/*
  ------------------------------------------------------------------------------
    LstmKernel.inl

    The work of LstmTrainer: an LSTM of one or more layers over a stretch of `lanes` streams
    at once, forwards, and backwards for the gradient; and that of LstmPlayer, a layer for one sample. Plain loops over the
    lanes, for the compiler to vectorise. Compiled twice, for any CPU
    (LstmKernel.cpp) and for AVX2 (LstmKernelAvx2.cpp), each in the namespace
    LSTM_KERNEL: nothing here may call a function shared with other files (the
    linker could keep the AVX2 copy for everyone), hence no standard library.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

namespace fxme::neural::LSTM_KERNEL
{

static constexpr int B = LstmKernelJob::lanes;

static inline float squash (float x) noexcept               // fastTanh (Lstm.h)
{
    const float limit = 7.90531110763549805f;
    x = x < -limit ? -limit : x;
    x = x > limit ? limit : x;
    const float q = x * x;
    const float p = x * (4.89352455891786e-03f + q * (6.37261928875436e-04f + q * (1.48572235717979e-05f + q * (5.12229709037114e-08f
                  + q * (-8.60467152213735e-11f + q * (2.00018790482477e-13f + q * -2.76076847742355e-16f))))));
    return p / (4.89352518554385e-03f + q * (2.26843463243900e-03f + q * (1.18534705686654e-04f + q * 1.19825839466702e-06f)));
}

/** One layer over the stretch. */
struct Layer
{
    int H, n, T;                                // n inputs
    const float *W, *x;                         // 4 H rows [inputs..., h..., 1]; [step][n][lane]
    float *h, *c, *g;                           // [T + 1][H][lane], twice; [T][4 H][lane]
};

static inline void forwards (const Layer& L) noexcept
{
    const int H = L.H, n = L.n, row = n + H + 1;
    for (int t = 0; t < L.T; ++t)
    {
        const float *x = L.x + t * n * B, *h0 = L.h + t * H * B, *c0 = L.c + t * H * B;
        float *h1 = L.h + (t + 1) * H * B, *c1 = L.c + (t + 1) * H * B, *G = L.g + t * 4 * H * B;
        for (int o = 0; o < 4 * H; ++o)
        {
            const float* r = L.W + o * row;
            const float bias = r[n + H], scale = o / H == 2 ? 1.0f : 0.5f;
            float a[B];
            for (int b = 0; b < B; ++b)
                a[b] = bias;
            for (int j = 0; j < n; ++j)
                for (int b = 0; b < B; ++b)
                    a[b] += r[j] * x[j * B + b];
            for (int j = 0; j < H; ++j)
            {
                const float v = r[n + j];
                const float* h = h0 + j * B;
                for (int b = 0; b < B; ++b)
                    a[b] += v * h[b];
            }
            float* g = G + o * B;
            for (int b = 0; b < B; ++b)
                g[b] = squash (scale * a[b]);
            if (o / H != 2)
                for (int b = 0; b < B; ++b)
                    g[b] = 0.5f + 0.5f * g[b];
        }
        for (int k = 0; k < H; ++k)
        {
            const float *i = G + k * B, *f = G + (H + k) * B, *g = G + (2 * H + k) * B, *o = G + (3 * H + k) * B, *c = c0 + k * B;
            float *cn = c1 + k * B, *hn = h1 + k * B;
            for (int b = 0; b < B; ++b)
            {
                cn[b] = f[b] * c[b] + i[b] * g[b];
                hn[b] = o[b] * squash (cn[b]);
            }
        }
    }
}

