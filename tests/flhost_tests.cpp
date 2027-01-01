// SPDX-License-Identifier: AGPL-3.0-or-later
// Plugin scanning against a fake FL install: the hidden list and missing plugins. No FL Studio needed.
#include "flhost/FlInstall.h"
#include "flhost/TransistorBass.h"
#include "flhost/HostedPlugin.h"
#include "flhost/PluginPianoNotes.h"
#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "flhost/win/EnginePath.h"
#include "flhost/win/UiScale.h"
#include "flhost/win/WindowLimits.h"
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>

namespace fs = std::filesystem;
using namespace fruitcase::flhost;

static int failures = 0;

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (! (cond)) { std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); ++failures; } \
    } while (0)

#if defined(_WIN32)
#define PLUGIN_EXT ".dll"
#else
#define PLUGIN_EXT ".dylib"
#endif

static void addPlugin (const fs::path& root, const char* kind, const char* name)
{
    const auto dir = root / "Plugins" / "Fruity" / kind / name;
    fs::create_directories (dir);
    std::ofstream (dir / (std::string (name) + "_x64" PLUGIN_EXT)) << "x";
}

// Transistor Bass gets what Fruit2Live gives it; no other plugin does.
static void testTransistorBass()
{
    namespace tb = transistorbass;
    CHECK (tb::matches ("Transistor Bass") && ! tb::matches ("Sytrus") && ! tb::matches ("Harmor") && ! tb::matches (""));
    CHECK (tb::pitchCents (60) == 0.0f && tb::pitchCents (72) == 1200.0f);
    CHECK (songTime (0, 2.0, 120.0) == 2.0);
    CHECK (songTime (0x80000000, 2.0, 120.0) == 2.0); // GT_LocalTime is a flag, not a format
    CHECK (songTime (1, 2.0, 120.0) == 1000.0);
    CHECK (songTime (4, 2.0, 120.0) == 192.0);
    const auto bits = (std::int32_t) tb::timeMultiplier();
    float speed = 0.0f;
    std::memcpy (&speed, &bits, sizeof speed);
    CHECK (speed == 1.0f);
    CHECK (tb::saturate (0.0f) == 0.0f && tb::saturate (4.0f) < 1.0f && tb::saturate (-4.0f) > -1.0f);
    float l = 0.0f, r = 0.0f;
    tb::computeLRVol (l, r, 0.0f, 1.0f);
    CHECK (std::abs (l - r) < 1.0e-6f && std::abs (l * l + r * r - 1.0f) < 1.0e-6f);
}

static const FlPluginEntry* find (const std::vector<FlPluginEntry>& v, const char* id)
{
    for (auto& e : v) if (e.id == id) return &e;
    return nullptr;
}

// Notes from the piano in an FL plugin's window come out in order, with the colour removed.
static void testPianoNotes()
{
    PluginPianoNotes notes;
    PianoNote n;
    CHECK (! notes.pop (n));
    notes.noteOn (60 | (3 << 16), 90);
    notes.noteOn (61, -1); // no velocity given
    notes.noteOff (60);
    notes.noteOnOff (62, 200);
    notes.noteOnOff (62, 0);
    notes.noteOn (500, 90); // not a key
    CHECK (notes.pop (n) && n.note == 60 && n.velocity == 90);
    CHECK (notes.pop (n) && n.note == 61 && n.velocity == 100);
    CHECK (notes.pop (n) && n.note == 60 && n.velocity == 0);
    CHECK (notes.pop (n) && n.note == 62 && n.velocity == 127);
    CHECK (notes.pop (n) && n.note == 62 && n.velocity == 0);
    CHECK (! notes.pop (n));

    for (int i = 0; i < 1000; ++i) notes.noteOn (60, 100); // never overwrites unread notes
    int count = 0;
    while (notes.pop (n)) ++count;
    CHECK (count == 255);
}

