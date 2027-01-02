/*
  ------------------------------------------------------------------------------
    RhythmGenerator.h

    Draws a rhythm on a step grid: blocks of whole steps that do not overlap,
    for a StringSequencer lane or any other step sequencer.

        fxme::RhythmSettings s;
        s.density = 0.5f;            // about half the steps are covered
        s.minLength = 1;             // steps
        s.maxLength = 4;
        s.onBeat = 0.7f;             // rather on the strong steps
        s.repeatBeats = 2;           // two beats, repeated to the end
        fxme::Random rng;
        for (const auto& b : fxme::generateRhythm (s, 16, 4.0, rng))
            sequencer.addBlock (b.start, b.length);

    The same settings and the same seed give the same rhythm.

    Allocates: not for the audio thread.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include "../util/Random.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace fxme
{

struct RhythmSettings
{
    float density     = 0.5f;   // 0 to 1: the share of the steps to cover
    int   minLength   = 1;      // of a block, in steps
    int   maxLength   = 4;
    float onBeat      = 0.5f;   // 0: starts anywhere; 1: nearly always on the strongest free steps
    int   repeatBeats = 0;      // length of the pattern that is repeated; 0: none is
};

struct RhythmBlock
{
    int start  = 0;
    int length = 1;
    int index  = 0;   // its rank in the repeated pattern: its copies have the same
};

/** How strong a step is, in 4/4: 1 on the first beat of a bar, then less for
    the third, the second and fourth, the half beats and the rest. */
inline float metricalStrength (int step, double stepsPerBeat) noexcept
{
    const double beat = (double) step / stepsPerBeat;
    auto isOn = [beat] (double period)
    {
        const double x = beat / period;
        return std::abs (x - std::round (x)) < 1.0e-6;
    };
    return isOn (4.0) ? 1.0f : isOn (2.0) ? 0.8f : isOn (1.0) ? 0.6f : isOn (0.5) ? 0.35f : 0.15f;
}

/** In order of start. Never more steps than asked for, except to keep one
    block of the minimum length; fewer when the gaps left are too short for
    the minimum length. Empty with a density of 0. `stepsPerBeat`: 4 for
    sixteenths, 0.25 for whole notes. A pattern that is not a whole number of
    steps, or not shorter than `numSteps`, is not repeated. */
inline std::vector<RhythmBlock> generateRhythm (const RhythmSettings& settings, int numSteps,
                                                double stepsPerBeat, Random& rng)
{
    std::vector<RhythmBlock> result;
    if (numSteps < 1 || ! (stepsPerBeat > 0.0) || ! (settings.density > 0.0f))
        return result;

    int span = numSteps;
    if (settings.repeatBeats > 0)
    {
        const double steps = settings.repeatBeats * stepsPerBeat;
        if (std::abs (steps - std::round (steps)) < 1.0e-6 && steps > 0.5 && steps < numSteps)
            span = (int) std::lround (steps);
    }

    const int shortest = std::max (1, std::min (settings.minLength, span));
    const int longest  = std::max (shortest, std::min (settings.maxLength, span));
    const int target   = std::max (shortest, (int) std::lround (std::min (1.0f, settings.density) * (float) span));
    const float onBeat = std::max (0.0f, std::min (1.0f, settings.onBeat));

    std::vector<int>   room ((std::size_t) span, 0);     // free steps from each one on
    std::vector<char>  taken ((std::size_t) span, 0);
    std::vector<float> weight ((std::size_t) span, 0.0f);

    for (int left = target; left >= shortest;)
    {
        float total = 0.0f;
        for (int s = span - 1; s >= 0; --s)
        {
            const auto i = (std::size_t) s;
            room[i] = taken[i] != 0 ? 0 : 1 + (s + 1 < span ? room[i + 1] : 0);
            weight[i] = room[i] < shortest ? 0.0f
                                           : std::pow (metricalStrength (s, stepsPerBeat), 4.0f * onBeat);
            total += weight[i];
        }
        if (! (total > 0.0f))
            break;

        float u = rng.nextFloat() * total;
        int start = -1;
        for (int s = 0; s < span; ++s)
        {
            const float w = weight[(std::size_t) s];
            if (! (w > 0.0f))
                continue;
            start = s;               // the last one possible, should rounding go past it
            if (u < w)
                break;
            u -= w;
        }

        RhythmBlock b;
        b.start  = start;
        b.length = std::min ({ rng.nextInt (shortest, longest + 1), room[(std::size_t) start], left });
        std::fill_n (taken.begin() + start, b.length, (char) 1);
        left -= b.length;
        result.push_back (b);
    }

    std::sort (result.begin(), result.end(),
               [] (const RhythmBlock& a, const RhythmBlock& b) { return a.start < b.start; });
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i].index = (int) i;

    // The copies; the last may be cut by the end, and a block too short then
    // is left out.
    const auto pattern = result;
    for (int offset = span; offset < numSteps; offset += span)
        for (auto b : pattern)
        {
            b.start += offset;
            b.length = std::min (b.length, numSteps - b.start);
            if (b.length >= shortest)
                result.push_back (b);
        }
    return result;
}

} // namespace fxme
