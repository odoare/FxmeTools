/*
  ------------------------------------------------------------------------------
    LatentCodec.cpp

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/neural/LatentCodec.h>

#include <algorithm>
#include <cmath>
#include <utility>

#if defined (_MSC_VER)
 #define FXME_RESTRICT __restrict
#else
 #define FXME_RESTRICT __restrict__
#endif

namespace fxme::neural
{

namespace
{
    /** y += x * W, W as [in][out]. Sums over inputs rather than over outputs:
        no reduction, so compilers vectorise it without fast-math. */
    void accumulate (const float* FXME_RESTRICT w, const float* FXME_RESTRICT x,
                     float* FXME_RESTRICT y, int in, int out) noexcept
    {
        int i = 0;
        for (; i + 4 <= in; i += 4)
        {
            const float x0 = x[i], x1 = x[i + 1], x2 = x[i + 2], x3 = x[i + 3];
            const float* FXME_RESTRICT w0 = w + (std::size_t) i * (std::size_t) out;
            const float* FXME_RESTRICT w1 = w0 + out;
            const float* FXME_RESTRICT w2 = w1 + out;
            const float* FXME_RESTRICT w3 = w2 + out;
            for (int o = 0; o < out; ++o)
                y[o] += x0 * w0[o] + x1 * w1[o] + x2 * w2[o] + x3 * w3[o];
        }
        for (; i < in; ++i)
        {
            const float x0 = x[i];
            const float* FXME_RESTRICT w0 = w + (std::size_t) i * (std::size_t) out;
            for (int o = 0; o < out; ++o)
                y[o] += x0 * w0[o];
        }
    }

    int ringLength (int frames)
    {
        int n = 1;
        while (n < frames)
            n *= 2;
        return n;
    }
}

void LatentNet::prepare (const LatentModel& model, const std::vector<LatentLayer>& layers, int inputChannels, int maxFrames, std::uint32_t noiseSeed)
{
    using Type = LatentLayer::Type;

    states.clear();
    slots.clear();
    seed = noiseSeed;
    channelsIn = inputChannels;
    framesMax = std::max (1, maxFrames);

    int channels = inputChannels, depth = 0;
    struct Held { int channels; std::size_t frames; };
    std::vector<Held> held;
    std::size_t frames = (std::size_t) framesMax, largest = frames * (std::size_t) channels;

    const auto reserve = [] (Slot& slot, std::size_t size)
    {
        if (slot.data.size() < size)
            slot.data.resize (size);
    };

    for (const auto& l : layers)
    {
        State s;
        s.layer = l;
        s.channels = channels;
        s.weights = model.weights.data() + l.weights;

        switch (l.type)
        {
            case Type::conv:
                s.length = ringLength ((l.taps - 1) * l.dilation + 1);
                channels = l.out;
                frames = (frames + (std::size_t) l.stride - 1) / (std::size_t) l.stride;
                break;
            case Type::up:
                s.length = ringLength (l.taps);
                channels = l.out;
                frames *= (std::size_t) l.stride;
                break;
            case Type::save:
                s.length = ringLength (l.amount + 1);
                s.slot = depth++;
                if ((int) slots.size() < depth)
                    slots.emplace_back();
                held.push_back ({ channels, frames });
                reserve (slots[(std::size_t) s.slot], frames * (std::size_t) channels);
                break;
            case Type::add:
                s.slot = --depth;
                held.pop_back();
                break;
            case Type::swap:
                s.slot = depth - 1;
                reserve (slots[(std::size_t) s.slot], frames * (std::size_t) channels);
                std::swap (held.back().channels, channels);
                std::swap (held.back().frames, frames);
                break;
            case Type::delay:
                s.length = ringLength (l.amount + 1);
                break;
            case Type::noise:
            {
                // The zero-phase filter whose response at A equally spaced
                // frequencies is the amplitudes, under a Hann window: taps 0
                // to A - 2, the others by symmetry (the last one is zero).
                const int amplitudes = channels / l.out, half = amplitudes - 1;
                const double pi = 3.14159265358979323846;
                for (int tap = 0; tap < half; ++tap)
                    for (int i = 0; i < amplitudes; ++i)
                    {
                        const double twice = i == 0 || i == half ? 1.0 : 2.0;
                        const double window = 0.5 + 0.5 * std::cos (pi * tap / half);
                        s.shape.push_back ((float) (window * twice * std::cos (pi * i * tap / half) / (2.0 * half)));
                    }
                s.taps.resize ((std::size_t) half);
                s.white.resize ((std::size_t) l.amount);
                channels = l.out;
                frames *= (std::size_t) l.amount;
                break;
            }
            case Type::gate:  --channels; break;
            case Type::split: channels /= l.amount; frames *= (std::size_t) l.amount; break;
            case Type::leaky:
            case Type::alternate: break;
        }

        if (l.type == Type::conv || l.type == Type::up || l.type == Type::save || l.type == Type::delay)
            s.ring.resize ((std::size_t) s.length * (std::size_t) s.channels);

        largest = std::max (largest, frames * (std::size_t) channels);
        states.push_back (std::move (s));
    }

    a.assign (largest, 0.0f);
    b.assign (largest, 0.0f);
    reset();
}

