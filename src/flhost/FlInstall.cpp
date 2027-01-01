// SPDX-License-Identifier: AGPL-3.0-or-later
#include "FlInstall.h"

#include <algorithm>
#include <array>
#include <system_error>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cwchar>

#if defined(_WIN32)
  #define WIN32_LEAN_AND_MEAN
  #define NOMINMAX
  #include <windows.h>
  #include <shlobj.h>
#endif

namespace fs = std::filesystem;

namespace fruitcase::flhost
{
namespace
{
std::string lower (std::string s)
{
    std::transform (s.begin(), s.end(), s.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return s;
}

// Plugins hidden from the picker, with the reason (see docs/SDK.md "Plugin status"). Edit this list.
// restorable = true: a saved project that already uses the plugin still loads it.
struct HiddenPlugin { const char* id; bool restorable; const char* reason; };

const char* const kMobile =
    "needs FL Studio's .NET bridge (FLMManaged) and FL-only data paths; it can't start outside FL Studio";

const char* const kWasp = "has no 64-bit version; the plugin in FL Studio's folder is only a placeholder that says so";

const HiddenPlugin kHiddenPlugins[] = {
    { "Wasp",                     true,  kWasp },
    { "Wasp XT",                  true,  kWasp },
    { "FL Studio Mobile",         false, kMobile },
    { "FL Studio Mobile Rack",    false, kMobile },
    { "FL Studio Mobile Rack FX", false, kMobile },
};

void applyHiddenList (FlPluginEntry& e)
{
    for (const auto& h : kHiddenPlugins)
        if (lower (e.id) == lower (h.id))
        {
            e.unsupportedReason = h.reason;
            e.restorable = h.restorable;
            return;
        }
}

#if defined(_WIN32)
// FL's installer writes these for the PC, FL Studio itself for the user. Any of them may be missing or outdated.
std::optional<fs::path> registryInstallPath()
{
    for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER })
        for (DWORD view : { RRF_SUBKEY_WOW6464KEY, RRF_SUBKEY_WOW6432KEY })
            for (const wchar_t* value : { L"Install path", L"FL Studio", L"FL Studio engine" })
            {
                wchar_t buf[1024] {};
                DWORD size = sizeof (buf);
                if (RegGetValueW (root, L"SOFTWARE\\Image-Line\\Shared\\Paths", value, RRF_RT_REG_SZ | view, nullptr, buf, &size)
                        != ERROR_SUCCESS || buf[0] == 0)
                    continue;
                const fs::path p (buf);
                if (isFlInstall (p)) return p;
                if (isFlInstall (p.parent_path())) return p.parent_path(); // the last two name a file in the folder
            }
    return std::nullopt;
}

// Where FL Studio usually is, on every built-in or USB hard drive.
std::vector<fs::path> usualParents()
{
    std::vector<fs::path> out;
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i)
    {
        const std::wstring root { (wchar_t) (L'A' + i), L':', L'\\' };
        if ((drives & (1u << i)) == 0 || GetDriveTypeW (root.c_str()) != DRIVE_FIXED) continue;
        for (const wchar_t* sub : { L"Program Files\\Image-Line", L"Program Files (x86)\\Image-Line", L"Image-Line", L"Program Files", L"" })
            out.push_back (fs::path (root) / sub);
    }
    return out;
}

// {major, minor, release, build}, comparable. FL Studio 2025's program is version 25.x. Without a readable version: the
// number in the folder's name.
std::array<unsigned long, 4> flVersion (const fs::path& flInstall)
{
    std::array<unsigned long, 4> v {};
    const auto text = flVersionString (flInstall);
    if (std::sscanf (text.c_str(), "%lu.%lu.%lu.%lu", &v[0], &v[1], &v[2], &v[3]) >= 1) return v;
    const auto name = flInstall.filename().wstring();
    if (const auto digit = name.find_first_of (L"0123456789"); digit != std::wstring::npos)
        v[0] = std::wcstoul (name.c_str() + digit, nullptr, 10);
    if (v[0] >= 2000) v[0] -= 2000;
    return v;
}
#endif

