// foldercheck: FL Studio on another drive without a registry entry, not found at all, and chosen by hand, with the actual
// Fruitcase plugin. Changes neither the registry nor the user's settings. Usage: foldercheck [folder for screenshots]
// SPDX-License-Identifier: AGPL-3.0-or-later
#include "plugin/PluginEditor.h"
#include "plugin/PluginProcessor.h"

#include <windows.h>

#include <cstdio>

using namespace fruitcase;
using Result = FruitcaseProcessor::FlFolderResult;

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    std::fflush (stdout);
    failures += ok ? 0 : 1;
}

static void screenshot (FruitcaseProcessor& p, const juce::File& file)
{
    FruitcaseEditor editor (p);
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (editor.createComponentSnapshot (editor.getLocalBounds()), out);
}

// A drive letter for a folder holding only "Image-Line\FL Studio 2099", searched with an empty registry.
static void otherDrive (const juce::File& temp)
{
    const auto fl = temp.getChildFile ("Image-Line").getChildFile ("FL Studio 2099");
    fl.getChildFile ("Plugins").getChildFile ("Fruity").createDirectory();
    fl.getChildFile ("FL64.exe").replaceWithText ("x");
    wchar_t drive[] = L"Z:";
    while (drive[0] > L'D' && (GetLogicalDrives() & (1u << (drive[0] - L'A'))) != 0) --drive[0];
    const auto target = temp.getFullPathName();
    if (! DefineDosDeviceW (0, drive, target.toWideCharPointer())) { check (false, "a spare drive letter"); return; }

    HKEY empty = nullptr;
    RegOpenKeyExW (HKEY_CURRENT_USER, L"Control Panel", 0, KEY_READ, &empty);
    RegOverridePredefKey (HKEY_LOCAL_MACHINE, empty);
    RegOverridePredefKey (HKEY_CURRENT_USER, empty);
    const auto found = flhost::findFlInstall();
    RegOverridePredefKey (HKEY_LOCAL_MACHINE, nullptr);
    RegOverridePredefKey (HKEY_CURRENT_USER, nullptr);
    RegCloseKey (empty);
    DefineDosDeviceW (DDD_REMOVE_DEFINITION | DDD_EXACT_MATCH_ON_REMOVE, drive, target.toWideCharPointer());
    check (found && *found == std::filesystem::path (std::wstring (drive) + L"\\Image-Line\\FL Studio 2099"),
           "found on another drive without a registry entry: " + juce::String (found ? found->wstring().c_str() : L"nothing"));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                          .getChildFile ("Fruitcase folder check " + juce::String (GetCurrentProcessId()));
    temp.createDirectory();
    const auto shots = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]) : temp;
    SetEnvironmentVariableW (L"FRUITCASE_TEST_SETTINGS", temp.getChildFile ("settings.xml").getFullPathName().toWideCharPointer());
    otherDrive (temp);

    juce::MemoryBlock project;
    juce::File fl;
    {
        FruitcaseProcessor p;
        fl = p.getFlFolder();
        for (const auto& e : p.getAvailablePlugins())
            if (e.id == "3x Osc") p.loadPlugin (e);
        check (p.getLoadedId() == "3x Osc", "3x Osc loads from " + fl.getFullPathName());
        p.getStateInformation (project);
    }

    SetEnvironmentVariableW (L"FRUITCASE_TEST_NO_FL", L"1");
    {
        FruitcaseProcessor p;
        check (p.getFlFolder() == juce::File() && p.getAvailablePlugins().empty(), "no FL Studio: " + p.getStatusText());
        screenshot (p, shots.getChildFile ("notfound.png"));
        p.setStateInformation (project.getData(), (int) project.getSize());
        juce::MemoryBlock kept;
        p.getStateInformation (kept);
        check (p.getHosted() == nullptr && kept == project, "a project opened without FL Studio is kept unchanged");
        check (p.chooseFlFolder (temp.getChildFile ("none")) == Result::noFlStudio && p.getFlFolder() == juce::File(), "a folder without FL Studio is refused");
        check (p.chooseFlFolder (fl.getParentDirectory()) == Result::inUse && p.getFlFolder() == fl, "the folder above FL Studio's is enough");
        check (p.getLoadedId() == "3x Osc", "the project's plugin loads at once: " + p.getStatusText());
        juce::MemoryBlock after;
        p.getStateInformation (after);
        check (after == project, "with the project's settings");
        screenshot (p, shots.getChildFile ("chosen.png"));
    }
    {
        FruitcaseProcessor p;
        check (p.getFlFolder() == fl && ! p.getAvailablePlugins().empty(), "the choice is remembered");
    }
    temp.deleteRecursively();
    std::printf ("%d failure(s)\n", failures);
    return failures;
}
