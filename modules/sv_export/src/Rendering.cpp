#include "sv/export/Rendering.h"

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

RenderingItemSource::RenderingItemSource (ExportFs& fs, contracts::RenderCache& cache, contracts::Renderer& r,
                                          PcmOpener openPcm, RecipeLookup recipes, AudioTarget target, std::string jobId,
                                          const contracts::CancelToken* cancel)
    : fs_ (fs), cache_ (cache), renderer_ (r), openPcm_ (std::move (openPcm)), recipes_ (std::move (recipes)),
      target_ (std::move (target)), owner_ { contracts::PinOwner::Kind::exportJob, std::move (jobId) }, cancel_ (cancel) {}

RenderingItemSource::~RenderingItemSource() { releasePins(); }

void RenderingItemSource::releasePins() { (void) cache_.releaseOwner (owner_); }

Result<contracts::CacheEntry> renderToCache (const PlannedItem& p, const AudioTarget& target, contracts::RenderCache& cache,
                                             contracts::Renderer& renderer, const PcmOpener& openPcm, const RecipeLookup& recipes,
                                             const contracts::PinOwner& owner, const contracts::CancelToken& cancel, std::atomic<int>* renders)
{
    if (! p.info.online) return fail (errc::sourceMissing, "source is offline");
    if (! contracts::isHashText (p.info.sourcePcmHash))
        return fail (errc::sourceChanged, "no PCM hash (C1 hash text) to key the render on");
    const bool isVirtual = p.info.ref.kind == ItemRef::Kind::virtualSample;
    const recipe::Recipe* recipe = nullptr;
    if (isVirtual)
    {
        recipe = recipes ? recipes (p.info) : nullptr;
        if (recipe == nullptr) return fail (errc::recipeUnavailable, "no recipe for virtual sample '" + p.info.name + "'");
    }
    if (! openPcm) return fail (errc::renderUnavailable, "no C1 source opener");
    // The source first: its PcmInfo is what the renderer keys on, and a source whose PCM is no longer the
    // catalogue's is caught here, before any lookup, so no render of other audio is ever served.
    auto opened = openPcm (p.info);
    if (! opened) return opened.error();
    const std::unique_ptr<contracts::PcmSource> source = std::move (*opened);
    const auto& pcm = source->info();
    if (pcm.pcmHash != p.info.sourcePcmHash)
        return fail (errc::sourceChanged, "the source's PCM hash " + pcm.pcmHash + " differs from the catalogue's " + p.info.sourcePcmHash);
    const auto settings = renderSettingsFor (outputFormatFor (p, target));
    // The key from the renderer (C4 1.2), never formed here. A 1.1 renderer answers unsupported_operation,
    // and that is this item's error.
    auto key = isVirtual ? renderer.keyFor (pcm, *recipe, settings) : renderer.conversionKeyFor (pcm, settings);
    if (! key) return key.error();
    const std::string expectedRecipe = isVirtual ? p.info.recipeHash : std::string (contracts::conversionOnlyRecipeHash);
    if (key->sourcePcmHash != pcm.pcmHash || key->recipeHash != expectedRecipe)
        return fail (errc::renderMismatch, "the renderer's key names another source or recipe (" + key->sourcePcmHash + ", " + key->recipeHash
                                           + ") than this item's (" + pcm.pcmHash + ", " + expectedRecipe + ")");
    // On a miss C6 calls this, and checks that the render's key is the one looked up (render_mismatch).
    return cache.acquire (*key, contracts::CacheArea::cache, owner, [&] (const std::filesystem::path& dir) -> Result<contracts::RenderResult>
    {
        if (renders) ++*renders;
        return isVirtual ? renderer.render (*source, *recipe, settings, dir, cancel)
                         : renderer.convert (*source, settings, dir, cancel);
    });
}

Result<std::unique_ptr<InputFile>> RenderingItemSource::open (const PlannedItem& p)
{
    if (! p.info.online) return fail (errc::sourceMissing, "source is offline");
    if (p.method == PlannedItem::Method::copy) return fs_.openRead (p.info.sourcePath);
    const contracts::CancelToken& cancel = cancel_ ? *cancel_ : never_;
    auto entry = renderToCache (p, target_, cache_, renderer_, openPcm_, recipes_, owner_, cancel, &renders_);
    if (! entry) return entry.error();
    return fs_.openRead (entry->file);   // pinned for this job, so it cannot be evicted while it is copied
}

} // namespace sv::exp
