/*
  ------------------------------------------------------------------------------
    CoreLstmTests.cpp

    fxme::neural::LstmModel, LstmPlayer and LstmTrainer:

      1. The player equals the LSTM's equations written plainly, for sizes that
         fill the vector registers and sizes that do not, on one layer and two.
      2. An attempt moves nothing; reset() is what a long silence leaves; a state
         is taken over exactly; none of it allocates.
      3. The gradient of the trainer's loops is that of numerical differences, on
         one, two and three layers, and a saturation with a memory is learnt
         to better than -20 dB in a few seconds, on one layer and on two.
      4. It stops when told, and refuses silence and sounds too short.
      5. A model that is not valid is refused, and plays silence.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/neural/LstmKernel.h>
#include <FxmeTools/neural/LstmTrainer.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <new>
#include <random>

static std::atomic<long> allocations { 0 };

void* operator new (std::size_t n)
{
    ++allocations;
    if (void* p = std::malloc (n > 0 ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept              { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

using namespace fxme::neural;

static int failures = 0;

static void check (bool ok, const char* what, double got = 0.0)
{
    std::printf ("%s  %s  (%.4g)\n", ok ? "ok  " : "FAIL", what, got);
    failures += ok ? 0 : 1;
}

static LstmModel randomModel (int hidden, int layers, unsigned seed)
{
    LstmModel m;
    m.hidden = hidden;
    m.layers = layers;
    std::mt19937 random (seed);
    std::normal_distribution<float> dice (0.0f, 0.4f);
    m.weights.resize (LstmModel::weightCount (hidden, layers));
    for (auto& w : m.weights)
        w = dice (random);
    return m;
}

/** The equations of Lstm.h, in double. The first states of the file are what it starts from. */
static std::vector<double> plainly (const LstmModel& m, const std::vector<float>& x, int warm)
{
    const auto H = (std::size_t) m.hidden, L = (std::size_t) m.layers;
    std::vector<std::vector<double>> h (L, std::vector<double> (H, 0.0)), c = h;
    std::vector<double> y;
    for (int n = -warm; n < (int) x.size(); ++n)
    {
        std::vector<double> in { n < 0 ? 0.0 : (double) x[(std::size_t) n] };
        std::size_t at = 0;
        for (std::size_t l = 0; l < L; ++l)
        {
            const std::size_t width = in.size() + H;
            std::vector<double> z (in);
            z.insert (z.end(), h[l].begin(), h[l].end());
            std::vector<double> g (4 * H);
            for (std::size_t o = 0; o < 4 * H; ++o)
            {
                g[o] = m.weights[at + 4 * H * width + o];
                for (std::size_t i = 0; i < width; ++i)
                    g[o] += m.weights[at + o * width + i] * z[i];
            }
            const auto s = [] (double v) { return 1.0 / (1.0 + std::exp (-v)); };
            for (std::size_t k = 0; k < H; ++k)
            {
                c[l][k] = s (g[H + k]) * c[l][k] + s (g[k]) * std::tanh (g[2 * H + k]);
                h[l][k] = s (g[3 * H + k]) * std::tanh (c[l][k]);
            }
            at += 4 * H * width + 4 * H + 2 * H;
            in = h[l];
        }
        double out = m.weights[at + H];
        for (std::size_t k = 0; k < H; ++k)
            out += m.weights[at + k] * in[k];
        if (n >= 0)
            y.push_back (out);
    }
    return y;
}

