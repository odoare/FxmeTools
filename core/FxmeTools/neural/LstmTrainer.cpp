/*
  ------------------------------------------------------------------------------
    LstmTrainer.cpp

    See LstmTrainer.h.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/neural/LstmTrainer.h>
#include <FxmeTools/neural/LstmKernel.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <mutex>
#include <random>
#include <thread>

#if defined (__x86_64__) || defined (_M_X64) || defined (__i386__) || defined (_M_IX86)
 #define FXME_LSTM_X86 1
 #include <xmmintrin.h>
 #if defined (_MSC_VER)
  #include <intrin.h>
 #endif
#endif

namespace fxme::neural
{

namespace
{
    constexpr int B = LstmKernelJob::lanes;
    constexpr int T = 256;                      // samples between two steps

    /** Denormals as zeros, on this thread, for as long as this lives. */
    struct NoDenormals
    {
       #if defined (FXME_LSTM_X86)
        NoDenormals() : before (_mm_getcsr()) { _mm_setcsr (before | 0x8040); }
        ~NoDenormals() { _mm_setcsr (before); }
        unsigned before;
       #endif
    };

    /** Threads that do the same job together, again and again. The caller is the first of them. */
    class Team
    {
    public:
        explicit Team (int count)
        {
            for (int i = 1; i < count; ++i)
                threads.emplace_back ([this, i] { work (i); });
        }
        ~Team()
        {
            {
                const std::lock_guard<std::mutex> lock (mutex);
                ending = true;
            }
            starts.notify_all();
            for (auto& t : threads)
                t.join();
        }
        int size() const noexcept { return (int) threads.size() + 1; }

        void run (const std::function<void (int)>& f)
        {
            {
                const std::lock_guard<std::mutex> lock (mutex);
                job = &f;
                left = (int) threads.size();
                ++round;
            }
            starts.notify_all();
            f (0);
            std::unique_lock<std::mutex> lock (mutex);
            ends.wait (lock, [this] { return left == 0; });
        }

    private:
        void work (int index)
        {
            const NoDenormals guard;
            long seen = 0;
            for (;;)
            {
                const std::function<void (int)>* f = nullptr;
                {
                    std::unique_lock<std::mutex> lock (mutex);
                    starts.wait (lock, [&] { return ending || round != seen; });
                    if (ending)
                        return;
                    seen = round;
                    f = job;
                }
                (*f) (index);
                const std::lock_guard<std::mutex> lock (mutex);
                if (--left == 0)
                    ends.notify_one();
            }
        }

        std::vector<std::thread> threads;
        std::mutex mutex;
        std::condition_variable starts, ends;
        const std::function<void (int)>* job = nullptr;
        long round = 0;
        int left = 0;
        bool ending = false;
    };
}

//==============================================================================
struct LstmTrainer::Impl
{
    std::vector<float> x, y, testX, testY;
    double rate = 48000.0, scale = 1.0;         // y is over it
    Options options;
    int H = 16, layers = 1;
    void (*kernel) (LstmKernelJob&) noexcept = lstmGeneric::run;

    std::vector<float> w, best;
    double error = 0.0, bestError = 1.0e9;      // dB
    bool usable = false;

    /** What one thread works in: `lanes` streams. */
    struct Stretch
    {
        std::vector<float> in, target, h, c, gates, out, dy, scratch, below, gradient;
        int H = 0, layers = 1;
        LstmKernelJob job;
        std::vector<std::size_t> at;            // where each stream is
        double loss = 0.0;                      // of the test

