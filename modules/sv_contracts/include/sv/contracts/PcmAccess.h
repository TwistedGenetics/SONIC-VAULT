#pragma once
// Contract C1, pcm-access/1.2: exact, random-access PCM for precise editing, analysis and rendering.
// Provider: the lead (sv_audio_io: sv::audio::PcmReader, a file-backed PcmSource). Consumers: Streams C,
// D, E, F. See docs/architecture/INTEGRATION-CONTRACTS.md (C1) for the version history.
//
// Guarantees of every PcmSource:
// - Exact frames. read(start, count) returns the frames [start, start + n) as float32, one buffer per
//   channel, exactly as a sequential decode of the whole source from its first frame produces them
//   (bit for bit; no dither, clipping, resampling or normalisation). n = min(count, frames - start).
// - Never the waveform overview cache. A source reads the audio itself; the quantised overview levels
//   (sv_waveform) are for drawing only and are never a source for editing, analysis or rendering.
// - info() is fixed for the life of the source and describes exactly what read() returns: `frames` is
//   the decoded length (not a header's claim), and `pcmHash` is the canonical PCM hash of those frames.
// - Decoder provenance (1.2). `decoder` names the decoder and its version that produced the frames
//   (for example "dr_wav/0.14.7"), as the scanner records it with analysis results; it is empty only for
//   a source with no file decoder (in memory, rendered). Stored derived data (embeddings, features)
//   records it beside the PCM hash (Review 02).
// - Read-only. A source opens its file read-only, and never writes to it, renames it or sets its attributes.
// - Thread safety: read() may be called from several threads on one instance (the provider serialises
//   it internally). It may lock, allocate and do file I/O, so it is never called on the audio thread.
// - Errors (sv::Error::code): read_range (start < 0, count < 0 or start > frames; nothing is written to
//   the buffers), read_error (decoding or I/O failed), source_changed (the file was modified after the
//   source was opened, so its frames may no longer match info()).
//   Platform note: on Windows the sv_audio_io decoders open files with _wfopen_s, which shares no
//   access, so while a provider holds a file open no other program can write to it (the writer gets a
//   sharing violation) and source_changed cannot occur for that file. A provider that keeps the decoded
//   frames in memory never reads the file again and never reports source_changed.
//
// This header includes no file-system header, so the pure render core (sv_render, SHARED-ARCHITECTURE
// §3 rule 1) may depend on it. Header-only; depends only on sv_core's Result.
#include "sv/contracts/SampleMetadata.h"
#include "sv/core/Result.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace sv::contracts {

inline constexpr const char* pcmAccessContractVersion = "pcm-access/1.2";

// ---- identity hashes ------------------------------------------------------------------------------
//
// Both hashes are xxh3-128 (XXH3_128bits, seed 0), written as text: "xxh3-128:" followed by the
// 32 lower-case hex digits of the 16-byte canonical (big-endian) digest. The same 16 bytes are stored
// in sample_files.content_hash and sample_files.audio_hash; the same text is the recipe schema's
// source.audio_hash form (doc 09, recipe.schema.json).
//
// contentHash: of the file's bytes, from the first to the last (Phase 1 scanner, `content_hash`).
// pcmHash:     method sv-pcm-f32le/1 (Phase 1 scanner, `audio_hash`): of the ASCII header
//              "sv-pcm-f32le/1:<sample rate>:<channels>" (decimal integers, no padding, no terminator)
//              followed by every decoded frame from the first to the last, channels interleaved, each
//              sample as IEEE-754 binary32 little-endian, exactly as the decoder produced it.
// A change to the file's metadata alone changes contentHash but not pcmHash; a different decoder
// output (a decoder change, a different file) changes pcmHash.

inline constexpr const char* pcmHashMethod = "sv-pcm-f32le/1";
inline constexpr std::string_view hashTextPrefix = "xxh3-128:";
inline constexpr std::size_t hashHexDigits = 32;

/** True for "xxh3-128:" followed by exactly 32 lower-case hex digits. */
constexpr bool isHashText (std::string_view text) noexcept
{
    if (text.size() != hashTextPrefix.size() + hashHexDigits || text.substr (0, hashTextPrefix.size()) != hashTextPrefix) return false;
    for (char c : text.substr (hashTextPrefix.size()))
        if (! ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    return true;
}

/** The 32 hex digits of a hash text (for formats that store bare hex, such as organisation backups
    and export manifests), or an empty view when `text` is not a hash text. */
constexpr std::string_view hashHexOf (std::string_view text) noexcept
{
    return isHashText (text) ? text.substr (hashTextPrefix.size()) : std::string_view();
}

/** "xxh3-128:" + hex, for 32 lower-case hex digits (sv::Hash128::hex()); empty when `hex` is not. */
inline std::string hashText (std::string_view hex)
{
    std::string text (hashTextPrefix);
    text += hex;
    return isHashText (text) ? text : std::string();
}

// ---- the source ---------------------------------------------------------------------------------

struct PcmInfo
{
    int channels = 0;            // >= 1
    double sampleRate = 0;       // Hz; an integer value for every decoder today (the PCM hash header writes it as one)
    std::int64_t frames = 0;     // exact decoded length
    std::string contentHash;     // hash text of the file's bytes; empty for a source with no file (in memory)
    std::string pcmHash;         // hash text, method sv-pcm-f32le/1; never empty
    std::string decoder;         // 1.2: decoder and version, e.g. "dr_wav/0.14.7"; empty for a source with no file decoder
};

/** Error codes of PcmSource::read. */
inline constexpr const char* pcmErrorReadRange = "read_range";
inline constexpr const char* pcmErrorRead = "read_error";
inline constexpr const char* pcmErrorSourceChanged = "source_changed";

class PcmSource
{
public:
    virtual ~PcmSource() = default;
    virtual const PcmInfo& info() const = 0;
    /** Exact frames [start, start + count) as float32 into channels[0 .. info().channels - 1], each with
        room for `count` floats. Returns the number of frames written: min(count, frames - start), so 0
        at the end. */
    virtual Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const = 0;
    /** UTF-8 path of the file this source reads, or empty for a source with no file. For write guards
        only (a renderer refuses to write next to its source); never used to open the file again. */
    virtual std::string sourceFileUtf8() const { return {}; }
    /** The file's own `smpl` chunk, for a conversion that must carry it (SV-ENG-002; additive). None by default. */
    virtual std::optional<SourceSampleChunk> sampleChunk() const { return std::nullopt; }
};

} // namespace sv::contracts