/** The largest error of the gradient, over its largest number. */
static double gradientError (int layers, void (*kernel) (LstmKernelJob&) noexcept)
{
    constexpr int H = 5, T = 12, B = LstmKernelJob::lanes, wide = H * B;
    const auto many = [] (int n) { return std::vector<float> ((std::size_t) n); };
    const int count = 4 * H * (H + 2) + (layers - 1) * 4 * H * (2 * H + 1) + H + 1;
    auto w = many (count), gradient = many (count), x = many (T * B), target = many (T * B), y = many (T * B), dy = many (T * B);
    auto h = many (layers * (T + 1) * wide), c = h, gates = many (layers * T * 4 * wide), scratch = many (7 * wide), below = many (2 * T * wide);
    std::mt19937 random (3);
    std::normal_distribution<float> dice (0.0f, 0.5f);
    for (auto* v : { &w, &x, &target })
        for (auto& f : *v)
            f = dice (random);
    LstmKernelJob job;
    job.hidden = H;
    job.steps = T;
    job.layers = layers;
    job.weights = w.data();
    job.x = x.data();
    job.target = target.data();
    job.h = h.data();
    job.c = c.data();
    job.gates = gates.data();
    job.y = y.data();
    job.dy = dy.data();
    job.scratch = scratch.data();
    job.below = below.data();
    job.weightSharp = 0.5f;
    const auto loss = [&]
    {
        job.gradient = nullptr;
        kernel (job);
        double sum = 0.0;
        for (int b = 0; b < B; ++b)
            for (int t = 0; t < T; ++t)
            {
                const auto error = [&] (int at) { return at < 0 ? 0.0 : (double) y[(std::size_t) (at * B + b)] - target[(std::size_t) (at * B + b)]; };
                sum += std::pow (error (t), 2.0) + 0.5 * std::pow (error (t) - job.emphasis * error (t - 1), 2.0);
            }
        return sum;
    };
    job.gradient = gradient.data();
    kernel (job);
    double worst = 0.0, most = 0.0;
    for (std::size_t i = 0; i < w.size(); ++i)
    {
        const float was = w[i], move = 3.0e-3f;
        w[i] = was + move;
        const double more = loss();
        w[i] = was - move;
        const double slope = (more - loss()) / (2.0 * move);
        w[i] = was;
        worst = std::max (worst, std::abs (slope - gradient[i]));
        most = std::max (most, std::abs (slope));
    }
    return worst / most;
}

static double decibels (double wrong, double power) { return 10.0 * std::log10 (std::max (wrong, 1.0e-30) / std::max (power, 1.0e-30)); }

