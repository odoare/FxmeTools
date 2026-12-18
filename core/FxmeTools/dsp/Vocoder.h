/*
  ------------------------------------------------------------------------------
    Vocoder.h

    A channel vocoder in the frequency domain: the spectral envelope of one or
    more modulators, imposed on a carrier.

    Not to be confused with the phase vocoder of SpectralBandEffects.h: here
    the carrier keeps its phases, only the gain of each frequency moves.

    Two classes, so that a synth can run one vocoder per voice cheaply:

      VocoderEngine   the FFT, the windows and the working buffers. One per
                      thread, shared by every vocoder processed on it.
      Vocoder         one vocoder's state (its recent input, its output being
                      built, the levels it follows).

    Once per hop:

      1. The power spectra of the carrier and of each modulator.
      2. Their envelopes, at `bands` centres evenly spaced on the ear's scale
         (ERB): the mean power over a band around each centre. When the pitch
         of a signal is given, a band is never narrower than the distance
         between its harmonics: it then always holds one, and the envelope has
         no holes between them, however high the note.
      3. Each envelope is followed in time (attack, release).
      4. The gain of a band: the modulator's level over a reference taken from
         the carrier, to the power of the modulator's depth. At depth 0 the
         carrier is untouched, at 1 it has the modulator's envelope; between,
         the move is even in dB. Several modulators multiply.

    The reference is what `flatten` sets. At 0 it is the carrier's overall
    level: the carrier's own colour stays under the modulator's. At 1 it is the
    carrier's own envelope, band by band: its colour is removed and only the
    modulator's is heard (the most intelligible). In both cases the output
    follows the modulator's level, whatever the carrier's.

    Latency: a vocoder normally delays by its whole window (about 21 ms here),
    much for a played note. The windows can be asymmetric instead: the same
    long analysis window, for the resolution, whose last part only is
    resynthesised (Mauler and Martin, "A low delay, variable resolution,
    perfect reconstruction spectral analysis-synthesis system", 2007). The
    latency is that part's length (getLatencySamples()), whatever the depths;
    halving it doubles the work. Measured at 48 kHz, one modulator, a mono
    carrier, one core of a laptop; the artefacts are what a steady harmonic
    sound gets between its harmonics, at worst (low note, steep formants):

        Latency::full       1024 samples, 21 ms    0.5 % CPU    -46 dB
        Latency::half        512 samples, 11 ms    1 %          -39 dB
        Latency::quarter     256 samples,  5 ms    2 %          -39 dB

    Realtime safe once prepared. The FFT is fxme::RealFft (WDL's): link
    FxmeCore.

    Author: Olivier Doaré, github.com/odoare
    Licenced under the GNU LGPL Version 3.0
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <FxmeTools/util/Fft.h>
#include <FxmeTools/util/Math.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

namespace fxme
{

class Vocoder;

//==============================================================================
/** What the vocoders of one thread share. Prepare it before them; it must
    outlive them. */
class VocoderEngine
{
public:
    static constexpr int maxBands    = 64;
    static constexpr int maxChannels = 2;

    /** Which part of the analysis window is resynthesised, so how long the
        latency is (see the file comment). */
    enum class Latency { full = 1, half = 2, quarter = 4 };

