#pragma once
// Rendering for export (architecture §4.1; ADR-0026): items planned as `render` go through C4 render/1.2
// into the C6 store, pinned for the job, and are copied from there into the export:
//  - virtual samples: Renderer::render (source, recipe, settings, ...);
//  - originals a target explicitly requires converted: Renderer::convert (source, settings, ...), the
//    conversion-only render (recipeHash "sv-conversion-only/1").
// Copies are untouched: their bytes, and so their rate, depth, channels and metadata, are preserved.
//
// The key comes from the renderer, before rendering (C4 1.2): the source is opened through C1, its PCM
// hash checked against the catalogue's, and Renderer::keyFor (virtual samples) or conversionKeyFor
// (conversions) gives the key C6 looks up. Nothing else forms a key. A renderer that cannot give one (a
// 1.1 provider: unsupported_operation) fails the item with that error: nothing is rendered, stored or
// served. The source is decoded once per rendered item and export, also on a cache hit (C1 opens by
// decoding): a hit saves the render, and the export never serves a render of a source that changed.
#include "sv/contracts/PcmAccess.h"
#include "sv/contracts/Render.h"
#include "sv/contracts/RenderCache.h"
#include "sv/export/Exporter.h"

#include <atomic>
#include <map>
#include <functional>
#include <memory>
#include <string>

namespace sv::exp {

/** C4 settings for an output format: rate, depth, float, channels, dither and container. */
contracts::RenderSettings renderSettingsFor (const OutputFormat&);

/** Opens an item's source through C1 (at integration: sv::audio::PcmReader::open (info.sourcePath)). */
using PcmOpener = std::function<Result<std::unique_ptr<contracts::PcmSource>> (const ItemInfo&)>;
/** The recipe of a virtual sample (at integration: Stream C's recipe store); nullptr if there is none.
 *  The pointer must stay valid until the export ends. */
using RecipeLookup = std::function<const recipe::Recipe* (const ItemInfo&)>;

/** A `render` item through C4 into the C6 cache area, pinned for `owner`: the source opened through C1 and
 *  checked against the catalogue, the key from the renderer first, then the lookup (and the render on a
 *  miss). Shared by export (RenderingItemSource) and previews (PreviewService). `renders` counts the
 *  renders actually made (both steps of a two-step render), if given. Errors as RenderingItemSource::open.
 *
 *  ADR-0030: a virtual sample whose output rate differs from its source's is rendered in two steps:
 *  render() at the render's own rate in 32-bit float, with no dither and no word-length reduction; then
 *  that render, read back through `openPcm` (with sourcePath set to the cached file), through convert()
 *  for rate, word length and dither. Both entries are pinned for `owner` under their own keys.
 *  When `cache` is Stream F's RenderCache, each entry's subject (the item's ItemRef) is recorded for the
 *  database mirror (CacheMirror.h). */
Result<contracts::CacheEntry> renderToCache (const PlannedItem&, const AudioTarget&, contracts::RenderCache&, contracts::Renderer&,
                                             const PcmOpener&, const RecipeLookup&, const contracts::PinOwner&,
                                             const contracts::CancelToken&, std::atomic<int>* renders = nullptr,
                                             std::vector<std::string>* notes = nullptr);

/** What a conversion writes of its source file's own smpl chunk (SV-ENG-002): the note as stated and the first loop
 *  if it lies inside the audio; nothing from the library or from analysis. What is left out is added to `notes`, in
 *  plain words, one sentence each. */
contracts::SampleMetadata convertedMetadata (const contracts::PcmSource&, std::vector<std::string>* notes);

/** ItemSource for real exports: copies from the source, renders through C6 and C4. */
class RenderingItemSource final : public ItemSource
{
public:
    RenderingItemSource (ExportFs&, contracts::RenderCache&, contracts::Renderer&, PcmOpener, RecipeLookup,
                         AudioTarget target, std::string jobId, const contracts::CancelToken* cancel = nullptr);
    ~RenderingItemSource() override;
    /** Errors: the C1, C4 or C6 error, unchanged (source_changed, unsupported_operation from a renderer
     *  that gives no key before rendering, unsupported_settings, render_mismatch, cancelled, ...), or from
     *  here: source_missing, recipe_unavailable, source_changed (the source's PCM hash is not the
     *  catalogue's), render_mismatch (the renderer's key names another source or recipe). */
    Result<std::unique_ptr<InputFile>> open (const PlannedItem&) override;
    std::vector<std::string> notesFor (const PlannedItem&) const override;
    /** Releases the job's cache pins (also done on destruction). */
    void releasePins();
    int rendersRequested() const { return renders_.load(); }

private:
    ExportFs& fs_;
    contracts::RenderCache& cache_;
    contracts::Renderer& renderer_;
    std::map<std::size_t, std::vector<std::string>> notes_;   // by item index, from open()
    PcmOpener openPcm_;
    RecipeLookup recipes_;
    AudioTarget target_;
    contracts::PinOwner owner_;
    const contracts::CancelToken* cancel_;
    contracts::CancelToken never_;
    std::atomic<int> renders_ { 0 };
};

} // namespace sv::exp
