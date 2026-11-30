#pragma once
// Decoder registry (§4: WAV, AIFF, FLAC, MP3, AAC, M4A, OGG, CAF; extensible). Readers never write:
// files are opened read-only, or read once into memory so the bytes can be hashed (I-1).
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
    std::string decoder;            // 'dr_wav/0.14.7', ... (recorded with analysis results)
};

class AudioReader
{
public:
    virtual ~AudioReader() = default;
    const AudioInfo& info() const { return info_; }
    /** Reads up to `frames` interleaved float frames; returns frames read (0 at the end). */
    virtual std::int64_t read (float* interleaved, std::int64_t frames) = 0;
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
