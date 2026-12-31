/*
  ------------------------------------------------------------------------------
    dsp/OnsetDetector.cpp

    See OnsetDetector.h.

    Author: Olivier Doaré, github.com/odoare
    Licenced under the GNU LGPL Version 3.0
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/dsp/OnsetDetector.h>
#include <FxmeTools/util/Fft.h>
#include <FxmeTools/util/Math.h>
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace fxme
{

namespace
{
    constexpr int fluxLag = 2;               // frames between the two spectra compared
    constexpr float silence = 1.0e-6f;       // peak below which a file is silent
}

void OnsetDetector::clear()
{
    flux.clear();
    energy.clear();
    length = 0;
    fluxPeak = 0.0f;
}

void OnsetDetector::analyse (const float* const* channels, int numChannels, int numSamples, double sampleRate)
{
    clear();
    if (channels == nullptr || numChannels <= 0 || numSamples <= 0 || sampleRate <= 0.0)
        return;

    float peak = 0.0f;
    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < numSamples; ++i)
            peak = jmax (peak, std::abs (channels[ch][i]));
    if (peak < silence)
        return;

    rate = sampleRate;
    length = numSamples;
    hop = jmax (1, roundToInt (rate * 0.005));
    fine = jmax (1, roundToInt (rate * 0.001));

    // The energy of 1 ms frames, all channels together.
    energy.assign ((std::size_t) ((numSamples + fine - 1) / fine), 0.0f);
    for (int ch = 0; ch < numChannels; ++ch)
        for (int i = 0; i < numSamples; ++i)
            energy[(std::size_t) (i / fine)] += channels[ch][i] * channels[ch][i];
    for (auto& e : energy)
        e /= (float) (fine * numChannels);

    // About 21 ms per spectrum, whatever the sample rate.
    const int order = rate > 100000.0 ? 12 : (rate > 50000.0 ? 11 : 10);
    const RealFft fft (order);
    const int size = fft.getSize();
    const int bins = size / 2 + 1;

    std::vector<float> window ((std::size_t) size);
    for (int i = 0; i < size; ++i)
        window[(std::size_t) i] = 0.5f - 0.5f * std::cos (MathConstants<float>::twoPi * (float) i / (float) size);

    // Frame k is centred on sample k * hop; the signal is silent outside the
    // file. Frames reaching past its end would see the cut as an attack.
    const int numFrames = jmax (1, (numSamples - size / 2) / hop + 1);
    flux.assign ((std::size_t) numFrames, 0.0f);

    // A sine at the file's peak comes out at 1.
    const float scale = 1.0f / (peak * 0.25f * (float) size);

    std::vector<float> buffer ((std::size_t) (2 * size));
    std::vector<std::vector<float>> spectra ((std::size_t) (fluxLag + 1), std::vector<float> ((std::size_t) bins));

    for (int ch = 0; ch < numChannels; ++ch)
    {
        for (auto& s : spectra)
            std::fill (s.begin(), s.end(), 0.0f);

        for (int k = 0; k < numFrames; ++k)
        {
            std::fill (buffer.begin(), buffer.end(), 0.0f);
            const int first = k * hop - size / 2;
            for (int i = jmax (0, -first); i < size && first + i < numSamples; ++i)
                buffer[(std::size_t) i] = channels[ch][first + i] * window[(std::size_t) i];
            fft.performFrequencyOnlyForwardTransform (buffer.data(), true);

            auto& now = spectra[(std::size_t) (k % (fluxLag + 1))];
            const auto& before = spectra[(std::size_t) ((k + 1) % (fluxLag + 1))];   // fluxLag frames ago

            float sum = 0.0f;
            for (int b = 0; b < bins; ++b)
            {
                const auto i = (std::size_t) b;
                now[i] = std::log1p (1000.0f * scale * buffer[i]);
                float reference = before[i];
                if (b > 0)
                    reference = jmax (reference, before[i - 1]);
                if (b + 1 < bins)
                    reference = jmax (reference, before[i + 1]);
                sum += jmax (0.0f, now[i] - reference);
            }
            flux[(std::size_t) k] += sum / (float) (bins * numChannels);
        }
    }

    fluxPeak = *std::max_element (flux.begin(), flux.end());
}

/** Where the attack seen at flux frame `frame` starts, in samples; -1 if the
    sound falls there rather than rises. */