    /** Allocates. The sizes are in time, so a higher rate gets longer
        windows (powers of two). Prepare the vocoders again after it. */
    void prepare (double newSampleRate, Latency latency = Latency::half)
    {
        sampleRate = newSampleRate > 0.0 ? newSampleRate : 44100.0;

        int order = 10;                                  // 1024 up to 48 kHz
        for (double r = sampleRate; r > 50000.0 && order < 14; r *= 0.5)
            ++order;

        fft = std::make_unique<RealFft> (order);
        size = fft->getSize();
        synthesisSize = size / (int) latency;
        hop = synthesisSize / 4;
        numBins = size / 2 + 1;

        // The two windows' product is a Hann window over the last
        // synthesisSize samples, so overlapping frames sum to one.
        constexpr double pi = MathConstants<double>::pi;
        const int fall = synthesisSize / 2, rise = size - fall, first = size - synthesisSize;
        analysis.assign ((std::size_t) size, 0.0f);
        synthesis.assign ((std::size_t) synthesisSize, 0.0f);
        double sumSquares = 0.0;
        for (int i = 0; i < size; ++i)
        {
            const double a = i < rise ? std::sin (0.5 * pi * (i + 0.5) / rise)
                                      : std::cos (0.5 * pi * (i - rise + 0.5) / fall);
            analysis[(std::size_t) i] = (float) a;
            sumSquares += a * a;
            if (i >= first)
            {
                const double h = std::sin (pi * (i - first + 0.5) / synthesisSize);
                synthesis[(std::size_t) (i - first)] = (float) (h * h / a * 2.0 * hop / synthesisSize);
            }
        }
        // Turns the sum of |X|^2 over the positive bins into a mean square.
        powerScale = (float) (2.0 / (size * sumSquares));

        for (auto& s : spectra)
            s.assign ((std::size_t) (2 * size), 0.0f);
        modulatorSpectrum.assign ((std::size_t) (2 * size), 0.0f);
        cumulative.assign ((std::size_t) numBins + 1, 0.0f);
    }

    double getSampleRate() const noexcept    { return sampleRate; }
    int getWindowSize() const noexcept       { return size; }
    int getHopSize() const noexcept          { return hop; }
    int getLatencySamples() const noexcept   { return synthesisSize; }

private:
    friend class Vocoder;

    double sampleRate = 44100.0;
    int size = 0, synthesisSize = 0, hop = 0, numBins = 0;
    float powerScale = 1.0f;
    std::unique_ptr<RealFft> fft;
    std::vector<float> analysis, synthesis;

    // Working buffers, of no meaning between two frames.
    std::vector<float> spectra[maxChannels], modulatorSpectrum;
    std::vector<float> cumulative;      // [k]: power of the bins below k
};

//==============================================================================
class Vocoder
{
public:
    struct Parameters
    {
        int   bands            = 24;        // 4 .. maxBands: few for a coarse envelope, many for a precise one
        float shiftSemitones   = 0.0f;      // moves the modulator's envelope along the frequencies
        float flatten          = 0.5f;      // 0: the carrier keeps its own colour, 1: it loses it
        float attackSeconds    = 0.002f;
        float releaseSeconds   = 0.02f;
    };

    static constexpr int maxBands    = VocoderEngine::maxBands;
    static constexpr int maxChannels = VocoderEngine::maxChannels;

    /** Allocates. `hopOffset` (in samples, any value) shifts when this
        vocoder does its work in the hop, without changing its latency: give
        each voice its own, so that they do not all transform on the same
        sample. */
    void prepare (VocoderEngine& sharedEngine, int numModulators, int hopOffset = 0)
    {
        engine = &sharedEngine;
        offset = ((hopOffset % engine->hop) + engine->hop) % engine->hop;
        const auto size = (std::size_t) engine->size;
        for (auto& h : carrierHistory) h.assign (size, 0.0f);
        for (auto& o : output)         o.assign ((std::size_t) engine->synthesisSize, 0.0f);
        modulators.clear();
        modulators.resize ((std::size_t) jmax (0, numModulators));
        for (auto& m : modulators)
            m.history.assign (size, 0.0f);
        layoutBands = 0;
        updateCoefficients();
        reset();
    }

    /** Forgets everything heard (a new note). */
    void reset() noexcept
    {
        for (auto& h : carrierHistory) std::fill (h.begin(), h.end(), 0.0f);
        for (auto& o : output)         std::fill (o.begin(), o.end(), 0.0f);
        for (auto& m : modulators)
        {
            std::fill (m.history.begin(), m.history.end(), 0.0f);
            std::fill (m.level, m.level + maxBands, 0.0f);
            m.heard = false;
        }
        std::fill (carrierLevel, carrierLevel + maxBands, 0.0f);
        carrierPower = 0.0f;
        writePos = readPos = 0;
        hopCount = offset;
        channels = 1;
    }

