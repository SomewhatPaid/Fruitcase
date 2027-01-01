// The samples an FL plugin gets from its host (Fruity Granulizer, Fruity Slicer, ...). See docs/SDK.md ("Samples").
// Each one keeps the audio file it came from, byte for byte, so a project can hold the audio itself.
// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace fruitcase::flhost
{

// Decoded audio: interleaved, 1 or 2 channels.
struct AudioData
{
    double sampleRate = 0.0;
    int channels = 0;
    std::vector<float> samples;
    std::size_t frames() const { return channels > 0 ? samples.size() / (std::size_t) channels : 0; }
};

using FileBytes = std::shared_ptr<const std::vector<std::uint8_t>>;

struct SampleFile
{
    std::string name;              // the path as the plugin stores it in its state (FHD_PackDataFile)
    FileBytes file;                // the audio file; null if it's too big to be kept, or missing
    bool isChannelSample = false;  // loaded into the plugin's "channel" (Granulizer), not asked for by name (Slicer)
};

// Files above this aren't saved in the project, only their path.
constexpr std::size_t kMaxKeptSampleBytes = 64u * 1024 * 1024;

// Band-limited sample rate conversion (windowed sinc). Not for the audio thread.
inline AudioData resampled (const AudioData& in, double rate)
{
    if (in.sampleRate <= 0.0 || rate <= 0.0 || std::abs (in.sampleRate - rate) < 1e-6 || in.frames() == 0) return in;
    constexpr double pi = 3.14159265358979323846;
    constexpr int kHalf = 16, kSteps = 512; // zero crossings on each side, table steps between them
    static const auto table = [] {
        std::vector<float> t ((std::size_t) kHalf * kSteps + 2, 0.0f);
        for (int i = 0; i < kHalf * kSteps; ++i)
        {
            const double x = (double) i / kSteps, w = 0.5 + 0.5 * std::cos (pi * x / kHalf);
            t[(std::size_t) i] = (float) ((i == 0 ? 1.0 : std::sin (pi * x) / (pi * x)) * w);
        }
        return t;
    }();

    const double step = in.sampleRate / rate, cutoff = std::min (1.0, 1.0 / step);
    const auto frames = (std::int64_t) in.frames();
    const auto outFrames = std::max<std::int64_t> (1, std::llround ((double) frames / step));
    const int reach = (int) std::ceil (kHalf / cutoff);
    AudioData out { rate, in.channels, std::vector<float> ((std::size_t) (outFrames * in.channels)) };
    for (std::int64_t i = 0; i < outFrames; ++i)
    {
        const double pos = (double) i * step;
        const auto centre = (std::int64_t) pos;
        double sum[2] {};
        for (auto k = std::max<std::int64_t> (0, centre - reach); k <= std::min (frames - 1, centre + reach + 1); ++k)
        {
            const double d = std::abs (pos - (double) k) * cutoff * kSteps;
            const auto at = (std::size_t) d;
            if (at >= (std::size_t) kHalf * kSteps) continue;
            const double g = table[at] + (table[at + 1] - table[at]) * (d - (double) at);
            for (int c = 0; c < in.channels; ++c) sum[c] += g * in.samples[(std::size_t) (k * in.channels + c)];
        }
        for (int c = 0; c < in.channels; ++c) out.samples[(std::size_t) (i * in.channels + c)] = (float) (sum[c] * cutoff);
    }
    return out;
}

class LoadedSample
{
public:
    LoadedSample (SampleFile f, AudioData a) : source (std::move (f)), audio (std::move (a)) {}

    // The audio as the plugin wants it. The memory stays valid as long as this object.
    const void* data (int channels, bool isFloat)
    {
        const std::lock_guard<std::mutex> l (lock);
        auto& f = floats[channels == 2];
        if (f.empty())
        {
            f.resize (audio.frames() * (std::size_t) channels);
            for (std::size_t i = 0; i < audio.frames(); ++i)
            {
                const float a = audio.samples[i * (std::size_t) audio.channels];
                const float b = audio.samples[i * (std::size_t) audio.channels + (std::size_t) audio.channels - 1];
                if (channels == 2) { f[2 * i] = a; f[2 * i + 1] = b; }
                else f[i] = 0.5f * (a + b);
            }
        }
        if (isFloat) return f.data();
        auto& n = ints[channels == 2];
        if (n.empty())
            for (const float x : f) n.push_back ((std::int16_t) std::lround (std::clamp (x, -1.0f, 1.0f) * 32767.0f));
        return n.data();
    }

    const SampleFile source;
    const AudioData audio;
    int channels = 2;        // the format the plugin asked for
    bool isFloat = true;
    bool keepsOwnRate = false;

private:
    std::mutex lock;
    std::array<std::vector<float>, 2> floats;
    std::array<std::vector<std::int16_t>, 2> ints;
};

// One plugin's samples by handle. Any thread.
class SampleBank
{
public:
    using Ptr = std::shared_ptr<LoadedSample>;

    Ptr find (std::intptr_t handle) const
    {
        const std::lock_guard<std::mutex> l (lock);
        const auto it = loaded.find (handle);
        return it == loaded.end() ? nullptr : it->second.now;
    }

    // A known handle gets the new sample, anything else a new handle. The plugin may go on reading the previous
    // sample until it asks for the new data, so that one is kept until the next change.
    std::intptr_t put (std::intptr_t handle, Ptr s)
    {
        const std::lock_guard<std::mutex> l (lock);
        auto it = loaded.find (handle);
        if (it == loaded.end()) it = loaded.emplace (++lastHandle, Entry {}).first;
        it->second.before = std::move (it->second.now);
        it->second.now = std::move (s);
        const auto& f = it->second.now->source;
        if (! f.isChannelSample) byName[key (f)] = f;
        return it->first;
    }

    void close (std::intptr_t handle)
    {
        const std::lock_guard<std::mutex> l (lock);
        loaded.erase (handle);
    }

    // The audio files saved in the project. A plugin asking for one of these paths gets the saved file, so the project
    // sounds the same when the file has changed, moved or never was on this computer.
    void setSaved (std::vector<SampleFile> files)
    {
        const std::lock_guard<std::mutex> l (lock);
        saved.clear();
        for (auto& f : files) { auto k = key (f); saved[std::move (k)] = std::move (f); }
    }
    FileBytes savedFile (const std::string& name) const
    {
        const std::lock_guard<std::mutex> l (lock);
        const auto it = saved.find (lower (name));
        return it == saved.end() ? nullptr : it->second.file;
    }

    bool isKnown (const std::string& name) const
    {
        const std::lock_guard<std::mutex> l (lock);
        return saved.count (lower (name)) != 0 || byName.count (lower (name)) != 0;
    }

    // Slicer copies a sample and closes it at once. Which files its sound needs is known from the paths it has packed
    // while saving its state (FHD_PackDataFile).
    void beginSave()
    {
        const std::lock_guard<std::mutex> l (lock);
        packing.clear();
    }
    void endSave()
    {
        const std::lock_guard<std::mutex> l (lock);
        packed = packing;
    }
    void notePacked (const std::string& name)
    {
        const std::lock_guard<std::mutex> l (lock);
        packing.push_back (lower (name));
    }

    // What belongs in the project: the samples in use, and those that couldn't be loaded here, so that saving on another
    // computer loses nothing.
    std::vector<SampleFile> inUse() const
    {
        const std::lock_guard<std::mutex> l (lock);
        std::map<std::string, SampleFile> all;
        for (const auto& [name, f] : saved) if (std::find (failed.begin(), failed.end(), name) != failed.end()) all[name] = f;
        for (const auto& [name, f] : byName) if (std::find (packed.begin(), packed.end(), name) != packed.end()) all[name] = f;
        for (const auto& [h, e] : loaded) if (e.now) all[key (e.now->source)] = e.now->source;
        std::vector<SampleFile> out;
        for (auto& [name, f] : all) out.push_back (std::move (f));
        return out;
    }
    void noteFailed (const SampleFile& f)
    {
        const std::lock_guard<std::mutex> l (lock);
        failed.push_back (key (f));
        saved.emplace (key (f), f);
    }
    void forgetFailures()
    {
        const std::lock_guard<std::mutex> l (lock);
        failed.clear();
    }

private:
    static std::string lower (std::string s)
    {
        for (auto& c : s) c = (char) std::tolower ((unsigned char) c);
        return s;
    }
    // The channel's sample is apart from those asked for by name ('|' can't be in a path).
    static std::string key (const SampleFile& f) { return (f.isChannelSample ? "|" : "") + lower (f.name); }

    struct Entry { Ptr now, before; };
    mutable std::mutex lock;
    std::map<std::intptr_t, Entry> loaded;
    std::map<std::string, SampleFile> saved, byName; // byName: every file a plugin asked for
    std::vector<std::string> failed, packing, packed;
    std::intptr_t lastHandle = 0;
};

} // namespace fruitcase::flhost
