// The FL Studio folder the user chose: one for all of Fruitcase, kept on this PC, not in projects.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "UiScaleSetting.h"

namespace fruitcase::flfoldersetting
{
inline juce::String get() { return uiscalesetting::open().getValue ("flFolder"); } // empty = find it automatically

inline bool set (const juce::String& folder)
{
    auto file = uiscalesetting::open();
    if (folder.isEmpty()) file.removeValue ("flFolder");
    else file.setValue ("flFolder", folder);
    return file.save();
}
} // namespace fruitcase::flfoldersetting