    /** Cheap when nothing changed: call it every block. */
    void setParameters (const Parameters& p) noexcept
    {
        const bool times = differs (p.attackSeconds, params.attackSeconds)
                        || differs (p.releaseSeconds, params.releaseSeconds);
        params = p;
        params.bands = jlimit (4, maxBands, p.bands);
        params.flatten = jlimit (0.0f, 1.0f, p.flatten);
        if (times)
            updateCoefficients();
    }

    const Parameters& getParameters() const noexcept { return params; }

    /** How far the carrier takes modulator `m`'s envelope, 0 to 1. */
    void setDepth (int m, float depth) noexcept
    {
        if (m >= 0 && m < (int) modulators.size())
            modulators[(std::size_t) m].depth = jlimit (0.0f, 1.0f, depth);
    }

    /** The pitches, when they are known (0: not): see the class comment. */
    void setModulatorPitch (int m, float hz) noexcept
    {
        if (m >= 0 && m < (int) modulators.size())
            modulators[(std::size_t) m].pitchHz = jmax (0.0f, hz);
    }

    void setCarrierPitch (float hz) noexcept { carrierPitchHz = jmax (0.0f, hz); }

    /** The carrier in place (one or two channels, sharing one set of gains),
        `n` samples, any number. `inputs` holds one mono signal per modulator
        prepared; a null one does nothing. A carrier may go from one channel
        to two at any time: the second takes over the first's past. */
    void process (const float* const* inputs, float* const* carrier, int numChannels, int n) noexcept
    {
        if (engine == nullptr || engine->size == 0)
            return;
        numChannels = jlimit (1, maxChannels, numChannels);
        for (int ch = channels; ch < numChannels; ++ch)
        {
            std::copy (carrierHistory[0].begin(), carrierHistory[0].end(), carrierHistory[ch].begin());
            std::copy (output[0].begin(), output[0].end(), output[ch].begin());
        }
        channels = numChannels;

        for (int done = 0; done < n;)
        {
            const int todo = jmin (jmin (n - done, engine->hop - hopCount),
                                   engine->size - writePos, engine->synthesisSize - readPos);

            for (std::size_t m = 0; m < modulators.size(); ++m)
            {
                auto* to = modulators[m].history.data() + writePos;
                if (inputs[m] != nullptr)
                {
                    modulators[m].heard = true;
                    std::copy (inputs[m] + done, inputs[m] + done + todo, to);
                }
                else if (modulators[m].heard)
                    std::fill (to, to + todo, 0.0f);
            }

            for (int ch = 0; ch < channels; ++ch)
            {
                float* x = carrier[ch] + done;
                float* h = carrierHistory[ch].data() + writePos;
                float* o = output[ch].data() + readPos;
                for (int i = 0; i < todo; ++i)
                {
                    h[i] = x[i];
                    x[i] = o[i];
                    o[i] = 0.0f;
                }
            }

            done += todo;
            hopCount += todo;
            if ((writePos += todo) == engine->size)         writePos = 0;
            if ((readPos += todo) == engine->synthesisSize) readPos = 0;
            if (hopCount == engine->hop)
            {
                hopCount = 0;
                processFrame (inputs);
            }
        }
    }

    int getLatencySamples() const noexcept { return engine != nullptr ? engine->synthesisSize : 0; }

private:
    struct Modulator
    {
        std::vector<float> history;
        float level[maxBands] {};       // the envelope followed: mean power per bin, band by band
        float depth = 1.0f, pitchHz = 0.0f;
        bool heard = false;             // had an input since the last reset (else its history is empty)
    };

    static constexpr float lowestHz = 60.0f, highestHz = 14000.0f;
    static constexpr float floorPower = 1.0e-11f;       // per band: what counts as silence (-110 dB)
    static constexpr float maxLog2Gain = 6.6f;          // +40 dB

    static bool differs (float a, float b) noexcept     { return a < b || a > b; }
    static float hzToErb (float hz) noexcept            { return 21.4f * std::log10 (1.0f + 0.00437f * hz); }
    static float erbToHz (float erb) noexcept           { return (std::pow (10.0f, erb / 21.4f) - 1.0f) / 0.00437f; }