        /** No parameters: it will not be asked for the gradient. */
        void prepare (int hidden, int howMany, int parameters)
        {
            H = hidden;
            layers = howMany;
            const std::size_t deep = (std::size_t) layers;
            const std::size_t block = (std::size_t) (T * B), wide = (std::size_t) (H * B);
            for (auto* v : { &in, &target, &out, &dy })
                v->assign (block, 0.0f);
            h.assign (deep * (std::size_t) (T + 1) * wide, 0.0f);
            c.assign (h.size(), 0.0f);
            gates.assign (deep * (std::size_t) T * 4 * wide, 0.0f);
            scratch.assign (7 * wide, 0.0f);
            gradient.assign ((std::size_t) parameters, 0.0f);
            below.assign (parameters > 0 ? 2 * (std::size_t) T * wide : 0, 0.0f);
            job.hidden = H;
            job.layers = layers;
            job.steps = T;
            job.x = in.data();
            job.target = target.data();
            job.h = h.data();
            job.c = c.data();
            job.gates = gates.data();
            job.y = out.data();
            job.dy = dy.data();
            job.scratch = scratch.data();
            job.below = below.data();
        }
        /** Each stream goes on from where the last stretch left it. */
        void carry()
        {
            const std::ptrdiff_t size = H * B;
            for (int l = 0; l < layers; ++l)
                for (auto* v : { &h, &c })
                {
                    const auto from = v->begin() + (std::ptrdiff_t) l * (T + 1) * size;
                    std::copy (from + T * size, from + (T + 1) * size, from);
                }
        }
        void clear (int lane)
        {
            for (int l = 0; l < layers; ++l)
                for (int k = 0; k < H; ++k)
                {
                    const auto i = (std::size_t) ((l * (T + 1) * H + k) * B + lane);
                    h[i] = c[i] = 0.0f;
                }
            job.lastError[lane] = 0.0f;
        }
    };

    /** A row of a layer's weights: its inputs, its h, 1. */
    int rowOf (int layer) const noexcept { return (layer == 0 ? 1 : H) + H + 1; }
    int parameters() const noexcept
    {
        int n = H + 1;
        for (int l = 0; l < layers; ++l)
            n += 4 * H * rowOf (l);
        return n;
    }

    /** The error on the test sound, in dB. Each lane of each thread has a part of it,
        and listens to what comes just before. */
    double test (Team& team, std::vector<Stretch>& stretches)
    {
        const long total = (long) testX.size(), parts = (long) stretches.size() * B, part = total / parts;
        const long warm = std::min<long> (total / 4, (long) (0.25 * rate));
        double power = 0.0;
        for (long k = 0; k < part * parts; ++k)
            power += (double) testY[(std::size_t) k] * testY[(std::size_t) k];
        team.run ([&] (int index)
        {
            auto& s = stretches[(std::size_t) index];
            s.loss = 0.0;
            s.job.weights = w.data();
            s.job.gradient = nullptr;
            for (int b = 0; b < B; ++b)
                s.clear (b);
            for (long k = -warm; k < part; k += T)
            {
                for (int t = 0; t < T; ++t)
                    for (int b = 0; b < B; ++b)
                    {
                        const long i = ((long) index * B + b) * part + k + t;
                        s.in[(std::size_t) (t * B + b)] = i >= 0 && i < total ? testX[(std::size_t) i] : 0.0f;
                    }
                kernel (s.job);
                for (int t = 0; t < T; ++t)
                    if (k + t >= 0 && k + t < part)
                        for (int b = 0; b < B; ++b)
                        {
                            const double d = s.out[(std::size_t) (t * B + b)] - testY[(std::size_t) (((long) index * B + b) * part + k + t)];
                            s.loss += d * d;
                        }
                s.carry();
            }
        });
        double sum = 0.0;
        for (const auto& s : stretches)
            sum += s.loss;
        return std::isfinite (sum) ? 10.0 * std::log10 (std::max (sum, 1.0e-30) / std::max (power, 1.0e-30)) : 1.0e9;
    }
};

