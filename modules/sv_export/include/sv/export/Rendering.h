#pragma once
// Rendering for export (architecture §4.1; ADR-0026): items planned as `render` go through C4 render/1.1
// into the C6 store, pinned for the job, and are copied from there into the export:
//  - virtual samples: Renderer::render (source, recipe, settings, ...);
//  - originals a target explicitly requires converted: Renderer::convert (source, settings, ...), the
//    conversion-only render (recipeHash "sv-conversion-only/1").
// Copies are untouched: their bytes, and so their rate, depth, channels and metadata, are preserved.
//
// The C6 lookup needs the C4 key before rendering. Two of its four fields come from the provider: the
// settings hash (method sv-render-settings/1, Stream C, not published in the contract) and the renderer
// version (C4's Renderer has no accessor). RenderKeyInputs supplies both; settingsHashStandIn is a
// placeholder that only a matching mock reproduces. With Stream C's renderer, a key formed with the
// stand-in differs from the render's key, and C6 refuses the render (render_mismatch) rather than
// storing it under a wrong key. See the open question in the stream report.
#include "sv/contracts/PcmAccess.h"
#include "sv/contracts/Render.h"
#include "sv/contracts/RenderCache.h"
#include "sv/export/Exporter.h"

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace sv::exp {

/** C4 settings for an output format: rate, depth, float, channels, dither and container. */
contracts::RenderSettings renderSettingsFor (const OutputFormat&);

/** PLACEHOLDER for Stream C's sv-render-settings/1 (canonical settings text, SHA-256). Method name of this
 *  stand-in: "sv-export-settings-standin/0". Not Stream C's method; used until C publishes its function. */
std::string settingsHashStandIn (const contracts::RenderSettings&);

struct RenderKeyInputs
{
    std::string rendererVersion;                                                     // the provider's renderer version
    std::function<std::string (const contracts::RenderSettings&)> settingsHash = settingsHashStandIn;
};

/** The C4 key a render of this item at this format will have. */
contracts::RenderKey renderKeyFor (const PlannedItem&, const contracts::RenderSettings&, const RenderKeyInputs&);

/** Opens an item's source through C1 (at integration: sv::audio::PcmReader::open (info.sourcePath)). */
using PcmOpener = std::function<Result<std::unique_ptr<contracts::PcmSource>> (const ItemInfo&)>;
/** The recipe of a virtual sample (at integration: Stream C's recipe store); nullptr if there is none.
 *  The pointer must stay valid until the export ends. */
using RecipeLookup = std::function<const recipe::Recipe* (const ItemInfo&)>;

/** ItemSource for real exports: copies from the source, renders through C6 and C4. */
class RenderingItemSource final : public ItemSource
{
public:
    RenderingItemSource (ExportFs&, contracts::RenderCache&, contracts::Renderer&, RenderKeyInputs, PcmOpener, RecipeLookup,
                         AudioTarget target, std::string jobId, const contracts::CancelToken* cancel = nullptr);
    ~RenderingItemSource() override;
    /** Errors: the C1, C4 or C6 error, unchanged (source_changed, unsupported_settings, render_mismatch,
     *  cancelled, ...), or source_missing / recipe_unavailable from here. */
    Result<std::unique_ptr<InputFile>> open (const PlannedItem&) override;
    /** Releases the job's cache pins (also done on destruction). */
    void releasePins();
    int rendersRequested() const { return renders_.load(); }

private:
    ExportFs& fs_;
    contracts::RenderCache& cache_;
    contracts::Renderer& renderer_;
    RenderKeyInputs keys_;
    PcmOpener openPcm_;
    RecipeLookup recipes_;
    AudioTarget target_;
    contracts::PinOwner owner_;
    const contracts::CancelToken* cancel_;
    contracts::CancelToken never_;
    std::atomic<int> renders_ { 0 };
};

} // namespace sv::exp
