#pragma once
// Contract C1 provider (pcm-access/1.2, sv/contracts/PcmAccess.h): exact, random-access PCM from an
// audio file, for the sample editor, the renderer, analysis and similarity. Never uses the waveform
// overview cache (it reads the file through the decoders below), and never writes to the file.
//
// open() reads the whole file once, read-only:
// - contentHash: xxh3-128 of the file's bytes, as the scanner's sample_files.content_hash;
// - pcmHash and frames: one full decode (the same decoders, content sniffing and Core Audio fallback as
//   the scanner, openRobust), hashed as sv-pcm-f32le/1, as the scanner's sample_files.audio_hash. The
//   format checks and error codes are the scanner's (bad_format, too_long, decode_error, empty, and
//   openRobust's: cloud_placeholder, not_audio, codec_unsupported, truncated, bad_header, read_error).
// The file's size and modification time are taken before and after; if they differ the open fails
// with source_changed, so both hashes describe one version of the file.
//
// read() then serves exact frames in one of three ways (accessMode()):
// - seek:    decoders that seek exactly (uncompressed, float, A-law and mu-law WAV/AIFF; FLAC) seek to
//            the first frame asked for. Memory use is the decoder's own.
// - memory:  other decoders (MP3, Ogg Vorbis, ADPCM, Core Audio formats) keep the PCM decoded at open
//            when it fits in PcmReaderOptions::memoryBudgetBytes; reads then copy from memory and never
//            touch the file again.
// - restart: the documented fallback for longer files from those decoders: a read that starts before
//            the decoder's position reopens the file and decodes forward from the first frame (exact by
//            construction; a backward jump costs a decode from the start). Forward reads continue.
// In seek and restart modes every read() first checks the file's size and modification time against
// those at open and fails with source_changed when they differ. If an exact seek fails at run time the
// reader switches to restart for good.
//
// Thread-safe: read() may be called from several threads (an internal mutex serialises them). It locks,
// allocates and reads files, so never call it on the audio thread.
#include "sv/audio_io/AudioReader.h"
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Result.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace sv::audio {

struct PcmReaderOptions
{
    double maxDurationSeconds = 24 * 3600;           // as the scanner (SV-R02)
    int maxChannels = 32;                            // as the scanner
    std::size_t memoryBudgetBytes = 64ull << 20;     // memory mode limit for decoders without exact seek
};

enum class PcmAccessMode { seek, memory, restart };

class PcmReader final : public contracts::PcmSource
{
public:
    static Result<std::unique_ptr<PcmReader>> open (const std::filesystem::path& file, const PcmReaderOptions& options = {});
    ~PcmReader() override;
    PcmReader (const PcmReader&) = delete;
    PcmReader& operator= (const PcmReader&) = delete;

    const contracts::PcmInfo& info() const override;
    Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const override;
    std::string sourceFileUtf8() const override;
    std::optional<contracts::SourceSampleChunk> sampleChunk() const override { return decoderInfo().sampleChunk; }

    PcmAccessMode accessMode() const;
    /** What the decoder reported at open (container, codec, decoder name and version). */
    const AudioInfo& decoderInfo() const;
    const std::filesystem::path& file() const;

private:
    PcmReader();
    struct State;
    std::unique_ptr<State> s;
};

} // namespace sv::audio