bool isPluginBinary (const fs::path& p, const std::string& folderName)
{
    const auto ext = lower (p.extension().string());
#if defined(_WIN32)
    if (ext != ".dll") return false;
#else
    if (ext != ".dylib" && ext != ".bundle") return false;
#endif
    const auto stem = lower (p.stem().string());
    const auto want = lower (folderName);
    return stem == want || stem == want + "_x64" || stem == want + "_arm64";
}
} // namespace

bool isFlInstall (const fs::path& dir)
{
    std::error_code ec;
#if defined(_WIN32)
    if (! fs::is_regular_file (dir / "FL64.exe", ec)) return false;
#endif
    return fs::is_directory (dir / "Plugins" / "Fruity", ec);
}

#if defined(_WIN32)
std::optional<fs::path> newestFlInstall (const std::vector<fs::path>& parents)
{
    std::optional<fs::path> best;
    for (const auto& parent : parents)
    {
        std::error_code ec;
        for (fs::directory_iterator it (parent, ec), end; ! ec && it != end; it.increment (ec))
            if (const auto& p = it->path(); p.filename().wstring().rfind (L"FL Studio", 0) == 0 && isFlInstall (p)
                && (! best || flVersion (p) > flVersion (*best)))
                best = p;
    }
    return best;
}
#endif

std::optional<fs::path> flInstallNear (const fs::path& picked)
{
    if (picked.empty()) return std::nullopt;
    for (auto p = picked;; p = p.parent_path())
    {
        if (isFlInstall (p)) return p;
        if (p == p.parent_path()) break;
    }
#if defined(_WIN32)
    return newestFlInstall ({ picked, picked / "Image-Line" });
#else
    return std::nullopt;
#endif
}

std::optional<fs::path> findFlInstall (const fs::path& chosen)
{
    if (! chosen.empty() && isFlInstall (chosen)) return chosen;
#if defined(_WIN32)
    if (GetEnvironmentVariableW (L"FRUITCASE_TEST_NO_FL", nullptr, 0) > 0) return std::nullopt;
    if (auto p = registryInstallPath()) return p;

    return newestFlInstall (usualParents());
#endif
    return std::nullopt; // macOS: deferred (see ROADMAP)
}

std::vector<FlPluginEntry> scanPlugins (const fs::path& flInstall)
{
    std::vector<FlPluginEntry> out;
    for (const auto& [sub, isGen] : { std::pair { "Generators", true }, std::pair { "Effects", false } })
    {
        const auto dir = flInstall / "Plugins" / "Fruity" / sub;
        std::error_code ec;
        for (const auto& folder : fs::directory_iterator (dir, ec))
        {
            if (! folder.is_directory()) continue;
            const auto name = folder.path().filename().string();
            std::error_code ec2;
            for (const auto& f : fs::directory_iterator (folder.path(), ec2))
            {
                if (! f.is_regular_file() || ! isPluginBinary (f.path(), name)) continue;
                FlPluginEntry e;
                e.id = name;
                e.dll = f.path();
                e.relPath = f.path().lexically_relative (flInstall).generic_string();
                e.generator = isGen;
                applyHiddenList (e);
                out.push_back (std::move (e));
                break;
            }
        }
    }
    std::sort (out.begin(), out.end(), [] (auto& a, auto& b) { return lower (a.id) < lower (b.id); });
    return out;
}

