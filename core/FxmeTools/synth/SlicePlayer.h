/*
  ------------------------------------------------------------------------------
    synth/SlicePlayer.h

    Plays a piece of a recording held in memory, from a marker, with its
    speed and its pitch set apart: one voice, mono or stereo.

    A read head advances at the pitch, while the place where it should be
    advances at the speed. When the two are half a window apart, the head
    jumps to the other side and crossfades, to where the recording matches
    best what it was about to play (normalised cross-correlation, as in
    SplicePitchShifter). Because the whole recording is at hand:

      * there is no latency, and the start is the recording itself: nothing is
        spliced before the head has drifted, and no jump goes back into the
        attack (the first 15 ms), so it is never heard twice. A later attack
        inside the piece can be, when the sound is slowed down or raised.
      * where the speed equals the pitch ratio there is no splice at all: the
        head reads on, like a tape. Mode::tape is that by choice: one reading
        rate, speed x pitch.
      * nothing at or after the end is heard, so a slice that stops at the
        next marker does not let its attack through. With the pitch raised it
        can stop a little early for that (about 10 ms at an octave).

    The recording is a MipmappedBuffer, so raising the pitch does not alias.
    At the original pitch, level 0 is read alone and unchanged.

    The sound fades in over 1 ms and out over 3 ms (setFades), which only
    keeps the edges from clicking; an envelope belongs to the caller. start()
    during a play cuts it: end the previous envelope first.

    Threading: no allocation, no locks. The buffer must outlive the play.

        player.prepare (sampleRate);
        player.start (buffer, fileRate, { from, to, 0.5, 1.0 });   // half speed, same pitch
        while (player.next (left, right)) ...

    Author: Olivier Doaré, github.com/odoare
    Licenced under the GNU LGPL Version 3.0
    SPDX-License-Identifier: LGPL-3.0-or-later
  ------------------------------------------------------------------------------
*/

#pragma once

#include <FxmeTools/synth/MipmappedBuffer.h>
#include <FxmeTools/util/Math.h>
#include <cmath>

namespace fxme
{

class SlicePlayer
{
public:
    enum class Mode { stretch, tape };

    /** The range of speeds and of pitch ratios (two octaves each way). */
    static constexpr double minRatio = 0.25, maxRatio = 4.0;

    struct Slice
    {
        double start = 0.0;         ///< first sample, in the recording
        double end = 1.0e12;        ///< where it stops; past the recording: at its end
        double speed = 1.0;         ///< 2: twice as fast
        double pitchRatio = 1.0;    ///< 2: an octave up
        Mode mode = Mode::stretch;
    };

    void prepare (double outputRate) noexcept
    {
        outRate = outputRate > 0.0 ? outputRate : 48000.0;
        crossfade = jmax (16, roundToInt (outRate * 0.010));
        setFades (fadeInMs, fadeOutMs);
        stop();
    }

    /** The edges' fades, in milliseconds (0: none). */
    void setFades (float inMs, float outMs) noexcept
    {
        fadeInMs = inMs;
        fadeOutMs = outMs;
        fadeInStep = inMs > 0.0f ? (float) (1.0 / jmax (1.0, outRate * 0.001 * (double) inMs)) : 1.0f;
        fadeOutSamples = jmax (1.0, outRate * 0.001 * (double) outMs);
    }

    /** Starts playing `slice` of `recording`, whose rate is `recordingRate`. */
    void start (const MipmappedBuffer& recording, double recordingRate, const Slice& slice) noexcept
    {
        stop();
        if (recording.getNumSamples() < 2 || recording.getNumChannels() < 1 || recordingRate <= 0.0)
            return;

        source = &recording;
        channels = jmin (2, recording.getNumChannels());
        rateRatio = recordingRate / outRate;
        first = jmax (0.0, slice.start);
        end = jmin ((double) recording.getNumSamples(), slice.end);
        mode = slice.mode;

        window = recordingRate * 0.040;
        search = jmax (8, roundToInt (recordingRate * 0.010));
        compare = jmax (16, roundToInt (recordingRate * 0.010));
        attack = recordingRate * 0.015;
        stride = jmax (1, roundToInt (recordingRate / 12000.0));

        head = place = first;
        fading = false;
        fadeIn = fadeInStep >= 1.0f ? 1.0f : 0.0f;
        setRates (slice.speed, slice.pitchRatio);
        playing = first < end;
    }

    /** Speed and pitch of the play going on, from now. */
    void setRates (double newSpeed, double newPitchRatio) noexcept
    {
        const double s = jlimit (minRatio, maxRatio, newSpeed);
        const double p = jlimit (minRatio, maxRatio, newPitchRatio);
        headStep = (mode == Mode::tape ? s * p : p) * rateRatio;
        placeStep = mode == Mode::tape ? headStep : s * rateRatio;
        level = source != nullptr ? levelFor (headStep) : 0.0f;

        // What a read at this level can hear ahead of the head: the taps of
        // the interpolation, and of the filter that made the level.
        margin = level > 0.0f ? 40.0 * std::exp2 (std::ceil ((double) level)) : 4.0;
        if (end >= (double) (source != nullptr ? source->getNumSamples() : 0))
            margin = 0.0;   // nothing after the end to keep out
    }

    void stop() noexcept
    {
        playing = false;
        source = nullptr;
    }

    bool isPlaying() const noexcept { return playing; }

    /** Where the play is in the recording, in samples (a play head to draw). */
    double getPosition() const noexcept { return place; }