//==============================================================================
LstmTrainer::LstmTrainer (std::vector<float> in, std::vector<float> out, std::vector<float> testIn, std::vector<float> testOut,
                          double sampleRate, const Options& o)
    : impl (std::make_unique<Impl>())
{
    auto& m = *impl;
    m.x = std::move (in);
    m.y = std::move (out);
    m.testX = std::move (testIn);
    m.testY = std::move (testOut);
    m.rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    m.options = o;
    m.H = std::min (std::max (o.hidden, 1), LstmModel::maxHidden);
    m.layers = std::min (std::max (o.layers, 1), LstmModel::maxLayers);
    if (isFast())
        m.kernel = lstmAvx2::run;

    const auto fine = [] (const std::vector<float>& v) { return std::all_of (v.begin(), v.end(), [] (float s) { return std::isfinite (s); }); };
    float most = 0.0f;
    for (const float v : m.y)
        most = std::max (most, std::abs (v));
    m.usable = m.x.size() == m.y.size() && m.testX.size() == m.testY.size() && (double) m.x.size() >= 2.0 * m.rate && (double) m.testX.size() >= 2.0 * m.rate
            && fine (m.x) && fine (m.y) && fine (m.testX) && fine (m.testY) && most > 1.0e-30f;
    if (! m.usable)
        return;
    m.scale = most;
    for (auto* v : { &m.y, &m.testY })
        for (auto& s : *v)
            s = (float) (s / m.scale);

    std::mt19937 random (o.seed);
    std::normal_distribution<float> normal (0.0f, 0.7f / std::sqrt ((float) m.H));
    m.w.resize ((std::size_t) m.parameters());
    for (auto& v : m.w)
        v = normal (random);
    for (int l = 0, at = 0; l < m.layers; at += 4 * m.H * m.rowOf (l), ++l)
        for (int k = 0; k < m.H; ++k)
            m.w[(std::size_t) (at + (m.H + k + 1) * m.rowOf (l) - 1)] = 1.5f;           // it remembers, to begin with
    m.best = m.w;
}

LstmTrainer::~LstmTrainer() = default;

bool LstmTrainer::isFast() noexcept
{
    return lstmHasAvx2();
}

double LstmTrainer::getError() const noexcept { return impl->bestError; }

LstmModel LstmTrainer::getModel() const
{
    const auto& m = *impl;
    LstmModel model;
    model.hidden = m.H;
    model.sampleRate = m.rate;
    if (! m.usable)
        return model;
    model.layers = m.layers;
    const float* w = m.best.data();
    for (int l = 0; l < m.layers; ++l)
    {
        const int row = m.rowOf (l);
        for (int o = 0; o < 4 * m.H; ++o)
            model.weights.insert (model.weights.end(), w + o * row, w + (o + 1) * row - 1);
        for (int o = 0; o < 4 * m.H; ++o)
            model.weights.push_back (w[(o + 1) * row - 1]);
        model.weights.insert (model.weights.end(), (std::size_t) (2 * m.H), 0.0f);
        w += 4 * m.H * row;
    }
    for (int k = 0; k <= m.H; ++k)
        model.weights.push_back ((float) (w[k] * m.scale));
    return model;
}

