/*
  ------------------------------------------------------------------------------
    CoreVocoderTests.cpp

    fxme::Vocoder on steady sounds:

      1. At depth 0 the carrier comes out unchanged, getLatencySamples()
         later, for every latency, sample rate and way of cutting the blocks.
      2. At depth 1 and fully flattened, the carrier takes the modulator's
         formant, and its level whatever its own.
      3. A formant shift of an octave moves that formant an octave.
      4. The envelope has no holes on a high note, when its pitch is given.
      5. A silent modulator silences the carrier; a carrier going from one
         channel to two does not click; hop offsets do not move the output.
      6. The artefacts between the harmonics stay below the level stated in
         the header.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    Licenced under the GNU LGPL Version 3.0
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/dsp/Vocoder.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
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
    constexpr double twoPi = 6.283185307179586;
    using Signal = std::vector<float>;
    using Latency = fxme::VocoderEngine::Latency;

    /** Harmonics of sampleRate / period, each at amplitude (its frequency). */
    Signal harmonics (double sampleRate, int period, int length, const std::function<double (double)>& amplitude)
    {
        Signal cycle ((size_t) period);
        const double f0 = sampleRate / period;
        for (int h = 1; h * f0 < 0.4 * sampleRate; ++h)
            for (int i = 0; i < period; ++i)
                cycle[(size_t) i] += (float) (amplitude (h * f0) * std::sin (twoPi * h * i / period + h * h));
        Signal x ((size_t) length);
        for (int i = 0; i < length; ++i)
            x[(size_t) i] = cycle[(size_t) (i % period)];
        return x;
    }

    double formant (double f, double centre) { return 0.1 / (1.0 + std::pow ((f - centre) / 150.0, 2.0)); }

    double rms (const Signal& x, size_t from)
    {
        double s = 0.0;
        for (size_t i = from; i < x.size(); ++i)
            s += (double) x[i] * x[i];
        return std::sqrt (s / (double) (x.size() - from));
    }

    double db (double ratio) { return 20.0 * std::log10 (ratio + 1.0e-12); }

    /** Amplitude of `x` at one frequency, over its second half. */
    double amplitudeAt (const Signal& x, double hz, double sampleRate)
    {
        double re = 0.0, im = 0.0, sum = 0.0;
        for (size_t i = x.size() / 2; i < x.size(); ++i)
        {
            const double t = (double) (i - x.size() / 2) / (double) (x.size() / 2);
            const double w = 0.5 - 0.5 * std::cos (twoPi * t);
            const double p = twoPi * std::fmod (hz * (double) i / sampleRate, 1.0);
            re += w * x[i] * std::cos (p);
            im += w * x[i] * std::sin (p);
            sum += w;
        }
        return 2.0 * std::sqrt (re * re + im * im) / sum;
    }

    struct Setup
    {
        double sampleRate = 48000.0;
        Latency latency = Latency::half;
        fxme::Vocoder::Parameters parameters;
        float depth = 1.0f;
        float modulatorPitch = 0.0f, carrierPitch = 0.0f;
        int block = 32, hopOffset = 0;
    };

    Signal run (const Setup& s, const Signal& modulator, Signal carrier, int* latency = nullptr)
    {
        fxme::VocoderEngine engine;
        engine.prepare (s.sampleRate, s.latency);
        fxme::Vocoder v;
        v.prepare (engine, 1, s.hopOffset);
        v.setParameters (s.parameters);
        v.setDepth (0, s.depth);
        v.setModulatorPitch (0, s.modulatorPitch);
        v.setCarrierPitch (s.carrierPitch);
        if (latency != nullptr)
            *latency = v.getLatencySamples();
        const int n = (int) carrier.size();
        for (int i = 0; i < n; i += s.block)
        {
            const float* in[] { modulator.data() + i };
            float* c[] { carrier.data() + i };
            v.process (in, c, 1, std::min (s.block, n - i));
        }
        return carrier;
    }
}

