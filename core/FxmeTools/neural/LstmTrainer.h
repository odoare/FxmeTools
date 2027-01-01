/*
  ------------------------------------------------------------------------------
    LstmTrainer.h

    Teaches an LSTM of one or more layers (Lstm.h) to do what something else does, from the
    sound that went in it and the sound that came out. JUCE-free, standard
    library only, on the CPU: a minute or two for an overdrive.

      LstmTrainer t (in, out, testIn, testOut, rate, options);
      t.run (90.0, &stop, [] (const LstmTrainer::Progress& p) { ... });
      LstmModel m = t.getModel();

    How: truncated back-propagation through time. Sixteen streams for each thread, each at a
    place of its own in the sound, go forward 256 samples at a time, each from
    the state it was left in (so the network does remember for longer than
    256 samples, though what it is taught is no longer). Adam, a step that falls
    along a cosine over the time given. What is minimised: the squared error, over the
    power of the sound, plus half of the same after a pre-emphasis (1 - 0.85 / z), or
    the treble would count for nothing.

    The test sound is not learnt from: once a second, the model of the moment
    is played on it, and the best is kept. A training can go astray, all the more when the
    sound is hard: the error jumps up and stays there. When it has been 1 dB
    above the best for a tenth of the time given, the training starts again from the best, with half the step.

    The sound is scaled inside, the model's weights take the scale in: it takes
    `in` and gives `out` as they are. An `in` that is about 1 at its loudest is best.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <FxmeTools/neural/Lstm.h>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace fxme::neural
{

class LstmTrainer
{
public:
    struct Options
    {
        int hidden = 16, layers = 1;            // two layers of 16 learn better than one of 32; their steps take four times as long as those of one of 16
        int threads = 0;                        // 0: four, or all the CPU has but one (more streams at once gain nothing)
        unsigned seed = 1;
        float rate = 1.2e-2f;                   // Adam's step, at first
    };

    struct Progress
    {
        double seconds = 0.0;                   // since run() began
        double error = 0.0;                     // dB, on the test sound: of the error's power over the sound's
        double best = 0.0;                      // the lowest so far, that of getModel()
        long steps = 0;
        int returns = 0;                        // to the best, after it went astray
    };

    /** in and out are as long, and at least two seconds; so are testIn and testOut. */
    LstmTrainer (std::vector<float> in, std::vector<float> out, std::vector<float> testIn, std::vector<float> testOut,
                 double sampleRate, const Options&);
    ~LstmTrainer();

    /** Learns for this long, or until `stop`. `tell` is called about once a second,
        by the thread that called this. False when there was nothing to learn from (silence, sizes). */
    bool run (double seconds, const std::atomic<bool>* stop = nullptr, const std::function<void (const Progress&)>& tell = {});

    /** The best model so far. */
    LstmModel getModel() const;
    double getError() const noexcept;           // dB

    /** Whether the loops for AVX2 are the ones that run. */
    static bool isFast() noexcept;

    LstmTrainer (const LstmTrainer&) = delete;
    LstmTrainer& operator= (const LstmTrainer&) = delete;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace fxme::neural
