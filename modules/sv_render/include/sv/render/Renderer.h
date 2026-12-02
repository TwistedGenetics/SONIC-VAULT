#pragma once
// Contract render/1.0 (INTEGRATION-CONTRACTS C4): renders a recipe to a file in a given directory.
//
// Deviation from the agreed starting point, for the lead and Stream F to review: render() takes a
// PcmSource (the C1 reader shape: info + exact frame reads) instead of audio::PcmInfo, because the
// info alone cannot produce audio. Until the lead's C1 PcmReader exists, openPcmFile() decodes through
// sv_audio_io (AudioReader) into memory.
//
// Writes: only `outputDirectory`, which must exist and must not lie inside a protected root (the
// registered libraries) or be the source file's own folder. A temporary file in that directory is
// renamed into place, so a cancelled or failed render leaves nothing behind. Sources are opened
// read-only and never written.
#include "sv/render/Encode.h"
#include "sv/render/Render.h"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::render {

struct PcmInfo
{
    int channels = 0;
    double sampleRate = 0;
    std::int64_t frames = 0;
    std::string audioHash;   // canonical PCM hash (pcmAudioHash), "xxh3-128:<hex>"
};

/** Read-only PCM access (contract C1 shape). Not for the audio thread. */
class PcmSource
{
public:
    virtual ~PcmSource() = default;
    virtual const PcmInfo& info() const = 0;
    /** Exact frames [start, start + count) as float32 per channel; returns frames read. */
    virtual Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const = 0;
    /** The file this source reads, when it has one (guards against rendering next to it). */
    virtual std::optional<std::filesystem::path> file() const { return std::nullopt; }
};

/** A source held in memory (tests, the editor's decoded buffer). */
class MemoryPcmSource : public PcmSource
{
public:
    explicit MemoryPcmSource (SourcePcm pcm, std::optional<std::filesystem::path> file = std::nullopt);
    const PcmInfo& info() const override { return info_; }
    Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const override;
    std::optional<std::filesystem::path> file() const override { return file_; }
    const SourcePcm& pcm() const { return pcm_; }
private:
    SourcePcm pcm_;
    PcmInfo info_;
    std::optional<std::filesystem::path> file_;
};

/** Decodes a whole file read-only (sv_audio_io, content sniffing, platform fallback) into memory.
    maxFrames guards memory. */
Result<std::unique_ptr<MemoryPcmSource>> openPcmFile (const std::filesystem::path& file, std::int64_t maxFrames = 48000LL * 60 * 30);

struct RenderResult
{
    RenderKey key;
    std::filesystem::path file;
    std::string outputSha256;
    std::int64_t frames = 0;
    std::optional<std::pair<std::int64_t, std::int64_t>> loop;   // output frames
    EncodeStats stats;
    double truePeak = 0;   // of the float64 render, before word-length conversion (linear)
};

class Renderer
{
public:
    virtual ~Renderer() = default;
    virtual Result<RenderResult> render (const PcmSource& source, const recipe::Recipe&, const RenderSettings&,
                                         const std::filesystem::path& outputDirectory, const CancelToken&) = 0;
};

class FileRenderer : public Renderer
{
public:
    /** protectedRoots: folders the renderer must never write into (registered library roots). */
    explicit FileRenderer (std::vector<std::filesystem::path> protectedRoots = {}, RenderOptions options = {});
    Result<RenderResult> render (const PcmSource& source, const recipe::Recipe&, const RenderSettings&,
                                 const std::filesystem::path& outputDirectory, const CancelToken&) override;
private:
    std::vector<std::filesystem::path> protectedRoots;
    RenderOptions options;
};

} // namespace sv::render