    void updateCoefficients() noexcept
    {
        if (engine == nullptr)
            return;
        // On powers, hence the 2: the times are those of the amplitudes.
        const double hopSeconds = engine->hop / engine->sampleRate;
        auto coefficient = [hopSeconds] (double seconds)
        {
            return seconds > 1.0e-5 ? (float) (1.0 - std::exp (-2.0 * hopSeconds / seconds)) : 1.0f;
        };
        attack = coefficient (params.attackSeconds);
        release = coefficient (params.releaseSeconds);
        carrierRelease = coefficient (0.03);
    }

    /** The bands' centres and widths, and where each bin sits between them. */
    void layOutBands() noexcept
    {
        const int previous = layoutBands;
        layoutBands = params.bands;
        const float binHz = (float) (engine->sampleRate / engine->size);
        const float low = hzToErb (lowestHz);
        const float high = hzToErb (jmin (highestHz, 0.45f * (float) engine->sampleRate));
        const float step = (high - low) / (float) (layoutBands - 1);
        for (int b = 0; b < layoutBands; ++b)
        {
            const float e = low + step * (float) b;
            centre[b] = erbToHz (e) / binHz;
            width[b] = (erbToHz (e + 0.5f * step) - erbToHz (e - 0.5f * step)) / binHz;
        }

        // The levels followed so far, read at the new centres.
        if (previous > 1)
        {
            resample (carrierLevel, previous);
            for (auto& m : modulators)
                resample (m.level, previous);
        }
    }

    void resample (float* level, int previous) const noexcept
    {
        float old[maxBands];
        std::copy (level, level + previous, old);
        for (int b = 0; b < layoutBands; ++b)
        {
            const float p = (float) (b * (previous - 1)) / (float) (layoutBands - 1);
            const int i = jmin ((int) p, previous - 2);
            level[b] = old[i] + (p - (float) i) * (old[i + 1] - old[i]);
        }
    }

    /** The last window of `history`, transformed into `spectrum`. */
    void transform (const std::vector<float>& history, std::vector<float>& spectrum) const noexcept
    {
        const int size = engine->size, tail = size - writePos;
        const float* w = engine->analysis.data();
        const float* h = history.data();
        float* s = spectrum.data();
        for (int i = 0; i < tail; ++i)     s[i] = h[writePos + i] * w[i];
        for (int i = tail; i < size; ++i)  s[i] = h[i - tail] * w[i];
        engine->fft->performRealOnlyForwardTransform (s, true);
    }

    /** Adds up the power of `count` spectra (their mean), bin after bin. */
    float accumulate (const std::vector<float>* spectrum, int count) const noexcept
    {
        float* c = engine->cumulative.data();
        const float scale = engine->powerScale / (float) count;
        float sum = 0.0f;
        c[0] = 0.0f;
        for (int k = 0; k < engine->numBins; ++k)
        {
            float p = 0.0f;
            for (int s = 0; s < count; ++s)
            {
                const float re = spectrum[s][(std::size_t) (2 * k)], im = spectrum[s][(std::size_t) (2 * k + 1)];
                p += re * re + im * im;
            }
            sum += p * scale;
            c[k + 1] = sum;
        }
        return sum;
    }

    /** The mean power per bin over `w` bins around bin `c` (fractional, both). */
    float meanPower (float c, float w) const noexcept
    {
        const float top = (float) engine->numBins;
        w = jlimit (2.0f, top, w);
        // Bin k covers [k, k + 1] here; a band that would pass an end is
        // moved inside, not cut: it must still hold a harmonic.
        const float from = jlimit (0.0f, top - w, c + 0.5f - 0.5f * w);
        return jmax (0.0f, powerBelow (from + w) - powerBelow (from)) / w;
    }

    float powerBelow (float x) const noexcept
    {
        const int k = jmin ((int) x, engine->numBins - 1);
        const float* c = engine->cumulative.data();
        return c[k] + (x - (float) k) * (c[k + 1] - c[k]);
    }

