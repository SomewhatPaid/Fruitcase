// Where FL plugins find FL Studio's shared files (QuickFontCache, SVG, ...).
// Every FL plugin reads "FL Studio engine" from Software\Image-Line\Shared\Paths (the user's, then the PC's) while its DLL
// loads, and takes the files from the Shared folder beside that path. If it's missing or names a folder that's gone, the
// plugin says "QuickFontCache DLL not found!" and doesn't load. Then, and only then, this process answers that one value
// with the FL Studio folder Fruitcase found. The registry itself is never changed.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <windows.h>

#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>

namespace fruitcase::flhost::enginepath
{
using OpenKeyFn = LSTATUS (WINAPI*) (HKEY, LPCWSTR, DWORD, REGSAM, PHKEY);
using QueryValueFn = LSTATUS (WINAPI*) (HKEY, LPCWSTR, LPDWORD, LPDWORD, LPBYTE, LPDWORD);

inline constexpr wchar_t kKey[] = L"Software\\Image-Line\\Shared\\Paths";
inline constexpr wchar_t kValue[] = L"FL Studio engine";

inline OpenKeyFn realOpenKey = nullptr; // set by redirect()
inline QueryValueFn realQueryValue = nullptr;
inline std::wstring answer;

// Whether the shared files are beside this engine path.
inline bool usable (const std::filesystem::path& engine)
{
    std::error_code ec;
    return engine.has_parent_path()
        && std::filesystem::is_regular_file (engine.parent_path() / "Shared" / "QuickFontCache_x64.dll", ec);
}

// The path an FL plugin would get now; empty if there's none.
inline std::wstring registered()
{
    for (HKEY root : { HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE })
    {
        HKEY key = nullptr;
        if (RegOpenKeyExW (root, kKey, 0, KEY_READ, &key) != ERROR_SUCCESS) continue;
        wchar_t text[1024] {};
        DWORD size = sizeof (text) - sizeof (wchar_t), type = 0;
        const auto result = RegQueryValueExW (key, kValue, nullptr, &type, (LPBYTE) text, &size);
        RegCloseKey (key);
        if (result == ERROR_SUCCESS && type == REG_SZ) return text;
    }
    return {};
}

inline LSTATUS WINAPI openKey (HKEY root, LPCWSTR name, DWORD options, REGSAM access, PHKEY out)
{
    const auto result = realOpenKey (root, name, options, access, out);
    // Without the key the plugin wouldn't even ask for the value: give it one that exists.
    if (result == ERROR_FILE_NOT_FOUND && name != nullptr && _wcsicmp (name, kKey) == 0)
        return realOpenKey (HKEY_CURRENT_USER, L"Software", 0, KEY_READ, out);
    return result;
}

inline LSTATUS WINAPI queryValue (HKEY key, LPCWSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size)
{
    if (name == nullptr || _wcsicmp (name, kValue) != 0) return realQueryValue (key, name, reserved, type, data, size);
    if (data != nullptr && size == nullptr) return ERROR_INVALID_PARAMETER;
    const auto needed = (DWORD) ((answer.size() + 1) * sizeof (wchar_t));
    const DWORD room = size != nullptr ? *size : 0;
    if (type != nullptr) *type = REG_SZ;
    if (size != nullptr) *size = needed;
    if (data == nullptr) return ERROR_SUCCESS;
    if (room < needed) return ERROR_MORE_DATA;
    std::memcpy (data, answer.c_str(), needed);
    return ERROR_SUCCESS;
}

// advapi32's registry functions only jump through a pointer to the real ones. Returns that pointer's place, or null if
// this Windows does it differently.
inline void** jumpTarget (const char* function)
{
    const HMODULE advapi = GetModuleHandleW (L"advapi32.dll");
    auto* code = advapi != nullptr ? (BYTE*) GetProcAddress (advapi, function) : nullptr;
    if (code == nullptr) return nullptr;
    if (*code == 0x48) ++code; // REX.W jmp
    if (code[0] != 0xff || code[1] != 0x25) return nullptr;
    int offset = 0;
    std::memcpy (&offset, code + 2, sizeof (offset));
    return (void**) (code + 6 + offset);
}

inline bool swap (void** place, void* target)
{
    DWORD old = 0;
    if (! VirtualProtect (place, sizeof (void*), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer (place, target);
    VirtualProtect (place, sizeof (void*), old, &old);
    return true;
}

// Answers the value with this engine path from now on. It can't end after the plugin has loaded: FLEX and Patcher ask
// again later. The DLL this is in therefore stays loaded.
inline bool redirect (const std::filesystem::path& engine)
{
    void** const open = jumpTarget ("RegOpenKeyExW");
    void** const query = jumpTarget ("RegQueryValueExW");
    HMODULE self = nullptr;
    if (open == nullptr || query == nullptr
        || ! GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                 (LPCWSTR) (void*) &queryValue, &self)) return false;
    answer = engine.wstring();
    realOpenKey = (OpenKeyFn) *open;
    realQueryValue = (QueryValueFn) *query;
    return swap (query, (void*) &queryValue) && swap (open, (void*) &openKey);
}

// Called before an FL plugin's DLL is loaded. Returns what was done, for the log; empty if all is well.
inline std::string ensure (const std::filesystem::path& flInstallDir)
{
    static std::mutex mutex;
    static bool done = false;
    const std::lock_guard lock (mutex);
    const auto engine = flInstallDir / "FLEngine_x64.dll";
    if (done || usable (registered())) return {};
    if (! usable (engine)) return "FL Studio's shared files are missing: its Shared folder has no QuickFontCache_x64.dll";
    done = true;
    return redirect (engine) ? "the registry has no usable path to FL Studio's engine; using the folder found instead"
                             : "the registry has no usable path to FL Studio's engine, and it couldn't be replaced";
}
} // namespace fruitcase::flhost::enginepath
