/*
  ------------------------------------------------------------------------------
    WaveformMarkerEditor.h

    A WaveformDisplay whose markers can be edited: the slices of a loop
    (fxme::SliceMarkers, core synth/SliceMarkers.h).

    Gestures:
      double-click an empty place  add a marker
      drag a marker                move it, between its neighbours
      alt + click a marker         remove it
      click a marker               onMarkerClicked (to hear its slice)
      drag an empty place          scroll
      wheel                        zoom in time around the mouse
      shift + wheel, or sideways   scroll
      alt + wheel                  zoom the amplitude

    The markers are the caller's: setSlices() shows some, onSlicesChanged
    receives them after each edit, once per gesture (at the end of a drag).
    Markers placed by hand and markers found are drawn in two colours.
    setPlayheads() draws where the recording is being played.

        editor.setBuffer (audio, sampleRate);
        editor.setSlices (markers);                  // made for audio's length
        editor.onSlicesChanged = [&] (const fxme::SliceMarkers& m) { ... };

    Buffer source only (setBuffer / setFile, not a tap). resetView() shows
    the whole recording again: a double click adds a marker here.

    Author: Olivier Doaré, github.com/odoare
    Dual-licensed, mirroring the JUCE framework it depends on: under the GNU
    AGPL Version 3.0, or under commercial terms available from the author.
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include "WaveformDisplay.h"
#include <FxmeTools/synth/SliceMarkers.h>
#include <functional>

namespace fxme
{

class WaveformMarkerEditor : public WaveformDisplay
{
public:
    struct MarkerColours
    {
        juce::Colour found    { 0xffe8b84f };
        juce::Colour placed   { 0xffe8704f };
        juce::Colour playhead { 0xffffffff };
    };

    WaveformMarkerEditor() = default;

    /** After an edit by the user (not after setSlices). */
    std::function<void (const SliceMarkers&)> onSlicesChanged;

    /** A click on a marker, without a drag: its id. */
    std::function<void (int)> onMarkerClicked;

    /** Shows these markers; a drag going on is dropped. */
    void setSlices (SliceMarkers newSlices)
    {
        if (newSlices == slices && heldId < 0)
            return;
        slices = std::move (newSlices);
        heldId = hoveredId = -1;
        repaint();
    }

    const SliceMarkers& getSlices() const noexcept { return slices; }

    /** Where the recording is being played, in samples (empty: nowhere). */
    void setPlayheads (std::vector<double> samples)
    {
        if (samples == playheads)
            return;
        playheads = std::move (samples);
        repaint();
    }

    void setMarkerColours (const MarkerColours& c) { markerColours = c; repaint(); }

    //==========================================================================
    void mouseDown (const juce::MouseEvent& e) override
    {
        heldId = -1;
        moved = false;
        pannedView = false;

        const int id = e.mods.isPopupMenu() ? -1 : markerAt (e.position);
        if (id < 0)
        {
            pannedView = true;
            WaveformDisplay::mouseDown (e);
            return;
        }

        if (e.mods.isAltDown())
        {
            hoveredId = -1;
            if (slices.remove (id))
                edited();
            return;
        }

        heldId = id;
        before = slices;
        grabOffset = e.position.x - xOf (slices[slices.indexOf (id)].sample);
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (heldId >= 0)
        {
            // A click that trembles is still a click.
            if (! moved && std::abs (e.position.x - e.mouseDownPosition.x) < 3.0f)
                return;
            moved = true;
            slices.move (heldId, sampleAt (e.position.x - grabOffset));
            WaveformDisplay::mouseMove (e);   // the read-out follows
            repaint();
        }
        else if (pannedView)
        {
            WaveformDisplay::mouseDrag (e);
        }
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const int id = std::exchange (heldId, -1);
        pannedView = false;
        if (id >= 0)
        {
            repaint();
            if (! moved)
            {
                if (onMarkerClicked != nullptr)
                    onMarkerClicked (id);
            }
            else if (slices != before)
                edited();
        }
        updateHover (e.position);
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || e.mods.isAltDown()
            || ! getPlotArea().contains (e.position) || markerAt (e.position) >= 0)
            return;
        if (slices.add (sampleAt (e.position.x)) >= 0)
        {
            edited();
            updateHover (e.position);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        WaveformDisplay::mouseMove (e);
        updateHover (e.position);
    }

    void mouseExit (const juce::MouseEvent& e) override
    {
        WaveformDisplay::mouseExit (e);
        updateHover ({ -1000.0f, -1000.0f });
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const auto plot = getPlotArea();
        if (! plot.contains (e.position) || heldId >= 0)
            return;

        if (e.mods.isAltDown())
        {
            WaveformDisplay::mouseWheelMove (e, w);
            return;
        }

        const double start = getTimeWindowStart(), length = getTimeWindowLength();
        const bool sideways = std::abs (w.deltaX) > std::abs (w.deltaY);
        if (sideways || e.mods.isShiftDown())
        {
            // Some systems turn shift + wheel into a sideways wheel already.
            setTimeWindow (start - (double) (sideways ? w.deltaX : w.deltaY) * length, length);
            return;
        }

        if (w.deltaY == 0.0f)
            return;
        const double at = xToTime (e.position.x, plot);
        const double wanted = length * std::exp (-2.0 * (double) w.deltaY);
        setTimeWindow (start, wanted);                       // clamps the length
        const double now = getTimeWindowLength();
        setTimeWindow (at - (at - start) * now / length, now);
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        WaveformDisplay::paint (g);

        const auto plot = getPlotArea();
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (plot.toNearestInt().expanded (handle, 0));
        g.setFont (juce::Font (juce::FontOptions (10.0f)));

        float labelsFrom = plot.getX() - 100.0f;
        for (int i = 0; i < slices.size(); ++i)
        {
            const auto& m = slices[i];
            const float x = xOf (m.sample);
            if (x < plot.getX() - 0.5f || x > plot.getRight() + 0.5f)
                continue;

            const bool lit = m.id == heldId || (heldId < 0 && m.id == hoveredId);
            const auto colour = m.automatic ? markerColours.found : markerColours.placed;
            g.setColour (lit ? colour.brighter (0.6f) : colour.withMultipliedAlpha (0.85f));
            g.fillRect (x - (lit ? 1.0f : 0.5f), plot.getY(), lit ? 2.0f : 1.0f, plot.getHeight());

            juce::Path flag;
            const float h = (float) handle;
            flag.addTriangle (x - h, plot.getBottom(), x + h, plot.getBottom(), x, plot.getBottom() - 1.6f * h);
            g.fillPath (flag);

            // Its rank, as the block language counts them, where there is room.
            if (x >= labelsFrom)
            {
                g.drawText (juce::String (i + 1), juce::Rectangle<float> (x + 3.0f, plot.getY() + 2.0f, 24.0f, 12.0f),
                            juce::Justification::centredLeft);
                labelsFrom = x + 20.0f;
            }
        }

        g.setColour (markerColours.playhead);
        for (double p : playheads)
        {
            const float x = xOf (p);
            if (x >= plot.getX() && x <= plot.getRight())
                g.fillRect (x - 0.5f, plot.getY(), 1.0f, plot.getHeight());
        }
    }

