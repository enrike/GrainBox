// GrainBox — the ixi pitch grid (ixi/snippets/PitchGrid.h: Off / Cents / Scale / Harmonic) adapted to the Red box's
// rate axis (decision 23). No JUCE: used by the engine (audio thread, no allocation) and by the UI.
//
// The Red box sets a playback rate -2 ... +2, linear (decision 6): 0 = silence, below 0 = backwards. A rate r is
// the pitch 12 * log2 (|r|) semitones above the sample's own pitch (rate 1 = 0 st = the root of the scales), played
// forwards or backwards by its sign. The grid works on |r| and keeps the sign:
//  - pitch range of the grid: RATE_GRID_LO_ST (-36 st, rate 1/8) ... RATE_GRID_HI_ST (+12 st, rate 2, the top);
//  - Harmonic: the harmonic series of the lowest pitch (rate 1/8): the rates k / 8, evenly spaced on the axis, with
//    the sample's own pitch as h8;
//  - a dragged Red box near the middle (|r| below half the lowest grid rate) lands on 0 (silence);
//  - Scale / Harmonic also quantise the rate every grain plays (Red + the Pale red random), as the other apps make
//    every item sound on the grid; a rate of exactly 0 stays silent.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

#include "../ixi/snippets/PitchGrid.h"

namespace grainbox
{

constexpr double RATE_GRID_LO_ST = -36.0;   // rate 1/8
constexpr double RATE_GRID_HI_ST = 12.0;    // rate 2 (the top of the Red axis)

inline double rateOfSemitones (double st) noexcept { return std::exp2 (st / 12.0); }
inline double semitonesOfRate (double absRate) noexcept { return 12.0 * std::log2 (absRate); }
inline double lowestGridRate() noexcept { return rateOfSemitones (RATE_GRID_LO_ST); }

/** The rate a grain plays: Scale / Harmonic put it on the grid (sign kept), Off / Cents leave it. */
inline double quantiseRate (ixi::PitchGrid grid, int scale, double rate) noexcept
{
    if ((grid != ixi::PitchGrid::Scale && grid != ixi::PitchGrid::Harmonic) || ! (std::abs (rate) > 0.0) || ! std::isfinite (rate))
        return rate;
    const double st = std::clamp (semitonesOfRate (std::abs (rate)), RATE_GRID_LO_ST, RATE_GRID_HI_ST);
    const double q = ixi::quantisePitch (grid, scale, st, RATE_GRID_LO_ST, RATE_GRID_HI_ST);
    return std::copysign (rateOfSemitones (q), rate);
}

/** The Cents grid's step at a rate: 10 cents where they are at least 3 px apart on the field there, else 50 (Lauki's
    ruler rule, per position since the axis is linear in rate). pxPerRate: field pixels per unit of rate. */
inline int centsStepAt (double absRate, double pxPerRate) noexcept
{
    return absRate * (std::exp2 (10.0 / 1200.0) - 1.0) * pxPerRate >= 3.0 ? 10 : 50;
}

/** Where a dragged Red box lands. centsStep: the Cents grid's step (10 or 50, from the field's height). */
inline double snapRate (ixi::PitchGrid grid, int scale, double rate, int centsStep) noexcept
{
    if (grid == ixi::PitchGrid::Off) return rate;
    if (std::abs (rate) < 0.5 * lowestGridRate()) return 0.0;
    if (grid == ixi::PitchGrid::Cents)
    {
        const double st = std::clamp (semitonesOfRate (std::abs (rate)), RATE_GRID_LO_ST, RATE_GRID_HI_ST);
        const double step = std::max (1, centsStep) / 100.0;
        const double q = std::clamp (std::round (st / step) * step, RATE_GRID_LO_ST, RATE_GRID_HI_ST);
        return std::copysign (rateOfSemitones (q), rate);
    }
    return quantiseRate (grid, scale, rate);
}

/** Calls f (rate, strong) for every positive grid rate in the range, low to high (the UI draws them, the model
    steps through them); strong = the root and its octaves (Scale), or h1, h2, h4, h8, h16 (Harmonic). Cents: every
    semitone, octaves strong. */
template <typename F>
void forEachGridRate (ixi::PitchGrid grid, int scale, F&& f)
{
    if (grid == ixi::PitchGrid::Off) return;
    if (grid == ixi::PitchGrid::Harmonic)
    {
        const int n = ixi::harmonicCount (RATE_GRID_LO_ST, RATE_GRID_HI_ST);
        for (int k = 1; k <= n; ++k)
            f (rateOfSemitones (ixi::harmonicSemitones (RATE_GRID_LO_ST, k)), (k & (k - 1)) == 0);
        return;
    }
    if (grid == ixi::PitchGrid::Scale)
    {
        // note by note: they may lie between semitones (Pelog)
        ixi::forEachScaleNote (scale, RATE_GRID_LO_ST, RATE_GRID_HI_ST, [&f] (double st, bool isRoot) { f (rateOfSemitones (st), isRoot); });
        return;
    }
    for (int st = (int) RATE_GRID_LO_ST; st <= (int) RATE_GRID_HI_ST; ++st)
        f (rateOfSemitones ((double) st), st % 12 == 0);
}

/** The next landing rate above (dir > 0) or below (dir < 0) `rate` on the grid, both signs and 0 included (the arrow
    keys step a Red box through the grid). Returns `rate` when there is none in that direction (the axis ends at +-2). */
inline double nextGridRate (ixi::PitchGrid grid, int scale, double rate, int dir, double maxRate = 2.0)
{
    double best = rate;
    bool found = false;
    auto consider = [&] (double r)
    {
        if (std::abs (r) > maxRate + 1e-9) return;
        const bool ahead = dir > 0 ? r > rate + 1e-6 : r < rate - 1e-6;
        if (ahead && (! found || std::abs (r - rate) < std::abs (best - rate))) { best = r; found = true; }
    };
    consider (0.0);
    forEachGridRate (grid, scale, [&] (double r, bool) { consider (r); consider (-r); });
    return best;
}

} // namespace grainbox
