#pragma once
// Decoder registry (§4: WAV, AIFF, FLAC, MP3, AAC, M4A, OGG, CAF; extensible). Readers never write:
// files are opened read-only, or read once into memory so the bytes can be hashed (I-1).
#include "sv/contracts/SampleMetadata.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::audio {

struct AudioInfo
{
    std::string container;          // wav, rf64, w64, aiff, flac, mp3, ogg, m4a, caf, ...
    std::string codec;              // pcm_s16, pcm_s24, pcm_f32, flac, mp3, vorbis, aac, alac, ...
    int sampleRate = 0;
    int channels = 0;
    int bitDepth = 0;               // 0 for lossy codecs
    bool isFloat = false;
    std::int64_t frames = -1;       // -1 when unknown before decoding
    std::optional<int> embeddedRootMidi;      // smpl / inst / acid chunk
    std::optional<double> embeddedBpm;        // acid chunk
    std::optional<bool> embeddedOneShot;      // acid chunk flag
    std::optional<std::string> embeddedLoopJson;   // [{"start":..,"end":..}] from smpl
    std::optional<contracts::SourceSampleChunk> sampleChunk;   // the first smpl chunk, whole and as stated (SV-ENG-002)
    std::string decoder;            // 'dr_wav/0.14.7', ... (recorded with analysis results)
};

/** An upper bound on the frames an MPEG audio stream decodes to (SV-R18), from the first part of the
    file: the Xing/Info or VBRI frame count (scaled up if the file holds more data than it says),
    otherwise the stream's size at its first frame's size for a constant bit rate, otherwise its size
    at the lowest bit rate. `head` is the start of the file (64 KiB after any ID3v2 tag is enough);
    `fileBytes` its total size. -1 if no MPEG audio frame is found. */
std::int64_t mpegFramesUpperBound (const std::uint8_t* head, std::size_t headBytes, std::uint64_t fileBytes);

class AudioReader
{
public:
    virtual ~AudioReader() = default;
    const AudioInfo& info() const { return info_; }
    /** Reads up to `frames` interleaved float frames; returns frames read (0 at the end). */
    virtual std::int64_t read (float* interleaved, std::int64_t frames) = 0;
    /** Adds a note to the decoder description (fallback used, extension mismatch). */
    void annotateDecoder (const std::string& note) { info_.decoder += note; }
    /** At least as many frames as read() will return, or -1 when not known. For playback buffers
        only (SV-R18): it may exceed the decoded length (encoder padding), so it is not the file's
        length and is never used for analysis. Default: the exact length when the header gives one. */
    virtual std::int64_t framesUpperBound() { return info_.frames; }
    /** True when seek() positions the next read() at exactly the frames a sequential read from the
        first frame returns there (contract C1): uncompressed PCM, float, A-law and mu-law WAV/AIFF, and
        FLAC (lossless, so any correct decode of a frame gives the same samples). False for lossy codecs
        and ADPCM, whose seek is approximate or decodes from the start, and for platform decoders. */
    virtual bool seeksExactly() const { return false; }
    /** Positions the next read() at `frame` (0 <= frame <= the decoded length). Only meaningful when
        seeksExactly(); returns false when the decoder could not seek (the position is then undefined). */
    virtual bool seek (std::int64_t frame) { (void) frame; return false; }
protected:
    AudioInfo info_;
};

using Bytes = std::shared_ptr<const std::vector<std::uint8_t>>;

bool isSupportedExtension (std::string_view extensionLowerNoDot);
/** True when a portable decoder can read this format from memory (so the scanner reads the file once). */
bool canDecodeFromMemory (std::string_view extensionLowerNoDot);
std::vector<std::string> supportedExtensions();

/** Decode from bytes already in memory (the scanner hashes the same bytes). */
std::unique_ptr<AudioReader> openMemory (Bytes bytes, std::string_view extensionLowerNoDot, std::string* error);
/** Decode straight from a file (used for very large files and for platform decoders). */
std::unique_ptr<AudioReader> openFile (const std::filesystem::path& file, std::string* error);

// ---- probing and robust opening (SV-R14) ----------------------------------------------------------
/** Container recognised from the first bytes ('wav', 'rf64', 'w64', 'aiff', 'flac', 'ogg', 'mp3',
    'm4a', 'caf'), or empty when the bytes are not a known audio format. Never trusts the extension. */
std::string sniffContainer (const std::uint8_t* head, std::size_t size);
/** True when the file is a cloud placeholder whose contents are not on this Mac (iCloud Drive,
    Dropbox or OneDrive online-only). Reading it would start a download, so the scanner does not. */
bool isCloudPlaceholder (const std::filesystem::path& file);

/** Why a file could not be opened, as a stable code plus a precise, human-readable detail.
    Codes: cloud_placeholder, not_audio, codec_unsupported, truncated, bad_header, read_error, empty,
    decode_error. */
struct OpenFailure { std::string code, detail, attempts; };   // attempts: decoders tried, in order

/** Version of the open-and-decode stage (sniffing, decoders, fallback, failure diagnosis; SV-R22). */
inline constexpr const char* decodeStageVersion = "decode/1.2";

/** What a RIFF/RF64/W64 or AIFF/AIFC header says (format tag or compression type, rate, channels,
    bits, declared data size against the file size), for failure reports. */
OpenFailure diagnoseHeader (const std::filesystem::path& file);

/** Opens by content rather than extension, then falls back to the platform decoder (Core Audio on
    macOS) when the portable decoder cannot read the file. `bytes` may hold the whole file already.
    On failure returns nullptr and fills `failure`. Never writes to the file. */
std::unique_ptr<AudioReader> openRobust (const std::filesystem::path& file, const Bytes* bytes,
                                         std::string_view extensionLowerNoDot, OpenFailure* failure);

/** Reads a whole file into memory, refusing files above maxBytes. */
std::optional<Bytes> readFileBytes (const std::filesystem::path& file, std::uint64_t maxBytes, std::string* error);

struct Decoded
{
    AudioInfo info;
    std::vector<float> samples;     // interleaved
    std::int64_t frames() const { return info.channels > 0 ? (std::int64_t) samples.size() / info.channels : 0; }
};
/** Convenience: decode an entire file (audition loader, tests). maxFrames guards memory. */
std::optional<Decoded> decodeFile (const std::filesystem::path& file, std::string* error,
                                   std::int64_t maxFrames = 48000LL * 60 * 20);

} // namespace sv::audio
