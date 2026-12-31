/*
  ------------------------------------------------------------------------------
    dsp/OnsetDetector.h

    Finds the attacks of a recording (a loop, a beat, a phrase), to place
    markers on it. Offline: it allocates, and belongs on a message or a
    background thread.

    Two steps, so that a sensitivity control can be turned without analysing
    the file again:

        fxme::OnsetDetector detector;
        detector.analyse (channels, numChannels, numSamples, sampleRate);
        auto markers = detector.pick (0.5f);       // sample positions, sorted

    analyse() computes a spectral flux every 5 ms: how much each frequency bin
    rose, on a log scale, against its neighbourhood 10 ms before (the
    neighbourhood keeps a vibrato from counting as attacks). A change of note
    at a constant level is therefore seen, which an energy envelope misses.

    pick() keeps the flux peaks that stand above their surroundings, then
    places each one on the signal itself: where the energy starts to rise, to
    1 ms and rather before than after, so that playing from a marker keeps the
    whole attack. A note change without a rise stays where the flux saw it
    (within about 15 ms). A sound that is cut is not an attack.

    Author: Olivier Doaré, github.com/odoare
    Licenced under the GNU LGPL Version 3.0
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <vector>

namespace fxme
{

class OnsetDetector
{
public:
    /** Analyses a whole recording; replaces any previous analysis. */
    void analyse (const float* const* channels, int numChannels, int numSamples, double sampleRate);

    /** The attacks, as sample positions in increasing order.

        `sensitivity` from 0 (only the strongest) to 1 (nearly every change),
        `minGapSeconds` the shortest time between two, `maxOnsets` the most
        returned (the strongest are kept). */
    std::vector<int> pick (float sensitivity = 0.5f, double minGapSeconds = 0.05, int maxOnsets = 256) const;

    /** Forgets the analysis. */
    void clear();

    bool isEmpty() const noexcept { return flux.empty(); }

private:
    int place (int frame) const;

    std::vector<float> flux;       // one value per hop
    std::vector<float> energy;     // mean square of each fine frame (1 ms)
    int hop = 240, fine = 48, length = 0;
    double rate = 48000.0;
    float fluxPeak = 0.0f;
};

} // namespace fxme
