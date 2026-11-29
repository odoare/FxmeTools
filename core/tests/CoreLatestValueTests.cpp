/*
  ------------------------------------------------------------------------------
    CoreLatestValueTests.cpp

    fxme::LatestValue (util/LatestValue.h), the triple buffer:

      1. Single thread: read() is false before any write, true once after a
         write, and returns the latest of several writes.
      2. Two threads: a writer publishes 500 000 snapshots whose fields are
         all derived from a counter; the reader, polling concurrently, never
         sees a torn snapshot (fields from two writes) and never sees the
         counter go backwards, and ends on the last value.

    Exit code 0 when everything passes.

    Author: Olivier Doaré, github.com/odoare
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#include <FxmeTools/util/LatestValue.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>

static int failures = 0;
static void check (bool ok, const char* what)
{
    std::printf ("  [%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok)
        ++failures;
}

namespace
{
    struct Snapshot
    {
        std::uint64_t counter = 0;
        std::uint64_t fields[31] {};   // 256 bytes: a copy is not atomic

        void set (std::uint64_t c) noexcept
        {
            counter = c;
            for (std::uint64_t i = 0; i < 31; ++i)
                fields[i] = c * 2654435761u + i;
        }

        bool consistent() const noexcept
        {
            for (std::uint64_t i = 0; i < 31; ++i)
                if (fields[i] != counter * 2654435761u + i)
                    return false;
            return true;
        }
    };
}

int main()
{
    std::printf ("LatestValue\n");

    {
        fxme::LatestValue<int> v;
        int out = -1;
        check (! v.read (out) && out == -1, "nothing to read before the first write");
        v.write (1);
        check (v.hasNewValue(), "hasNewValue after a write");
        check (v.read (out) && out == 1, "read returns the written value");
        check (! v.read (out) && out == 1, "a second read finds nothing new");
        v.write (2);
        v.write (3);
        v.write (4);
        check (v.read (out) && out == 4, "read returns the latest of several writes");

        fxme::LatestValue<int> initial (7);
        int o = 0;
        check (! initial.read (o), "an initial value is not a new value");
    }

    {
        constexpr std::uint64_t writes = 500000;
        fxme::LatestValue<Snapshot> latest;
        std::atomic<bool> done { false };

        std::thread writer ([&]
        {
            Snapshot s;
            for (std::uint64_t c = 1; c <= writes; ++c)
            {
                s.set (c);
                latest.write (s);
            }
            done.store (true);
        });

        bool torn = false, backwards = false;
        std::uint64_t last = 0, reads = 0;
        Snapshot s;
        for (;;)
        {
            const bool finished = done.load();
            while (latest.read (s))
            {
                ++reads;
                torn = torn || ! s.consistent();
                backwards = backwards || s.counter < last;
                last = s.counter;
            }
            if (finished)
                break;
        }
        writer.join();
        if (latest.read (s))
            last = s.counter;

        std::printf ("  (%llu reads during %llu writes)\n",
                     static_cast<unsigned long long> (reads), static_cast<unsigned long long> (writes));
        check (! torn, "two threads: no torn snapshot");
        check (! backwards, "two threads: the counter never goes backwards");
        check (last == writes, "two threads: the reader ends on the last value");
    }

    std::printf (failures == 0 ? "All passed.\n" : "%d failure(s).\n", failures);
    return failures == 0 ? 0 : 1;
}
