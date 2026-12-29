// GrainBox — sound engine. SPDX-License-Identifier: GPL-3.0-or-later
//
// Two grain spaces (A, B), each granulating its own mono sound with the 17 parameters set by its 10 boxes, plus the
// original's comb + allpass reverb per space (docs/ORIGINAL.md §3, docs/DESIGN.md §4). Everything that sounds runs
// here, on the audio thread, so it works with the editor closed and when a host renders offline.
//
// Does not depend on JUCE: it is tested with a plain executable (plugin/tests/engine_tests.cpp).
//
// Timing: grains start on a sample-accurate trigger (as SuperCollider's Impulse.ar); the reverb coefficients are
// recomputed every CONTROL_N samples counted from prepare() (not from the block start), so the output does not
// depend on the block size.
//
// Threads:
//  - audio thread: prepare(), process(), reset(). Never allocates, locks or frees memory (prepare() allocates the
//    delay lines; hosts call it outside the audio callback).
//  - message thread: writes the sample table and the space -> sample slots (atomics), reads the Status and drains
//    the grain events (single consumer).
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "RateGrid.h"

namespace grainbox
{

constexpr int NUM_SPACES = 2;          // A and B, as the original (decision 2)
constexpr int NUM_BOXES = 10;          // per space (decision 3)
constexpr int MAX_GRAINS = 128;        // per space (decision 17; the original's TGrains had 63)
constexpr int MAX_SAMPLES = 512;       // sample library slots
constexpr int CONTROL_N = 16;          // reverb coefficient period in samples

constexpr double MIN_GRAIN_S = 0.01;   // shortest grain, also after the random offset (fixes ORIGINAL.md §6.5)
constexpr double COMB_MAX_S = 0.6;     // comb delay line (the original: 0.1 s, clipped; fixes §6.6)
constexpr double AP_MAX_S = 0.6;       // allpass delay line (the original: 0.15 s)
constexpr double SMOOTH_S = 0.05;      // reverb controls glide (time constant)
constexpr double STOP_S = 0.030;       // Stop / space Off: 30 ms fade-out (ixi-juce-guide §6)
constexpr double TAU_MASTER = 0.015;   // master volume smoothing
constexpr float MIN_REGION = 0.01f;    // shortest region (guide: kMinClipSpan)

constexpr float MIN_DB = -60.0f, MAX_DB = 6.0f;   // volumes in dB, as the other apps; MIN_DB = silence

// The reverb delay times of the original, as compiled in synthdefs/granny.scsyndef (ORIGINAL.md §3.4)
inline constexpr float kCombBase[4] = { 0.038685f, 0.053236f, 0.082242f, 0.081810f };
inline constexpr float kApBaseL[4]  = { 0.004886f, 0.025630f, 0.023824f, 0.048287f };
inline constexpr float kApBaseR[4]  = { 0.008809f, 0.016636f, 0.033615f, 0.013965f };

// ---------------------------------------------------------------- the 17 parameters of a space
enum Param
{
    Dur, TrigRate, Rate, Centre, Pan, Amp,
    CentreRandWidth, CentreRandFreq, DurRandWidth, DurRandFreq, RateRandWidth, RateRandFreq,
    RevVol, CombDelay, CombDecay, ApDelay, ApDecay,
    kNumParams
};

struct ParamSpec
{
    const char* id;        // suffix of the host parameter id ("a_dur")
    const char* name;      // "Grain duration"
    float min, max;
    bool exponential;      // the original's \exponential warp; otherwise linear
    const char* unit;      // for the display: "s", "/s", "Hz", "x", ""
};

inline constexpr ParamSpec kParamSpecs[kNumParams] = {
    { "dur",             "Grain duration",           0.01f, 1.5f,  true,  "s" },    // original 0.1 ... 1.5 (decision 5)
    { "trigRate",        "Trigger rate",             1.0f,  60.0f, true,  "/s" },
    { "rate",            "Rate",                     -2.0f, 2.0f,  false, "" },
    { "centre",          "Position",                 0.0f,  1.0f,  false, "%" },    // fraction of the region
    { "pan",             "Pan spread",               0.01f, 1.0f,  false, "" },
    { "amp",             "Amplitude",                0.0f,  0.9f,  false, "" },
    { "centreRandWidth", "Position random width",    0.0f,  0.4f,  false, "s" },
    { "centreRandFreq",  "Position random rate",     0.0f,  10.0f, false, "Hz" },
    { "durRandWidth",    "Duration random width",    0.0f,  0.4f,  false, "s" },
    { "durRandFreq",     "Duration random rate",     0.0f,  10.0f, false, "Hz" },
    { "rateRandWidth",   "Rate random width",        0.0f,  0.3f,  false, "" },
    { "rateRandFreq",    "Rate random rate",         0.0f,  10.0f, false, "Hz" },
    { "revVol",          "Reverb send",              0.0f,  0.3f,  false, "" },
    { "combDelay",       "Comb delay",               0.01f, 6.0f,  false, "x" },
    { "combDecay",       "Comb decay",               0.01f, 10.0f, false, "s" },
    { "apDelay",         "Allpass delay",            0.01f, 10.0f, false, "x" },
    { "apDecay",         "Allpass decay",            0.01f, 20.0f, false, "s" },
};

/** Box coordinate (0..1) -> parameter value, with the original's warp. */
float mapParam (int param, float norm) noexcept;
/** Parameter value -> box coordinate (0..1). */
float unmapParam (int param, float value) noexcept;

struct SpaceParams
{
    float v[kNumParams] {};
    float clipStart = 0.0f, clipEnd = 1.0f;   // region of the sound, 0..1
    bool on = true;
    int pitchGrid = 0;                        // ixi::PitchGrid of the space (decision 23)
    int scale = ixi::kDefaultScale;
};

struct Params
{
    SpaceParams space[NUM_SPACES];
    float masterDb = 0.0f;
    bool play = false;
};

/** Immutable mono sample. The model creates it and frees it on the message thread once no grain uses it. */
struct SampleData
{
    std::vector<float> mono;     // stereo files are mixed to mono (decision 10)
    int len = 0;
    double sr = 44100.0;
    std::atomic<bool> retired { false };   // set when deleted; freed when status.retiredRefs is 0
};

/** One grain started, for the field's grain marks. */
struct GrainEvent
{
    uint8_t space = 0;
    float pos = 0;       // centre of the grain in the region, 0..1
    float dur = 0;       // seconds
    float amp = 0;
};

/** Single producer (audio thread) / single consumer (message thread) ring of grain events; drops when full. */
class GrainEventFifo
{
public:
    static constexpr int SIZE = 1024;
    bool push (const GrainEvent& e) noexcept;
    bool pop (GrainEvent& e) noexcept;
private:
    std::array<GrainEvent, SIZE> buf {};
    std::atomic<uint32_t> w { 0 }, r { 0 };
};

/** Published by the audio thread at the end of every block. */
struct Status
{
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };          // max since the last read (post-master)
    std::array<std::atomic<int32_t>, NUM_SPACES> grains {};     // grains sounding now, per space
    std::array<std::atomic<uint32_t>, NUM_SPACES> started {};   // +1 per grain started (tests)
    std::array<std::atomic<uint32_t>, NUM_SPACES> dropped {};   // +1 per grain not started, pool full (tests)
    std::atomic<int32_t> retiredRefs { 0 };                     // grains still using retired samples
    std::atomic<int64_t> frames { 0 };                          // frames processed since prepare()
};