namespace
{
std::optional<fs::path> userPresetRoot()
{
#if defined(_WIN32)
    PWSTR docs = nullptr;
    std::optional<fs::path> out;
    if (const auto shared = sharedDataDir())
    {
        std::error_code ec;
        if (fs::is_directory (*shared / "FL Studio", ec)) return *shared / "FL Studio" / "Presets" / "Plugin presets";
    }
    if (SHGetKnownFolderPath (FOLDERID_Documents, 0, nullptr, &docs) == S_OK)
        out = fs::path (docs) / "Image-Line" / "FL Studio" / "Presets" / "Plugin presets";
    CoTaskMemFree (docs);
    return out;
#else
    return std::nullopt;
#endif
}

// The plugin's own preset format, for plugins whose presets come in it; "" for the others.
std::string nativePresetExtension (const std::string& pluginId)
{
    const auto id = lower (pluginId);
    if (id == "gms") return ".gmsynth";
    if (id == "minisynth") return ".flms";
    if (id == "morphine") return ".mrp";
    if (id == "toxic biohazard") return ".tbio";
    return {};
}

void collectPresets (const fs::path& dir, const std::string& nativeExt, bool user, std::vector<PresetEntry>& out)
{
    std::error_code ec;
    if (! fs::is_directory (dir, ec)) return;
    for (auto it = fs::recursive_directory_iterator (dir, fs::directory_options::skip_permission_denied, ec);
         it != fs::recursive_directory_iterator(); it.increment (ec))
    {
        if (ec) break;
        if (! it->is_regular_file()) continue;
        try
        {
            const auto ext = lower (it->path().extension().string());
            const bool native = ! nativeExt.empty() && ext == nativeExt;
            if (! native && ext != ".fst") continue;
            PresetEntry p;
            p.native = native;
            p.name = it->path().stem().string();
            // Not fs::relative: it asks the disk several times per file, which took most of the loading time.
            p.category = it->path().parent_path().lexically_relative (dir).generic_string();
            if (p.category == ".") p.category.clear();
            p.file = it->path();
            p.user = user;
            out.push_back (std::move (p));
        }
        catch (const std::system_error&) {} // a name the plugins' ANSI strings can't hold: left out
    }
}
} // namespace

