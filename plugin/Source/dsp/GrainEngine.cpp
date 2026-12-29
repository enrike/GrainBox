// GrainBox — sound engine. SPDX-License-Identifier: GPL-3.0-or-later
#include "GrainEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace grainbox
{

static constexpr double PI = 3.14159265358979323846;
static constexpr auto relaxed = std::memory_order_relaxed;

static float dbToGain (float db) noexcept { return db <= MIN_DB ? 0.0f : std::pow (10.0f, db / 20.0f); }

// ================================================================ parameters
float mapParam (int param, float norm) noexcept
{
    const auto& s = kParamSpecs[param];
    const float x = std::clamp (norm, 0.0f, 1.0f);
    if (s.exponential) return s.min * std::pow (s.max / s.min, x);
    return s.min + x * (s.max - s.min);
}

float unmapParam (int param, float value) noexcept
{
    const auto& s = kParamSpecs[param];
    const float v = std::clamp (value, s.min, s.max);
    if (s.exponential) return std::clamp (std::log (v / s.min) / std::log (s.max / s.min), 0.0f, 1.0f);
    return std::clamp ((v - s.min) / (s.max - s.min), 0.0f, 1.0f);
}

// ================================================================ grain events
bool GrainEventFifo::push (const GrainEvent& e) noexcept
{
    const uint32_t wi = w.load (relaxed);
    if (wi - r.load (std::memory_order_acquire) >= (uint32_t) SIZE) return false;
    buf[wi % SIZE] = e;
    w.store (wi + 1, std::memory_order_release);
    return true;
}

bool GrainEventFifo::pop (GrainEvent& e) noexcept
{
    const uint32_t ri = r.load (relaxed);
    if (ri == w.load (std::memory_order_acquire)) return false;
    e = buf[ri % SIZE];
    r.store (ri + 1, std::memory_order_release);
    return true;
}

// ================================================================ delay line
void GrainEngine::Delay::init (int minLen)
{
    int len = 1;
    while (len < minLen) len <<= 1;
    buf.assign ((size_t) len, 0.0f);
    mask = len - 1;
    w = 0;
}

void GrainEngine::Delay::clear() noexcept
{
    if (! buf.empty()) std::memset (buf.data(), 0, buf.size() * sizeof (float));
    w = 0;
}

float GrainEngine::Delay::read (double d) const noexcept
{
    const double rp = (double) w - d;
    const double fl = std::floor (rp);
    const int i = (int) fl;
    const float f = (float) (rp - fl);
    const float a = buf[(size_t) (i & mask)], b = buf[(size_t) ((i + 1) & mask)];
    return a + f * (b - a);
}

// ================================================================ engine
GrainEngine::GrainEngine()
{
    for (auto& s : spaceSample) s.store (-1);
}

float GrainEngine::nextRandom (uint32_t& x) noexcept
{
    // xorshift32
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return (float) (x >> 8) * (1.0f / 16777216.0f);
}

void GrainEngine::panGains (float pan, float& gl, float& gr) noexcept
{
    const float q = std::clamp (pan * 0.5f + 0.5f, 0.0f, 1.0f);
    gl = std::cos (q * (float) PI * 0.5f);
    gr = std::sin (q * (float) PI * 0.5f);
}

void GrainEngine::prepare (double sampleRate)
{
    sr = sampleRate > 0 ? sampleRate : 44100.0;
    kSmooth = (float) (1.0 - std::exp (-1.0 / (SMOOTH_S * sr)));
    kMaster = (float) (1.0 - std::exp (-1.0 / (TAU_MASTER * sr)));
    fadeStep = (float) (1.0 / (STOP_S * sr));
    dcCoef = (float) std::exp (std::log (0.995) * 44100.0 / sr);   // the original's LeakDC 0.995 at 44.1 kHz, same cut-off
    uint32_t s = seed != 0 ? seed : 1u;
    for (auto& sp : space)
    {
        for (auto& d : sp.comb) d.init ((int) std::ceil (COMB_MAX_S * sr) + 4);
        for (auto& d : sp.apL) d.init ((int) std::ceil (AP_MAX_S * sr) + 4);
        for (auto& d : sp.apR) d.init ((int) std::ceil (AP_MAX_S * sr) + 4);
        sp.rng = s;
        s = s * 1664525u + 1013904223u;
        if (sp.rng == 0) sp.rng = 1;
        clearSpace (sp);
        sp.started = false;
        sp.gain = 1.0f;
        sp.wasOn = true;
    }
    frameCounter = 0;
    playGain = 0.0f;
    wasPlaying = false;
    mGain = 1.0f;
    status.frames.store (0, std::memory_order_release);
}

void GrainEngine::clearSpace (Space& sp) noexcept
{
    sp.active = 0;
    sp.trigPhase = 1.0;
    sp.rDur = sp.rRate = sp.rPos = SampleHold {};
    for (auto& d : sp.comb) d.clear();
    for (auto& d : sp.apL) d.clear();
    for (auto& d : sp.apR) d.clear();
    sp.dcxL = sp.dcyL = sp.dcxR = sp.dcyR = 0;
}

void GrainEngine::reset() noexcept
{
    for (auto& sp : space) clearSpace (sp);
}

void GrainEngine::tick (SampleHold& h, float freq, double sampleRate, uint32_t& rng) noexcept
{
    // Impulse.kr (freq) + TRand: a new value on each tick; freq 0 fires once (the first time) and then holds
    if (h.phase >= 1.0)
    {
        h.phase -= std::floor (h.phase);
        h.value = nextRandom (rng) * 2.0f - 1.0f;
    }
    h.phase += (double) std::max (0.0f, freq) / sampleRate;
}

void GrainEngine::updateReverbCoefficients (Space& sp) noexcept
{
    // CalcFeedback of SuperCollider: 60 dB decay time -> feedback = 0.001^(delay / decay)
    static const double log001 = std::log (0.001);
    for (int k = 0; k < 4; ++k)
    {
        const double dc = kCombBase[k] * sp.combMul, dl = kApBaseL[k] * sp.apMul, dr = kApBaseR[k] * sp.apMul;
        sp.combG[(size_t) k] = (float) std::exp (log001 * dc / std::max (0.01f, sp.combDec));
        sp.apG[(size_t) k] = (float) std::exp (log001 * dl / std::max (0.01f, sp.apDec));
        sp.apGR[(size_t) k] = (float) std::exp (log001 * dr / std::max (0.01f, sp.apDec));
    }
}

void GrainEngine::startGrain (int s, const SpaceParams& p) noexcept
{
    auto& sp = space[(size_t) s];
    const int slot = spaceSample[(size_t) s].load (std::memory_order_acquire);
    const SampleData* d = slot >= 0 && slot < MAX_SAMPLES ? samples[(size_t) slot].load (std::memory_order_acquire) : nullptr;
    if (d == nullptr || d->len < 4 || d->retired.load (relaxed)) return;
    if (sp.active >= MAX_GRAINS)
    {
        status.dropped[(size_t) s].fetch_add (1, relaxed);   // as TGrains: no new grain while the pool is full
        return;
    }
    // the region, in frames of the file (at least MIN_REGION and 4 frames)
    float c0 = std::clamp (p.clipStart, 0.0f, 1.0f - MIN_REGION);
    float c1 = std::clamp (p.clipEnd, c0 + MIN_REGION, 1.0f);
    int rs = (int) std::floor (c0 * (float) d->len);
    int rl = std::max (4, (int) std::floor (c1 * (float) d->len) - rs);
    if (rs + rl > d->len) { rl = std::min (rl, d->len); rs = d->len - rl; }

    const auto& v = p.v;
    const double durS = std::max (MIN_GRAIN_S, (double) v[Dur] + (double) sp.rDur.value * v[DurRandWidth]);
    const int len = std::max (4, (int) std::floor (durS * sr));
    // the pitch grid (Scale / Harmonic) puts the rate every grain plays on the grid (decision 23)
    const double rate = quantiseRate (ixi::pitchGridFromIndex (p.pitchGrid), p.scale,
                                      (double) v[Rate] + (double) sp.rRate.value * v[RateRandWidth]);
    const double step = rate * d->sr / sr;
    const double centreS = ((double) rs + (double) std::clamp (v[Centre], 0.0f, 1.0f) * rl) / d->sr
                         + (double) sp.rPos.value * v[CentreRandWidth];
    double pos = centreS * d->sr - 0.5 * len * step;
    pos = (double) rs + std::fmod (pos - (double) rs, (double) rl);
    if (pos < (double) rs) pos += (double) rl;

    const float pan = (nextRandom (sp.rng) * 2.0f - 1.0f) * std::clamp (v[Pan], 0.0f, 1.0f);
    float gl, gr;
    panGains (pan, gl, gr);
    const float amp = std::clamp (v[Amp], 0.0f, 1.0f);

    auto& g = sp.grains[(size_t) sp.active++];
    g.data = d;
    g.pos = pos;
    g.step = step;
    g.left = len;
    const double w = PI / (double) len;
    g.b1 = 2.0 * std::cos (w);
    g.y1 = std::sin (w);
    g.y2 = 0.0;
    g.gl = gl * amp;
    g.gr = gr * amp;
    g.regionStart = rs;
    g.regionLen = rl;
    status.started[(size_t) s].fetch_add (1, relaxed);

    double c = std::fmod (centreS * d->sr - (double) rs, (double) rl);
    if (c < 0) c += rl;
    GrainEvent e;
    e.space = (uint8_t) s;
    e.pos = (float) (c / rl);
    e.dur = (float) (len / sr);
    e.amp = amp;
    events.push (e);
}

void GrainEngine::processSpace (int s, const SpaceParams& p, float& outL, float& outR, bool trigger) noexcept
{
    auto& sp = space[(size_t) s];
    const auto& v = p.v;

    // random modulation (TRand + Impulse.kr)
    tick (sp.rDur, v[DurRandFreq], sr, sp.rng);
    tick (sp.rRate, v[RateRandFreq], sr, sp.rng);
    tick (sp.rPos, v[CentreRandFreq], sr, sp.rng);

    // trigger (Impulse.ar): a grain each time the phase wraps
    if (trigger)
    {
        if (sp.trigPhase >= 1.0)
        {
            sp.trigPhase -= std::floor (sp.trigPhase);
            startGrain (s, p);
        }
        sp.trigPhase += (double) std::max (0.0f, v[TrigRate]) / sr;
    }

    // grains
    float gL = 0, gR = 0;
    for (int i = 0; i < sp.active;)
    {
        auto& g = sp.grains[(size_t) i];
        const float* m = g.data->mono.data();
        const int rs = g.regionStart, rl = g.regionLen;
        const double fl = std::floor (g.pos);
        const int ip = (int) fl;
        const float f = (float) (g.pos - fl);
        float xm1, x0, x1, x2;
        if (ip - 1 >= rs && ip + 2 < rs + rl)
        {
            xm1 = m[ip - 1]; x0 = m[ip]; x1 = m[ip + 1]; x2 = m[ip + 2];
        }
        else
        {
            auto at = [m, rs, rl] (int k) { int o = (k - rs) % rl; if (o < 0) o += rl; return m[rs + o]; };
            xm1 = at (ip - 1); x0 = at (ip); x1 = at (ip + 1); x2 = at (ip + 2);
        }
        // cubic Hermite (as Lauki)
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        const float smp = ((c3 * f + c2) * f + c1) * f + x0;
        const float env = (float) (g.y1 * g.y1);
        gL += smp * env * g.gl;
        gR += smp * env * g.gr;
        const double y0 = g.b1 * g.y1 - g.y2;
        g.y2 = g.y1;
        g.y1 = y0;
        g.pos += g.step;
        if (g.pos >= (double) (rs + rl)) g.pos -= (double) rl;
        else if (g.pos < (double) rs) g.pos += (double) rl;
        if (--g.left <= 0) g = sp.grains[(size_t) --sp.active];   // remove (the last one takes its place)
        else ++i;
    }

    // reverb (the original's: mono send, 4 parallel combs, 2 x 4 allpasses in series, DC blocker)
    const float in = (gL + gR) * sp.send;
    float c = 0;
    for (int k = 0; k < 4; ++k)
    {
        auto& d = sp.comb[(size_t) k];
        const double ds = std::clamp ((double) kCombBase[k] * sp.combMul * sr, 1.0, (double) d.mask - 2.0);
        const float dv = d.read (ds);
        d.write (in + sp.combG[(size_t) k] * dv);
        c += dv;
    }
    float xl = c, xr = c;
    for (int k = 0; k < 4; ++k)
    {
        auto& dl = sp.apL[(size_t) k];
        const float vl = dl.read (std::clamp ((double) kApBaseL[k] * sp.apMul * sr, 1.0, (double) dl.mask - 2.0));
        const float dwl = vl * sp.apG[(size_t) k] + xl;
        dl.write (dwl);
        xl = vl - sp.apG[(size_t) k] * dwl;
        auto& dr = sp.apR[(size_t) k];
        const float vr = dr.read (std::clamp ((double) kApBaseR[k] * sp.apMul * sr, 1.0, (double) dr.mask - 2.0));
        const float dwr = vr * sp.apGR[(size_t) k] + xr;
        dr.write (dwr);
        xr = vr - sp.apGR[(size_t) k] * dwr;
    }
    const float yl = xl - sp.dcxL + dcCoef * sp.dcyL;
    sp.dcxL = xl; sp.dcyL = yl;
    const float yr = xr - sp.dcxR + dcCoef * sp.dcyR;
    sp.dcxR = xr; sp.dcyR = yr;

    outL = gL + yl;   // true stereo (fixes ORIGINAL.md §6.1)
    outR = gR + yr;
}

void GrainEngine::process (float* outL, float* outR, int n, const Params& p) noexcept
{
    const float mTarget = dbToGain (p.masterDb);

    if (p.play && ! wasPlaying)
    {
        for (auto& sp : space) { sp.trigPhase = 1.0; sp.gain = 1.0f; }
        playGain = 1.0f;
    }
    wasPlaying = p.play;

    for (int s = 0; s < NUM_SPACES; ++s)
    {
        auto& sp = space[(size_t) s];
        const auto& q = p.space[s];
        if (! sp.started)
        {
            sp.send = q.v[RevVol]; sp.combMul = q.v[CombDelay]; sp.combDec = q.v[CombDecay];
            sp.apMul = q.v[ApDelay]; sp.apDec = q.v[ApDecay];
            updateReverbCoefficients (sp);
            sp.started = true;
        }
        if (q.on && ! sp.wasOn) { sp.gain = 1.0f; sp.trigPhase = 1.0; }
        sp.wasOn = q.on;
    }

    for (int i = 0; i < n; ++i)
    {
        if (frameCounter % CONTROL_N == 0)
            for (auto& sp : space) updateReverbCoefficients (sp);
        ++frameCounter;
        mGain += kMaster * (mTarget - mGain);

        if (! p.play && playGain > 0.0f)
        {
            playGain -= fadeStep;
            if (playGain <= 0.0f) { playGain = 0.0f; reset(); }
        }
        if (playGain <= 0.0f)
        {
            outL[i] = 0.0f;
            if (outR != nullptr) outR[i] = 0.0f;
            continue;
        }

        float l = 0, r = 0;
        for (int s = 0; s < NUM_SPACES; ++s)
        {
            auto& sp = space[(size_t) s];
            const auto& q = p.space[s];
            if (! q.on && sp.gain > 0.0f)
            {
                sp.gain -= fadeStep;
                if (sp.gain <= 0.0f) { sp.gain = 0.0f; clearSpace (sp); }
            }
            if (sp.gain <= 0.0f) continue;
            sp.send += kSmooth * (q.v[RevVol] - sp.send);
            sp.combMul += kSmooth * (q.v[CombDelay] - sp.combMul);
            sp.combDec += kSmooth * (q.v[CombDecay] - sp.combDec);
            sp.apMul += kSmooth * (q.v[ApDelay] - sp.apMul);
            sp.apDec += kSmooth * (q.v[ApDecay] - sp.apDec);
            float sl, sr2;
            processSpace (s, q, sl, sr2, p.play && q.on);
            l += sl * sp.gain;
            r += sr2 * sp.gain;
        }
        const float g = mGain * playGain;
        outL[i] = l * g;
        if (outR != nullptr) outR[i] = r * g;
    }

    // status
    int retired = 0;
    for (int s = 0; s < NUM_SPACES; ++s)
    {
        const auto& sp = space[(size_t) s];
        status.grains[(size_t) s].store (sp.active, relaxed);
        for (int i = 0; i < sp.active; ++i) retired += sp.grains[(size_t) i].data->retired.load (relaxed) ? 1 : 0;
    }
    status.retiredRefs.store (retired, std::memory_order_release);
    status.frames.store (frameCounter, std::memory_order_release);
}

void GrainEngine::meter (const float* outL, const float* outR, int n) noexcept
{
    float pl = 0, pr = 0;
    for (int i = 0; i < n; ++i)
    {
        pl = std::max (pl, std::abs (outL[i]));
        if (outR != nullptr) pr = std::max (pr, std::abs (outR[i]));
    }
    if (outR == nullptr) pr = pl;
    if (pl > status.peakL.load (relaxed)) status.peakL.store (pl, relaxed);
    if (pr > status.peakR.load (relaxed)) status.peakR.store (pr, relaxed);
}

} // namespace grainbox