int OnsetDetector::place (int frame) const
{
    // The flux compares two spectra: the change is between their centres. An
    // attack out of silence is seen as soon as the window touches it, so it
    // can also be up to half a window later.
    const int seen = jlimit (0, length - 1, (frame - fluxLag / 2) * hop);
    const int count = (int) energy.size();
    const int centre = seen / fine;

    const int from = jmax (0, centre - 10), to = jmin (count, centre + 21);
    float before = 0.0f, after = 0.0f;
    for (int j = jmax (0, from - 15); j < from; ++j)
        before = jmax (before, energy[(std::size_t) j]);
    for (int j = from; j < to; ++j)
        after = jmax (after, energy[(std::size_t) j]);

    if (after > 2.0f * before)
    {
        // The steepest rise, then back to where it started.
        int steepest = from;
        float best = -1.0f;
        for (int j = from; j < to; ++j)
        {
            float recent = 0.0f;
            for (int i = jmax (0, j - 3); i < j; ++i)
                recent = jmax (recent, energy[(std::size_t) i]);
            const float rise = energy[(std::size_t) j] - recent;
            if (rise > best)
            {
                best = rise;
                steepest = j;
            }
        }
        const float quiet = 2.0f * before + 0.01f * energy[(std::size_t) steepest];
        int start = steepest;
        while (start > from && energy[(std::size_t) (start - 1)] > quiet)
            --start;
        return start * fine;
    }

    // No rise: a change of note, or a sound that stops (its cut spreads over
    // the whole spectrum, which the flux takes for an attack).
    float later = 0.0f;
    for (int j = jmin (count - 1, centre + 16); j < jmin (count, centre + 31); ++j)
        later = jmax (later, energy[(std::size_t) j]);
    return later < 0.25f * before ? -1 : seen;
}

std::vector<int> OnsetDetector::pick (float sensitivity, double minGapSeconds, int maxOnsets) const
{
    struct Onset { int sample; float strength; };
    std::vector<Onset> found;

    const int n = (int) flux.size();
    if (n == 0 || fluxPeak <= 0.0f || maxOnsets <= 0)
        return {};

    // The height a peak needs above its surroundings: 60 % of the strongest
    // attack at 0, 11 % at 0.5, 2 % at 1.
    const float needed = fluxPeak * 0.6f * std::pow (0.02f / 0.6f, jlimit (0.0f, 1.0f, sensitivity));
    const int gap = jmax (1, roundToInt (minGapSeconds * rate));
    constexpr int beside = 3;       // frames: a peak is the highest within 15 ms
    constexpr int around = 20;    // frames: its surroundings, 100 ms each side

    std::vector<float> sorted;
    sorted.reserve ((std::size_t) (2 * around + 1));

    for (int k = 0; k < n; ++k)
    {
        const float value = flux[(std::size_t) k];
        if (value < needed)
            continue;

        bool highest = true;
        for (int j = jmax (0, k - beside); j <= jmin (n - 1, k + beside) && highest; ++j)
            highest = j < k ? flux[(std::size_t) j] < value : flux[(std::size_t) j] <= value;
        if (! highest)
            continue;

        sorted.assign (flux.begin() + jmax (0, k - around), flux.begin() + jmin (n, k + around + 1));
        const auto middle = sorted.begin() + (std::ptrdiff_t) (sorted.size() / 2);
        std::nth_element (sorted.begin(), middle, sorted.end());
        if (value < *middle + needed)
            continue;

        const int sample = place (k);
        if (sample < 0)
            continue;

        // Two within the gap: the stronger one.
        if (! found.empty() && sample - found.back().sample < gap)
        {
            if (value > found.back().strength)
                found.back() = { sample, value };
            continue;
        }
        found.push_back ({ sample, value });
    }

    if ((int) found.size() > maxOnsets)
    {
        std::sort (found.begin(), found.end(), [] (const Onset& a, const Onset& b) { return a.strength > b.strength; });
        found.resize ((std::size_t) maxOnsets);
    }

    std::vector<int> samples;
    samples.reserve (found.size());
    for (const auto& o : found)
        samples.push_back (o.sample);
    std::sort (samples.begin(), samples.end());
    return samples;
}

} // namespace fxme