#if defined(_WIN32)
// FL plugins get the path of the FL Studio that was found, also without any registry key. Only this process sees it.
static void testEnginePath (const fs::path& root)
{
    namespace ep = enginepath;
    const auto fl = root / "FL";
    const auto engine = fl / "FLEngine_x64.dll";
    CHECK (! ep::usable ({}) && ! ep::usable (engine));
    fs::create_directories (fl / "Shared");
    std::ofstream (fl / "Shared" / "QuickFontCache_x64.dll") << "x";
    CHECK (ep::usable (engine) && ! ep::usable (root / "Gone" / "FLEngine_x64.dll"));

    CHECK (ep::redirect (engine));
    CHECK (ep::registered() == engine.wstring());
    HKEY key = nullptr;
    for (HKEY hive : { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE })
    {
        CHECK (RegOpenKeyExW (hive, L"Software\\Image-Line\\Shared\\Paths", 0, KEY_READ, &key) == ERROR_SUCCESS);
        DWORD size = 0, type = 0;
        CHECK (RegQueryValueExW (key, L"FL Studio engine", nullptr, &type, nullptr, &size) == ERROR_SUCCESS);
        CHECK (type == REG_SZ && size == (engine.wstring().size() + 1) * sizeof (wchar_t));
        BYTE small[4] {};
        DWORD room = sizeof (small);
        CHECK (RegQueryValueExW (key, L"FL Studio engine", nullptr, nullptr, small, &room) == ERROR_MORE_DATA && room == size);
        CHECK (RegQueryValueExW (key, L"Fruitcase no such value", nullptr, nullptr, nullptr, &size) == ERROR_FILE_NOT_FOUND);
        RegCloseKey (key);
    }
    CHECK (RegOpenKeyExW (HKEY_CURRENT_USER, L"Software\\Fruitcase no such key", 0, KEY_READ, &key) == ERROR_FILE_NOT_FOUND);
}

static void testWindowLimits()
{
    using namespace fruitcase::flhost::windowlimits;
    const Limits doubleColumn { 1314, 600, 1314, 600 }, singleColumn { 1080, 600, 1080, 600 };
    CHECK (fit ({ 1080, 600 }, doubleColumn, false) == (Size { 1314, 600 })); // FLEX opened with two columns
    CHECK (fit ({ 1080, 600 }, doubleColumn, true) == (Size { 1314, 600 }));
    CHECK (fit ({ 1314, 600 }, singleColumn, true) == (Size { 1080, 600 }));
    CHECK (fit ({ 920, 534 }, { 920, 428, 920, 428 }, false) == (Size { 920, 534 })); // PitchHiker opens above its maximum
    CHECK (fit ({ 830, 535 }, { 830, 560, 65536, 65536 }, false) == (Size { 830, 560 })); // Gross Beat
    CHECK (fit ({ 626, 385 }, {}, true) == (Size { 626, 385 })); // no answer
    CHECK (fit ({ 626, 385 }, { 900, 900, 10, 10 }, true) == (Size { 626, 385 }));
}

// FL plugins get the chosen window size only while Fruitcase loads them, and only on that thread.
static void testUiScale()
{
    const auto read = [] (const wchar_t* name) -> std::wstring {
        HKEY key = nullptr;
        if (RegOpenKeyExW (HKEY_CURRENT_USER, L"Software", 0, KEY_READ, &key) != ERROR_SUCCESS) return L"no key";
        wchar_t text[32] {};
        DWORD size = sizeof (text) - sizeof (wchar_t), type = 0;
        const auto result = RegQueryValueExW (key, name, nullptr, &type, (LPBYTE) text, &size);
        RegCloseKey (key);
        return result == ERROR_SUCCESS && type == REG_SZ ? text : L"";
    };
    CHECK (read (L"Main PPI").empty());
    {
        const uiscale::Scope scope (150);
        CHECK (read (L"Main PPI") == L"144" && read (L"Popups PPI") == L"144" && read (L"toolbars ppi") == L"144");
        CHECK (read (L"True PPI").empty());
        std::wstring other = L"?";
        std::thread ([&] { other = read (L"Main PPI"); }).join();
        CHECK (other.empty());
        {
            const uiscale::Scope automatic (0);
            CHECK (read (L"Main PPI").empty());
        }
        CHECK (read (L"Main PPI") == L"144");
    }
    CHECK (read (L"Main PPI").empty());
}

