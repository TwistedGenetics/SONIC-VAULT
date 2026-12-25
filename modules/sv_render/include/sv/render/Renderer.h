#pragma once
// The file-output adapter: contract render/1.2 (sv/contracts/Render.h, INTEGRATION-CONTRACTS C4). The
// only part of sv_render that touches the file system (SHARED-ARCHITECTURE §3 rule 1); the core
// (Render.h, Encode.h) has none.
//
// Writes: only `outputDirectory`, which must exist and must not lie inside a protected root (the
// registered libraries) or be the source file's own folder (C1 sourceFileUtf8()). A temporary file in
// that directory is renamed into place, so a cancelled or failed render leaves nothing behind. Sources
// are read through C1 (for files: sv::audio::PcmReader) and never written.
#include "sv/contracts/Render.h"
#include "sv/render/Encode.h"
#include "sv/render/Render.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace sv::render {

// The contract's types, used under their contract names (render/1.2, pcm-access/1.1).
using contracts::CancelToken;
using contracts::PcmInfo;
using contracts::PcmSource;
using contracts::RenderKey;
using contracts::RenderResult;
using contracts::RenderSettings;

/** Fills "as rendered" values (0 sample rate or channels), lower-cases the format, and refuses what
    renderer 0.3.0 cannot do exactly (unsupported_settings): sample-rate or channel conversion, formats
    other than wav, bit depths other than 16/24/32 integer or 32 float, dither other than none/tpdf, dither
    on float output. */
Result<ResolvedSettings> resolveSettings (const RenderSettings&, int renderedRate, int renderedChannels);

/** convert()'s settings (DSP-SPECIFICATIONS §9): "as rendered" means the source's rate and channels; a
    rate change between the export rates and a channel change C -> 1 or 1 -> 2 (proposed methods only, unless channelsByDefault)
    are accepted (checkConversion), then word length, dither and format as resolveSettings. */
Result<ResolvedSettings> resolveConversionSettings (const RenderSettings&, int sourceRate, int sourceChannels, const RenderOptions&);

/** ditherSeedOf (key.sourcePcmHash, key.recipeHash, key.settingsHash): the renderer version is not part
    of the seed, so a dithered render keeps its noise across compatible renderer versions. For a key whose
    settings carry metadata (SV-ENG-001) the renderer seeds from the same settings without it instead. */
std::uint64_t ditherSeed (const RenderKey& key);

/** A C1 source held in memory (tests, the editor's decoded buffer). contentHash is empty (no file);
    pcmHash is computed from the frames. */
class MemoryPcmSource : public contracts::PcmSource
{
public:
    explicit MemoryPcmSource (SourcePcm pcm, std::string sourceFileUtf8 = {});
    const PcmInfo& info() const override { return info_; }
    Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const override;
    std::string sourceFileUtf8() const override { return file_; }
    const SourcePcm& pcm() const { return pcm_; }
private:
    SourcePcm pcm_;
    PcmInfo info_;
    std::string file_;
};

/** What a render measured beyond the contract's RenderResult. */
struct RenderReport
{
    RenderResult result;
    double truePeak = 0;                  // tg.truepeak/1 of the float64 render, before word-length conversion (linear)
    std::vector<std::string> methods;     // method versions used (method-version register)
};

class FileRenderer : public contracts::Renderer
{
public:
    /** protectedRoots: folders the renderer must never write into (registered library roots). */
    explicit FileRenderer (std::vector<std::filesystem::path> protectedRoots = {}, RenderOptions options = {});

    Result<RenderResult> render (const PcmSource& source, const recipe::Recipe&, const RenderSettings&,
                                 const std::filesystem::path& outputDirectory, const CancelToken&) override;
    /** Conversion-only render (DSP-SPECIFICATIONS §9): channel conversion (C -> 1, 1 -> 2; proposed
        tg.channels/1, refused unless proposed methods are enabled or channelsByDefault, §2.1), then sample-rate conversion between
        44.1, 48 and 96 kHz (r8brain), then word length, float output and TPDF dither exactly as in
        render(). Without a rate or channel change the output is what it always was. */
    Result<RenderResult> convert (const PcmSource& source, const RenderSettings&, const std::filesystem::path& outputDirectory,
                                  const CancelToken&) override;
    /** render/1.2: the key render() gives for this source, recipe and settings, without reading audio or
        writing anything. It raises the render's own recipe, source (by PcmInfo) and settings errors, in
        the render's order, and render() takes its key from here, so the two are equal by construction
        (and checked after rendering). The rendered format is known in advance: the source's sample
        rate (repitch keeps it) and channelsOut(recipe). */
    Result<RenderKey> keyFor (const PcmInfo& source, const recipe::Recipe&, const RenderSettings&) const override;
    /** render/1.2: the key convert() gives for this source and these settings; same errors as convert()
        apart from the output folder's. */
    Result<RenderKey> conversionKeyFor (const PcmInfo& source, const RenderSettings&) const override;
    contracts::SampleMetadata recipeMetadata (const recipe::Recipe& r, std::optional<int> sourceRoot = std::nullopt) const override
    { return render::recipeMetadata (r, sourceRoot); }
    /** render() with the measurements of RenderReport. */
    Result<RenderReport> renderWithReport (const PcmSource& source, const recipe::Recipe&, const RenderSettings&,
                                           const std::filesystem::path& outputDirectory, const CancelToken&);

private:
    Result<void> checkOutput (const PcmSource& source, const std::filesystem::path& outputDirectory) const;
    Result<RenderResult> encodeAndWrite (const RenderedAudio& audio, const ResolvedSettings& settings, RenderKey key,
                                         const std::filesystem::path& outputDirectory, const CancelToken&) const;
    std::vector<std::filesystem::path> protectedRoots;
    RenderOptions options;
};

} // namespace sv::render
