/*
  ------------------------------------------------------------------------------
    CoreSliceTests.cpp

    fxme::OnsetDetector:
      1. Decaying noise bursts: each found once, within 3 ms, never late by
         more than 1 ms.
      2. A change of note at a constant level is found.
      3. A held tone has its start only, silence nothing, a cut is no attack.
      4. More sensitivity never finds fewer; the gap and the maximum hold.

    fxme::SlicePlayer:
      5. At speed 1 and pitch 1, the output is the recording.
      6. Speed and pitch apart: the duration follows the speed, the frequency
         the pitch, without holes; also from another sample rate.
      7. The attack comes out as recorded, once.
      8. Nothing after the slice's end is heard.
      9. Tape: one reading rate.

    fxme::SliceMarkers:
     10. A new detection replaces the found markers only, and brings the same
         ids back; edits stay in order and apart.
     11. A draw is even, and adding or removing a marker disturbs no other.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/dsp/OnsetDetector.h>
#include <FxmeTools/synth/SliceMarkers.h>
#include <FxmeTools/synth/SlicePlayer.h>
#include <FxmeTools/util/Random.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

namespace
{
    constexpr double pi = 3.14159265358979323846;
    using Signal = std::vector<float>;

    Signal sine (double hz, double rate, double seconds, double amp = 0.5)
    {
        Signal x ((std::size_t) (rate * seconds));
        for (std::size_t i = 0; i < x.size(); ++i)
            x[i] = (float) (amp * std::sin (2.0 * pi * hz * (double) i / rate));
        return x;
    }

    void addBurst (Signal& x, int at, double rate, float amp, fxme::Random& random)
    {
        for (int i = 0; at + i < (int) x.size() && i < (int) (0.15 * rate); ++i)
            x[(std::size_t) (at + i)] += amp * (2.0f * random.nextFloat() - 1.0f)
                                         * (float) std::exp (-(double) i / (0.025 * rate));
    }

    std::vector<int> onsets (const Signal& x, double rate, float sensitivity = 0.5f, double gap = 0.05, int most = 256)
    {
        const float* channels[] { x.data() };
        fxme::OnsetDetector d;
        d.analyse (channels, 1, (int) x.size(), rate);
        return d.pick (sensitivity, gap, most);
    }

    fxme::MipmappedBuffer bufferOf (const Signal& x)
    {
        const float* channels[] { x.data() };
        fxme::MipmappedBuffer b;
        b.build (channels, 1, (int) x.size());
        return b;
    }

    Signal play (const fxme::MipmappedBuffer& b, double fileRate, double outRate, const fxme::SlicePlayer::Slice& slice)
    {
        fxme::SlicePlayer p;
        p.prepare (outRate);
        p.start (b, fileRate, slice);
        Signal out;
        float l = 0.0f, r = 0.0f;
        while (p.next (l, r) && out.size() < 2000000)
            out.push_back (l);
        return out;
    }

    /** Rising zero crossings per second over the middle of x. */
    double frequencyOf (const Signal& x, double rate)
    {
        const std::size_t from = x.size() / 10, to = x.size() - x.size() / 10;
        double firstAt = -1.0, lastAt = -1.0;
        int count = 0;
        for (std::size_t i = from + 1; i < to; ++i)
            if (x[i - 1] < 0.0f && x[i] >= 0.0f)
            {
                const double at = (double) i - (double) x[i] / ((double) x[i] - (double) x[i - 1]);
                if (firstAt < 0.0)
                    firstAt = at;
                else
                    ++count;
                lastAt = at;
            }
        return count > 0 ? (double) count * rate / (lastAt - firstAt) : 0.0;
    }

    /** The quietest 10 ms of the middle of x (rms). */
    double quietest (const Signal& x, double rate)
    {
        const auto n = (std::size_t) (0.010 * rate);
        double least = 1.0e9;
        for (std::size_t i = x.size() / 10; i + n < x.size() - x.size() / 10; i += n)
        {
            double e = 0.0;
            for (std::size_t k = i; k < i + n; ++k)
                e += (double) x[k] * (double) x[k];
            least = std::min (least, std::sqrt (e / (double) n));
        }
        return least;
    }

    void testOnsets()
    {
        std::printf ("OnsetDetector\n");
        for (double rate : { 44100.0, 96000.0 })
        {
            fxme::Random random (1);
            Signal x ((std::size_t) (2.2 * rate), 0.0f);
            std::vector<int> expected;
            for (int k = 0; k < 8; ++k)
            {
                expected.push_back ((int) ((0.1 + 0.25 * k) * rate) + 37 * k);
                addBurst (x, expected.back(), rate, k % 2 == 0 ? 0.8f : 0.4f, random);
            }
            const auto found = onsets (x, rate);
            check (found.size() == expected.size(), "every burst found once");
            bool close = found.size() == expected.size();
            for (std::size_t k = 0; close && k < found.size(); ++k)
            {
                const double late = (double) (found[k] - expected[k]) / rate;
                close = late > -0.003 && late < 0.001;
            }
            check (close, "each where it starts, rather before than after");
        }

        const double rate = 48000.0;
        {
            Signal x = sine (440.0, rate, 0.5);
            const Signal y = sine (660.0, rate, 0.5);
            x.insert (x.end(), y.begin(), y.end());
            const auto found = onsets (x, rate);
            bool seen = false;
            for (int s : found)
                seen = seen || std::abs ((double) s / rate - 0.5) < 0.015;
            check (seen, "a change of note at a constant level");
        }
        {
            const auto held = onsets (sine (220.0, rate, 1.0), rate);
            check (held.size() == 1 && held[0] < (int) (0.005 * rate), "a held tone: its start only");
            check (onsets (Signal (48000, 0.0f), rate).empty(), "silence: nothing");

            Signal cut = sine (220.0, rate, 1.0);
            std::fill (cut.begin() + 24000, cut.end(), 0.0f);
            check (onsets (cut, rate).size() == 1, "a sound that stops is no attack");
        }
        {
            fxme::Random random (3);
            Signal x ((std::size_t) (3.0 * rate), 0.0f);
            for (int k = 0; k < 10; ++k)
                addBurst (x, (int) ((0.1 + 0.28 * k) * rate), rate, k % 2 == 0 ? 0.8f : 0.01f, random);
            std::size_t last = 0;
            bool grows = true;
            for (float s : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            {
                const auto n = onsets (x, rate, s).size();
                grows = grows && n >= last;
                last = n;
            }
            check (grows && last >= 10, "more sensitivity finds more");
            check (onsets (x, rate, 1.0f, 0.05, 3).size() == 3, "the maximum holds");

            const auto apart = onsets (x, rate, 1.0f, 0.4);
            bool gapHeld = apart.size() > 1;
            for (std::size_t k = 1; k < apart.size(); ++k)
                gapHeld = gapHeld && apart[k] - apart[k - 1] >= (int) (0.4 * rate);
            check (gapHeld, "the gap holds");
        }
    }

    void testPlayer()
    {
        std::printf ("SlicePlayer\n");
        using Mode = fxme::SlicePlayer::Mode;
        const double rate = 48000.0, end = 1.0e12;

        {
            fxme::Random random (5);
            Signal x (24000);
            for (auto& v : x)
                v = random.nextFloat() - 0.5f;
            const auto out = play (bufferOf (x), rate, rate, { 1000.0, end, 1.0, 1.0, Mode::stretch });
            bool same = out.size() == 23000;
            for (std::size_t i = 100; same && i < 22000; ++i)
                same = std::abs (out[i] - x[i + 1000]) < 1.0e-6f;
            check (same, "speed 1, pitch 1: the recording itself");
        }

        struct Case { double speed, pitch, fileRate; };
        for (const auto& c : { Case { 0.5, 1.0, 48000.0 }, Case { 2.0, 1.0, 48000.0 }, Case { 1.0, 2.0, 48000.0 },
                               Case { 1.0, 0.5, 48000.0 }, Case { 0.75, 1.5, 48000.0 }, Case { 0.8, 1.2, 44100.0 } })
        {
            const auto b = bufferOf (sine (330.0, c.fileRate, 2.0));
            const auto out = play (b, c.fileRate, rate, { 0.0, end, c.speed, c.pitch, Mode::stretch });
            const double seconds = (double) out.size() / rate;
            const double hz = frequencyOf (out, rate);
            const double low = quietest (out, rate);
            std::printf ("  speed %.2f pitch %.2f: %.3f s, %.2f Hz, quietest %.3f\n", c.speed, c.pitch, seconds, hz, low);
            check (std::abs (seconds - 2.0 / c.speed) < 0.03, "  the duration follows the speed");
            check (std::abs (hz / (330.0 * c.pitch) - 1.0) < 0.01, "  the frequency follows the pitch");
            check (low > 0.25, "  no holes at the splices");
        }

        {
            // A click 2 ms after the marker, then a quiet tone.
            Signal x = sine (200.0, rate, 1.0, 0.05);
            x[96] = 1.0f;
            const auto b = bufferOf (x);
            bool once = true, intact = true;
            for (double speed : { 0.25, 0.5, 1.0, 2.0 })
                for (double pitch : { 0.5, 1.0, 1.5, 2.0 })
                {
                    const auto out = play (b, rate, rate, { 0.0, end, speed, pitch, Mode::stretch });
                    int clicks = 0;
                    std::size_t lastClick = 0;
                    for (std::size_t i = 0; i < out.size(); ++i)
                        if (std::abs (out[i]) > 0.15f)
                        {
                            if (clicks == 0 || i - lastClick > 48)
                                ++clicks;
                            lastClick = i;
                        }
                    once = once && clicks == 1;
                    if (pitch == 1.0)
                        for (std::size_t i = 60; i < 460; ++i)
                            intact = intact && std::abs (out[i] - x[i]) < 1.0e-6f;
                }
            check (once, "the attack is heard once");
            check (intact, "and as recorded");
        }

        {
            // Silence up to the slice's end, full level after it.
            Signal x (48000, 0.0f);
            std::fill (x.begin() + 24000, x.end(), 1.0f);
            const auto b = bufferOf (x);
            float loudest = 0.0f;
            for (double speed : { 0.5, 1.0, 2.0 })
                for (double pitch : { 0.5, 1.0, 1.5, 2.0, 4.0 })
                    for (float v : play (b, rate, rate, { 12000.0, 24000.0, speed, pitch, Mode::stretch }))
                        loudest = std::max (loudest, std::abs (v));
            check (loudest < 1.0e-4f, "nothing after the end is heard");
        }

        {
            const auto b = bufferOf (sine (330.0, rate, 2.0));
            const auto out = play (b, rate, rate, { 0.0, end, 0.5, 1.5, Mode::tape });
            check (std::abs ((double) out.size() / rate - 2.0 / 0.75) < 0.01
                       && std::abs (frequencyOf (out, rate) / (330.0 * 0.75) - 1.0) < 0.002,
                   "tape: speed x pitch, duration and frequency together");
        }

        {
            fxme::SlicePlayer p;
            p.prepare (rate);
            float l = 1.0f, r = 1.0f;
            check (! p.next (l, r) && l == 0.0f && r == 0.0f, "silent before any start");
            p.start (fxme::MipmappedBuffer {}, rate, {});
            check (! p.isPlaying(), "an empty recording does not play");
        }
    }

    void testMarkers()
    {
        std::printf ("SliceMarkers\n");
        fxme::SliceMarkers m (48000, 64);
        m.setDetected ({ 1000, 9000, 20000 });
        const int byHand = m.add (15000);
        check (m.size() == 4 && m[2].id == byHand && ! m[2].automatic && m[0].automatic, "found and placed, in order");
        check (m.add (15010) < 0 && m.add (-1) < 0 && m.add (48000) < 0, "too close or outside: refused");
        check (m.endOf (0) == 9000 && m.endOf (3) == 48000, "a slice ends at the next marker, or at the end");

        const int movedId = m[1].id;
        check (m.move (movedId, 40000) && m[1].id == movedId && m[1].sample == 15000 - 64, "a move stops at its neighbour");
        m.move (movedId, 9500);

        m.setDetected ({ 1000 });
        check (m.size() == 3 && m.indexOf (movedId) == 1 && m.indexOf (byHand) == 2, "a new detection leaves what was touched");
        m.setDetected ({ 1000, 9000, 20000 });
        check (m.size() == 4 && m[1].sample == 9500 && m[3].id == 20000, "and does not double what was moved");

        fxme::SliceMarkers copy (48000, 64);
        for (const auto& k : m.all())
            copy.restore (k);
        check (copy == m && ! copy.restore (m[0]), "saved and restored");

        fxme::SliceMarkers d (48000, 64);
        d.setDetected ({ 0, 5000, 10000, 15000 });
        auto more = d;
        const int added = more.add (12000);
        constexpr int n = 20000;
        int counts[4] {};
        int toAdded = 0;
        bool stable = true;
        for (int i = 0; i < n; ++i)
        {
            const auto key = fxme::detrand::mix (7, (std::uint64_t) i);
            const int a = d.draw (key), b = more.draw (key);
            ++counts[a];
            if (more[b].id == added)
                ++toAdded;
            else
                stable = stable && more[b].id == d[a].id;
        }
        bool even = std::abs (toAdded - n / 5) < n / 50;
        for (int c : counts)
            even = even && std::abs (c - n / 4) < n / 50;
        check (even, "every marker as likely");
        check (stable, "a marker added changes only the draws it takes");
        check (fxme::SliceMarkers (100).draw (1) == -1, "nothing to draw without markers");
    }
}

int main()
{
    testOnsets();
    testPlayer();
    testMarkers();
    std::printf ("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
