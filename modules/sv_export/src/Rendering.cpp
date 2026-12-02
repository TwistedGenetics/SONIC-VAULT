#include "sv/export/Rendering.h"

#include "sv/core/Hash.h"
#include "sv/core/Json.h"

namespace sv::exp {

std::string renderSettingsHash (const OutputFormat& f)
{
    json::Value v = json::Value::object();
    v.set ("container", f.container);
    v.set ("sample_rate", f.sampleRate);
    v.set ("bit_depth", f.bitDepth);
    v.set ("float", f.isFloat);
    v.set ("channels", f.channels);
    v.set ("dither", f.dither);
    return sha256Hex (json::write (v, true));
}

RenderKey renderKeyFor (const PlannedItem& p, const OutputFormat& f, const std::string& rendererVersion)
{
    return { p.info.sourceContentHash, p.info.recipeHash.empty() ? std::string (identityRecipe) : p.info.recipeHash,
             renderSettingsHash (f), rendererVersion };
}

RenderingItemSource::RenderingItemSource (ExportFs& fs, RenderCache& cache, Renderer& r, AudioTarget target, std::string jobId)
    : fs_ (fs), cache_ (cache), renderer_ (r), target_ (std::move (target)), owner_ { PinOwner::Kind::exportJob, std::move (jobId) } {}

RenderingItemSource::~RenderingItemSource() { releasePins(); }

void RenderingItemSource::releasePins() { (void) cache_.releaseOwner (owner_); }

Result<std::unique_ptr<InputFile>> RenderingItemSource::open (const PlannedItem& p)
{
    if (! p.info.online) return Error { errc::sourceMissing, "source is offline" };
    if (p.method == PlannedItem::Method::copy) return fs_.openRead (p.info.sourcePath);
    if (p.info.sourceContentHash.empty()) return Error { errc::sourceChanged, "no content hash to key the render on" };
    const auto format = outputFormatFor (p, target_);
    const auto key = renderKeyFor (p, format, renderer_.version());
    auto entry = cache_.acquire (key, CacheArea::cache, owner_, [&] (const std::filesystem::path& staging)
    {
        ++renders_;
        return renderer_.render (p, format, staging);
    }, format.container);
    if (! entry)
    {
        const auto code = entry.error().code == errc::sourceChanged || entry.error().code == errc::sourceMissing ? entry.error().code : errc::renderFailed;
        return Error { code, entry.error().message };
    }
    return fs_.openRead (entry->file);   // pinned for this job, so it cannot be evicted while it is copied
}

} // namespace sv::exp
