/*
  ------------------------------------------------------------------------------
    PluginSettings.h

    A plugin's machine-wide settings (one file on disk, shared by every
    instance and every session): the hover-help switch, the GUI size
    (fxme::ScalableEditor), and whatever else a plugin keeps outside its
    state. The file is <applicationName>.settings in

        Linux     ~/.config/FX-Mechanics/
        macOS     ~/Library/Application Support/FX-Mechanics/
        Windows   %APPDATA%\FX-Mechanics\

    the same place the hand-written AppSettings.h of the older plugins
    (Camshaft, Dede, MechanOdd, Dynette) already use, Linux folder trap
    included: JUCE puts the folder under ~ itself on Linux, so it must say
    ".config/" explicitly.

        // Source/AppSettings.h
        inline juce::ApplicationProperties& appProperties()
        {
            return fxme::pluginSettings ("MyPlugin");
        }

    One settings file per plugin binary: the object is a function static, so
    the first name asked for is the one used (asking for a second name
    asserts). Message thread only.

    Author: Olivier Doaré, github.com/odoare
    Dual-licensed, mirroring the JUCE framework it depends on: under the GNU
    AGPL Version 3.0, or under commercial terms available from the author.
    SPDX-License-Identifier: AGPL-3.0-or-later OR LicenseRef-FXME-Commercial
  ------------------------------------------------------------------------------
*/

#pragma once

#include <juce_data_structures/juce_data_structures.h>

namespace fxme
{

inline juce::ApplicationProperties& pluginSettings (const juce::String& applicationName)
{
    static juce::ApplicationProperties props;
    static const juce::String name = [&applicationName]
    {
        juce::PropertiesFile::Options o;
        o.applicationName     = applicationName;
        o.filenameSuffix      = "settings";
       #if JUCE_LINUX || JUCE_BSD
        o.folderName          = ".config/FX-Mechanics";   // JUCE puts it under ~ itself on Linux
       #else
        o.folderName          = "FX-Mechanics";           // already under the application data folder
       #endif
        o.osxLibrarySubFolder = "Application Support";
        props.setStorageParameters (o);
        return applicationName;
    }();

    jassert (name == applicationName);   // one settings file per plugin binary
    return props;
}

} // namespace fxme
