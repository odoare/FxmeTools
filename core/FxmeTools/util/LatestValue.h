/*
  ------------------------------------------------------------------------------
    util/LatestValue.h

    Hands the latest value of something from one thread to another, without
    locks or waiting: a triple buffer. Typical use is a snapshot of the audio
    thread's state (a meter reading, the contours of a shape, a plot's data)
    that an editor redraws at its own rate.

        // shared
        fxme::LatestValue<Snapshot> latest;

        // writer (one thread, e.g. processBlock)
        latest.write (snapshot);

        // reader (one other thread, e.g. a 60 Hz timer)
        Snapshot s;
        if (latest.read (s))
            draw (s);

    Semantics:
      - One writer thread and one reader thread (each may change over time,
        never two at once on the same side).
      - write() never waits and never overwrites the value the reader is
        copying; read() never waits and returns a complete value written by
        a single write(), never a mix of two (no tearing).
      - read() returns true only if a write happened since the last read;
        values written in between are skipped (only the latest matters).
      - T must be trivially copyable (it is copied by assignment into one of
        three slots). No allocation, no locks, no exceptions: real-time safe
        on both sides.

    How: three slots; the writer owns one ("back"), the reader one ("front"),
    and the third ("middle") is exchanged atomically, its index carrying a
    "fresh" flag set by the writer and cleared by the reader.

    Author: Olivier Doaré, github.com/odoare
    Licenced under the GNU LGPL Version 3.0
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <array>
#include <atomic>
#include <type_traits>

namespace fxme
{

template <typename T>
class LatestValue
{
    static_assert (std::is_trivially_copyable_v<T>, "LatestValue copies T by assignment between threads");

public:
    LatestValue() = default;
    explicit LatestValue (const T& initial) noexcept { slots.fill (initial); }

    LatestValue (const LatestValue&) = delete;
    LatestValue& operator= (const LatestValue&) = delete;

    /** Writer thread: publishes a value. */
    void write (const T& value) noexcept
    {
        slots[static_cast<std::size_t> (back)] = value;
        back = middle.exchange (back | freshFlag, std::memory_order_acq_rel) & indexMask;
    }

    /** Reader thread: copies the latest value into `out` and returns true if
        one was written since the last read; otherwise leaves `out` alone and
        returns false. */
    bool read (T& out) noexcept
    {
        if ((middle.load (std::memory_order_relaxed) & freshFlag) == 0)
            return false;
        front = middle.exchange (front, std::memory_order_acq_rel) & indexMask;
        out = slots[static_cast<std::size_t> (front)];
        return true;
    }

    /** Reader thread: whether a value was written since the last read. */
    bool hasNewValue() const noexcept
    {
        return (middle.load (std::memory_order_relaxed) & freshFlag) != 0;
    }

private:
    static constexpr int indexMask = 3;
    static constexpr int freshFlag = 4;

    std::array<T, 3> slots {};
    std::atomic<int> middle { 1 };   // index of the middle slot, plus freshFlag
    int back = 0;                    // writer's slot
    int front = 2;                   // reader's slot
};

} // namespace fxme