    /** One output sample (a mono recording gives it twice); false, and
        silence, when the slice is over. */
    bool next (float& left, float& right) noexcept
    {
        left = right = 0.0f;
        if (! playing)
            return false;

        // Output samples left, from the place and from the head.
        const double remaining = jmin ((end - place) / placeStep, (end - margin - head) / headStep);
        if (remaining <= 0.0)
        {
            stop();
            return false;
        }

        if (! fading && mode == Mode::stretch)
            spliceIfNeeded();

        source->readBlendedPair (level, head, MipmappedBuffer::Interpolation::cubic, left, right);
        if (fading)
        {
            float oldLeft, oldRight;
            source->readBlendedPair (level, oldHead, MipmappedBuffer::Interpolation::cubic, oldLeft, oldRight);
            // The two are aligned: their gains sum to one, not their powers.
            const float t = (float) fadePos / (float) crossfade;
            const float in = 0.5f - 0.5f * std::cos (MathConstants<float>::pi * t);
            left = oldLeft + in * (left - oldLeft);
            right = oldRight + in * (right - oldRight);
            oldHead += headStep;
            fading = ++fadePos < crossfade;
        }

        float gain = fadeIn;
        if (fadeIn < 1.0f)
            fadeIn = jmin (1.0f, fadeIn + fadeInStep);
        if (remaining < fadeOutSamples)
            gain *= (float) (remaining / fadeOutSamples);
        left *= gain;
        right *= gain;

        head += headStep;
        place += placeStep;
        return true;
    }

private:
    /** The mip level for a reading step. MipmappedBuffer::levelForSpeed()
        already leans on level 1 at the original pitch, which dulls it; here
        level 0 is alone up to about a semitone and a half (a 48 kHz file in a
        44.1 kHz session included), then the two rules join. */
    float levelFor (double step) const noexcept
    {
        const double octaves = std::log2 (jmax (1.0e-6, step));
        if (octaves <= 0.15)
            return 0.0f;
        const double l = jmin (octaves + (double) MipmappedBuffer::levelBias, 4.0 * (octaves - 0.15));
        return (float) jmin (l, (double) (source->getNumLevels() - 1));
    }

    void spliceIfNeeded() noexcept
    {
        const double drift = head - place;
        const double reserve = headStep * (double) crossfade + margin;   // the old head still travels

        if (drift > 0.0)
        {
            // Ahead: back by about a window; sooner when the end is near.
            const bool endNear = head + reserve + headStep >= end && drift > 0.125 * window;
            if ((drift >= 0.5 * window || endNear) && head + reserve <= end)
                jump (place - 0.5 * window, first + attack, head - 0.2 * window);
        }
        else if (-drift >= 0.5 * window)
        {
            jump (place + 0.5 * window, head + 0.2 * window, end - reserve);
        }
    }

    /** Starts a crossfade to the best match near `target`, within [lowest,
        highest]. Nothing yet if that leaves too few places to choose from (a
        splice taken there would not be aligned): the head reads on, and the
        next sample asks again. */
    void jump (double target, double lowest, double highest) noexcept
    {
        if (highest - lowest < (double) search + 2.0)
            return;

        // Whole samples from the head: the fraction stays, so what is
        // compared is what will be heard.
        const double centre = jlimit (lowest, highest, target);
        const int lo = (int) std::ceil (jmax (lowest, centre - (double) search) - head);
        const int hi = (int) std::floor (jmin (highest, centre + (double) search) - head);
        const int middle = jlimit (lo, hi, roundToInt (centre - head));
        int best = middle;
        double bestScore = score (middle, stride);
        for (int shift = lo; shift <= hi; shift += stride)
        {
            const double s = score (shift, stride);
            if (s > bestScore)
            {
                bestScore = s;
                best = shift;
            }
        }
        const int coarse = best;
        bestScore = score (coarse, 1);
        for (int shift = jmax (lo, coarse - stride + 1); shift <= jmin (hi, coarse + stride - 1); ++shift)
        {
            const double s = score (shift, 1);
            if (s > bestScore)
            {
                bestScore = s;
                best = shift;
            }
        }

        oldHead = head;
        head += (double) best;
        fading = true;
        fadePos = 0;
    }

    /** How well what follows `head + shift` matches what follows the head. */
    double score (int shift, int step) const noexcept
    {
        const int from = (int) head;
        const int length = source->getNumSamples();
        const int count = jmin (compare, length - from, length - from - shift);
        if (from + shift < 0)
            return -1.0e30;

        const float* a = source->getLevel0 (0);
        const float* b = channels > 1 ? source->getLevel0 (1) : nullptr;
        double cross = 0.0, energy = 1.0e-9;
        for (int k = from; k < from + count; k += step)
        {
            double x = (double) a[k], y = (double) a[k + shift];
            if (b != nullptr)
            {
                x += (double) b[k];
                y += (double) b[k + shift];
            }
            cross += x * y;
            energy += y * y;
        }
        return cross / std::sqrt (energy);
    }

    const MipmappedBuffer* source = nullptr;
    Mode mode = Mode::stretch;
    int channels = 1;
    double outRate = 48000.0, rateRatio = 1.0;

    double first = 0.0, end = 0.0;           // the slice, in the recording
    double head = 0.0, place = 0.0;          // what is read, where it should be
    double headStep = 1.0, placeStep = 1.0;  // per output sample
    double margin = 0.0;
    float level = 0.0f;
    bool playing = false;

    double window = 1920.0, attack = 720.0;  // in the recording's samples
    int search = 480, compare = 480, stride = 4;

    int crossfade = 480;                     // output samples
    double oldHead = 0.0;
    bool fading = false;
    int fadePos = 0;

    float fadeInMs = 1.0f, fadeOutMs = 3.0f;
    float fadeIn = 1.0f, fadeInStep = 1.0f;
    double fadeOutSamples = 1.0;
};

} // namespace fxme
