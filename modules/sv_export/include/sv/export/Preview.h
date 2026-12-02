#pragma once
// Previews (F-22; architecture §10): what an item will sound like as the export writes it, before
// exporting. Engine only; no GUI (no export GUI design is approved).
// - A copy is previewed from its source: the source file itself, read-only, is the preview.
// - A render or a conversion goes through C4 into the C6 cache area, with the key from the renderer first,
//   exactly as export does (renderToCache), pinned for the pack project until released. Export then
//   reuses the same render.
// - A preview never writes into a pack or a library: only C6 writes, and only in its own folders.
#include "sv/export/Rendering.h"

#include <atomic>
#include <filesystem>
#include <optional>
#include <string>

namespace sv::exp {

struct Preview
{
    std::filesystem::path file;                          // to read, never to write: the source, or the cache file
    PlannedItem::Method method = PlannedItem::Method::copy;
    OutputFormat format;                                 // what the export would write
    std::optional<contracts::CacheEntry> cacheEntry;     // renders only
};

class PreviewService
{
public:
    /** `packProjectUuid` names the pins (C6 PinOwner::Kind::packProject). */
    PreviewService (ExportFs&, contracts::RenderCache&, contracts::Renderer&, PcmOpener, RecipeLookup, AudioTarget target,
                    std::string packProjectUuid, const contracts::CancelToken* cancel = nullptr);
    ~PreviewService();   // releases the pins
    /** Errors: source_missing (offline or gone), skipped items (not_found), and every error of renderToCache. */
    Result<Preview> preview (const PlannedItem&);
    /** Releases this project's preview pins; the renders stay in the cache area until evicted. */
    void release();
    int rendersRequested() const { return renders_.load(); }

private:
    ExportFs& fs_;
    contracts::RenderCache& cache_;
    contracts::Renderer& renderer_;
    PcmOpener openPcm_;
    RecipeLookup recipes_;
    AudioTarget target_;
    contracts::PinOwner owner_;
    const contracts::CancelToken* cancel_;
    contracts::CancelToken never_;
    std::atomic<int> renders_ { 0 };
};

} // namespace sv::exp
