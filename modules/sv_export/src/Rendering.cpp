#include "sv/export/Rendering.h"

#include "sv/core/Hash.h"
#include "sv/core/Json.h"

namespace sv::exp {

contracts::RenderSettings renderSettingsFor (const OutputFormat& f)
{
    contracts::RenderSettings s;
    s.sampleRate = f.sampleRate;
    s.bitDepth = f.bitDepth;
    s.floatOutput = f.isFloat;
    s.channels = f.channels;
    s.ditherMode = f.dither;
    s.format = f.container;
    return s;
}

std::string settingsHashStandIn (const contracts::RenderSettings& s)
{
    json::Value v = json::Value::object();
    v.set ("method", "sv-export-settings-standin/0");
    v.set ("sample_rate", s.sampleRate);
    v.set ("bit_depth", s.bitDepth);
    v.set ("float", s.floatOutput);
    v.set ("channels", s.channels);
    v.set ("dither", s.ditherMode);
    v.set ("format", s.format);
    return sha256Hex (json::write (v, true));
}

contracts::RenderKey renderKeyFor (const PlannedItem& p, const contracts::RenderSettings& s, const RenderKeyInputs& in)
{
    const bool isVirtual = p.info.ref.kind == ItemRef::Kind::virtualSample;
    return { p.info.sourcePcmHash, isVirtual ? p.info.recipeHash : std::string (contracts::conversionOnlyRecipeHash),
             in.settingsHash ? in.settingsHash (s) : settingsHashStandIn (s), in.rendererVersion };
}

RenderingItemSource::RenderingItemSource (ExportFs& fs, contracts::RenderCache& cache, contracts::Renderer& r, RenderKeyInputs keys,
                                          PcmOpener openPcm, RecipeLookup recipes, AudioTarget target, std::string jobId,
                                          const contracts::CancelToken* cancel)
    : fs_ (fs), cache_ (cache), renderer_ (r), keys_ (std::move (keys)), openPcm_ (std::move (openPcm)), recipes_ (std::move (recipes)),
      target_ (std::move (target)), owner_ { contracts::PinOwner::Kind::exportJob, std::move (jobId) }, cancel_ (cancel) {}

RenderingItemSource::~RenderingItemSource() { releasePins(); }

void RenderingItemSource::releasePins() { (void) cache_.releaseOwner (owner_); }

Result<std::unique_ptr<InputFile>> RenderingItemSource::open (const PlannedItem& p)
{
    if (! p.info.online) return fail (errc::sourceMissing, "source is offline");
    if (p.method == PlannedItem::Method::copy) return fs_.openRead (p.info.sourcePath);
    if (! contracts::isHashText (p.info.sourcePcmHash))
        return fail (errc::sourceChanged, "no PCM hash (C1 hash text) to key the render on");
    const bool isVirtual = p.info.ref.kind == ItemRef::Kind::virtualSample;
    const recipe::Recipe* recipe = nullptr;
    if (isVirtual)
    {
        recipe = recipes_ ? recipes_ (p.info) : nullptr;
        if (recipe == nullptr) return fail (errc::recipeUnavailable, "no recipe for virtual sample '" + p.info.name + "'");
    }
    if (! openPcm_) return fail (errc::renderUnavailable, "no C1 source opener");
    const auto settings = renderSettingsFor (outputFormatFor (p, target_));
    const auto key = renderKeyFor (p, settings, keys_);
    const contracts::CancelToken& cancel = cancel_ ? *cancel_ : never_;
    auto entry = cache_.acquire (key, contracts::CacheArea::cache, owner_, [&] (const std::filesystem::path& dir) -> Result<contracts::RenderResult>
    {
        ++renders_;
        auto source = openPcm_ (p.info);
        if (! source) return source.error();
        if ((*source)->info().pcmHash != p.info.sourcePcmHash)
            return fail (errc::sourceChanged, "the source's PCM hash " + (*source)->info().pcmHash + " differs from the catalogue's " + p.info.sourcePcmHash);
        return isVirtual ? renderer_.render (**source, *recipe, settings, dir, cancel)
                         : renderer_.convert (**source, settings, dir, cancel);
    });
    if (! entry) return entry.error();
    return fs_.openRead (entry->file);   // pinned for this job, so it cannot be evicted while it is copied
}

} // namespace sv::exp
