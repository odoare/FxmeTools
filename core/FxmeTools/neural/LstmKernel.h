/*
  ------------------------------------------------------------------------------
    LstmKernel.h

    What LstmTrainer and LstmPlayer ask of their inner loops (LstmKernel.inl). Not for others.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

namespace fxme::neural
{

struct LstmKernelJob
{
    static constexpr int lanes = 16;            // streams at once: two AVX registers, four of SSE or NEON

    int hidden = 0, steps = 0, layers = 1;
    const float* weights = nullptr;             // for each layer, 4 H rows [its inputs..., h..., 1] of i, f, g, o in turn; then w, b
    const float *x = nullptr, *target = nullptr;            // [step][lane]
    float *h = nullptr, *c = nullptr;           // [layer][steps + 1][H][lane]: the first is given
    float *gates = nullptr, *y = nullptr;       // [layer][steps][4 H][lane], [steps][lane]

    // For the gradient, added to what is there; null: forwards only.
    float* gradient = nullptr;
    float *dy = nullptr, *scratch = nullptr;    // [steps][lane], 7 H lanes
    float *below = nullptr;                     // [2][steps][H][lane], for more than one layer
    float lastError[lanes] = {};                // before the first step
    float emphasis = 0.85f, weightPlain = 1.0f, weightSharp = 0.0f;
    float loss = 0.0f;                          // the sum of the squared errors, added
};

/** One layer, one sample, one stream: for playing. */
struct LstmStepJob
{
    int hidden = 0, inputs = 0;
    const float *columns = nullptr, *bias = nullptr;        // [inputs, then H][4 H] and [4 H], of i, f, g, o in turn
    const float *input = nullptr, *from = nullptr;          // [inputs]; h and c, one after the other
    float *to = nullptr, *gates = nullptr;                  // the same; [4 H]
};

namespace lstmGeneric { void run (LstmKernelJob&) noexcept; void step (const LstmStepJob&) noexcept; }
namespace lstmAvx2    { void run (LstmKernelJob&) noexcept; void step (const LstmStepJob&) noexcept; bool isBuilt() noexcept; }

/** Whether the loops for AVX2 were built, and this CPU can run them. */
bool lstmHasAvx2() noexcept;

} // namespace fxme::neural
