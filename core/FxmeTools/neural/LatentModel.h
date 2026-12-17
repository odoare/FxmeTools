/*
  ------------------------------------------------------------------------------
    LatentModel.h

    A convolutional audio autoencoder (RAVE v1, BRAVE) as data: two lists of
    layers, encoder and decoder, and their weights. LatentCodec.h plays it.

    The file (.fxlatent) is a text header, one item per line, then the weights
    as little-endian 32-bit floats:

        FXLATENT 2
        name <text>            optional, as are family, source and licence
        rate 44100             the rate the model was trained at
        hop 128                samples per latent frame
        latent 128             latent dimensions
        delay 112              samples the streaming form adds (see below)
        encoder <n>            then n layers, audio to latent
        decoder <n>            then n layers, latent to audio
        weights <count>        then count floats

    Layers, on frames of C channels:

        conv in out kernel stride dilation phase bias
                               weights [tap][in][out], tap 0 the newest, then
                               [out] biases; with a stride, it answers the
                               input frames number phase, phase + stride...
        up in out taps stride bias
                               transposed: weights [tap][in][stride * out]
        leaky slope
        save delay             pushes a copy, delayed, for a residual branch
        add                    pops it and adds it
        swap                   exchanges the frames and the last copy
        delay n                n frames
        noise size bands       each frame of bands * A amplitudes becomes size
                               frames of `bands` channels: white noise shaped
                               by the A amplitudes, from 0 Hz to Nyquist
        alternate phase        negates the odd channels of every other frame
        gate                   C + 1 channels to C: tanh times a loudness
        split n                one frame of C channels to n frames of C / n

    The delays are explicit (phase, save, delay) because a network trained with
    look-ahead only streams when its branches are realigned. The converter
    computes them, and `delay` is their sum.

    A file may come from anywhere: parse() checks every size and the whole
    chain of channels and rates before anything is allocated from them.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace fxme::neural
{

struct LatentLayer
{
    enum class Type { conv, up, leaky, save, add, swap, delay, noise, alternate, gate, split };

    Type type = Type::leaky;
    int in = 0, out = 0;        // channels (noise: out, its bands)
    int taps = 1, stride = 1, dilation = 1, phase = 0;
    bool bias = false;
    float slope = 0.0f;         // leaky
    int amount = 0;             // save, delay: frames, alternate: phase, split: n, noise: size
    std::size_t weights = 0;    // offset into LatentModel::weights
};

struct LatentModel
{
    std::string name, family, source, licence;
    double sampleRate = 44100.0;
    int hop = 0, latentSize = 0;
    int streamingDelay = 0;     // samples, without the host-side buffering

    std::vector<LatentLayer> encoder, decoder;
    std::vector<float> weights;

    /** Off the audio thread. Null and a message in `error` when the file is
        not a valid model. */
    static std::shared_ptr<const LatentModel> parse (const void* data, std::size_t size, std::string& error);
};

} // namespace fxme::neural
