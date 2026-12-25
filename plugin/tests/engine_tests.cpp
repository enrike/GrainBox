// GrainBox — engine tests: the pure DSP (no JUCE), at the sample rate given on the command line.
// Usage: grainbox_engine_tests <sampleRate>
// SPDX-License-Identifier: GPL-3.0-or-later
#include "dsp/GrainEngine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

using namespace grainbox;

static int failures = 0;
static void check (bool ok, const std::string& what)
{
    std::printf ("  %s %s\n", ok ? "[ok]  " : "[FAIL]", what.c_str());
    if (! ok) ++failures;
}
static std::string f2 (double v) { char b[64]; std::snprintf (b, sizeof (b), "%.4f", v); return b; }

static double SR = 48000.0;
static constexpr double PI = 3.14159265358979323846;

static std::unique_ptr<SampleData> makeSample (double fileSr, int len, float (*fn) (int, int, double))
{
    auto d = std::make_unique<SampleData>();
    d->sr = fileSr;
    d->len = len;
    d->mono.resize ((size_t) len);
    for (int i = 0; i < len; ++i) d->mono[(size_t) i] = fn (i, len, fileSr);
    return d;
}

/** Quiet defaults: one space (A) on, no randomness, no reverb, centred pan. */
static Params baseParams()
{
    Params p;
    for (auto& s : p.space)
    {
        s.v[Dur] = 0.1f; s.v[TrigRate] = 1.0f; s.v[Rate] = 1.0f; s.v[Centre] = 0.5f; s.v[Pan] = 0.0f; s.v[Amp] = 0.5f;
        s.v[CentreRandWidth] = 0; s.v[CentreRandFreq] = 0; s.v[DurRandWidth] = 0; s.v[DurRandFreq] = 0;
        s.v[RateRandWidth] = 0; s.v[RateRandFreq] = 0;
        s.v[RevVol] = 0; s.v[CombDelay] = 1; s.v[CombDecay] = 1; s.v[ApDelay] = 1; s.v[ApDecay] = 1;
        s.on = true;
    }
    p.space[1].on = false;
    p.play = true;
    return p;
}

struct Rig
{
    GrainEngine e;
    std::vector<std::unique_ptr<SampleData>> data;
    explicit Rig (uint32_t seed = 0x2004u) { e.seed = seed; e.prepare (SR); }
    void give (int space, std::unique_ptr<SampleData> d)
    {
        const int slot = (int) data.size();
        e.samples[(size_t) slot].store (d.get());
        e.spaceSample[(size_t) space].store (slot);
        data.push_back (std::move (d));
    }
    void render (const Params& p, double secs, std::vector<float>& L, std::vector<float>& R, int block = 256)
    {
        const int n = (int) std::lround (secs * SR);
        L.assign ((size_t) n, 0.0f);
        R.assign ((size_t) n, 0.0f);
        for (int i = 0; i < n; i += block)
        {
            const int m = std::min (block, n - i);
            e.process (L.data() + i, R.data() + i, m, p);
        }
    }
};

static float dc (int, int, double) { return 1.0f; }
static float ramp (int i, int len, double) { return (float) i / (float) len; }
static float sine441 (int i, int, double fs) { return std::sin (2.0 * PI * 441.0 * i / fs); }
static float regionOnes (int i, int len, double) { return i >= len / 4 && i < len / 2 ? 1.0f : 0.0f; }

/** Runs of non-zero output (grains apart): their lengths. */
static std::vector<int> runs (const std::vector<float>& x)
{
    std::vector<int> r;
    int cur = 0;
    for (float v : x)
    {
        if (std::abs (v) > 1e-9f) ++cur;
        else if (cur > 0) { r.push_back (cur); cur = 0; }
    }
    if (cur > 0) r.push_back (cur);
    return r;
}

static int zeroCrossings (const std::vector<float>& x, int a, int b)
{
    int z = 0;
    for (int i = a + 1; i < b; ++i) if ((x[(size_t) i - 1] < 0) != (x[(size_t) i] < 0)) ++z;
    return z;
}

