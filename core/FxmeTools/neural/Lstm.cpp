/*
  ------------------------------------------------------------------------------
    Lstm.cpp

    See Lstm.h.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/neural/Lstm.h>
#include <FxmeTools/neural/LstmKernel.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

#if defined (__x86_64__) || defined (_M_X64) || defined (__i386__) || defined (_M_IX86)
 #define FXME_LSTM_X86 1
 #include <xmmintrin.h>
 #if defined (_MSC_VER)
  #include <intrin.h>
 #endif
#endif

namespace fxme::neural
{

static bool cpuHasAvx2() noexcept
{
   #if ! defined (FXME_LSTM_X86)
    return false;
   #elif defined (_MSC_VER)
    int r[4] {};
    __cpuid (r, 0);
    if (r[0] < 7)
        return false;
    __cpuid (r, 1);
    if ((r[2] & (1 << 12)) == 0 || (r[2] & (1 << 27)) == 0 || (_xgetbv (0) & 6) != 6)      // FMA, and the system saves the registers
        return false;
    __cpuidex (r, 7, 0);
    return (r[1] & (1 << 5)) != 0;
   #else
    return __builtin_cpu_supports ("avx2") && __builtin_cpu_supports ("fma");
   #endif
}

bool lstmHasAvx2() noexcept
{
    static const bool fast = lstmAvx2::isBuilt() && cpuHasAvx2();
    return fast;
}

std::size_t LstmModel::weightCount (int hidden, int layers) noexcept
{
    const std::size_t h = (std::size_t) hidden;
    std::size_t count = h + 1;
    for (int l = 0; l < layers; ++l)
        count += 4 * h * ((l == 0 ? 1 : h) + h) + 4 * h + 2 * h;
    return count;
}

bool LstmModel::isValid() const noexcept
{
    return hidden >= 1 && hidden <= maxHidden && layers >= 1 && layers <= maxLayers && sampleRate > 0.0 && std::isfinite (sampleRate)
        && weights.size() == weightCount (hidden, layers)
        && std::all_of (weights.begin(), weights.end(), [] (float w) { return std::isfinite (w); });
}

std::string LstmModel::toNam (const std::string& metadata) const
{
    std::ostringstream s;
    s.imbue (std::locale::classic());
    s.precision (9);
    s << "{\"version\": \"0.5.4\", \"metadata\": {" << metadata << "}, \"architecture\": \"LSTM\", \"config\": {\"input_size\": 1, \"hidden_size\": "
      << hidden << ", \"num_layers\": " << layers << "}, \"weights\": [";
    for (std::size_t i = 0; i < weights.size(); ++i)
        s << (i > 0 ? ", " : "") << weights[i];
    s << "], \"sample_rate\": " << sampleRate << "}";
    return s.str();
}

//==============================================================================
LstmPlayer::LstmPlayer (std::shared_ptr<const LstmModel> m) : model (std::move (m)), step (lstmHasAvx2() ? lstmAvx2::step : lstmGeneric::step)
{
    if (model == nullptr || ! model->isValid())
    {
        model = nullptr;
        return;
    }
    H = model->hidden;
    layers = model->layers;
    const std::size_t h = (std::size_t) H, gate = 4 * h;
    const float* w = model->weights.data();
    state.resize (2 * h * (std::size_t) layers);
    next.resize (state.size());
    gates.resize (gate);
    for (int l = 0; l < layers; ++l)
    {
        const std::size_t inputs = (l == 0 ? 1 : h) + h, at = columns.size();
        columns.resize (at + inputs * gate);
        for (std::size_t row = 0; row < gate; ++row)
            for (std::size_t i = 0; i < inputs; ++i)
                columns[at + i * gate + row] = *w++;
        bias.insert (bias.end(), w, w + gate);
        w += gate;
        std::copy (w, w + 2 * h, state.begin() + (std::ptrdiff_t) ((std::size_t) l * 2 * h));
        w += 2 * h;
    }
    head.assign (w, w + h + 1);

    // A long silence: until nothing moves, two seconds at most.
    const int longest = (int) std::min (2.0 * model->sampleRate, 400000.0);
    int still = 0;
    float last = 0.0f;
    for (int i = 0; i < longest && still < 2000; ++i)
    {
        restOutput = process (0.0f);
        still = std::abs (restOutput - last) <= 1.0e-7f ? still + 1 : 0;
        last = restOutput;
    }
    rest = state;
}

float LstmPlayer::attempt (float x) noexcept
{
    if (model == nullptr)
        return 0.0f;
    const std::size_t h = (std::size_t) H, gate = 4 * h;
    LstmStepJob job;
    job.hidden = H;
    job.inputs = 1;
    job.columns = columns.data();
    job.bias = bias.data();
    job.input = &x;
    job.from = state.data();
    job.to = next.data();
    job.gates = gates.data();
    for (int l = 0; l < layers; ++l)
    {
        step (job);
        job.columns += ((std::size_t) job.inputs + h) * gate;
        job.bias += gate;
        job.input = job.to;
        job.inputs = H;
        job.from += 2 * h;
        job.to += 2 * h;
    }
    const float* input = job.input;
    float y = head[(std::size_t) H];
    for (int k = 0; k < H; ++k)
        y += head[(std::size_t) k] * input[k];
    return y;
}

void LstmPlayer::reset() noexcept
{
    std::copy (rest.begin(), rest.end(), state.begin());
}

bool LstmPlayer::copyFrom (const LstmPlayer& o) noexcept
{
    if (o.model != model || o.state.size() != state.size())
        return false;
    std::copy (o.state.begin(), o.state.end(), state.begin());
    return true;
}

} // namespace fxme::neural