// Several FL versions side by side: the newest 64-bit one counts, not the last by name.
static void testNewestInstall (const fs::path& root)
{
    const auto base = root / "Image-Line";
    const auto add = [&] (const char* name, bool program) {
        fs::create_directories (base / name / "Plugins" / "Fruity");
        if (program) std::ofstream (base / name / "FL64.exe") << "x";
    };
    CHECK (! newestFlInstall ({ base }).has_value());
    add ("FL Studio 9", false);  // 32-bit only
    add ("FL Studio 21", false); // left over after uninstalling
    CHECK (! isFlInstall (base / "FL Studio 9") && ! newestFlInstall ({ base }).has_value());
    add ("FL Studio 2025", true);
    CHECK (newestFlInstall ({ root / "Gone", base }) == base / "FL Studio 2025");
    add ("FL Studio 21", true);
    add ("FL Studio 9", true);
    add ("FL Studio", true);
    CHECK (newestFlInstall ({ base }) == base / "FL Studio 2025");
    add ("FL Studio 2026", true);
    CHECK (newestFlInstall ({ base }) == base / "FL Studio 2026");

    // A folder picked by hand: FL's own, one inside it, or one above it.
    const auto fl = base / "FL Studio 2025";
    CHECK (flInstallNear (fl) == fl && flInstallNear (fl / "Plugins" / "Fruity") == fl);
    CHECK (flInstallNear (base) == base / "FL Studio 2026" && flInstallNear (root) == base / "FL Studio 2026");
    CHECK (! flInstallNear ({}).has_value() && ! flInstallNear (root / "Gone").has_value());
    CHECK (findFlInstall (fl) == fl);                          // the chosen one wins over the registry
    CHECK (findFlInstall (root / "Gone") == findFlInstall());  // one that's gone doesn't count
}
#endif

static AudioData sine (double rate, double hz, int channels)
{
    AudioData a { rate, channels, {} };
    for (int i = 0; i < (int) rate; ++i)
        for (int c = 0; c < channels; ++c) a.samples.push_back ((c == 0 ? 0.5f : -0.5f) * (float) std::sin (2.0 * 3.14159265358979 * hz * i / rate));
    return a;
}

static void testSamples()
{
    for (const auto& [from, to] : std::vector<std::pair<double, double>> { { 22050, 44100 }, { 48000, 44100 }, { 44100, 96000 } })
    {
        const auto out = resampled (sine (from, 440.0, 2), to), want = sine (to, 440.0, 2);
        CHECK (out.sampleRate == to && out.channels == 2 && out.frames() == want.frames());
        float off = 0.0f;
        for (std::size_t i = 400; i + 400 < std::min (out.samples.size(), want.samples.size()); ++i) off = std::max (off, std::abs (out.samples[i] - want.samples[i]));
        CHECK (off < 0.005f);
    }
    const auto high = resampled (sine (96000, 30000.0, 1), 44100); // above what 44.1 kHz can hold: gone, not folded down
    float left = 0.0f;
    for (std::size_t i = 400; i + 400 < high.samples.size(); ++i) left = std::max (left, std::abs (high.samples[i]));
    CHECK (left < 0.01f);

    const auto file = [] (std::uint8_t b) { return std::make_shared<const std::vector<std::uint8_t>> (1, b); };
    const auto loaded = [&] (const char* name, std::uint8_t b, bool channel) { return std::make_shared<LoadedSample> (SampleFile { name, file (b), channel }, sine (100, 1, 2)); };
    const auto s = loaded ("x.wav", 1, false);
    const auto* mono = static_cast<const float*> (s->data (1, true));
    CHECK (std::abs (mono[10]) < 1e-6f); // left and right cancel out
    CHECK (static_cast<const std::int16_t*> (s->data (2, false))[2 * 25] == -static_cast<const std::int16_t*> (s->data (2, false))[2 * 25 + 1]);

    SampleBank bank;
    bank.setSaved ({ { "C:\\A.wav", file (7), false }, { "lost.wav", file (8), true } });
    CHECK (bank.savedFile ("c:\\a.WAV") && bank.savedFile ("c:\\a.WAV")->front() == 7);
    CHECK (! bank.savedFile ("lost.wav")); // the channel's sample isn't found by name
    CHECK (bank.inUse().empty());
    bank.noteFailed ({ "lost.wav", file (8), true });
    CHECK (bank.inUse().size() == 1 && bank.inUse()[0].isChannelSample); // kept, though it couldn't be loaded
    bank.forgetFailures();
    const auto h = bank.put (0, loaded ("b.wav", 1, false));
    CHECK (h != 0 && bank.put (h, loaded ("c.wav", 2, false)) == h && bank.inUse().size() == 1 && bank.inUse()[0].name == "c.wav");
    bank.close (h);
    CHECK (bank.inUse().empty() && bank.find (h) == nullptr);
    bank.beginSave();
    bank.notePacked ("B.wav");
    bank.endSave();
    CHECK (bank.inUse().size() == 1 && bank.inUse()[0].name == "b.wav"); // closed, but the saved state names it
}

