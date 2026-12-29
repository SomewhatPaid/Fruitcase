// SPDX-License-Identifier: AGPL-3.0-or-later
// The size an FL plugin wants its window to have (FPD_WindowMinMax). The host has to ask for it and resize the window:
// FLEX only lays itself out for its "Double column" list and leaves the window as it was. See docs/SDK.md.
#pragma once

#include <algorithm>

namespace fruitcase::flhost::windowlimits
{
struct Size
{
    int w = 0, h = 0;
    bool operator== (const Size&) const = default;
};

struct Limits
{
    int minW = 0, minH = 0, maxW = 0, maxH = 0; // as the plugin fills in the SDK's PRect
    bool operator== (const Limits&) const = default;
};

// A window below the minimum always grows, or part of the plugin is cut off. It shrinks to the maximum only when the
// limits changed while it was open: a few plugins (Dashboard, PitchHiker) open larger than the maximum they give.
inline Size fit (Size now, const Limits& limits, bool limitsChanged)
{
    const auto axis = [limitsChanged] (int size, int lo, int hi) {
        if (lo <= 0 || hi < lo) return size; // no answer
        return limitsChanged ? std::clamp (size, lo, hi) : std::max (size, lo);
    };
    return { axis (now.w, limits.minW, limits.maxW), axis (now.h, limits.minH, limits.maxH) };
}
} // namespace fruitcase::flhost::windowlimits
