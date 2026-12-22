#pragma once
// Part of contract C4 (SV-ENG-001, 22 December 2026): what a rendered WAV states about itself. In a header of
// its own because the pure render core uses it and must not see <filesystem> (SHARED-ARCHITECTURE §3 rule 1).
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace sv::contracts {

/** What a rendered WAV states about itself in a `smpl` chunk (SV-ENG-001; additive, defaults write nothing).
    A loop is in frames, end exclusive. The root is the MIDI note the audio sounds at; absent = not known,
    which the file then marks (smplUnknownRootProduct) because the chunk's note field cannot be left out. */
struct SampleMetadata
{
    std::optional<std::pair<std::int64_t, std::int64_t>> loop;
    std::uint32_t loopType = 0;                 // the chunk's own numbers: 0 forward, 1 alternating (ping-pong), 2 backward
    std::uint32_t playCount = 0;                // 0: for ever
    std::optional<std::uint32_t> rootMidi;
    std::uint32_t pitchFraction = 0;            // above rootMidi, in 1/2^32 semitone
    bool empty() const { return ! loop && ! rootMidi; }
    bool operator== (const SampleMetadata&) const = default;
};

/** The `smpl` chunk a source file holds, as it states it and unchecked (SV-ENG-002): a loop may lie outside the
    audio. Frames, first and last included. `note` is absent when the file carries Sonic Vault's "root not stated". */
struct SourceSampleChunk
{
    struct Loop { std::uint32_t type = 0, first = 0, last = 0, playCount = 0; };
    std::vector<Loop> loops;
    std::optional<std::uint32_t> note;
    std::uint32_t pitchFraction = 0;
};

} // namespace sv::contracts
