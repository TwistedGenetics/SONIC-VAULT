#pragma once
// Part of contract C4 (SV-ENG-001, 22 December 2026): what a rendered WAV states about itself. In a header of
// its own because the pure render core uses it and must not see <filesystem> (SHARED-ARCHITECTURE §3 rule 1).
#include <cstdint>
#include <optional>
#include <utility>

namespace sv::contracts {

/** What a rendered WAV states about itself in a `smpl` chunk (SV-ENG-001; additive, defaults write nothing).
    A loop is in frames, end exclusive. The root is the MIDI note the audio sounds at; absent = not known,
    which the file then marks (smplUnknownRootProduct) because the chunk's note field cannot be left out. */
struct SampleMetadata
{
    std::optional<std::pair<std::int64_t, std::int64_t>> loop;
    bool pingPong = false;
    std::optional<int> rootMidi;
    bool empty() const { return ! loop && ! rootMidi; }
    bool operator== (const SampleMetadata&) const = default;
};

} // namespace sv::contracts
