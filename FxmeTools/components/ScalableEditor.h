/*
  ------------------------------------------------------------------------------
    ScalableEditor.h

    A user-chosen GUI size (zoom) for a plugin editor, from 50 % to 200 %,
    remembered machine-wide in the plugin's settings file (every instance,
    every session) and applied at once to every open editor of the plugin.

        // the editor
        class MyEditor : public fxme::ScalableEditor
        {
            MyEditor (MyProcessor& p) : fxme::ScalableEditor (p, appProperties()) ...
        };

        // the options panel behind the gear
        fxme::GuiScaleCombo guiScale { appProperties() };

        // or, for a plugin with no options panel, a gear that opens one
        // holding only the GUI size
        fxme::GuiScaleGearButton gear { appProperties() };
        gear.setAccent (theme::accent);
        topBar.setRightControls ({ ..., { &gear, 24 }, { &infoButton, 22 } });

    The settings are the plugin's machine-wide ApplicationProperties: its
    AppSettings.h appProperties(), or fxme::pluginSettings ("MyPlugin")
    (presets/PluginSettings.h).

    How it works: the whole editor is drawn through a scale transform
    (Component::setTransform), so it keeps its own coordinates and layout and
    only its size on screen changes; every plugin wrapper (VST3, AU, LV2,
    CLAP, standalone) measures the editor through that transform and resizes
    the host window to match. Popup menus, callouts and tooltips launched
    from the editor follow the same scale.

    The transform is also how a host asks for a non-unity scale
    (AudioProcessorEditor::setScaleFactor: CLAP on Windows and Linux, JUCE
    based hosts), and JUCE asserts that nobody else sets one. So this class
    overrides setScaleFactor, remembers the host's factor, and hands JUCE the
    product of the two: the editor never calls setTransform itself.

    The value is stored under "guiScale" (an integer percentage) in the
    plugin's own ApplicationProperties, the one its AppSettings.h already
    keeps for the tooltip switch: one setting per plugin, not one for the
    whole FX-Mechanics family. The list of open editors is a static of this
    header, so it is per plugin binary as well.

    Message thread only, like any component.

    Author: Olivier Doaré, github.com/odoare
    Dual-licensed, mirroring the JUCE framework it depends on: under the GNU
    AGPL Version 3.0, or under commercial terms available from the author.
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "GearButton.h"
#include "../lookandfeels/FxmeLookAndFeel.h"
#include <algorithm>
#include <vector>

namespace fxme
{

class ScalableEditor : public juce::AudioProcessorEditor
{
public:
    /** `settings` is the plugin's machine-wide settings (its AppSettings.h
        appProperties()); it must outlive every editor, which a function
        static does. The saved size is applied here, before the derived
        editor's setSize, which is fine: the transform does not depend on the
        size. */
    ScalableEditor (juce::AudioProcessor& processor, juce::ApplicationProperties& settings)
        : juce::AudioProcessorEditor (processor),
          userScale (loadUserScale (settings))
    {
        applyScale();
        openEditors().push_back (this);
    }

    ~ScalableEditor() override
    {
        auto& list = openEditors();
        list.erase (std::remove (list.begin(), list.end(), this), list.end());
    }

    /** Called by a host that wants a non-unity scale; combined with the
        user's choice rather than replacing it. */
    void setScaleFactor (float newHostScale) override
    {
        hostScale = newHostScale > 0.0f ? newHostScale : 1.0f;
        applyScale();
    }

    /** This editor's user scale, 1 for 100 %. */
    float getUserScale() const noexcept { return userScale; }

    //==========================================================================
    /** The sizes offered, in percent. */
    static constexpr int percentSteps[] = { 50,  60,  70,  80,  90, 100, 110, 120,
                                            130, 140, 150, 160, 170, 180, 190, 200 };
    static constexpr int minPercent = 50, maxPercent = 200;

    /** The saved size, in percent (100 when none is saved). */
    static int loadPercent (juce::ApplicationProperties& settings)
    {
        auto* s = settings.getUserSettings();
        const int p = s != nullptr ? s->getIntValue (settingsKey, 100) : 100;
        return juce::jlimit (minPercent, maxPercent, p > 0 ? p : 100);
    }

    static float loadUserScale (juce::ApplicationProperties& settings)
    {
        return (float) loadPercent (settings) / 100.0f;
    }

    /** Saves a new size and applies it to every open editor of this plugin. */
    static void setPercentForAll (juce::ApplicationProperties& settings, int percent)
    {
        percent = juce::jlimit (minPercent, maxPercent, percent);

        if (auto* s = settings.getUserSettings())
        {
            s->setValue (settingsKey, percent);
            s->saveIfNeeded();
        }

        // A copy: an editor's resize may run host code, which could in
        // principle close another editor while we iterate.
        const auto editors = openEditors();
        for (auto* e : editors)
            if (std::find (openEditors().begin(), openEditors().end(), e) != openEditors().end())
                e->setUserScale ((float) percent / 100.0f);
    }