/** `up`: the loss by each h it leaves, [T][H][lane]; `down`: by each input, null if nobody asks. */
static inline void backwards (const Layer& L, const float* up, float* down, float* grad, float* scratch) noexcept
{
    const int H = L.H, n = L.n, row = n + H + 1;
    float *dh = scratch, *dc = dh + H * B, *nh = dc + H * B, *da = nh + H * B;
    for (int k = 0; k < 2 * H * B; ++k)
        dh[k] = 0.0f;
    for (int t = L.T - 1; t >= 0; --t)
    {
        const float *x = L.x + t * n * B, *h0 = L.h + t * H * B, *c0 = L.c + t * H * B, *c1 = L.c + (t + 1) * H * B, *G = L.g + t * 4 * H * B, *u = up + t * H * B;
        for (int k = 0; k < H; ++k)
        {
            const float *i = G + k * B, *f = G + (H + k) * B, *g = G + (2 * H + k) * B, *o = G + (3 * H + k) * B, *c = c0 + k * B, *cn = c1 + k * B, *e = u + k * B;
            float *Dh = dh + k * B, *Dc = dc + k * B, *ai = da + k * B, *af = da + (H + k) * B, *ag = da + (2 * H + k) * B, *ao = da + (3 * H + k) * B;
            for (int b = 0; b < B; ++b)
            {
                const float D = Dh[b] + e[b], th = squash (cn[b]), C = Dc[b] + D * o[b] * (1.0f - th * th);
                ai[b] = C * g[b] * i[b] * (1.0f - i[b]);
                af[b] = C * c[b] * f[b] * (1.0f - f[b]);
                ag[b] = C * i[b] * (1.0f - g[b] * g[b]);
                ao[b] = D * th * o[b] * (1.0f - o[b]);
                Dc[b] = C * f[b];
            }
        }
        for (int k = 0; k < H * B; ++k)
            nh[k] = 0.0f;
        float* dx = down != nullptr ? down + t * n * B : nullptr;
        if (dx != nullptr)
            for (int k = 0; k < n * B; ++k)
                dx[k] = 0.0f;
        for (int o = 0; o < 4 * H; ++o)
        {
            const float *a = da + o * B, *r = L.W + o * row;
            float* q = grad + o * row;
            float s1 = 0.0f;
            for (int b = 0; b < B; ++b)
                s1 += a[b];
            q[n + H] += s1;
            for (int j = 0; j < n; ++j)
            {
                float s = 0.0f;
                for (int b = 0; b < B; ++b)
                    s += a[b] * x[j * B + b];
                q[j] += s;
                if (dx != nullptr)
                    for (int b = 0; b < B; ++b)
                        dx[j * B + b] += r[j] * a[b];
            }
            for (int j = 0; j < H; ++j)
            {
                const float v = r[n + j];
                const float* h = h0 + j * B;
                float* m = nh + j * B;
                float s = 0.0f;
                for (int b = 0; b < B; ++b)
                {
                    s += a[b] * h[b];
                    m[b] += v * a[b];
                }
                q[n + j] += s;
            }
        }
        float* swap = dh;
        dh = nh;
        nh = swap;
    }
}

void run (LstmKernelJob& job) noexcept
{
    const int H = job.hidden, T = job.steps, wide = H * B, first = 4 * H * (H + 2), other = 4 * H * (2 * H + 1);
    const auto layer = [&] (int l) noexcept
    {
        return Layer { H, l == 0 ? 1 : H, T, job.weights + (l == 0 ? 0 : first + (l - 1) * other), l == 0 ? job.x : job.h + ((l - 1) * (T + 1) + 1) * wide,
                       job.h + l * (T + 1) * wide, job.c + l * (T + 1) * wide, job.gates + l * T * 4 * wide };
    };
    const int head = first + (job.layers - 1) * other;
    const float *w = job.weights + head, *top = job.h + ((job.layers - 1) * (T + 1) + 1) * wide;
    float* ys = job.y;
    for (int l = 0; l < job.layers; ++l)
        forwards (layer (l));
    for (int t = 0; t < T; ++t)
    {
        float* y = ys + t * B;
        for (int b = 0; b < B; ++b)
            y[b] = w[H];
        for (int k = 0; k < H; ++k)
        {
            const float v = w[k];
            const float* h = top + t * wide + k * B;
            for (int b = 0; b < B; ++b)
                y[b] += v * h[b];
        }
    }
    if (job.gradient == nullptr)
        return;

    // The loss: the error, and the error of what a pre-emphasis leaves.
    const float p = job.emphasis, plain = 2.0f * job.weightPlain, sharp = 2.0f * job.weightSharp;
    float* dy = job.dy;
    for (int k = 0; k < T * B; ++k)
        dy[k] = 0.0f;
    float loss = 0.0f;
    for (int t = 0; t < T; ++t)
    {
        const float *y = ys + t * B, *z = job.target + t * B;
        float* d = dy + t * B;
        for (int b = 0; b < B; ++b)
        {
            const float e = y[b] - z[b];
            const float before = t > 0 ? ys[(t - 1) * B + b] - job.target[(t - 1) * B + b] : job.lastError[b];
            const float s = e - p * before;
            d[b] += plain * e + sharp * s;
            if (t > 0)
                dy[(t - 1) * B + b] -= sharp * p * s;
            loss += e * e;
        }
    }
    job.loss += loss;
    for (int b = 0; b < B; ++b)
        job.lastError[b] = ys[(T - 1) * B + b] - job.target[(T - 1) * B + b];

    // Backwards, from the last layer.
    float *up = job.below, *down = up + T * wide, *gw = job.gradient + head;
    for (int t = 0; t < T; ++t)
    {
        const float* e = dy + t * B;
        float all = 0.0f;
        for (int b = 0; b < B; ++b)
            all += e[b];
        gw[H] += all;
        for (int k = 0; k < H; ++k)
        {
            const float v = w[k];
            const float* h = top + t * wide + k * B;
            float *u = up + t * wide + k * B, sum = 0.0f;
            for (int b = 0; b < B; ++b)
            {
                sum += e[b] * h[b];
                u[b] = v * e[b];
            }
            gw[k] += sum;
        }
    }
    for (int l = job.layers - 1; l >= 0; --l)
    {
        backwards (layer (l), up, l > 0 ? down : nullptr, job.gradient + (l == 0 ? 0 : first + (l - 1) * other), job.scratch);
        float* swap = up;
        up = down;
        down = swap;
    }
}