int main()
{
    std::mt19937 random (7);
    std::uniform_real_distribution<float> dice (-1.0f, 1.0f);

    // 1, 2. The player.
    std::vector<float> x (2000);
    for (auto& v : x)
        v = dice (random);
    for (const auto& [hidden, layers] : { std::pair { 1, 1 }, { 5, 1 }, { 16, 1 }, { 20, 1 }, { 32, 1 }, { 8, 2 }, { 13, 3 } })
    {
        const auto m = std::make_shared<const LstmModel> (randomModel (hidden, layers, (unsigned) (hidden * 10 + layers)));
        LstmPlayer player (m), other (m);
        const auto right = plainly (*m, x, 4000);
        const long before = allocations;
        double worst = 0.0;
        bool still = true;
        for (std::size_t n = 0; n < x.size(); ++n)
        {
            const float first = player.attempt (x[n]);
            player.attempt (3.0f * x[n] + 1.0f);
            still = still && player.attempt (x[n]) == first;
            player.accept();
            worst = std::max (worst, std::abs (first - right[n]));
        }
        char text[80];
        std::snprintf (text, sizeof text, "player %dx%d: the equations", layers, hidden);
        check (worst < 2.0e-5, text, worst);
        check (still, "  an attempt moves nothing");
        check (other.copyFrom (player), "  a state is taken over");
        bool same = true;
        for (const float v : x)
            same = same && player.process (v) == other.process (v);
        check (same, "  exactly");
        player.reset();
        check (std::abs (player.process (0.0f) - player.getRest()) < 1.0e-5f, "  reset() is rest");
        check (allocations == before, "  no allocation", (double) (allocations - before));
        check (! player.copyFrom (LstmPlayer (std::make_shared<const LstmModel> (randomModel (4, 1, 3)))), "  not the state of another model");
    }

    // 5. What is not a model.
    {
        auto bad = randomModel (8, 1, 1);
        check (bad.isValid(), "a valid model");
        bad.weights.pop_back();
        check (! bad.isValid(), "a weight is missing");
        LstmPlayer silent (std::make_shared<const LstmModel> (bad));
        check (silent.process (0.5f) == 0.0f, "it plays silence");
        bad.weights.push_back (std::numeric_limits<float>::quiet_NaN());
        check (! bad.isValid(), "a weight is not a number");
        bad.hidden = 1 << 30;
        check (! bad.isValid(), "a size beyond reason");
        const auto text = randomModel (8, 1, 1).toNam ("\"name\": \"Test\"");
        check (text.find ("\"architecture\": \"LSTM\"") != std::string::npos && text.find ("\"name\": \"Test\"") != std::string::npos && text.find ("nan") == std::string::npos,
               "the text of a .nam file", (double) text.size());
    }

    // 3. The gradient, then the trainer.
    for (int layers = 1; layers <= 3; ++layers)
        for (const bool fast : { false, true })
            if (! fast || LstmTrainer::isFast())
            {
                char text[80];
                std::snprintf (text, sizeof text, "gradient, %d layers%s", layers, fast ? ", AVX2" : "");
                const double off = gradientError (layers, fast ? lstmAvx2::run : lstmGeneric::run);
                check (off < 2.0e-3, text, off);
            }

    // A low-pass, a bent curve, a DC block.
    {
        const auto play = [&] (std::size_t length, std::vector<float>& in, std::vector<float>& out)
        {
            float slow = 0.0f, low = 0.0f, dc = std::tanh (0.3f), level = 0.5f;
            for (std::size_t n = 0; n < length; ++n)
            {
                if (n % 6000 == 0)
                    level = 0.05f + 0.95f * std::abs (dice (random));
                slow += 0.2f * (dice (random) - slow);
                const float v = level * slow * 2.0f;
                low += 0.35f * (v - low);
                const float bent = std::tanh (5.0f * low + 0.3f);
                dc += 0.002f * (bent - dc);
                in.push_back (v);
                out.push_back (0.4f * (bent - dc));
            }
        };
        std::vector<float> in, out, testIn, testOut;
        play (48000 * 20, in, out);
        play (48000 * 3, testIn, testOut);
        LstmTrainer::Options options;
        options.hidden = 12;
        options.threads = 2;
        for (const int layers : { 1, 2 })
        {
            options.layers = layers;
            LstmTrainer trainer (in, out, testIn, testOut, 48000.0, options);
            int told = 0;
            check (trainer.run (12.0, nullptr, [&] (const LstmTrainer::Progress&) { ++told; }), layers == 1 ? "the trainer runs, one layer" : "the trainer runs, two layers");
            check (told >= 5, "  it says where it is", told);
            check (trainer.getError() < (LstmTrainer::isFast() ? -20.0 : -14.0), "  a saturation with a memory, dB", trainer.getError());
            const auto m = std::make_shared<const LstmModel> (trainer.getModel());
            check (m->isValid() && m->hidden == 12 && m->layers == layers, "  a valid model");
            LstmPlayer player (m);
            double wrong = 0.0, power = 0.0;
            for (std::size_t n = 0; n < testIn.size(); ++n)
            {
                const double e = player.process (testIn[n]) - testOut[n];
                if (n >= 4800)
                {
                    wrong += e * e;
                    power += (double) testOut[n] * testOut[n];
                }
            }
            check (std::abs (decibels (wrong, power) - trainer.getError()) < 1.0, "  the player's error is the one it said", decibels (wrong, power));
        }

        // 4.
        std::atomic<bool> stop { true };
        const auto began = std::chrono::steady_clock::now();
        LstmTrainer (in, out, testIn, testOut, 48000.0, options).run (100.0, &stop);
        check (std::chrono::duration<double> (std::chrono::steady_clock::now() - began).count() < 5.0, "it stops when told");
        check (! LstmTrainer (in, std::vector<float> (in.size(), 0.0f), testIn, testOut, 48000.0, options).run (1.0), "refuses silence");
        check (! LstmTrainer ({ 1.0f, 2.0f }, { 1.0f, 2.0f }, testIn, testOut, 48000.0, options).run (1.0), "refuses a sound too short");
    }

    std::printf (failures == 0 ? "all passed\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