int main()
{
    testPianoNotes();
    testTransistorBass();

    // Voice pitch: middle C is 0 cents, 100 per semitone. The key counts from MIDI note 0.
    CHECK (voiceKeyCents (60) == 6000.0f);
    CHECK (voicePitchCents (60) == 0.0f);
    CHECK (voicePitchCents (72) == 1200.0f);
    CHECK (voicePitchCents (0) == -6000.0f);

    const auto root = fs::temp_directory_path() / "fruitcase_flhost_tests";
    std::error_code ec;
    fs::remove_all (root, ec);
    addPlugin (root, "Generators", "Sytrus");
    addPlugin (root, "Generators", "FL Keys");
    addPlugin (root, "Generators", "FPC");
    addPlugin (root, "Generators", "Fruity DrumSynth Live");
    addPlugin (root, "Generators", "FL Studio Mobile");
    addPlugin (root, "Generators", "Wasp XT");
    addPlugin (root, "Effects", "Fruity Reeverb 2");

    const auto all = scanPlugins (root);
    CHECK (all.size() == 7);

    // Normal plugins: shown and restorable.
    for (auto id : { "Sytrus", "Fruity Reeverb 2" })
        if (auto e = find (all, id)) { CHECK (e->unsupportedReason.empty()); CHECK (e->restorable); }
        else CHECK (! "plugin missing from scan");

    // Hidden until they played notes; now shown like any other.
    for (auto id : { "FL Keys", "FPC", "Fruity DrumSynth Live" })
        if (auto e = find (all, id)) { CHECK (e->unsupportedReason.empty()); CHECK (e->restorable); }
        else CHECK (! "plugin missing from scan");

    // Placeholders without a 64-bit version: hidden, but a project that has one still opens.
    if (auto e = find (all, "Wasp XT")) { CHECK (! e->unsupportedReason.empty()); CHECK (e->restorable); }
    else CHECK (false);
    // Mobile: hidden and never loaded.
    if (auto e = find (all, "FL Studio Mobile")) { CHECK (! e->unsupportedReason.empty()); CHECK (! e->restorable); }
    else CHECK (! "plugin missing from scan");

    // Resolving a saved state: by id (any case), by relative path, or not at all.
    CHECK (resolvePlugin (all, "sytrus", {}).has_value());
    CHECK (resolvePlugin (all, "Renamed", "Plugins/Fruity/Generators/Sytrus/Sytrus_x64" PLUGIN_EXT).has_value());
    CHECK (! resolvePlugin (all, "Harmor", "Plugins/Fruity/Generators/Harmor/Harmor_x64" PLUGIN_EXT).has_value());
    CHECK (! resolvePlugin ({}, "Sytrus", {}).has_value()); // FL Studio not found at all

    // FL's default for a new FLEX: only FLEX, and only when the file exists.
    FlPluginEntry flex; flex.id = "FLEX"; flex.generator = true;
    CHECK (! newInstancePreset (root, flex).has_value());
    fs::create_directories (root / "Data" / "System");
    std::ofstream (root / "Data" / "System" / "FLEX.fst") << "x";
    std::ofstream (root / "Data" / "System" / "Sytrus.fst") << "x";
    CHECK (newInstancePreset (root, flex) == root / "Data" / "System" / "FLEX.fst");
    if (auto e = find (all, "Sytrus")) CHECK (! newInstancePreset (root, *e).has_value());
    if (auto e = find (all, "Sytrus")) CHECK (e->relPath == "Plugins/Fruity/Generators/Sytrus/Sytrus_x64" PLUGIN_EXT); // saved in projects

    // FL Keys and the drum plugins start with their factory default.
    if (auto e = find (all, "FPC"))
    {
        CHECK (! newInstancePreset (root, *e).has_value());
        const auto dir = root / "Data" / "Patches" / "Plugin presets" / "Generators" / "FPC";
        fs::create_directories (dir);
        std::ofstream (dir / "Default.fst") << "x";
        CHECK (newInstancePreset (root, *e) == dir / "Default.fst");
    }

    // Presets in a plugin's own format are listed too, but only for that plugin.
    {
        FlPluginEntry gms; gms.id = "GMS"; gms.generator = true;
        const auto gens = root / "Data" / "Patches" / "Plugin presets" / "Generators";
        fs::create_directories (gens / "GMS" / "Basses");
        std::ofstream (gens / "GMS" / "Basses" / "Test Deep.gmsynth") << "x";
        std::ofstream (gens / "GMS" / "Test Plain.fst") << "x";
        std::ofstream (gens / "GMS" / "Test Other.tbio") << "x";
        int native = 0, fst = 0, other = 0;
        for (const auto& p : listPresets (root, gms))
        {
            if (p.user) continue; // whatever is in this computer's Documents
            if (p.name == "Test Deep") { ++native; CHECK (p.native && p.category == "Basses"); }
            else if (p.name == "Test Plain") { ++fst; CHECK (! p.native && p.category.empty()); }
            else ++other;
        }
        CHECK (native == 1 && fst == 1 && other == 0);
    }

    // Save dialog folders: created up front, removed again when nothing was saved into them.
    const auto presetDir = root / "Docs" / "Plugin presets" / "Generators" / "Sytrus";
    fs::create_directories (root / "Docs");
    auto made = createFolders (presetDir);
    CHECK (fs::is_directory (presetDir));
    CHECK (made.size() == 3 && made.front() == root / "Docs" / "Plugin presets" && made.back() == presetDir);
    CHECK (createFolders (presetDir).empty()); // already there
    removeFoldersIfEmpty (made);               // cancelled: all three go, the existing parent stays
    CHECK (! fs::exists (root / "Docs" / "Plugin presets") && fs::is_directory (root / "Docs"));
    made = createFolders (presetDir);
    std::ofstream (presetDir / "Mine.fst") << "x";
    removeFoldersIfEmpty (made);               // saved: everything stays
    CHECK (fs::exists (presetDir / "Mine.fst"));
    fs::remove (presetDir / "Mine.fst");
    std::ofstream (root / "Docs" / "Plugin presets" / "other.txt") << "x";
    removeFoldersIfEmpty (made);               // only the empty inner folders go
    CHECK (! fs::exists (root / "Docs" / "Plugin presets" / "Generators") && fs::exists (root / "Docs" / "Plugin presets"));

    // Paths for FL plugins: plain ones unchanged, others by a name that leads to the same folder.
    CHECK (ansiPath ("C:\\Users\\Me\\") == "C:\\Users\\Me\\");
    for (const wchar_t* name : { L"\u97f3\u697d \u041c\u0443\u0437", L"M\u00fcsik" })
    {
        fs::create_directories (root / name);
        const auto readable = ansiPath (root / name);
        CHECK (readable.empty() || fs::equivalent (fs::path (readable), root / name, ec)); // empty: a drive without short names
    }

    // Parameter names without FL's hint-bar markup (real names from FL 2026 plugins).
    CHECK (displayParamName ("^b^aLow cut") == "Low cut");
    CHECK (displayParamName ("^aType") == "Type");
    CHECK (displayParamName ("^d^aHold visualization") == "Hold visualization");
    CHECK (displayParamName ("^b^a^^Space ^Play / pause") == "Play / pause");
    CHECK (displayParamName ("^b^a^^M^Mute audio") == "Mute audio");
    CHECK (displayParamName ("^b^a^^(shift-click for I + II) ^Mode") == "Mode");
    CHECK (displayParamName ("Main - Master level") == "Main - Master level");
    CHECK (displayParamName ("LFO1->DCO1 Amount ") == "LFO1->DCO1 Amount");
    CHECK (displayParamName ("^b^a") == "");
    CHECK (displayParamName ("^^unclosed") == "^^unclosed");

#if defined(_WIN32)
    testNewestInstall (root);
    testEnginePath (root);
    testUiScale();
    testWindowLimits();
#endif
    testSamples();

    fs::remove_all (root, ec);
    std::printf (failures == 0 ? "all flhost tests passed\n" : "%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
