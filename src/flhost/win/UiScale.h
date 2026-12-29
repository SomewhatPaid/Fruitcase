// The size of the FL plugins' own windows.
// Every FL plugin reads FL Studio's GUI scaling ("Main PPI" and others: 96 = 100 %, 0 = automatic) from
// Software\Image-Line\Shared\General while its DLL loads. While Fruitcase loads a plugin with a chosen size, those values are
// answered with that size, on the loading thread only. The registry itself is never changed.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "EnginePath.h"

namespace fruitcase::flhost::uiscale
{
inline enginepath::QueryValueFn realQueryValue = nullptr;
inline thread_local int answeredPpi = 0; // 0 = not answering

inline LSTATUS WINAPI queryValue (HKEY key, LPCWSTR name, LPDWORD reserved, LPDWORD type, LPBYTE data, LPDWORD size)
{
    const auto isScale = [name] {
        for (const auto* n : { L"Main PPI", L"Popups PPI", L"Toolbars PPI" })
            if (_wcsicmp (name, n) == 0) return true;
        return false;
    };
    if (answeredPpi <= 0 || name == nullptr || ! isScale()) return realQueryValue (key, name, reserved, type, data, size);
    if (data != nullptr && size == nullptr) return ERROR_INVALID_PARAMETER;
    const auto answer = std::to_wstring (answeredPpi);
    const auto needed = (DWORD) ((answer.size() + 1) * sizeof (wchar_t));
    const DWORD room = size != nullptr ? *size : 0;
    if (type != nullptr) *type = REG_SZ;
    if (size != nullptr) *size = needed;
    if (data == nullptr) return ERROR_SUCCESS;
    if (room < needed) return ERROR_MORE_DATA;
    std::memcpy (data, answer.c_str(), needed);
    return ERROR_SUCCESS;
}

// Puts queryValue in place, once. The DLL this is in stays loaded from then on.
inline bool install()
{
    static const bool ok = [] {
        void** const query = enginepath::jumpTarget ("RegQueryValueExW");
        HMODULE self = nullptr;
        if (query == nullptr
            || ! GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                     (LPCWSTR) (void*) &queryValue, &self)) return false;
        realQueryValue = (enginepath::QueryValueFn) *query;
        return enginepath::swap (query, (void*) &queryValue);
    }();
    return ok;
}

// While this exists, FL plugins loaded on this thread get the size. 0 percent = automatic: nothing is answered.
class Scope
{
public:
    explicit Scope (int percent) : before (answeredPpi)
    {
        answeredPpi = percent > 0 && install() ? percent * 96 / 100 : 0;
    }
    ~Scope() { answeredPpi = before; }
    Scope (const Scope&) = delete;
    Scope& operator= (const Scope&) = delete;

private:
    const int before;
};
} // namespace fruitcase::flhost::uiscale