void LatentNet::reset() noexcept
{
    for (auto& s : states)
    {
        std::fill (s.ring.begin(), s.ring.end(), 0.0f);
        s.position = 0;
        // conv: frames until the next answer.
        s.phase = s.layer.type == LatentLayer::Type::alternate ? s.layer.amount : s.layer.phase;
        s.random = seed;
    }
}

void LatentNet::pushFrame (State& s, const float* frame) noexcept
{
    std::copy_n (frame, s.channels, s.ring.data() + (std::size_t) s.position * (std::size_t) s.channels);
}

void LatentNet::delayFrames (State& s, const float* from, float* to, int frames) noexcept
{
    const int mask = s.length - 1;
    const auto width = (std::size_t) s.channels;
    for (int t = 0; t < frames; ++t)
    {
        pushFrame (s, from + (std::size_t) t * width);
        std::copy_n (s.ring.data() + (std::size_t) ((s.position - s.layer.amount) & mask) * width, width, to + (std::size_t) t * width);
        s.position = (s.position + 1) & mask;
    }
}

void LatentNet::makeNoise (State& s, const float* in, float* out) noexcept
{
    const int bands = s.layer.out, size = s.layer.amount;
    const int amplitudes = s.channels / bands, half = amplitudes - 1;

    for (int band = 0; band < bands; ++band, in += amplitudes)
    {
        std::fill (s.taps.begin(), s.taps.end(), 0.0f);
        for (int i = 0; i < amplitudes; ++i)
        {
            const float level = 2.0f * std::pow (1.0f / (1.0f + std::exp (5.0f - in[i])), 2.3f) + 1.0e-7f;
            for (int tap = 0; tap < half; ++tap)
                s.taps[(std::size_t) tap] += level * s.shape[(std::size_t) (tap * amplitudes + i)];
        }

        for (auto& w : s.white)
        {
            s.random = s.random * 1664525u + 1013904223u;
            w = (float) ((double) s.random / 2147483648.0 - 1.0);
        }

        // As in training: each block is filtered alone, and what the filter's
        // negative taps would take from before it comes from its start.
        for (int n = 0; n < size; ++n)
        {
            float v = 0.0f;
            for (int tap = 0; tap < half && tap <= n; ++tap)
                v += s.taps[(std::size_t) tap] * s.white[(std::size_t) (n - tap)];
            for (int tap = std::max (1, size - n); tap < half; ++tap)
                v += s.taps[(std::size_t) tap] * s.white[(std::size_t) (n - size + tap)];
            out[n * bands + band] = v;
        }
    }
}