int main()
{
    std::printf ("fxme::Vocoder\n");
    auto saw = [] (double f) { return 30.0 / f; };

    {
        bool exact = true;
        for (double rate : { 44100.0, 48000.0, 96000.0 })
            for (auto latency : { Latency::full, Latency::half, Latency::quarter })
                for (int block : { 1, 32, 333, 4096 })
                {
                    Setup s;
                    s.sampleRate = rate;
                    s.latency = latency;
                    s.block = block;
                    s.depth = 0.0f;
                    s.hopOffset = 17;
                    const auto in = harmonics (rate, 211, 12000, saw);
                    const auto mod = harmonics (rate, 300, 12000, saw);
                    int delay = 0;
                    const auto out = run (s, mod, in, &delay);
                    for (size_t i = 0; i < out.size(); ++i)
                    {
                        const float expected = i < (size_t) delay ? 0.0f : in[i - (size_t) delay];
                        exact = exact && std::abs (out[i] - expected) < 2.0e-5f;
                    }
                }
        check (exact, "depth 0: the carrier, unchanged, after the stated latency");
    }

    {
        // Period 480: 100 Hz at 48 kHz, so harmonics fall on round frequencies.
        const auto mod = harmonics (48000.0, 480, 48000, [] (double f) { return formant (f, 1000.0); });
        const auto car = harmonics (48000.0, 480, 48000, saw);
        Signal quiet (car);
        for (auto& x : quiet)
            x *= 0.1f;

        Setup s;
        s.parameters.flatten = 1.0f;
        s.modulatorPitch = s.carrierPitch = 100.0f;
        const auto out = run (s, mod, car), outQuiet = run (s, mod, quiet);
        auto level = [] (const Signal& x, double f) { return db (amplitudeAt (x, f, 48000.0)); };
        const double contrast = level (out, 1000.0) - level (out, 3000.0);
        const double wanted = level (mod, 1000.0) - level (mod, 3000.0);
        std::printf ("  formant 1 kHz over 3 kHz: %.1f dB (modulator %.1f dB)\n", contrast, wanted);
        check (contrast > wanted - 6.0, "the carrier takes the modulator's formant");
        const double gap = db (rms (out, 24000) / rms (mod, 24000)), gapQuiet = db (rms (outQuiet, 24000) / rms (mod, 24000));
        std::printf ("  level against the modulator: %.1f dB, with a carrier 20 dB down %.1f dB\n", gap, gapQuiet);
        check (std::abs (gap) < 3.0 && std::abs (gapQuiet - gap) < 0.5, "the output has the modulator's level, whatever the carrier's");

        s.parameters.shiftSemitones = 12.0f;
        const auto up = run (s, mod, car);
        check (level (up, 2000.0) > level (up, 1000.0) + 15.0 && level (up, 2000.0) > level (up, 4000.0) + 15.0,
               "shifted an octave, the formant moves from 1 to 2 kHz");

        s.parameters.shiftSemitones = 0.0f;
        s.depth = 0.5f;
        const auto half = run (s, mod, car);
        const double middle = 0.5 * (level (car, 1000.0) - level (car, 3000.0) + contrast);
        check (std::abs (level (half, 1000.0) - level (half, 3000.0) - middle) < 1.5, "at half depth, half of the way in dB");
    }

    {
        // A flat modulator at 1 kHz, a carrier five semitones lower: its
        // harmonics fall between the modulator's.
        const auto mod = harmonics (48000.0, 48, 48000, [] (double) { return 0.05; });
        const auto car = harmonics (48000.0, 64, 48000, [] (double) { return 0.05; });
        Setup s;
        s.parameters.bands = 64;
        s.parameters.flatten = 1.0f;
        auto ripple = [&]
        {
            const auto out = run (s, mod, car);
            double low = 1.0e9, high = -1.0e9;
            for (int h = 2; h <= 12; ++h)
            {
                const double a = db (amplitudeAt (out, 750.0 * h, 48000.0));
                low = std::min (low, a);
                high = std::max (high, a);
            }
            return high - low;
        };
        const double without = ripple();
        s.modulatorPitch = 1000.0f;
        s.carrierPitch = 750.0f;
        const double with = ripple();
        std::printf ("  flat spectrum at 1 kHz on a carrier at 750 Hz: %.1f dB of ripple, pitches given %.1f dB\n", without, with);
        check (with < 4.0 && with < 0.5 * without, "no holes between the harmonics of a high note");
    }

    {
        const auto car = harmonics (48000.0, 218, 48000, saw);
        const auto mod = harmonics (48000.0, 218, 48000, [] (double f) { return formant (f, 700.0) + formant (f, 2600.0); });
        Setup s;
        check (rms (run (s, Signal (car.size()), car), 24000) < 1.0e-3 * rms (car, 24000), "a silent modulator silences the carrier");

        // Stereo from the middle on: the second channel goes on as the first.
        fxme::VocoderEngine engine;
        engine.prepare (48000.0);
        fxme::Vocoder v;
        v.prepare (engine, 2);
        Signal left (car), right (car);
        for (size_t i = 0; i < car.size(); i += 32)
        {
            const float* in[] { mod.data() + i, nullptr };
            float* c[] { left.data() + i, right.data() + i };
            v.process (in, c, i < 24000 ? 1 : 2, 32);
        }
        bool same = true, finite = true;
        for (size_t i = 24000; i < car.size(); ++i)
        {
            same = same && std::abs (left[i] - right[i]) < 1.0e-6f;
            finite = finite && std::isfinite (left[i]);
        }
        check (same && finite, "from one channel to two, the second carries on from the first");

        const auto a = run (s, mod, car);
        s.hopOffset = 50;
        const auto b = run (s, mod, car);
        double difference = 0.0;
        for (size_t i = 24000; i < a.size(); ++i)
            difference += (double) (a[i] - b[i]) * (a[i] - b[i]);
        difference = std::sqrt (difference / 24000.0);
        check (difference < 0.02 * rms (a, 24000), "a hop offset moves the work, not the sound");
    }

    {
        double worst = -200.0;
        for (auto latency : { Latency::full, Latency::half, Latency::quarter })
            for (int period : { 436, 218, 109 })
            {
                const auto car = harmonics (48000.0, period, 48000, saw);
                const auto mod = harmonics (48000.0, period, 48000, [] (double f)
                                            { return formant (f, 700.0) + formant (f, 1200.0) + formant (f, 2600.0); });
                Setup s;
                s.latency = latency;
                s.modulatorPitch = s.carrierPitch = (float) (48000.0 / period);
                const auto out = run (s, mod, car);
                Signal residual (out.size() - (size_t) period);
                for (size_t i = 0; i < residual.size(); ++i)
                    residual[i] = (out[i] - out[i + (size_t) period]) / std::sqrt (2.0f);
                worst = std::max (worst, db (rms (residual, 24000) / rms (out, 24000)));
            }
        std::printf ("  between the harmonics: %.1f dB at worst\n", worst);
        check (worst < -35.0, "steady sounds stay clean");
    }

    std::printf (failures == 0 ? "All vocoder tests passed\n" : "%d vocoder test(s) FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