// The four gates before their curves: the bias, then the matrix column by column, kept in registers from the first to the
// last. Written out for AVX2: a compiler left to itself may do it one number at a time, five times slower.
#if defined (__AVX2__)
template <int registers>
static inline void gatesOf (const LstmStepJob& job, int first) noexcept
{
    const int H = job.hidden, all = 4 * H;
    __m256 a[registers];
    for (int r = 0; r < registers; ++r)
        a[r] = _mm256_loadu_ps (job.bias + first + 8 * r);
    const float* w = job.columns + first;
    for (int part = 0; part < 2; ++part)
    {
        const float* v = part == 0 ? job.input : job.from;
        for (int i = 0, n = part == 0 ? job.inputs : H; i < n; ++i, w += all)
        {
            const __m256 x = _mm256_broadcast_ss (v + i);
            for (int r = 0; r < registers; ++r)
                a[r] = _mm256_fmadd_ps (x, _mm256_loadu_ps (w + 8 * r), a[r]);
        }
    }
    for (int r = 0; r < registers; ++r)
        _mm256_storeu_ps (job.gates + first + 8 * r, a[r]);
}
#endif

static inline void fourGatesOf (const LstmStepJob& job, int first) noexcept
{
    const int H = job.hidden, all = 4 * H;
    float a0 = job.bias[first], a1 = job.bias[first + 1], a2 = job.bias[first + 2], a3 = job.bias[first + 3];
    const float* w = job.columns + first;
    for (int part = 0; part < 2; ++part)
    {
        const float* v = part == 0 ? job.input : job.from;
        for (int i = 0, n = part == 0 ? job.inputs : H; i < n; ++i, w += all)
        {
            a0 += v[i] * w[0];
            a1 += v[i] * w[1];
            a2 += v[i] * w[2];
            a3 += v[i] * w[3];
        }
    }
    job.gates[first] = a0;
    job.gates[first + 1] = a1;
    job.gates[first + 2] = a2;
    job.gates[first + 3] = a3;
}

void step (const LstmStepJob& job) noexcept
{
    const int H = job.hidden;
    int first = 0;
   #if defined (__AVX2__)
    for (; first + 64 <= 4 * H; first += 64)
        gatesOf<8> (job, first);
    for (; first + 32 <= 4 * H; first += 32)
        gatesOf<4> (job, first);
    for (; first + 8 <= 4 * H; first += 8)
        gatesOf<1> (job, first);
   #endif
    for (; first < 4 * H; first += 4)
        fourGatesOf (job, first);

    float* g = job.gates;
    for (int k = 0; k < 2 * H; ++k)                         // i, f: from -1 to 1 as the others, made 0 to 1 below
        g[k] = squash (0.5f * g[k]);
    for (int k = 2 * H; k < 3 * H; ++k)
        g[k] = squash (g[k]);
    for (int k = 3 * H; k < 4 * H; ++k)
        g[k] = squash (0.5f * g[k]);
    const float *c0 = job.from + H, *i = g, *f = g + H, *n = g + 2 * H, *o = g + 3 * H;
    float *h1 = job.to, *c1 = job.to + H;
    for (int k = 0; k < H; ++k)
        c1[k] = 0.5f * (1.0f + f[k]) * c0[k] + 0.5f * (1.0f + i[k]) * n[k];
    for (int k = 0; k < H; ++k)
        h1[k] = 0.5f * (1.0f + o[k]) * squash (c1[k]);
}

} // namespace fxme::neural::LSTM_KERNEL
