/*
  ------------------------------------------------------------------------------
    LatentCodec.h

    Plays a LatentModel, one hop at a time: audio to latent (encode), latent to
    audio (decode). The two halves are independent, so an encoder can feed the
    decoder of another model, and a decoder can be played without any encoder.

      LatentNet     one list of layers as a streaming process: every layer
                    keeps the past it needs in a ring buffer.
      LatentCodec   the encoder and the decoder of one model.

    prepare() allocates; encode(), decode() and reset() do not, take no lock
    and cost the same at every call, so they may run on the audio thread. The
    network has no feedback: a bad input is forgotten after its receptive
    field, and silence cannot decay into denormals inside it for longer than
    that (flush them anyway, as everywhere).

    The weights are shared: several codecs of the same model cost their states
    only.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <FxmeTools/neural/LatentModel.h>

#include <cstdint>

namespace fxme::neural
{

class LatentNet
{
public:
    /** Allocates for at most `maxFrames` input frames at a time. `model` must
        outlive this (LatentCodec holds it); `layers` is one of its lists. */
    void prepare (const LatentModel& model, const std::vector<LatentLayer>& layers, int inputChannels, int maxFrames, std::uint32_t noiseSeed = 1);

    /** Back to silence, and to the start of the noise. */
    void reset() noexcept;

    /** Frames are interleaved (all channels of a frame together). Returns the
        number of frames written. */
    int process (const float* in, int numFrames, float* out) noexcept;

private:
    struct State
    {
        LatentLayer layer;
        const float* weights = nullptr;
        std::vector<float> ring;    // conv, up, save, delay: the last `length` input frames
        int length = 1, position = 0;
        int phase = 0;              // conv: the stride's, alternate: the sign's
        int channels = 0;           // of the input
        int slot = 0;               // save, add, swap: which of `slots`

        std::vector<float> shape;   // noise: amplitudes to filter taps
        std::vector<float> taps, white;
        std::uint32_t random = 1;
    };

    /** A copy set aside by save. */
    struct Slot
    {
        std::vector<float> data;
        int channels = 0, frames = 0;
    };

    static void pushFrame (State&, const float* frame) noexcept;
    static void delayFrames (State&, const float* from, float* to, int frames) noexcept;
    static void makeNoise (State&, const float* amplitudes, float* out) noexcept;

    std::vector<State> states;
    std::vector<float> a, b;
    std::vector<Slot> slots;
    int channelsIn = 1, framesMax = 0;
    std::uint32_t seed = 1;
};

class LatentCodec
{
public:
    /** Models with a noise part draw it from `noiseSeed`: give the channels of
        a stereo pair different ones, or their noise is mono. */
    void prepare (std::shared_ptr<const LatentModel>, std::uint32_t noiseSeed = 1);
    void reset() noexcept;

    bool isReady() const noexcept                { return model != nullptr; }
    const LatentModel* getModel() const noexcept { return model.get(); }

    /** getModel()->hop samples to latentSize values. */
    void encode (const float* audio, float* latent) noexcept;

    /** latentSize values to hop samples. */
    void decode (const float* latent, float* audio) noexcept;

private:
    std::shared_ptr<const LatentModel> model;
    LatentNet encoder, decoder;
    std::vector<float> input;       // a copy of the input, without NaN or infinity
};

} // namespace fxme::neural
