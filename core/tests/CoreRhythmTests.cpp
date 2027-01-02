/*
  ------------------------------------------------------------------------------
    CoreRhythmTests.cpp

    fxme::generateRhythm:
      1. Over many settings: in range, in order, without overlap, lengths
         within their limits, never more steps than asked for.
      2. The density asked for is the one got, where single steps allow it.
      3. On the beat: the starts go to the strong steps; off, anywhere.
      4. A repeated pattern is the same each time, and cut at the end.
      5. The same seed gives the same rhythm, another one another.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/midi/RhythmGenerator.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

static int covered (const std::vector<fxme::RhythmBlock>& blocks)
{
    int n = 0;
    for (const auto& b : blocks)
        n += b.length;
    return n;
}

static void testLimits()
{
    bool ordered = true, lengths = true, amount = true, never = true;
    fxme::Random rng (1);
    for (int i = 0; i < 20000; ++i)
    {
        fxme::RhythmSettings s;
        s.density   = 0.05f + 0.95f * rng.nextFloat();
        s.minLength = rng.nextInt (1, 9);
        s.maxLength = rng.nextInt (1, 17);               // may be under the minimum
        s.onBeat    = rng.nextFloat();
        const int numSteps = rng.nextInt (1, 65);
        const double perBeat[] { 4.0, 2.0, 1.0, 0.5, 0.25 };
        const auto blocks = fxme::generateRhythm (s, numSteps, perBeat[rng.nextInt (5)], rng);

        const int shortest = std::min (s.minLength, numSteps);
        int end = 0;
        for (const auto& b : blocks)
        {
            ordered = ordered && b.start >= end && b.start + b.length <= numSteps;
            lengths = lengths && b.length >= shortest && b.length <= std::max (shortest, s.maxLength);
            end = b.start + b.length;
        }
        never  = never && ! blocks.empty();
        amount = amount && covered (blocks) <= std::max (shortest, (int) std::lround (s.density * (float) numSteps));
    }
    check (ordered, "in range, in order, apart");
    check (lengths, "lengths within their limits");
    check (amount, "never more steps than asked for");
    check (never, "at least one block");

    fxme::RhythmSettings none;
    none.density = 0.0f;
    check (fxme::generateRhythm (none, 16, 4.0, rng).empty(), "nothing at density 0");
}

static void testDensity()
{
    fxme::Random rng (2);
    bool exact = true;
    for (int percent = 10; percent <= 100; percent += 10)
    {
        fxme::RhythmSettings s;
        s.density = (float) percent / 100.0f;
        exact = exact && covered (fxme::generateRhythm (s, 40, 4.0, rng)) == percent * 40 / 100;
    }
    check (exact, "the density asked for");
}

static void testOnBeat()
{
    auto shareOnBeats = [] (float onBeat)
    {
        fxme::Random rng (3);
        fxme::RhythmSettings s;
        s.density = 0.125f;                              // 2 steps of 16
        s.maxLength = 1;
        s.onBeat = onBeat;
        int on = 0, all = 0;
        for (int i = 0; i < 5000; ++i)
            for (const auto& b : fxme::generateRhythm (s, 16, 4.0, rng))
            {
                ++all;
                on += b.start % 4 == 0 ? 1 : 0;
            }
        return (double) on / all;
    };
    check (std::abs (shareOnBeats (0.0f) - 0.25) < 0.02, "anywhere: a quarter of the starts on the beats");
    check (shareOnBeats (1.0f) > 0.85, "on the beat: nearly all of them");
}

static void testRepeat()
{
    fxme::Random rng (4);
    bool same = true, cut = true;
    for (int i = 0; i < 500; ++i)
    {
        fxme::RhythmSettings s;
        s.minLength = 2;
        s.repeatBeats = 2;                               // 8 steps
        const auto blocks = fxme::generateRhythm (s, 20, 4.0, rng);
        for (const auto& b : blocks)
        {
            const auto& first = blocks[(std::size_t) b.index];
            same = same && first.start < 8 && b.start % 8 == first.start
                && (b.length == first.length || b.start + b.length == 20);
            cut = cut && b.start + b.length <= 20 && b.length >= 2;
        }
    }
    check (same, "each repeat is the same");
    check (cut, "the last one stops at the end");

    fxme::RhythmSettings s;
    s.repeatBeats = 1;                                   // a quarter of a whole-note step
    bool whole = true;
    for (int i = 0; i < 100; ++i)
    {
        const auto blocks = fxme::generateRhythm (s, 8, 0.25, rng);
        for (std::size_t k = 0; k < blocks.size(); ++k)
            whole = whole && blocks[k].index == (int) k;
    }
    check (whole, "a pattern shorter than a step is not repeated");
}

static void testSeed()
{
    auto draw = [] (int seed)
    {
        fxme::Random rng (seed);
        std::vector<int> v;
        for (const auto& b : fxme::generateRhythm ({}, 64, 4.0, rng))
        {
            v.push_back (b.start);
            v.push_back (b.length);
        }
        return v;
    };
    check (draw (5) == draw (5), "the same seed, the same rhythm");
    check (draw (5) != draw (123456), "another seed, another rhythm");
}

int main()
{
    testLimits();
    testDensity();
    testOnBeat();
    testRepeat();
    testSeed();
    std::printf ("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
