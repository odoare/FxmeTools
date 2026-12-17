/*
  ------------------------------------------------------------------------------
    LatentModel.cpp

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/neural/LatentModel.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <locale>
#include <sstream>
#include <utility>

namespace fxme::neural
{

namespace
{
    constexpr int maxChannels = 8192, maxTaps = 4096, maxStride = 4096, maxDelay = 1 << 16;
    constexpr int maxLayers = 1024, maxHop = 1 << 16, maxNesting = 4;
    constexpr std::int64_t maxWeights = std::int64_t (1) << 28;   // 1 GB
    constexpr std::int64_t maxState = std::int64_t (1) << 26;     // floats of past and of work, 256 MB

    bool within (int v, int lo, int hi) { return v >= lo && v <= hi; }

    /** Reads one layer; `offset` advances over its weights. */
    bool parseLayer (const std::string& line, LatentLayer& l, std::int64_t& offset)
    {
        std::istringstream s (line);
        s.imbue (std::locale::classic());
        std::string type;
        s >> type;

        std::int64_t count = 0;
        int bias = 0;

        if (type == "conv")
        {
            l.type = LatentLayer::Type::conv;
            s >> l.in >> l.out >> l.taps >> l.stride >> l.dilation >> l.phase >> bias;
            if (! within (l.dilation, 1, maxDelay) || ! within (l.phase, 0, l.stride - 1))
                return false;
        }
        else if (type == "up")
        {
            l.type = LatentLayer::Type::up;
            s >> l.in >> l.out >> l.taps >> l.stride >> bias;
        }
        else if (type == "leaky")     { l.type = LatentLayer::Type::leaky;     s >> l.slope; }
        else if (type == "save")      { l.type = LatentLayer::Type::save;      s >> l.amount; }
        else if (type == "add")       { l.type = LatentLayer::Type::add; }
        else if (type == "swap")      { l.type = LatentLayer::Type::swap; }
        else if (type == "delay")     { l.type = LatentLayer::Type::delay;     s >> l.amount; }
        else if (type == "noise")     { l.type = LatentLayer::Type::noise;     s >> l.amount >> l.out; }
        else if (type == "alternate") { l.type = LatentLayer::Type::alternate; s >> l.amount; }
        else if (type == "gate")      { l.type = LatentLayer::Type::gate; }
        else if (type == "split")     { l.type = LatentLayer::Type::split;     s >> l.amount; }
        else
            return false;

        if (s.fail())
            return false;

        if (l.type == LatentLayer::Type::conv || l.type == LatentLayer::Type::up)
        {
            if (! within (l.in, 1, maxChannels) || ! within (l.out, 1, maxChannels)
                || ! within (l.taps, 1, maxTaps) || ! within (l.stride, 1, maxStride) || ! within (bias, 0, 1))
                return false;

            l.bias = bias == 1;
            const std::int64_t width = std::int64_t (l.out) * (l.type == LatentLayer::Type::up ? l.stride : 1);
            count = std::int64_t (l.taps) * l.in * width + (l.bias ? l.out : 0);
        }

        l.weights = (std::size_t) offset;
        offset += count;
        return offset <= maxWeights;
    }

    /** Follows the channels and the number of frames per hop through the
        layers. A layer must give whole frames at every hop. */
    bool checkChain (const std::vector<LatentLayer>& layers, int channels, int lastChannels,
                     std::int64_t frames, std::int64_t lastFrames, std::int64_t& state)
    {
        struct Saved { int channels; std::int64_t frames; };
        std::vector<Saved> saved;

        // What LatentNet will allocate, rings at most doubled by rounding up.
        const auto remember = [&state] (std::int64_t length, int width) { state += 2 * length * width; };

        for (const auto& l : layers)
        {
            switch (l.type)
            {
                case LatentLayer::Type::conv:
                    if (l.in != channels) return false;
                    remember (std::int64_t (l.taps - 1) * l.dilation + 1, channels);
                    channels = l.out;
                    if (frames % l.stride != 0) return false;
                    frames /= l.stride;
                    break;
                case LatentLayer::Type::up:
                    if (l.in != channels) return false;
                    remember (l.taps, channels);
                    channels = l.out;
                    frames *= l.stride;
                    break;
                case LatentLayer::Type::leaky:
                    if (! std::isfinite (l.slope)) return false;
                    break;
                case LatentLayer::Type::save:
                    if (! within (l.amount, 0, maxDelay) || (int) saved.size() >= maxNesting) return false;
                    remember (l.amount + 1, channels);
                    saved.push_back ({ channels, frames });
                    break;
                case LatentLayer::Type::add:
                    if (saved.empty() || saved.back().channels != channels
                        || saved.back().frames != frames)
                        return false;
                    saved.pop_back();
                    break;
                case LatentLayer::Type::swap:
                    if (saved.empty()) return false;
                    std::swap (saved.back().channels, channels);
                    std::swap (saved.back().frames, frames);
                    break;
                case LatentLayer::Type::delay:
                    if (! within (l.amount, 0, maxDelay)) return false;
                    remember (l.amount + 1, channels);
                    break;
                case LatentLayer::Type::noise:
                {
                    // A amplitudes give a filter of 2 (A - 1) taps, which must fit.
                    if (! within (l.out, 1, channels) || channels % l.out != 0) return false;
                    const int amplitudes = channels / l.out;
                    if (! within (amplitudes, 2, 1024) || ! within (l.amount, 2 * (amplitudes - 1), maxStride)) return false;
                    remember (l.amount, 2);
                    channels = l.out;
                    frames *= l.amount;
                    break;
                }
                case LatentLayer::Type::alternate:
                    if (! within (l.amount, 0, 1)) return false;
                    break;
                case LatentLayer::Type::gate:
                    if (channels < 2) return false;
                    --channels;
                    break;
                case LatentLayer::Type::split:
                    if (! within (l.amount, 1, maxStride) || channels % l.amount != 0) return false;
                    channels /= l.amount;
                    frames *= l.amount;
                    break;
            }

            if (frames > maxHop || state > maxState || frames * channels > maxState)
                return false;
        }

        return saved.empty() && channels == lastChannels && frames == lastFrames;
    }
}

