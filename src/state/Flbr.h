// Fruitcase — FLBR plugin-state container. See docs/ARCHITECTURE.md ("State format").
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace fruitcase::state
{

using Bytes = std::vector<std::uint8_t>;
using Tag   = std::array<char, 4>;

struct Chunk
{
    Tag   tag {};
    Bytes data;
};

// An audio file the plugin uses, saved with the project.
struct Sample
{
    std::string name;                  // its path when it was loaded; the plugin asks for it by this name
    std::shared_ptr<const Bytes> file; // the file itself; null if only the path is saved (very big files)
    bool isChannelSample = false;      // the one sample loaded into the plugin (Granulizer), not one it asks for (Slicer)
};

// How far the pitch wheel bends a note, in semitones.
constexpr int kDefaultBendRange = 2, kMaxBendRange = 48;

// Everything Fruitcase persists for one hosted FL plugin.
struct PluginState
{
    std::string pluginId;           // portable identity, e.g. "Sytrus"
    std::string relPath;            // relative to the FL plugin root, '/'-separated (hint)
    std::string absPath;            // where it lived when saved (last-resort hint)
    std::string platform;           // "win-x64", "mac-arm64", ...
    std::vector<std::int32_t> paramMap; // slot index -> hosted parameter index (-1 = unused)
    Bytes data;                     // hosted plugin's own state, opaque
    std::string presetName;         // last loaded/saved FL preset ("" = none); optional PNAM chunk
    int bendRange = kDefaultBendRange; // semitones, 1 to kMaxBendRange; optional PBND chunk
    int modWheelParam = -1;         // hosted parameter the mod wheel moves, -1 = none; optional PMOD chunk
    std::vector<Sample> samples;    // optional, one SMPL chunk each
    std::vector<Chunk> unknownChunks; // chunks from newer writers, preserved on rewrite
    std::uint32_t sourceVersion = 3;  // version the blob was read from
};

constexpr std::uint32_t kCurrentVersion = 3;

// Serialise as FLBR v3.
Bytes write (const PluginState& state);

// Parse FLBR v2 or v3. On failure returns nullopt and, if `error` is given, a reason.
std::optional<PluginState> read (const std::uint8_t* data, std::size_t size, std::string* error = nullptr);

inline std::optional<PluginState> read (const Bytes& b, std::string* error = nullptr)
{
    return read (b.data(), b.size(), error);
}

// "Plugins\\Fruity\\Generators\\Sytrus\\Sytrus_x64.dll" -> "Sytrus"
std::string pluginIdFromPath (const std::string& path);

// The platform tag of the running build.
std::string currentPlatform();

} // namespace fruitcase::state