class GrainEngine
{
public:
    GrainEngine();

    // --- message thread ---
    std::array<std::atomic<const SampleData*>, MAX_SAMPLES> samples {};
    std::array<std::atomic<int32_t>, NUM_SPACES> spaceSample {};   // index in `samples`, -1 = none
    Status status;
    GrainEventFifo events;
    uint32_t seed = 0x2004u;      // random generators (set before prepare(); tests)

    // --- audio thread ---
    void prepare (double sampleRate);
    void process (float* outL, float* outR, int n, const Params& p) noexcept;
    /** The L/R meters: call it with what goes out, after the limiter. R = nullptr: mono. */
    void meter (const float* L, const float* R, int n) noexcept;
    void reset() noexcept;        // every grain and reverb tail silent at once (no fade)

    /** Equal-power pan of TGrains: gains for a pan of -1..+1 (0 = 0.707 each). */
    static void panGains (float pan, float& gl, float& gr) noexcept;

private:
    struct Grain
    {
        const SampleData* data = nullptr;
        double pos = 0, step = 0;              // read position (frames of the file) and increment per output sample
        int left = 0;                          // output samples left
        double b1 = 0, y1 = 0, y2 = 0;         // sin^2 envelope (recursive sine, as TGrains)
        float gl = 0, gr = 0;
        int regionStart = 0, regionLen = 1;    // wrap inside the region (frames)
    };

    struct Delay
    {
        std::vector<float> buf;
        int mask = 0, w = 0;
        void init (int minLen);
        void clear() noexcept;
        float read (double delaySamples) const noexcept;   // linear interpolation
        void write (float v) noexcept { buf[(size_t) w] = v; w = (w + 1) & mask; }
    };

    struct SampleHold   // TRand + Impulse.kr: a new uniform value in -1..1 on each tick
    {
        double phase = 1.0;
        float value = 0;
    };

    struct Space
    {
        std::array<Grain, MAX_GRAINS> grains {};
        int active = 0;
        double trigPhase = 1.0;                // >= 1: the first grain starts at once
        SampleHold rDur, rRate, rPos;
        uint32_t rng = 1;
        float gain = 1.0f;                     // On / Off fade
        bool wasOn = true;
        // reverb
        std::array<Delay, 4> comb;
        std::array<Delay, 4> apL, apR;
        float send = 0, combMul = 1, combDec = 1, apMul = 1, apDec = 1;   // smoothed controls
        std::array<float, 4> combD {}, combG {}, apDL {}, apDR {}, apG {};
        std::array<float, 4> apGR {};
        float dcxL = 0, dcyL = 0, dcxR = 0, dcyR = 0;
        bool started = false;                  // controls initialised (no glide from defaults)
    };

    void processSpace (int s, const SpaceParams& sp, float& outL, float& outR, bool trigger) noexcept;
    void startGrain (int s, const SpaceParams& sp) noexcept;
    void updateReverbCoefficients (Space& sp) noexcept;
    void clearSpace (Space& sp) noexcept;
    static float nextRandom (uint32_t& state) noexcept;   // 0..1
    static void tick (SampleHold& h, float freq, double sr, uint32_t& rng) noexcept;

    std::array<Space, NUM_SPACES> space {};
    double sr = 44100.0;
    float kSmooth = 0, kMaster = 0, mGain = 1.0f, dcCoef = 0.995f;
    float playGain = 0.0f, fadeStep = 0.0f;
    bool wasPlaying = false;
    int64_t frameCounter = 0;
};

} // namespace grainbox