private:
    static constexpr const char* settingsKey = "guiScale";

    void setUserScale (float s)
    {
        if (juce::approximatelyEqual (s, userScale))
            return;
        userScale = s;
        applyScale();
    }

    void applyScale()
    {
        juce::AudioProcessorEditor::setScaleFactor (hostScale * userScale);
    }

    static std::vector<ScalableEditor*>& openEditors()
    {
        static std::vector<ScalableEditor*> editors;
        return editors;
    }

    float hostScale = 1.0f;
    float userScale = 1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ScalableEditor)
};

//==============================================================================
/** The GUI size selector for an options panel: "50 %" to "200 %", showing the
    saved size, saving and applying a new one (to every open editor of the
    plugin). Style it like the panel's other combo boxes; the item ids are the
    percentages. */
class GuiScaleCombo : public juce::ComboBox
{
public:
    explicit GuiScaleCombo (juce::ApplicationProperties& s)
        : juce::ComboBox ("guiScale"), settings (s)
    {
        for (const int p : ScalableEditor::percentSteps)
            addItem (juce::String (p) + " %", p);

        // A hand-edited value between two steps shows as text, unselected.
        const int current = ScalableEditor::loadPercent (settings);
        if (std::find (std::begin (ScalableEditor::percentSteps),
                       std::end (ScalableEditor::percentSteps), current)
            != std::end (ScalableEditor::percentSteps))
            setSelectedId (current, juce::dontSendNotification);
        else
            setText (juce::String (current) + " %", juce::dontSendNotification);

        // ComboBox reports a menu choice asynchronously: by the time this
        // runs the menu is gone, so rescaling the editor under it is safe.
        onChange = [this]
        {
            if (const int p = getSelectedId(); p > 0)
                ScalableEditor::setPercentForAll (settings, p);
        };
    }

private:
    juce::ApplicationProperties& settings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuiScaleCombo)
};

//==============================================================================
/** The gear's callout for a plugin that has no options panel of its own: a
    "Settings" title and the GUI size. Drawn with its own FxmeLookAndFeel in
    the given accent, so it looks the same whatever the editor uses. */
class GuiScalePanel : public juce::Component
{
public:
    GuiScalePanel (juce::ApplicationProperties& settings, juce::Colour accentColour)
        : combo (settings), accent (accentColour)
    {
        laf.setAccentColour (accent);
        setLookAndFeel (&laf);

        combo.setTooltip ("The size of the window and everything in it, from 50 to 200 % "
                          "(for every instance).");
        combo.setColour (juce::ComboBox::outlineColourId, accent.darker());
        combo.setColour (juce::ComboBox::arrowColourId,   accent.brighter (0.3f));
        addAndMakeVisible (combo);

        setSize (210, 2 * kMargin + kTitleHeight + kGap + kRowHeight);
    }

    ~GuiScalePanel() override { setLookAndFeel (nullptr); }

    /** Opens the panel in a callout pointing at `anchor` (the gear). The
        callout is a child of the editor holding the anchor, so it is drawn at
        the editor's scale and follows a change of it. */
    static void launch (juce::Component& anchor, juce::ApplicationProperties& settings,
                        juce::Colour accentColour)
    {
        auto content = std::make_unique<GuiScalePanel> (settings, accentColour);

        if (auto* editor = anchor.findParentComponentOfClass<juce::AudioProcessorEditor>())
            juce::CallOutBox::launchAsynchronously (std::move (content),
                                                    editor->getLocalArea (&anchor, anchor.getLocalBounds()),
                                                    editor);
        else
            juce::CallOutBox::launchAsynchronously (std::move (content), anchor.getScreenBounds(), nullptr);
    }

    void paint (juce::Graphics& g) override
    {
        auto area = getLocalBounds().reduced (kMargin);

        g.setColour (accent);
        g.setFont (juce::Font (juce::FontOptions (13.0f, juce::Font::bold)));
        g.drawText ("Settings", area.removeFromTop (kTitleHeight), juce::Justification::centredLeft);

        area.removeFromTop (kGap);
        g.setColour (juce::Colour (0xffb4b4c0));
        g.setFont (juce::Font (juce::FontOptions (12.0f)));
        g.drawText ("GUI size", area.removeFromTop (kRowHeight).removeFromLeft (kLabelWidth),
                    juce::Justification::centredLeft);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (kMargin);
        area.removeFromTop (kTitleHeight + kGap);
        auto row = area.removeFromTop (kRowHeight);
        row.removeFromLeft (kLabelWidth);
        combo.setBounds (row.reduced (0, 1));
    }

private:
    static constexpr int kMargin = 10, kTitleHeight = 18, kGap = 6, kRowHeight = 24, kLabelWidth = 70;

    FxmeLookAndFeel laf;   // declared first: the combo is destroyed before it
    GuiScaleCombo combo;
    juce::Colour accent;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuiScalePanel)
};

//==============================================================================
/** A top-bar gear that opens a GuiScalePanel in its accent colour (see
    GearButton::setAccent). For a plugin with no other machine-wide setting
    behind a gear. */
class GuiScaleGearButton : public GearButton
{
public:
    explicit GuiScaleGearButton (juce::ApplicationProperties& s) : settings (s)
    {
        setTooltip ("Settings: the GUI size.");
        onClick = [this] { GuiScalePanel::launch (*this, settings, getAccent()); };
    }

private:
    juce::ApplicationProperties& settings;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GuiScaleGearButton)
};

} // namespace fxme