int main (int argc, char** argv)
{
    if (argc > 1) SR = std::atof (argv[1]);
    std::printf ("GrainBox engine tests at %.0f Hz\n", SR);

    // ---------------------------------------------------------------- mapping (box <-> parameter)
    {
        bool ends = true;
        for (int p = 0; p < kNumParams; ++p)
            ends = ends && std::abs (mapParam (p, 0) - kParamSpecs[p].min) < 1e-6f && std::abs (mapParam (p, 1) - kParamSpecs[p].max) < 1e-4f;
        check (ends, "every parameter: box 0 / 1 = the range ends");
        bool round = true;
        for (int p = 0; p < kNumParams; ++p)
            for (float x : { 0.0f, 0.13f, 0.5f, 0.77f, 1.0f }) round = round && std::abs (unmapParam (p, mapParam (p, x)) - x) < 1e-5f;
        check (round, "box -> parameter -> box round trip");
        check (std::abs (mapParam (TrigRate, 0.5f) - std::sqrt (60.0f)) < 1e-4f, "trigger rate is exponential: middle = 7.746 /s");
        check (std::abs (mapParam (Dur, 0.48f) - 0.1108f) < 0.0005f, "grain duration 0.01 ... 1.5 s exp: 0.48 = 0.11 s (the default)");
        check (std::abs (mapParam (Rate, 0.75f) - 1.0f) < 1e-6f && std::abs (mapParam (Rate, 0.5f)) < 1e-6f, "rate -2 ... +2 linear: 0.75 = 1, 0.5 = 0");
        check (std::abs (mapParam (CombDelay, 0.2f) - 1.208f) < 1e-4f && std::abs (mapParam (ApDecay, 0.1f) - 2.009f) < 1e-4f,
               "reverb ranges as the original (comb x0.01..6, allpass decay 0.01..20 s)");
        float l, r;
        GrainEngine::panGains (0, l, r);
        bool pan = std::abs (l - 0.70711f) < 1e-4f && std::abs (r - 0.70711f) < 1e-4f;
        GrainEngine::panGains (-1, l, r);
        pan = pan && std::abs (l - 1) < 1e-6f && std::abs (r) < 1e-6f;
        GrainEngine::panGains (1, l, r);
        pan = pan && std::abs (l) < 1e-6f && std::abs (r - 1) < 1e-6f;
        check (pan, "pan law of TGrains: centre 0.707 / 0.707, hard left 1 / 0, hard right 0 / 1");
    }

    std::vector<float> L, R, L2, R2;

    // ---------------------------------------------------------------- trigger rate
    {
        Rig rig;
        rig.give (0, makeSample (44100, 44100, dc));
        auto p = baseParams();
        p.space[0].v[TrigRate] = 10;
        p.space[0].v[Dur] = 0.02f;
        rig.render (p, 2.0, L, R);
        const auto n = rig.e.status.started[0].load();
        check (n == 20 || n == 21, "10 grains per second: " + std::to_string (n) + " in 2 s");
        check (std::abs (L[0]) > 0 || std::abs (L[1]) > 0, "the first grain starts at once on Play");
    }

    // ---------------------------------------------------------------- grain length, envelope, level
    {
        Rig rig;
        rig.give (0, makeSample (44100, 88200, dc));
        auto p = baseParams();
        p.space[0].v[Dur] = 0.05f;
        rig.render (p, 0.5, L, R);
        const auto rr = runs (L);
        const int expect = (int) std::floor (0.05 * SR);
        check (! rr.empty() && std::abs (rr[0] - expect) <= 1, "grain length = duration (" + std::to_string (rr.empty() ? 0 : rr[0]) + " samples)");
        float peak = 0;
        for (float v : L) peak = std::max (peak, v);
        check (std::abs (peak - 0.5f * 0.70711f) < 0.002f, "peak = amp x 0.707 (centre pan): " + f2 (peak));
        const float quarter = L[(size_t) (expect / 4)];
        check (std::abs (quarter / peak - 0.5f) < 0.02f, "sin^2 envelope: a quarter in, half the peak (" + f2 (quarter / peak) + ")");
        bool same = true;
        for (size_t i = 0; i < L.size(); ++i) same = same && std::abs (L[i] - R[i]) < 1e-6f;
        check (same, "true stereo: a centred grain is the same on L and R (the original's right = L + R, ORIGINAL.md 6.1)");
    }

    // ---------------------------------------------------------------- shortest grain with random duration
    {
        Rig rig;
        rig.give (0, makeSample (44100, 88200, dc));
        auto p = baseParams();
        p.space[0].v[TrigRate] = 4;
        p.space[0].v[Dur] = 0.01f;
        p.space[0].v[DurRandWidth] = 0.2f;
        p.space[0].v[DurRandFreq] = 10;
        rig.render (p, 4.0, L, R);
        const auto rr = runs (L);
        int shortest = 1 << 30, longest = 0;
        for (int v : rr) { shortest = std::min (shortest, v); longest = std::max (longest, v); }
        check (rr.size() >= 14 && shortest >= (int) std::floor (MIN_GRAIN_S * SR) - 1,
               "grains never shorter than 0.01 s (no 4-sample clicks, ORIGINAL.md 6.5): shortest " + std::to_string (shortest));
        check (longest > shortest + (int) (0.05 * SR), "the random width changes the length (longest " + std::to_string (longest) + ")");

        Rig hold;
        hold.give (0, makeSample (44100, 88200, dc));
        p.space[0].v[DurRandFreq] = 0;
        p.space[0].v[Dur] = 0.2f;
        hold.render (p, 3.0, L, R);
        const auto hr = runs (L);
        bool equal = hr.size() >= 3;
        for (int v : hr) equal = equal && std::abs (v - hr[0]) <= 1;
        check (equal, "random rate 0: the value drawn at the start is held (Impulse.kr (0) fires once)");
    }

    // ---------------------------------------------------------------- rate
    {
        Rig rig;
        rig.give (0, makeSample (22050, 44100, sine441));
        auto p = baseParams();
        p.space[0].v[Dur] = 0.4f;
        rig.render (p, 0.5, L, R);
        const int a = (int) (0.1 * SR), b = (int) (0.3 * SR);
        const double hz = zeroCrossings (L, a, b) / 2.0 / 0.2;
        check (std::abs (hz - 441.0) < 8.0, "rate 1 plays the file at its own speed (22.05 kHz file): " + f2 (hz) + " Hz");
        p.space[0].v[Rate] = 2;
        Rig rig2;
        rig2.give (0, makeSample (22050, 44100, sine441));
        rig2.render (p, 0.5, L, R);
        const double hz2 = zeroCrossings (L, a, b) / 2.0 / 0.2;
        check (std::abs (hz2 - 882.0) < 12.0, "rate 2: an octave up (" + f2 (hz2) + " Hz)");
        p.space[0].v[Rate] = 0;
        Rig rig0;
        rig0.give (0, makeSample (22050, 44100, sine441));
        rig0.render (p, 0.5, L, R);
        check (zeroCrossings (L, a, b) <= 2, "rate 0: no oscillation (the original's 'inaudible' centre)");
    }
    {
        auto forward = [] (float rate)
        {
            Rig rig;
            rig.give (0, makeSample (44100, 88200, ramp));
            auto p = baseParams();
            p.space[0].v[Dur] = 0.2f;
            p.space[0].v[Rate] = rate;
            std::vector<float> l, r;
            rig.render (p, 0.3, l, r);
            const size_t len = (size_t) (0.2 * SR);
            return l[len * 4 / 10] < l[len * 6 / 10];   // the envelope is symmetric: the ramp decides
        };
        check (forward (1.0f) && ! forward (-1.0f), "negative rate reads backwards");
    }

    // ---------------------------------------------------------------- pitch grid on the rate axis (decision 23)
    {
        using ixi::PitchGrid;
        const double semi = std::exp2 (1.0 / 12.0);
        check (std::abs (quantiseRate (PitchGrid::Scale, 0, 1.02) - 1.0) < 1e-9
               && std::abs (quantiseRate (PitchGrid::Scale, 0, -1.02) + 1.0) < 1e-9, "Scale (chromatic): 1.02 (+0.34 st) -> 1, -1.02 -> -1 (sign kept)");
        check (std::abs (quantiseRate (PitchGrid::Scale, 0, 1.04) - semi) < 1e-9, "Scale (chromatic): 1.04 (+0.68 st) -> one semitone up");
        check (std::abs (quantiseRate (PitchGrid::Scale, ixi::kDefaultScale, 1.10) - std::exp2 (3.0 / 12.0)) < 1e-9,
               "Scale (minor pentatonic): 1.10 (+1.65 st) -> +3 st, the nearest note of the scale");
        check (quantiseRate (PitchGrid::Scale, 0, 0.0) == 0.0 && quantiseRate (PitchGrid::Harmonic, 0, 0.0) == 0.0, "rate 0 stays silent");
        check (std::abs (quantiseRate (PitchGrid::Harmonic, 0, 0.70) - 0.75) < 1e-9 && std::abs (quantiseRate (PitchGrid::Harmonic, 0, 1.97) - 2.0) < 1e-9,
               "Harmonic: the rates k / 8, nearest in semitones (0.70 -> 6/8, 1.97 -> 16/8)");
        check (quantiseRate (PitchGrid::Off, 0, 1.03) == 1.03 && quantiseRate (PitchGrid::Cents, 0, 1.03) == 1.03,
               "Off / Cents leave the sounding rate");
        check (snapRate (PitchGrid::Scale, 0, 0.05, 10) == 0.0 && snapRate (PitchGrid::Cents, 0, -0.05, 10) == 0.0,
               "a dragged Red box near the middle lands on 0");
        check (std::abs (snapRate (PitchGrid::Cents, 0, 1.0, 50) - 1.0) < 1e-9
               && std::abs (snapRate (PitchGrid::Cents, 0, std::exp2 (0.3 / 12.0), 50) - std::exp2 (0.5 / 12.0)) < 1e-9,
               "Cents: snaps to the cent step (30 ct -> 50 ct)");
        check (std::abs (nextGridRate (PitchGrid::Scale, 0, 1.0, 1) - semi) < 1e-9 && std::abs (nextGridRate (PitchGrid::Scale, 0, 1.0, -1) - 1.0 / semi) < 1e-9
               && nextGridRate (PitchGrid::Scale, 0, std::exp2 (-36.0 / 12.0), -1) == 0.0 && nextGridRate (PitchGrid::Scale, 0, 2.0, 1) == 2.0,
               "next grid rate: semitone steps, then 0 below the lowest, none above 2");
        int lines = 0;
        forEachGridRate (PitchGrid::Harmonic, 0, [&] (double, bool) { ++lines; });
        check (lines == 16, "Harmonic grid: h1 ... h16 (" + std::to_string (lines) + ")");

        // every scale: the lines drawn are where a drag lands, what the arrows step through and what sounds (Pelog lies between semitones)
        bool agree = true, inOctave = true;
        for (int sc = 0; sc < ixi::kNumScales; ++sc)
        {
            std::vector<double> drawn;
            forEachGridRate (PitchGrid::Scale, sc, [&] (double r, bool) { drawn.push_back (r); });
            inOctave = inOctave && (int) drawn.size() == 4 * ixi::kScales[sc].count + 1;   // 4 octaves and the top root
            double r = drawn.front();
            for (size_t i = 0; i < drawn.size(); ++i)
            {
                const double x = drawn[i];
                agree = agree && std::abs (quantiseRate (PitchGrid::Scale, sc, x) - x) < 1e-9 && std::abs (snapRate (PitchGrid::Scale, sc, -x, 10) + x) < 1e-9
                        && std::abs (r - x) < 1e-9;
                r = nextGridRate (PitchGrid::Scale, sc, r, 1);
            }
            for (double x = 0.125; x < 2.0; x += 0.00137)   // anywhere else, the nearest line in pitch
            {
                double best = drawn.front();
                for (double l : drawn) if (std::abs (std::log2 (l / x)) < std::abs (std::log2 (best / x))) best = l;
                agree = agree && std::abs (quantiseRate (PitchGrid::Scale, sc, x) - best) < 1e-9;
            }
        }
        check (inOctave && ixi::kNumScales == 16, "16 scales, each with all its notes on the axis");
        check (agree, "every scale: lines, drag, arrows and sound agree");
        check (std::abs (quantiseRate (PitchGrid::Scale, 12, 1.15) - std::exp2 (2.7 / 12.0)) < 1e-9, "Pelog: 1.15 (+2.42 st) -> +2.7 st, between two semitones");

        // the engine plays the quantised rate: Red at 1.04 with Scale (chromatic) sounds one semitone up
        auto playedHz = [&] (int grid, int scaleIndex = 0, float red = 1.02f)
        {
            Rig rig;
            rig.give (0, makeSample (22050, 44100, sine441));
            auto p = baseParams();
            p.space[0].v[Dur] = 0.4f;
            p.space[0].v[Rate] = red;
            p.space[0].pitchGrid = grid;
            p.space[0].scale = scaleIndex;
            rig.render (p, 0.5, L, R);
            const int a = (int) (0.1 * SR), b = (int) (0.3 * SR);
            return zeroCrossings (L, a, b) / 2.0 / 0.2;
        };
        const double off = playedHz ((int) PitchGrid::Off), scale = playedHz ((int) PitchGrid::Scale);
        check (std::abs (off - 441.0 * 1.02) < 5.0 && std::abs (scale - 441.0) < 5.0,
               "grid Scale: rate 1.02 plays at 1 (" + f2 (off) + " Hz off, " + f2 (scale) + " Hz on the grid)");
        const double pelog = playedHz ((int) PitchGrid::Scale, 12, 1.15f);
        check (std::abs (pelog - 441.0 * std::exp2 (2.7 / 12.0)) < 4.0, "Pelog sounds between two semitones: " + f2 (pelog) + " Hz (515.4)");
    }

    // ---------------------------------------------------------------- region
    {
        Rig rig;
        rig.give (0, makeSample (44100, 44100, regionOnes));
        auto p = baseParams();
        p.space[0].clipStart = 0.25f;
        p.space[0].clipEnd = 0.5f;
        p.space[0].v[Dur] = 0.6f;
        p.space[0].v[Rate] = 2;
        rig.render (p, 0.62, L, R);
        const int len = (int) std::floor (0.6 * SR);
        double worst = 0;
        double y1 = std::sin (PI / len), y2 = 0, b1 = 2 * std::cos (PI / len);
        for (int i = 0; i < len; ++i)
        {
            const double expect = y1 * y1 * 0.5 * 0.70710678;
            worst = std::max (worst, std::abs (L[(size_t) i] - expect));
            const double y0 = b1 * y1 - y2; y2 = y1; y1 = y0;
        }
        check (worst < 1e-3, "grains wrap inside the region (never read outside it): max error " + f2 (worst));
    }

    // ---------------------------------------------------------------- grain pool
    {
        Rig rig;
        rig.give (0, makeSample (44100, 88200, dc));
        auto p = baseParams();
        p.space[0].v[TrigRate] = 200;
        p.space[0].v[Dur] = 1.5f;
        p.space[0].v[Amp] = 0.01f;
        rig.render (p, 1.0, L, R);
        check (rig.e.status.grains[0].load() == MAX_GRAINS && rig.e.status.dropped[0].load() > 0,
               "pool of 128 grains: full, new grains dropped (" + std::to_string (rig.e.status.dropped[0].load()) + ")");
    }

    // ---------------------------------------------------------------- reverb delays (whole box range)
    {
        auto firstEcho = [] (float combDelay)
        {
            Rig rig;
            rig.give (0, makeSample (44100, 88200, dc));
            auto p = baseParams();
            p.space[0].v[Dur] = 0.01f;
            p.space[0].v[RevVol] = 0.3f;
            p.space[0].v[CombDelay] = combDelay;
            p.space[0].v[CombDecay] = 0.01f;
            p.space[0].v[ApDelay] = 0.01f;
            p.space[0].v[ApDecay] = 0.01f;
            std::vector<float> l, r;
            rig.render (p, 0.9, l, r);
            const size_t from = (size_t) (0.012 * SR);
            for (size_t i = from; i < l.size(); ++i) if (std::abs (l[i]) > 1e-4f) return (double) i / SR;
            return -1.0;
        };
        const double e6 = firstEcho (6.0f), e1 = firstEcho (1.0f);
        check (std::abs (e6 - 0.038685 * 6) < 0.004, "comb delay x6: first echo at 0.232 s (the original clipped at 0.1 s): " + f2 (e6));
        check (std::abs (e1 - 0.038685) < 0.004, "comb delay x1: first echo at 0.039 s: " + f2 (e1));
    }

    // ---------------------------------------------------------------- stop and space off: 30 ms fades
    {
        Rig rig;
        rig.give (0, makeSample (44100, 88200, dc));
        auto p = baseParams();
        p.space[0].v[Dur] = 1.0f;
        p.space[0].v[RevVol] = 0.2f;
        rig.render (p, 0.5, L, R);
        p.play = false;
        rig.render (p, 0.1, L, R);
        const int fade = (int) std::ceil (STOP_S * SR);
        float jump = 0, after = 0;
        for (int i = 1; i < fade; ++i) jump = std::max (jump, std::abs (L[(size_t) i] - L[(size_t) i - 1]));
        for (size_t i = (size_t) fade + 2; i < L.size(); ++i) after = std::max (after, std::abs (L[i]));
        check (L[0] > 0.2f && jump < 0.001f, "Stop fades out (no click): largest step " + f2 (jump));
        check (after == 0.0f && rig.e.status.grains[0].load() == 0, "after 30 ms: silent, grains and reverb cleared");

        Rig r2;
        r2.give (0, makeSample (44100, 88200, dc));
        r2.give (1, makeSample (44100, 88200, dc));
        auto q = baseParams();
        q.space[1].on = true;
        q.space[0].v[Dur] = q.space[1].v[Dur] = 1.0f;
        r2.render (q, 0.5, L, R);
        q.space[1].on = false;
        r2.render (q, 0.1, L, R);
        const float level = L.back();
        check (r2.e.status.grains[1].load() == 0 && r2.e.status.grains[0].load() > 0 && level > 0.1f,
               "space B Off: B fades out and stops, A plays on");
        q.space[1].on = true;
        r2.render (q, 0.05, L, R);
        check (r2.e.status.grains[1].load() > 0, "space B On again: it starts at once");
    }

    // ---------------------------------------------------------------- determinism and block size
    {
        auto run = [] (uint32_t seed, int block, std::vector<float>& l, std::vector<float>& r)
        {
            Rig rig (seed);
            rig.give (0, makeSample (44100, 44100, sine441));
            rig.give (1, makeSample (48000, 30000, ramp));
            auto p = baseParams();
            p.space[1].on = true;
            for (auto& s : p.space)
            {
                s.v[TrigRate] = 23; s.v[Dur] = 0.13f; s.v[Pan] = 1; s.v[RevVol] = 0.2f; s.v[CombDelay] = 2.5f; s.v[ApDelay] = 3;
                s.v[DurRandWidth] = 0.05f; s.v[DurRandFreq] = 3; s.v[RateRandWidth] = 0.2f; s.v[RateRandFreq] = 7;
                s.v[CentreRandWidth] = 0.1f; s.v[CentreRandFreq] = 5;
            }
            rig.render (p, 1.5, l, r, block);
        };
        run (7, 64, L, R);
        run (7, 517, L2, R2);
        double diff = 0;
        for (size_t i = 0; i < L.size(); ++i) diff = std::max (diff, (double) std::abs (L[i] - L2[i]) + std::abs (R[i] - R2[i]));
        check (diff == 0.0, "same output whatever the block size (64 / 517)");
        run (8, 64, L2, R2);
        diff = 0;
        for (size_t i = 0; i < L.size(); ++i) diff = std::max (diff, (double) std::abs (L[i] - L2[i]));
        check (diff > 1e-3, "another seed: another random texture");
        bool finite = true;
        float peak = 0;
        for (size_t i = 0; i < L.size(); ++i) { finite = finite && std::isfinite (L[i]) && std::isfinite (R[i]); peak = std::max (peak, std::abs (L[i])); }
        check (finite && peak > 0.01f, "both spaces with every random modulation and the reverb: finite, sounding");
    }

    // ---------------------------------------------------------------- deleted sample
    {
        Rig rig;
        rig.give (0, makeSample (44100, 88200, dc));
        auto p = baseParams();
        p.space[0].v[TrigRate] = 20;
        rig.render (p, 0.2, L, R);
        rig.data[0]->retired.store (true);
        const auto before = rig.e.status.started[0].load();
        rig.render (p, 0.3, L, R);
        check (rig.e.status.started[0].load() == before && rig.e.status.grains[0].load() == 0 && rig.e.status.retiredRefs.load() == 0,
               "a deleted sample starts no new grain; when the last one ends nothing refers to it");
    }

    std::printf ("%s\n", failures == 0 ? "ALL OK" : (std::to_string (failures) + " FAILURES").c_str());
    return failures == 0 ? 0 : 1;
}
