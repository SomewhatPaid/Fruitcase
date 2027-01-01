// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace fruitcase::flhost
{

struct FlPluginEntry
{
    std::string id;                 // portable identity, e.g. "Sytrus"
    std::filesystem::path dll;      // absolute path
    std::string relPath;            // relative to the FL install, '/'-separated
    bool generator = false;         // found under Generators (vs Effects)
    std::string unsupportedReason;  // non-empty: hidden from the picker (list in FlInstall.cpp)
    bool restorable = true;         // false: never loaded, not even from a saved project
};

// Locates the FL Studio install: the folder the user chose, if there's still one in it, then the registry, then the usual
// folders on every drive. nullopt if none. FRUITCASE_TEST_NO_FL=1 leaves only the chosen folder, for tests.
std::optional<std::filesystem::path> findFlInstall (const std::filesystem::path& chosen = {});

// The FL Studio a user means by picking this folder: the folder itself, one it's inside of, or the newest directly in it.
std::optional<std::filesystem::path> flInstallNear (const std::filesystem::path& picked);

// Whether this folder holds a 64-bit FL Studio: not one that's too old, nor what an uninstalled one left behind.
bool isFlInstall (const std::filesystem::path& dir);

// The newest FL Studio (by version, not by name) in the "FL Studio*" folders inside these. Windows only.
std::optional<std::filesystem::path> newestFlInstall (const std::vector<std::filesystem::path>& parents);

// Lists plugins under <install>/Plugins/Fruity/{Generators,Effects}/<Name>/<Name>[_x64].dll
std::vector<FlPluginEntry> scanPlugins (const std::filesystem::path& flInstall);

struct PresetEntry
{
    std::string name;            // file name without extension
    std::string category;        // subfolder path ("" for top level), '/'-separated
    std::filesystem::path file;
    bool user = false;           // from the user's Documents presets
    bool native = false;         // the plugin's own format: load with HostedPlugin::loadFile, not as an .fst
};

// Factory presets (<FL>/Data/Patches/Plugin presets/<Generators|Effects>/<id>) plus the user's own
// (Documents/Image-Line/FL Studio/Presets/Plugin presets/...), sorted by category then name. Lists .fst files, and
// for GMS, MiniSynth, Morphine and Toxic Biohazard also their own format, which nearly all their presets are in.
std::vector<PresetEntry> listPresets (const std::filesystem::path& flInstall, const FlPluginEntry& plugin);

// The folder FL keeps its user data in ("Documents/Image-Line" unless moved in FL's file settings), if it exists.
// FRUITCASE_TEST_FL_DATA=<folder> replaces it in tests.
std::optional<std::filesystem::path> sharedDataDir();

// A path as the 8-bit text FL plugins expect. They don't agree on its encoding (FLEX reads UTF-8, others the system's code
// page), so a path that isn't plain ASCII is given by its short 8.3 name; it must exist for that. On a drive without short
// names it's in the code page, or empty if that lacks a character.
std::string ansiPath (const std::filesystem::path& path);

// Where FL keeps the user's own presets for this plugin, and where FL's "Save preset as" starts:
// Documents/Image-Line/FL Studio/Presets/Plugin presets/<Generators|Effects>/<id>. May not exist yet.
// (Image-Line = sharedDataDir() if the user moved it.)
std::optional<std::filesystem::path> userPresetDir (const FlPluginEntry& plugin);

// The plugin name to write into a preset (event 201), spelled as FL's own presets spell it. That's the
// plugin's long name when it matches the id apart from case ("Fruity delay 2", "Bassdrum", "Fruit kick"),
// else the DLL's name ("Fruity 7 Band EQ"; its long name is "Fruity 7 Band Equalizer").
std::string presetPluginName (const FlPluginEntry& plugin, const std::string& longName);

// A parameter name as a DAW should show it. FL names start with markup for FL's own hint bar: flag
// tokens "^" + letter ("^b^aLow cut", "^d^aHold ...") and a hotkey hint between "^^" and "^"
// ("^b^a^^Space ^Play / pause", "^^M^Mute audio"). This drops that leading markup, control characters
// and surrounding spaces; the rest is kept as is.
std::string displayParamName (const std::string& raw);

// Creates `dir` and any missing parents. Returns the folders it created, outermost first (empty if
// `dir` already existed or couldn't be created), for removeFoldersIfEmpty.
std::vector<std::filesystem::path> createFolders (const std::filesystem::path& dir);

// Removes the given folders, innermost first, as long as each is empty. Errors are ignored.
void removeFoldersIfEmpty (const std::vector<std::filesystem::path>& created);

// The installed FL's version as FL writes it into presets (event 199), e.g. "26.1.7.5654"; "" if unknown.
std::string flVersionString (const std::filesystem::path& flInstall);

// The preset a freshly picked instance starts with (not one restored from a project). FLEX: the one FL itself
// loads, <FL>/Data/System/FLEX.fst (the other .fst files there are FL track templates). FL Keys, FPC and Fruity
// DrumSynth Live: their factory Default.fst, as they're silent without one. nullopt for every other plugin, or
// when the file is missing.
std::optional<std::filesystem::path> newInstancePreset (const std::filesystem::path& flInstall, const FlPluginEntry& plugin);

// Resolves a saved plugin: by id first, then relative path. nullopt if not installed here.
std::optional<FlPluginEntry> resolvePlugin (const std::vector<FlPluginEntry>& installed,
                                            const std::string& id, const std::string& relPath);

} // namespace fruitcase::flhost
