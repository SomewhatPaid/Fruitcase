// The "UI scale" setting: one for all Fruitcase windows, kept on this PC, not in projects.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <juce_data_structures/juce_data_structures.h>

namespace fruitcase::uiscalesetting
{
inline constexpr int kChoices[] { 100, 125, 150, 200 }; // percent

// The instrument, the effect and other DAWs share the file, so it's opened afresh every time.
inline juce::PropertiesFile open()
{
   #if JUCE_WINDOWS
    const auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
   #else
    const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #endif
    juce::PropertiesFile::Options o;
    o.millisecondsBeforeSaving = -1;
    // FRUITCASE_TEST_SETTINGS=<file> replaces the settings file in tests.
    if (const auto test = juce::SystemStats::getEnvironmentVariable ("FRUITCASE_TEST_SETTINGS", {}); test.isNotEmpty())
        return juce::PropertiesFile (juce::File (test), o);
    return juce::PropertiesFile (base.getChildFile ("Fruitcase").getChildFile ("settings.xml"), o);
}

// In percent; 0 = automatic (Windows' and FL Studio's own settings decide).
inline int get()
{
    // FRUITCASE_TEST_UI_SCALE replaces the setting in tests.
    const auto test = juce::SystemStats::getEnvironmentVariable ("FRUITCASE_TEST_UI_SCALE", {});
    const int percent = test.isNotEmpty() ? test.getIntValue() : open().getIntValue ("uiScale", 0);
    for (int choice : kChoices)
        if (choice == percent) return percent;
    return 0;
}

inline bool set (int percent)
{
    auto file = open();
    file.setValue ("uiScale", percent);
    return file.save();
}

// The size in use until the DAW restarts. FL plugins keep the size they were first loaded with, so Fruitcase's own bar
// and plugins loaded later keep to it too, and a changed setting never leaves a window with two sizes.
inline int active()
{
    static const int percent = get();
    return percent;
}

inline bool needsRestart() { return get() != active(); }
} // namespace fruitcase::uiscalesetting
