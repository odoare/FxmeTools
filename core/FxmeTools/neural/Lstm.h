/*
  ------------------------------------------------------------------------------
    Lstm.h

    A small LSTM network, one sample in, one sample out: the kind of neural
    model a CPU plays for almost nothing, and trains in a minute (LstmTrainer.h).

      LstmModel    the weights, in the order of a NAM file (.nam, architecture
                   "LSTM"), and the rate it was trained at.
      LstmPlayer   plays it. The answer to an input can be asked before that
                   input is final: attempt() any number of times, then accept()
                   the last. So the model can sit inside a solver that looks
                   for its input, without a delay.

    One layer, for a hidden size H, with [x, h] the input and the last outputs:

        i, f, o = sigmoid (W [x, h] + b)      g = tanh (W [x, h] + b)
        c' = f c + i g        h' = o tanh (c')        y = w . h' + b

    The next layers take h' for x. In the file: for each layer, W (4 H rows,
    those of i, f, g, o in turn), b (4 H), the first h and c; then w and b.

    tanh is a rational approximation, right to a few units of the last digit,
    the same here and in the trainer. (NAM's own players use a rougher one: the same
    file differs there by about -42 dB.)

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

struct LstmStepJob;

struct LstmModel
{
    int hidden = 16, layers = 1;
    double sampleRate = 48000.0;
    std::vector<float> weights;                 // in the order of a NAM file

    static constexpr int maxHidden = 256, maxLayers = 8;

    static std::size_t weightCount (int hidden, int layers) noexcept;

    /** The sizes are sane, the weights as many as they say and all finite. */
    bool isValid() const noexcept;

    /** The text of a .nam file. `metadata`: JSON members to put in its
        "metadata" object, as they are ("\"name\": \"Fuzz\""); may be empty. */
    std::string toNam (const std::string& metadata = {}) const;
};

/** tanh (x), right to 3e-7: a ratio of polynomials. */
inline float fastTanh (float x) noexcept
{
    constexpr float limit = 7.90531110763549805f;
    x = x < -limit ? -limit : (x > limit ? limit : x);
    const float q = x * x;
    const float p = x * (4.89352455891786e-03f + q * (6.37261928875436e-04f + q * (1.48572235717979e-05f + q * (5.12229709037114e-08f
                  + q * (-8.60467152213735e-11f + q * (2.00018790482477e-13f + q * -2.76076847742355e-16f))))));
    return p / (4.89352518554385e-03f + q * (2.26843463243900e-03f + q * (1.18534705686654e-04f + q * 1.19825839466702e-06f)));
}

class LstmPlayer
{
public:
    /** Allocates; nothing else does. An invalid model plays silence. It
        starts from the state that a long silence leaves. */
    explicit LstmPlayer (std::shared_ptr<const LstmModel>);

    const LstmModel* getModel() const noexcept { return model.get(); }

    /** The output for the input x, now. The state does not move. */
    float attempt (float x) noexcept;

    /** The last attempt was the one: on to the next sample. */
    void accept() noexcept { state.swap (next); }

    float process (float x) noexcept
    {
        const float y = attempt (x);
        accept();
        return y;
    }

    /** Back to the state after a long silence, and what the output is there. */
    void reset() noexcept;
    float getRest() const noexcept { return restOutput; }

    /** The state of another player of the same model. False: another model. */
    bool copyFrom (const LstmPlayer&) noexcept;

private:
    std::shared_ptr<const LstmModel> model;
    void (*step) (const LstmStepJob&) noexcept;             // for AVX2 where there is
    int H = 0, layers = 0;
    std::vector<float> columns, bias;           // the matrices by columns, [input][gate], layer after layer
    std::vector<float> head;                    // H weights, a bias
    std::vector<float> state, next, rest;       // h and c of each layer
    std::vector<float> gates;
    float restOutput = 0.0f;
};

} // namespace fxme::neural