bool LstmTrainer::run (double seconds, const std::atomic<bool>* stop, const std::function<void (const Progress&)>& tell)
{
    auto& m = *impl;
    if (! m.usable)
        return false;
    using Clock = std::chrono::steady_clock;
    const auto began = Clock::now();
    const auto elapsed = [&] { return std::chrono::duration<double> (Clock::now() - began).count(); };
    const NoDenormals guard;

    const int most = std::max (1, (int) std::thread::hardware_concurrency());
    Team team (std::min (std::max (m.options.threads > 0 ? m.options.threads : std::min (most - 1, 4), 1), 32));
    const int parameters = m.parameters();
    std::vector<Impl::Stretch> learners ((std::size_t) team.size()), testers ((std::size_t) team.size());
    std::mt19937 random (m.options.seed + 1);
    const std::size_t last = m.x.size() - (std::size_t) T - 1;
    for (auto& s : learners)
    {
        s.prepare (m.H, m.layers, parameters);
        s.at.resize ((std::size_t) B);
        for (auto& p : s.at)
            p = random() % last;
    }
    for (auto& s : testers)
        s.prepare (m.H, m.layers, 0);

    // The error counts against the power of the sound, plain and pre-emphasised.
    const float emphasis = LstmKernelJob().emphasis;
    double power = 0.0, sharp = 0.0;
    for (std::size_t i = 1; i < m.y.size(); ++i)
    {
        const double d = m.y[i] - emphasis * m.y[i - 1];
        power += (double) m.y[i] * m.y[i];
        sharp += d * d;
    }
    const double each = 1.0 / ((double) team.size() * B * T), size = (double) m.y.size();
    for (auto& s : learners)
    {
        s.job.weightPlain = (float) (each * size / std::max (power, 1.0e-30));
        s.job.weightSharp = (float) (0.5 * each * size / std::max (sharp, 1.0e-30));
    }

    std::vector<float> g ((std::size_t) parameters), m1 (g.size(), 0.0f), m2 (g.size(), 0.0f);
    m.bestError = m.test (team, testers);
    const int patience = std::max (5, (int) (0.1 * seconds));          // tests: jitter goes back under before that
    int astray = 0, returns = 0;
    float gentle = 1.0f;                        // of the step
    long steps = 0;
    double nextTest = 1.0;
    double b1 = 1.0, b2 = 1.0;
    for (;;)
    {
        const double now = elapsed();
        const bool over = now >= seconds || (stop != nullptr && stop->load());
        if (now >= nextTest || over)
        {
            m.error = m.test (team, testers);
            if (m.error < m.bestError)
            {
                m.bestError = m.error;
                m.best = m.w;
            }
            // Gone astray, or to infinity: from the best again, more gently.
            astray = m.error > m.bestError + 1.0 ? astray + 1 : 0;
            if (astray >= patience || ! (m.error < 1.0e8))
            {
                m.w = m.best;
                std::fill (m1.begin(), m1.end(), 0.0f);
                for (auto& s : learners)
                    for (int b = 0; b < B; ++b)
                        s.clear (b);
                astray = 0;
                ++returns;
                gentle = std::max (0.5f * gentle, 0.05f);
            }
            if (tell)
                tell ({ now, m.error, m.bestError, steps, returns });
            nextTest = elapsed() + 1.0;
            if (over)
                break;
        }

        team.run ([&] (int index)
        {
            auto& s = learners[(std::size_t) index];
            for (int b = 0; b < B; ++b)
            {
                const float *in = m.x.data() + s.at[(std::size_t) b], *out = m.y.data() + s.at[(std::size_t) b];
                for (int t = 0; t < T; ++t)
                {
                    s.in[(std::size_t) (t * B + b)] = in[t];
                    s.target[(std::size_t) (t * B + b)] = out[t];
                }
            }
            std::fill (s.gradient.begin(), s.gradient.end(), 0.0f);
            s.job.weights = m.w.data();
            s.job.gradient = s.gradient.data();
            m.kernel (s.job);
            s.carry();
        });

        std::fill (g.begin(), g.end(), 0.0f);
        for (const auto& s : learners)
            for (std::size_t i = 0; i < g.size(); ++i)
                g[i] += s.gradient[i];
        double norm = 0.0;
        for (const float v : g)
            norm += (double) v * v;
        norm = std::sqrt (norm);
        if (std::isfinite (norm))
        {
            ++steps;
            const float clip = norm > 1.0 ? (float) (1.0 / norm) : 1.0f;
            const double through = std::min (elapsed() / std::max (seconds, 1.0e-3), 1.0);
            const float step = gentle * m.options.rate * (float) (0.5 * (1.0 + std::cos (3.14159265358979 * through))) + 3.0e-5f;
            b1 *= 0.9;
            b2 *= 0.999;
            const float c1 = (float) (1.0 / (1.0 - b1)), c2 = (float) (1.0 / (1.0 - b2));
            for (std::size_t i = 0; i < g.size(); ++i)
            {
                const float v = g[i] * clip;
                m1[i] = 0.9f * m1[i] + 0.1f * v;
                m2[i] = 0.999f * m2[i] + 0.001f * v * v;
                m.w[i] -= step * m1[i] * c1 / (std::sqrt (m2[i] * c2) + 1.0e-8f);
            }
        }

        // On, or elsewhere: at the end of the sound, and now and then.
        for (auto& s : learners)
            for (int b = 0; b < B; ++b)
            {
                auto& p = s.at[(std::size_t) b];
                p += (std::size_t) T;
                if (p >= last || random() % 200 == 0 || ! std::isfinite (norm))
                {
                    p = random() % last;
                    s.clear (b);
                }
            }
    }
    return true;
}

} // namespace fxme::neural