    void processFrame (const float* const* inputs) noexcept
    {
        auto& e = *engine;
        if (layoutBands != params.bands)
            layOutBands();

        const float binsPerHz = (float) (e.size / e.sampleRate);

        // The carrier, and the reference its bands are measured against.
        for (int ch = 0; ch < channels; ++ch)
            transform (carrierHistory[ch], e.spectra[ch]);
        const float power = accumulate (e.spectra, channels);
        follow (carrierPower, power, 1.0f, carrierRelease);

        float reference[maxBands], logGain[maxBands] {};
        {
            // The carrier's power spread evenly over the octaves, as a
            // natural sound's is: power / (f ln (high / low)) per bin.
            const float spread = carrierPower / std::log (centre[layoutBands - 1] / centre[0]);
            const float minWidth = carrierPitchHz * binsPerHz;
            for (int b = 0; b < layoutBands; ++b)
            {
                follow (carrierLevel[b], meanPower (centre[b], jmax (width[b], minWidth)), 1.0f, carrierRelease);
                const float floor = floorPower / width[b];
                const float overall = std::log2 (spread / centre[b] + floor);
                const float own = std::log2 (carrierLevel[b] + floor);
                reference[b] = overall + params.flatten * (own - overall);
            }
        }

        // The modulators.
        const float ratio = std::exp2 (-params.shiftSemitones / 12.0f);
        for (std::size_t i = 0; i < modulators.size(); ++i)
        {
            auto& m = modulators[i];
            if (inputs[i] == nullptr || ! m.heard)
                continue;
            transform (m.history, e.modulatorSpectrum);
            accumulate (&e.modulatorSpectrum, 1);
            const float minWidth = m.pitchHz * binsPerHz;
            for (int b = 0; b < layoutBands; ++b)
            {
                // Shifted by a ratio, the envelope is stretched as well: the
                // power per bin is divided by it, so the level stays.
                const float p = meanPower (centre[b] * ratio, jmax (width[b] * ratio, minWidth)) * ratio;
                follow (m.level[b], p, attack, release);
                logGain[b] += 0.5f * m.depth * (std::log2 (m.level[b] + floorPower / width[b]) - reference[b]);
            }
        }

        float gain[maxBands];
        for (int b = 0; b < layoutBands; ++b)
            gain[b] = std::exp2 (jmin (logGain[b], maxLog2Gain));

        // Each bin's gain, between the two centres around it.
        int b = 0;
        for (int k = 0; k < e.numBins; ++k)
        {
            while (b < layoutBands && centre[b] <= (float) k)
                ++b;
            float g;
            if (b == 0)                  g = gain[0];
            else if (b == layoutBands)   g = gain[layoutBands - 1];
            else
                g = gain[b - 1] + (gain[b] - gain[b - 1]) * ((float) k - centre[b - 1]) / (centre[b] - centre[b - 1]);
            for (int ch = 0; ch < channels; ++ch)
            {
                e.spectra[ch][(std::size_t) (2 * k)]     *= g;
                e.spectra[ch][(std::size_t) (2 * k + 1)] *= g;
            }
        }

        // Back in time: the window's last part joins the output.
        const int first = e.size - e.synthesisSize, tail = e.synthesisSize - readPos;
        for (int ch = 0; ch < channels; ++ch)
        {
            e.fft->performRealOnlyInverseTransform (e.spectra[ch].data());
            const float* y = e.spectra[ch].data() + first;
            const float* w = e.synthesis.data();
            float* o = output[ch].data();
            for (int i = 0; i < tail; ++i)                 o[readPos + i] += y[i] * w[i];
            for (int i = tail; i < e.synthesisSize; ++i)   o[i - tail] += y[i] * w[i];
        }
    }

    static void follow (float& level, float target, float up, float down) noexcept
    {
        level += (target - level) * (target > level ? up : down);
    }

    VocoderEngine* engine = nullptr;
    Parameters params;

    std::vector<float> carrierHistory[maxChannels], output[maxChannels];
    std::vector<Modulator> modulators;
    int writePos = 0, readPos = 0, hopCount = 0, offset = 0, channels = 1;

    int layoutBands = 0;
    float centre[maxBands] {}, width[maxBands] {};      // in bins
    float carrierLevel[maxBands] {}, carrierPower = 0.0f, carrierPitchHz = 0.0f;
    float attack = 1.0f, release = 1.0f, carrierRelease = 1.0f;
};

} // namespace fxme
