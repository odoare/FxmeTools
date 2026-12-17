/*
  ------------------------------------------------------------------------------
    CoreLatentCodecTests.cpp

    fxme::neural::LatentModel and LatentCodec, on a small model written here
    with one layer of every kind:

      1. The streaming output equals a direct, stateless evaluation of the
         same layers on the whole signal.
      2. reset() is bit-exact, and two codecs share one model.
      3. No allocation in encode(), decode() and reset().
      4. NaN and infinity at the input: finite output, and no trace of them
         once the receptive field has passed.
      5. Invalid files are refused: every truncation, wrong sizes, layers that
         do not fit, unfinite weights, random corruption of the header.

    The comparison with the networks as trained (PyTorch) is BTrave's
    training/test_engine.py.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/neural/LatentCodec.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <random>
#include <string>
#include <vector>

static long allocations = 0;

void* operator new (std::size_t n)
{
    ++allocations;
    if (void* p = std::malloc (n > 0 ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept              { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

namespace
{
    using fxme::neural::LatentCodec;
    using fxme::neural::LatentLayer;
    using fxme::neural::LatentModel;
    using Type = LatentLayer::Type;

    constexpr double pi = 3.14159265358979323846;

    const std::string header =
        "FXLATENT 2\nname test\nrate 48000\nhop 32\nlatent 3\ndelay 0\nfuture key\n"
        "encoder 5\n"
        "conv 1 4 9 16 1 3 0\n"          // 36
        "alternate 1\n"
        "conv 4 5 5 2 1 1 1\n"          // 105
        "leaky 0.2\n"
        "conv 5 3 3 1 2 0 0\n"          // 45
        "decoder 17\n"
        "conv 3 6 2 1 1 0 1\n"          // 42
        "up 6 4 2 8 1\n"                // 388
        "save 3\n"
        "leaky 0.2\n"
        "conv 4 4 3 1 5 0 0\n"          // 48
        "add\n"
        "conv 4 5 3 1 1 0 0\n"          // 60
        "save 0\n"
        "gate\n"
        "delay 2\n"
        "swap\n"
        "conv 5 20 2 8 1 1 1\n"         // 220
        "noise 8 4\n"                  // five amplitudes for each of 4 bands
        "add\n"
        "alternate 0\n"
        "conv 4 4 2 1 1 0 0\n"          // 32
        "split 4\n";
    constexpr int numWeights = 36 + 105 + 45 + 42 + 388 + 48 + 60 + 220 + 32;

    std::vector<char> file (const std::string& head, int count, unsigned seed = 1)
    {
        std::mt19937 rng (seed);
        std::normal_distribution<float> normal (0.0f, 0.4f);
        const std::string text = head + "weights " + std::to_string (count) + "\n";
        std::vector<char> bytes (text.begin(), text.end());
        for (int i = 0; i < count; ++i)
        {
            const float w = normal (rng);
            const char* p = reinterpret_cast<const char*> (&w);
            bytes.insert (bytes.end(), p, p + sizeof (float));
        }
        return bytes;
    }

    std::shared_ptr<const LatentModel> load (const std::vector<char>& bytes)
    {
        std::string error;
        return LatentModel::parse (bytes.data(), bytes.size(), error);
    }

    using Signal = std::vector<std::vector<double>>;    // [frame][channel]

    /** The layers from their definition, on a whole signal. */
    Signal direct (const LatentModel& m, const std::vector<LatentLayer>& layers, Signal x)
    {
        std::vector<Signal> saved;
        const auto at = [] (const Signal& s, int t, int c) { return t < 0 ? 0.0 : s[(std::size_t) t][(std::size_t) c]; };

        for (const auto& l : layers)
        {
            const float* w = m.weights.data() + l.weights;
            Signal y;
            switch (l.type)
            {
                case Type::conv:
                    for (int t = l.phase; t < (int) x.size(); t += l.stride)
                    {
                        std::vector<double> f ((std::size_t) l.out);
                        for (int o = 0; o < l.out; ++o)
                        {
                            double v = l.bias ? w[l.taps * l.in * l.out + o] : 0.0;
                            for (int k = 0; k < l.taps; ++k)
                                for (int i = 0; i < l.in; ++i)
                                    v += w[(k * l.in + i) * l.out + o] * at (x, t - k * l.dilation, i);
                            f[(std::size_t) o] = v;
                        }
                        y.push_back (f);
                    }
                    x = y;
                    break;
                case Type::up:
                    for (int t = 0; t < (int) x.size() * l.stride; ++t)
                    {
                        std::vector<double> f ((std::size_t) l.out);
                        for (int o = 0; o < l.out; ++o)
                        {
                            double v = l.bias ? w[l.taps * l.in * l.out * l.stride + o] : 0.0;
                            for (int k = 0; k < l.taps; ++k)
                                for (int i = 0; i < l.in; ++i)
                                    v += w[(k * l.in + i) * l.out * l.stride + (t % l.stride) * l.out + o] * at (x, t / l.stride - k, i);
                            f[(std::size_t) o] = v;
                        }
                        y.push_back (f);
                    }
                    x = y;
                    break;
                case Type::leaky:
                    for (auto& f : x) for (auto& v : f) v = v > 0.0 ? v : (double) l.slope * v;
                    break;
                case Type::save:
                    for (int t = 0; t < (int) x.size(); ++t)
                    {
                        std::vector<double> f;
                        for (int c = 0; c < (int) x[0].size(); ++c) f.push_back (at (x, t - l.amount, c));
                        y.push_back (f);
                    }
                    saved.push_back (y);
                    break;
                case Type::add:
                    for (std::size_t t = 0; t < x.size(); ++t)
                        for (std::size_t c = 0; c < x[t].size(); ++c) x[t][c] += saved.back()[t][c];
                    saved.pop_back();
                    break;
                case Type::swap:
                    std::swap (x, saved.back());
                    break;
                case Type::delay:
                    for (int t = 0; t < (int) x.size(); ++t)
                    {
                        std::vector<double> f;
                        for (int c = 0; c < (int) x[0].size(); ++c) f.push_back (at (x, t - l.amount, c));
                        y.push_back (f);
                    }
                    x = y;
                    break;
                case Type::noise:
                {
                    // The filter from its definition: an inverse DFT, centred,
                    // windowed, and a circular convolution without its wrap.
                    const int amps = (int) x[0].size() / l.out, n = 2 * (amps - 1), size = l.amount;
                    std::uint32_t state = 1;
                    for (const auto& f : x)
                    {
                        std::vector<std::vector<double>> block ((std::size_t) size, std::vector<double> ((std::size_t) l.out));
                        for (int band = 0; band < l.out; ++band)
                        {
                            std::vector<double> kernel ((std::size_t) size), white ((std::size_t) size);
                            for (int i = 0; i < n; ++i)
                            {
                                const int time = i - n / 2;
                                double v = 0.0;
                                for (int bin = 0; bin < n; ++bin)
                                {
                                    const double a = f[(std::size_t) (band * amps + std::min (bin, n - bin))];
                                    v += (2.0 * std::pow (1.0 / (1.0 + std::exp (5.0 - a)), 2.3) + 1e-7) * std::cos (2.0 * pi * bin * time / n) / n;
                                }
                                kernel[(std::size_t) ((time + size) % size)] += v * (0.5 - 0.5 * std::cos (2.0 * pi * i / n));
                            }
                            for (auto& sample : white)
                            {
                                state = state * 1664525u + 1013904223u;
                                sample = state / 2147483648.0 - 1.0;
                            }
                            for (int t = 0; t < size; ++t)
                                for (int u = 0; u <= t; ++u)
                                    block[(std::size_t) t][(std::size_t) band] += white[(std::size_t) u] * kernel[(std::size_t) (t - u)];
                        }
                        y.insert (y.end(), block.begin(), block.end());
                    }
                    x = y;
                    break;
                }
                case Type::alternate:
                    for (std::size_t t = 0; t < x.size(); ++t)
                        for (std::size_t c = 1; c < x[t].size(); c += 2)
                            if (((int) t + l.amount) % 2 == 0) x[t][c] = -x[t][c];
                    break;
                case Type::gate:
                    for (auto& f : x)
                    {
                        const double level = 2.0 * std::pow (1.0 / (1.0 + std::exp (-f.back())), 2.3) + 1e-7;
                        f.pop_back();
                        for (auto& v : f) v = std::tanh (v) * level;
                    }
                    break;
                case Type::split:
                    for (const auto& f : x)
                        for (std::size_t s = 0; s < f.size(); s += f.size() / (std::size_t) l.amount)
                            y.emplace_back (f.begin() + (std::ptrdiff_t) s, f.begin() + (std::ptrdiff_t) (s + f.size() / (std::size_t) l.amount));
                    x = y;
                    break;
            }
        }
        return x;
    }

    std::vector<float> render (LatentCodec& c, const std::vector<float>& x)
    {
        const auto hop = (std::size_t) c.getModel()->hop;
        std::vector<float> y (x.size()), z ((std::size_t) c.getModel()->latentSize);
        for (std::size_t t = 0; t + hop <= x.size(); t += hop)
        {
            c.encode (x.data() + t, z.data());
            c.decode (z.data(), y.data() + t);
        }
        return y;
    }

    std::string replaced (std::string s, const std::string& from, const std::string& to)
    {
        return s.replace (s.find (from), from.size(), to);
    }
}

