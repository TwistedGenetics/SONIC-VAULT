#include "sv/export/Rendering.h"

#include "sv/core/Hash.h"
#include "sv/core/Json.h"

#include <fstream>
#include <iterator>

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
    return { p.info.sourcePcmHash, p.info.recipeHash.empty() ? std::string (identityRecipe) : p.info.recipeHash,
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
    if (! contracts::isHashText (p.info.sourcePcmHash)) return Error { errc::sourceChanged, "no PCM hash (C1 hash text) to key the render on" };
    const auto format = outputFormatFor (p, target_);
    const auto key = renderKeyFor (p, format, renderer_.version());
    auto entry = cache_.acquire (key, CacheArea::cache, owner_, [&] (const std::filesystem::path& dir) -> Result<RenderResult>
    {
        ++renders_;
        const auto file = dir / (contracts::renderKeyDigest (key) + "." + format.container);
        if (auto s = renderer_.render (p, format, file); ! s.ok()) return s.error();
        std::ifstream in (file, std::ios::binary);
        std::string bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
        RenderResult r;
        r.key = key;
        r.file = file;
        r.outputSha256 = sha256Hex (bytes);
        return r;
    });
    if (! entry)
    {
        const auto& code = entry.error().code;
        return Error { code == errc::sourceChanged || code == errc::sourceMissing ? code : std::string (errc::renderFailed), entry.error().message };
    }
    return fs_.openRead (entry->file);   // pinned for this job, so it cannot be evicted while it is copied
}

} // namespace sv::exp
