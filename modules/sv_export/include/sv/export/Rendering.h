#pragma once
// Rendering for export (architecture §4.1): items planned as `render` (virtual samples, and originals the
// target explicitly requires converted) are rendered through C4 into the C6 cache, pinned for the job,
// and copied from there into the export. Copies are untouched: their bytes, and so their rate, depth,
// channels and metadata, are preserved.
#include "sv/export/Exporter.h"
#include "sv/export/RenderCache.h"

#include <atomic>
#include <string>

namespace sv::exp {

/** Recipe hash used for a conversion-only render of an original (no recipe). */
inline constexpr const char* identityRecipe = "identity";

std::string renderSettingsHash (const OutputFormat&);
RenderKey renderKeyFor (const PlannedItem&, const OutputFormat&, const std::string& rendererVersion);

/** Mirror of C4 `render/1.0` until sv_contracts is on develop (the lead adds the conversion-only path). */
class Renderer
{
public:
    virtual ~Renderer() = default;
    virtual std::string version() const = 0;
    /** Writes the item, rendered (or converted) at `format`, to `outFile`. Verifies the source's content
     *  hash first (errc::sourceChanged / sourceMissing). */
    virtual Result<void> render (const PlannedItem&, const OutputFormat&, const std::filesystem::path& outFile) = 0;
};

/** ItemSource for real exports: copies from the source, renders through the cache. */
class RenderingItemSource final : public ItemSource
{
public:
    RenderingItemSource (ExportFs&, RenderCache&, Renderer&, AudioTarget target, std::string jobId);
    ~RenderingItemSource() override;
    Result<std::unique_ptr<InputFile>> open (const PlannedItem&) override;
    /** Releases the job's cache pins (also done on destruction). */
    void releasePins();
    int rendersPerformed() const { return renders_.load(); }

private:
    ExportFs& fs_;
    RenderCache& cache_;
    Renderer& renderer_;
    AudioTarget target_;
    PinOwner owner_;
    std::atomic<int> renders_ { 0 };
};

} // namespace sv::exp
