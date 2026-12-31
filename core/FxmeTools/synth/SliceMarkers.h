/*
  ------------------------------------------------------------------------------
    synth/SliceMarkers.h

    The markers of a recording: where its slices start. Some were found
    (OnsetDetector), some were placed or moved by hand, and a new detection
    replaces only the former.

    Every marker has an id that never changes while it exists, so that what
    refers to a marker (a random draw, a saved choice) does not follow its
    rank. A found marker's id is the position it was found at: turning the
    sensitivity down and up again brings the same markers back. One moved by
    hand keeps its id, and so stands for that attack: a new detection does not
    put a second marker at the old place.

    draw() picks a marker at random from a key, with the same stability:
    adding a marker changes only the draws that now fall on it, removing one
    only those that fell on it.

    Plain data, no locks: edit a copy on the message thread and hand it over.

    Author: Olivier Doaré, github.com/odoare
    Licenced under the GNU LGPL Version 3.0
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <FxmeTools/dsp/DeterministicRandom.h>
#include <FxmeTools/util/Math.h>
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace fxme
{

class SliceMarkers
{
public:
    struct Marker
    {
        int id = 0;
        int sample = 0;
        bool automatic = false;   ///< found, and not touched since

        bool operator== (const Marker& o) const noexcept
        {
            return id == o.id && sample == o.sample && automatic == o.automatic;
        }
        bool operator!= (const Marker& o) const noexcept { return ! (*this == o); }
    };

    static constexpr int maxMarkers = 256;
    static constexpr int firstManualId = 1 << 30;   ///< above any position

    SliceMarkers() = default;

    /** For a recording of `numSamples`; two markers are never closer than
        `minDistance` samples. Drops the markers. */
    explicit SliceMarkers (int numSamples, int minDistance = 64)
        : length (jmax (0, numSamples)), distance (jmax (1, minDistance)) {}

    //==========================================================================
    int size() const noexcept                         { return (int) markers.size(); }
    bool isEmpty() const noexcept                     { return markers.empty(); }
    int getLength() const noexcept                    { return length; }

    /** In increasing order of position. */
    const std::vector<Marker>& all() const noexcept   { return markers; }
    const Marker& operator[] (int index) const noexcept { return markers[(std::size_t) index]; }

    /** The rank of marker `id`, -1 if there is none. */
    int indexOf (int id) const noexcept
    {
        for (int i = 0; i < size(); ++i)
            if ((*this)[i].id == id)
                return i;
        return -1;
    }

    /** Where the slice of marker `index` ends: the next marker, or the end. */
    int endOf (int index) const noexcept
    {
        return index + 1 < size() ? (*this)[index + 1].sample : length;
    }

    /** The rank of the marker drawn by `key` (detrand::mix() of a seed and
        the event's coordinates), each as likely; -1 without markers. */
    int draw (std::uint64_t key) const noexcept
    {
        int best = -1;
        std::uint64_t highest = 0;
        for (int i = 0; i < size(); ++i)
        {
            const auto h = detrand::mix (key, (std::uint64_t) (*this)[i].id);
            if (best < 0 || h > highest)
            {
                highest = h;
                best = i;
            }
        }
        return best;
    }

    //==========================================================================
    /** Places a marker by hand; its id, or -1 (outside the recording, too
        close to another, or too many). */
    int add (int sample)
    {
        if (sample < 0 || sample >= length || size() >= maxMarkers || ! isFree (sample))
            return -1;
        int id = firstManualId;
        for (const auto& m : markers)
            id = jmax (id, m.id + 1);
        insert ({ id, sample, false });
        return id;
    }

    /** Moves a marker, between its two neighbours at most. It is then one
        placed by hand. False if it did not move. */
    bool move (int id, int sample)
    {
        const int i = indexOf (id);
        if (i < 0)
            return false;
        const int lowest = i > 0 ? (*this)[i - 1].sample + distance : 0;
        const int highest = i + 1 < size() ? (*this)[i + 1].sample - distance : length - 1;
        if (lowest > highest)
            return false;
        const int target = jlimit (lowest, highest, sample);
        auto& m = markers[(std::size_t) i];
        if (target == m.sample)
            return false;
        m.sample = target;
        m.automatic = false;
        return true;
    }

    bool remove (int id)
    {
        const int i = indexOf (id);
        if (i < 0)
            return false;
        markers.erase (markers.begin() + i);
        return true;
    }

    void clear() noexcept { markers.clear(); }

    /** The positions of a new detection: they replace the found markers, and
        leave those placed or moved by hand. */
    void setDetected (const std::vector<int>& positions)
    {
        markers.erase (std::remove_if (markers.begin(), markers.end(), [] (const Marker& m) { return m.automatic; }),
                       markers.end());
        for (int p : positions)
            if (p >= 0 && p < length && size() < maxMarkers && indexOf (p) < 0 && isFree (p))
                insert ({ p, p, true });
    }

    /** A saved marker, put back as it was. False if it does not fit (a
        damaged state): outside, or an id or a position already taken. */
    bool restore (const Marker& m)
    {
        if (m.id < 0 || m.sample < 0 || m.sample >= length || size() >= maxMarkers || indexOf (m.id) >= 0)
            return false;
        for (const auto& other : markers)
            if (other.sample == m.sample)
                return false;
        insert (m);
        return true;
    }

    bool operator== (const SliceMarkers& o) const noexcept { return length == o.length && markers == o.markers; }
    bool operator!= (const SliceMarkers& o) const noexcept { return ! (*this == o); }

private:
    bool isFree (int sample) const noexcept
    {
        for (const auto& m : markers)
            if (sample > m.sample - distance && sample < m.sample + distance)
                return false;
        return true;
    }

    void insert (const Marker& m)
    {
        const auto at = std::find_if (markers.begin(), markers.end(), [&m] (const Marker& o) { return o.sample > m.sample; });
        markers.insert (at, m);
    }

    std::vector<Marker> markers;
    int length = 0, distance = 64;
};

} // namespace fxme