std::shared_ptr<const LatentModel> LatentModel::parse (const void* data, std::size_t size, std::string& error)
{
    error.clear();
    const auto fail = [&error] (const char* why) { error = why; return nullptr; };

    const char* p = static_cast<const char*> (data);
    const char* const end = p + (data != nullptr ? size : 0);

    const auto nextLine = [&p, end] (std::string& line)
    {
        const std::size_t left = (std::size_t) (end - p);
        const auto* nl = left > 0 ? static_cast<const char*> (std::memchr (p, '\n', left < 4096 ? left : 4096)) : nullptr;
        if (nl == nullptr)
            return false;
        line.assign (p, nl);
        p = nl + 1;
        return true;
    };

    std::string line;
    if (! nextLine (line) || line.rfind ("FXLATENT ", 0) != 0)
        return fail ("not a latent model file");
    if (line != "FXLATENT 2")
        return fail ("a latent model file of another version, to be converted again");

    auto model = std::make_shared<LatentModel>();
    std::int64_t offset = 0, count = -1;

    while (count < 0)
    {
        if (! nextLine (line))
            return fail ("truncated header");

        const auto space = line.find (' ');
        const std::string key = line.substr (0, space);
        const std::string text = space == std::string::npos ? std::string() : line.substr (space + 1);
        std::istringstream value (text);
        value.imbue (std::locale::classic());

        if      (key == "name")    model->name = text;
        else if (key == "family")  model->family = text;
        else if (key == "source")  model->source = text;
        else if (key == "licence") model->licence = text;
        else if (key == "rate")    value >> model->sampleRate;
        else if (key == "hop")     value >> model->hop;
        else if (key == "latent")  value >> model->latentSize;
        else if (key == "delay")   value >> model->streamingDelay;
        else if (key == "weights") { value >> count; if (count < 0) return fail ("bad weight count"); }
        else if (key == "encoder" || key == "decoder")
        {
            int n = 0;
            value >> n;
            auto& layers = key == "encoder" ? model->encoder : model->decoder;
            if (value.fail() || ! within (n, 1, maxLayers) || ! layers.empty())
                return fail ("bad layer count");

            for (int i = 0; i < n; ++i)
            {
                LatentLayer l;
                if (! nextLine (line) || ! parseLayer (line, l, offset))
                    return fail ("bad layer");
                layers.push_back (l);
            }
        }
        // any other key: from a later minor revision, ignored

        if (value.fail())
            return fail ("bad value in the header");
    }

    if (! within (model->hop, 1, maxHop) || ! within (model->latentSize, 1, maxChannels)
        || ! within (model->streamingDelay, 0, 1 << 24)
        || ! (model->sampleRate >= 8000.0 && model->sampleRate <= 192000.0))
        return fail ("bad rate, hop or latent size");

    std::int64_t state = 0;
    if (! checkChain (model->encoder, 1, model->latentSize, model->hop, 1, state)
        || ! checkChain (model->decoder, model->latentSize, 1, 1, model->hop, state))
        return fail ("the layers do not fit together");

    if (count != offset || (std::uint64_t) (end - p) != (std::uint64_t) count * sizeof (float))
        return fail ("the weights do not match the layers");

    model->weights.resize ((std::size_t) count);
    if (count > 0)
        std::memcpy (model->weights.data(), p, (std::size_t) count * sizeof (float));

    for (float w : model->weights)
        if (! std::isfinite (w))
            return fail ("a weight is not a number");

    return model;
}

} // namespace fxme::neural