int main()
{
    std::printf ("LatentCodec\n");

    const auto good = file (header, numWeights);
    const auto model = load (good);
    check (model != nullptr, "a valid model loads");
    if (model == nullptr)
        return 1;
    check (model->name == "test" && model->hop == 32 && model->latentSize == 3, "its description is read");

    std::mt19937 rng (7);
    std::normal_distribution<float> normal (0.0f, 1.0f);
    std::vector<float> x (32 * 100);
    for (auto& v : x) v = normal (rng);

    LatentCodec codec;
    codec.prepare (model);
    const auto y = render (codec, x);

    Signal s;
    for (float v : x) s.push_back ({ (double) v });
    const auto reference = direct (*model, model->decoder, direct (*model, model->encoder, s));
    double worst = 0.0, peak = 0.0;
    for (std::size_t i = 0; i < y.size() && i < reference.size(); ++i)
    {
        worst = std::max (worst, std::abs (reference[i][0] - (double) y[i]));
        peak = std::max (peak, std::abs (reference[i][0]));
    }
    std::printf ("    peak %.3f, largest difference %.1e\n", peak, worst);
    check (reference.size() == y.size() && peak > 0.05 && worst < 1e-5 * std::max (1.0, peak), "streaming equals the direct evaluation");

    codec.reset();
    LatentCodec second;
    second.prepare (model);
    check (render (codec, x) == y && render (second, x) == y, "reset() and a second codec give the same output");

    LatentCodec other;
    other.prepare (model, 2);
    check (render (other, x) != y, "another seed, another noise");

    std::vector<float> z (3), block (32);
    const long before = allocations;
    for (int i = 0; i < 100; ++i)
    {
        codec.encode (x.data(), z.data());
        codec.decode (z.data(), block.data());
    }
    codec.reset();
    check (allocations == before, "no allocation in encode(), decode() and reset()");

    auto bad = x;
    bad[40] = std::numeric_limits<float>::quiet_NaN();
    bad[41] = std::numeric_limits<float>::infinity();
    codec.reset();
    const auto yb = render (codec, bad);
    check (std::all_of (yb.begin(), yb.end(), [] (float v) { return std::isfinite (v); }), "NaN and infinity: finite output");
    check (std::equal (yb.begin() + 1600, yb.end(), y.begin() + 1600), "and forgotten after the receptive field");

    bool refused = true;
    for (std::size_t n = 0; n < good.size(); ++n)
        refused = refused && load (std::vector<char> (good.begin(), good.begin() + (std::ptrdiff_t) n)) == nullptr;
    check (refused, "every truncated file is refused");

    check (load (file (header, numWeights + 1)) == nullptr, "too many weights");
    check (load (file (replaced (header, "conv 4 5 5", "conv 3 5 5"), numWeights - 25)) == nullptr, "channels that do not fit");
    check (load (file (replaced (header, "hop 32", "hop 64"), numWeights)) == nullptr, "a hop the strides do not give");
    check (load (file (replaced (header, "save 3", "leaky 1"), numWeights)) == nullptr, "an add without a save");
    check (load (file (replaced (header, "conv 1 4 9 16 1", "conv 1 4 9 0 1"), numWeights)) == nullptr, "a stride of zero");
    check (load (file (replaced (header, "conv 1 4 9", "conv 1 4 2000000000"), numWeights)) == nullptr, "a huge layer");
    check (load (file (replaced (header, "conv 1 4 9 16 1 3 0", "conv 1 4 9 16 60000 3 0"), numWeights)) != nullptr
               && load (file (replaced (header, "save 3", "save 65536"), numWeights)) != nullptr,
           "long delays are fine");
    check (load (file ("FXLATENT 2\nrate 48000\nhop 1\nlatent 4096\nencoder 3\nconv 1 4096 1 1 1 0 0\nsave 65000\nadd\n"
                       "decoder 1\nconv 4096 1 1 1 1 0 0\n", 8192)) == nullptr, "more memory than any real model needs");
    check (load (file (replaced (header, "noise 8 4", "noise 7 4"), numWeights)) == nullptr, "a noise filter longer than its block");
    check (load (file (replaced (header, "conv 5 20 2 8 1 1 1", "conv 5 20 2 8 1 8 1"), numWeights)) == nullptr, "a phase past the stride");
    check (load (file (replaced (header, "FXLATENT 2", "FXLATENT 1"), numWeights)) == nullptr, "another version");

    auto nan = good;
    const float notANumber = std::numeric_limits<float>::quiet_NaN();
    std::memcpy (nan.data() + nan.size() - 4, &notANumber, 4);
    check (load (nan) == nullptr, "a weight that is not a number");

    // Whatever a damaged header says, it is refused or it plays safely
    // (run under the address sanitizer to make the most of this one).
    int accepted = 0;
    for (int i = 0; i < 20000; ++i)
    {
        auto damaged = good;
        damaged[rng() % header.size()] = (char) ("0123456789 -\nacels"[rng() % 18]);
        if (const auto m = load (damaged))
        {
            LatentCodec c;
            c.prepare (m);
            std::vector<float> in ((std::size_t) m->hop, 0.5f), out ((std::size_t) m->hop), latent ((std::size_t) m->latentSize);
            c.encode (in.data(), latent.data());
            c.decode (latent.data(), out.data());
            ++accepted;
        }
    }
    std::printf ("    damaged headers: %d of 20000 still valid, and played\n", accepted);
    check (true, "damaged headers do no harm");

    std::printf (failures == 0 ? "all passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