std::optional<fs::path> sharedDataDir()
{
#if defined(_WIN32)
    wchar_t buf[1024] {};
    DWORD size = sizeof (buf);
    const DWORD n = GetEnvironmentVariableW (L"FRUITCASE_TEST_FL_DATA", buf, 1024);
    if (n >= 1024) return std::nullopt;
    if (n == 0 && RegGetValueW (HKEY_CURRENT_USER, L"Software\\Image-Line\\Shared\\Paths", L"Shared data",
                                RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return std::nullopt;
    const fs::path p (buf);
    std::error_code ec;
    if (! p.empty() && fs::is_directory (p, ec)) return p;
#endif
    return std::nullopt;
}

std::string ansiPath (const fs::path& path)
{
#if defined(_WIN32)
    const auto convert = [] (const std::wstring& w) -> std::string {
        char out[1024] {};
        // Without this flag "similar" letters are used instead, which is another folder.
        const DWORD flags = GetACP() == CP_UTF8 ? 0 : WC_NO_BEST_FIT_CHARS;
        BOOL lossy = FALSE;
        const int n = WideCharToMultiByte (CP_ACP, flags, w.c_str(), -1, out, sizeof (out), nullptr,
                                           GetACP() == CP_UTF8 ? nullptr : &lossy);
        return n > 0 && ! lossy ? std::string (out) : std::string();
    };
    const auto& w = path.native();
    if (std::all_of (w.begin(), w.end(), [] (wchar_t c) { return c < 128; })) return convert (w);
    wchar_t shortName[1024] {};
    const DWORD n = GetShortPathNameW (path.c_str(), shortName, 1024);
    const auto s = n > 0 && n < 1024 ? convert (shortName) : std::string();
    return s.empty() ? convert (w) : s;
#else
    return path.string();
#endif
}

std::vector<PresetEntry> listPresets (const fs::path& flInstall, const FlPluginEntry& plugin)
{
    std::vector<PresetEntry> out;
    const auto nativeExt = nativePresetExtension (plugin.id);
    const char* kind = plugin.generator ? "Generators" : "Effects";
    collectPresets (flInstall / "Data" / "Patches" / "Plugin presets" / kind / plugin.id, nativeExt, false, out);
    if (auto u = userPresetRoot()) collectPresets (*u / kind / plugin.id, nativeExt, true, out);
    std::sort (out.begin(), out.end(), [] (const PresetEntry& a, const PresetEntry& b) {
        if (a.user != b.user) return ! a.user; // factory first
        const auto ca = lower (a.category), cb = lower (b.category);
        return ca != cb ? ca < cb : lower (a.name) < lower (b.name);
    });
    return out;
}

std::optional<fs::path> userPresetDir (const FlPluginEntry& plugin)
{
    if (auto u = userPresetRoot()) return *u / (plugin.generator ? "Generators" : "Effects") / plugin.id;
    return std::nullopt;
}

std::vector<fs::path> createFolders (const fs::path& dir)
{
    std::vector<fs::path> missing;
    std::error_code ec;
    for (auto p = dir; ! p.empty() && ! fs::exists (p, ec); p = p.parent_path())
    {
        missing.insert (missing.begin(), p);
        if (p == p.parent_path()) break;
    }
    std::vector<fs::path> created;
    for (const auto& p : missing)
    {
        if (! fs::create_directory (p, ec)) break;
        created.push_back (p);
    }
    return created;
}

void removeFoldersIfEmpty (const std::vector<fs::path>& created)
{
    std::error_code ec;
    for (auto it = created.rbegin(); it != created.rend(); ++it)
    {
        if (! fs::is_directory (*it, ec) || ! fs::is_empty (*it, ec) || ec) return;
        fs::remove (*it, ec);
    }
}

std::string displayParamName (const std::string& raw)
{
    size_t i = 0;
    while (i + 1 < raw.size() && raw[i] == '^')
    {
        const char c = raw[i + 1];
        if (c == '^')
        {
            const auto end = raw.find ('^', i + 2); // hotkey hint "^^key^"
            if (end == std::string::npos) break;
            i = end + 1;
        }
        else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) i += 2; // flag "^b"
        else break;
    }
    std::string s;
    for (; i < raw.size(); ++i)
        if ((unsigned char) raw[i] >= 0x20 && raw[i] != 0x7f) s += raw[i];
    const auto first = s.find_first_not_of (' ');
    if (first == std::string::npos) return {};
    return s.substr (first, s.find_last_not_of (' ') - first + 1);
}

std::string presetPluginName (const FlPluginEntry& plugin, const std::string& longName)
{
    if (! longName.empty() && lower (longName) == lower (plugin.id)) return longName;
    auto stem = plugin.dll.stem().string();
    for (const char* suffix : { "_x64", "_x86", "_arm64" })
    {
        const std::string sfx (suffix);
        if (stem.size() > sfx.size() && lower (stem.substr (stem.size() - sfx.size())) == sfx)
        {
            stem.resize (stem.size() - sfx.size());
            break;
        }
    }
    return lower (stem) == lower (plugin.id) ? stem : plugin.id;
}

std::string flVersionString (const fs::path& flInstall)
{
#if defined(_WIN32)
    const auto exe = flInstall / "FL64.exe";
    DWORD dummy = 0;
    const DWORD size = GetFileVersionInfoSizeW (exe.c_str(), &dummy);
    if (size == 0) return {};
    std::vector<std::uint8_t> buf (size);
    VS_FIXEDFILEINFO* ffi = nullptr;
    UINT len = 0;
    if (! GetFileVersionInfoW (exe.c_str(), 0, size, buf.data())
        || ! VerQueryValueW (buf.data(), L"\\", (void**) &ffi, &len) || ffi == nullptr)
        return {};
    return std::to_string (HIWORD (ffi->dwFileVersionMS)) + "." + std::to_string (LOWORD (ffi->dwFileVersionMS)) + "."
         + std::to_string (HIWORD (ffi->dwFileVersionLS)) + "." + std::to_string (LOWORD (ffi->dwFileVersionLS));
#else
    (void) flInstall;
    return {};
#endif
}

std::optional<fs::path> newInstancePreset (const fs::path& flInstall, const FlPluginEntry& plugin)
{
    const auto id = lower (plugin.id);
    fs::path file;
    if (id == "flex")
        file = flInstall / "Data" / "System" / "FLEX.fst";
    else if (id == "fl keys" || id == "fpc" || id == "fruity drumsynth live") // empty and silent without one
        file = flInstall / "Data" / "Patches" / "Plugin presets" / "Generators" / plugin.id / "Default.fst";
    else
        return std::nullopt;
    std::error_code ec;
    if (! fs::is_regular_file (file, ec)) return std::nullopt;
    return file;
}

std::optional<FlPluginEntry> resolvePlugin (const std::vector<FlPluginEntry>& installed,
                                            const std::string& id, const std::string& relPath)
{
    const auto lid = lower (id);
    for (const auto& e : installed)
        if (lower (e.id) == lid) return e;

    const auto lrel = lower (relPath);
    for (const auto& e : installed)
        if (! lrel.empty() && lower (e.relPath) == lrel) return e;

    return std::nullopt;
}

} // namespace fruitcase::flhost