private:
    static constexpr int handle = 5;              // half the width of a marker's foot
    static constexpr float reach = 6.0f;          // pixels: how close a click must be

    float xOf (double sample) const
    {
        return timeToX (sample / getSampleRate() - getTimeOffset(), getPlotArea());
    }

    int sampleAt (float x) const
    {
        return juce::roundToInt ((xToTime (x, getPlotArea()) + getTimeOffset()) * getSampleRate());
    }

    /** The marker under `p`, the nearest one; -1 if none. */
    int markerAt (juce::Point<float> p) const
    {
        const auto plot = getPlotArea();
        if (! plot.expanded (reach, 0.0f).contains (p))
            return -1;
        int id = -1;
        float nearest = reach;
        for (const auto& m : slices.all())
        {
            const float x = xOf (m.sample);
            if (x < plot.getX() - 0.5f || x > plot.getRight() + 0.5f)
                continue;
            const float d = std::abs (x - p.x);
            if (d <= nearest)
            {
                nearest = d;
                id = m.id;
            }
        }
        return id;
    }

    void updateHover (juce::Point<float> p)
    {
        const int id = markerAt (p);
        if (id == hoveredId)
            return;
        hoveredId = id;
        setMouseCursor (id >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }

    void edited()
    {
        repaint();
        if (onSlicesChanged != nullptr)
            onSlicesChanged (slices);
    }

    SliceMarkers slices, before;                  // `before`: at the start of a drag
    std::vector<double> playheads;
    MarkerColours markerColours;

    int heldId = -1, hoveredId = -1;
    float grabOffset = 0.0f;
    bool moved = false, pannedView = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (WaveformMarkerEditor)
};

} // namespace fxme