int LatentNet::process (const float* in, int numFrames, float* out) noexcept
{
    using Type = LatentLayer::Type;

    int frames = std::min (numFrames, framesMax), channels = channelsIn;
    float* x = a.data();
    float* y = b.data();
    std::copy_n (in, (std::size_t) frames * (std::size_t) channels, x);

    for (auto& s : states)
    {
        const auto& l = s.layer;
        const int mask = s.length - 1;
        const auto past = [&s, mask] (int ago)
        {
            return s.ring.data() + (std::size_t) ((s.position - ago) & mask) * (std::size_t) s.channels;
        };

        switch (l.type)
        {
            case Type::conv:
            case Type::up:
            {
                const int repeat = l.type == Type::up ? l.stride : 1;
                const int width = l.out * repeat;
                const std::size_t tapSize = (std::size_t) l.in * (std::size_t) width;
                const float* bias = s.weights + (std::size_t) l.taps * tapSize;
                int written = 0;

                for (int t = 0; t < frames; ++t)
                {
                    pushFrame (s, x + (std::size_t) t * (std::size_t) channels);

                    if (s.phase == 0)
                    {
                        float* dest = y + (std::size_t) written * (std::size_t) width;
                        for (int r = 0; r < repeat; ++r)
                        {
                            if (l.bias) std::copy_n (bias, l.out, dest + r * l.out);
                            else        std::fill_n (dest + r * l.out, l.out, 0.0f);
                        }
                        for (int k = 0; k < l.taps; ++k)
                            accumulate (s.weights + (std::size_t) k * tapSize, past (k * l.dilation), dest, l.in, width);
                        ++written;
                    }

                    if (l.type == Type::conv)
                        s.phase = s.phase == 0 ? l.stride - 1 : s.phase - 1;
                    s.position = (s.position + 1) & mask;
                }

                frames = written * repeat;
                channels = l.out;
                std::swap (x, y);
                break;
            }

            case Type::leaky:
                for (int i = 0, n = frames * channels; i < n; ++i)
                    x[i] = x[i] > 0.0f ? x[i] : l.slope * x[i];
                break;

            case Type::save:
            {
                auto& slot = slots[(std::size_t) s.slot];
                delayFrames (s, x, slot.data.data(), frames);
                slot.channels = channels;
                slot.frames = frames;
                break;
            }

            case Type::swap:
            {
                auto& slot = slots[(std::size_t) s.slot];
                std::copy_n (slot.data.data(), (std::size_t) slot.frames * (std::size_t) slot.channels, y);
                std::copy_n (x, (std::size_t) frames * (std::size_t) channels, slot.data.data());
                std::swap (slot.channels, channels);
                std::swap (slot.frames, frames);
                std::swap (x, y);
                break;
            }

            case Type::delay:
                delayFrames (s, x, y, frames);
                std::swap (x, y);
                break;

            case Type::noise:
                for (int t = 0; t < frames; ++t)
                    makeNoise (s, x + (std::size_t) t * (std::size_t) channels,
                               y + (std::size_t) t * (std::size_t) l.amount * (std::size_t) l.out);
                channels = l.out;
                frames *= l.amount;
                std::swap (x, y);
                break;

            case Type::add:
            {
                const float* FXME_RESTRICT from = slots[(std::size_t) s.slot].data.data();
                for (int i = 0, n = frames * channels; i < n; ++i)
                    x[i] += from[i];
                break;
            }

            case Type::alternate:
                for (int t = 0; t < frames; ++t)
                {
                    if (s.phase == 0)
                        for (int c = 1; c < channels; c += 2)
                            x[(std::size_t) t * (std::size_t) channels + (std::size_t) c] *= -1.0f;
                    s.phase ^= 1;
                }
                break;

            case Type::gate:
            {
                const int kept = channels - 1;
                for (int t = 0; t < frames; ++t)
                {
                    const float* from = x + (std::size_t) t * (std::size_t) channels;
                    float* to = y + (std::size_t) t * (std::size_t) kept;
                    const float level = 2.0f * std::pow (1.0f / (1.0f + std::exp (-from[kept])), 2.3f) + 1.0e-7f;
                    for (int c = 0; c < kept; ++c)
                        to[c] = std::tanh (from[c]) * level;
                }
                channels = kept;
                std::swap (x, y);
                break;
            }

            case Type::split:
                channels /= l.amount;
                frames *= l.amount;
                break;
        }
    }

    std::copy_n (x, (std::size_t) frames * (std::size_t) channels, out);
    return frames;
}

void LatentCodec::prepare (std::shared_ptr<const LatentModel> newModel, std::uint32_t noiseSeed)
{
    model = std::move (newModel);
    if (model == nullptr)
        return;

    input.assign ((std::size_t) model->hop, 0.0f);
    encoder.prepare (*model, model->encoder, 1, model->hop, noiseSeed);
    decoder.prepare (*model, model->decoder, model->latentSize, 1, noiseSeed);
}

void LatentCodec::reset() noexcept
{
    encoder.reset();
    decoder.reset();
}

void LatentCodec::encode (const float* audio, float* latent) noexcept
{
    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] = std::isfinite (audio[i]) ? audio[i] : 0.0f;

    encoder.process (input.data(), model->hop, latent);
}

void LatentCodec::decode (const float* latent, float* audio) noexcept
{
    decoder.process (latent, 1, audio);
}

} // namespace fxme::neural
