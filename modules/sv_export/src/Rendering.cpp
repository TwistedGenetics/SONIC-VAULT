#include "sv/export/Rendering.h"
#include "sv/export/RenderCache.h"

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
    s.writeRecipeMetadata = true;   // SV-ENG-001: loop points and root note as the recipe asks (metadata_out)
    return s;
}

contracts::SampleMetadata convertedMetadata (const contracts::PcmSource& source, std::vector<std::string>* notes)
{
    contracts::SampleMetadata m;
    const auto chunk = source.sampleChunk();
    if (! chunk) return m;
    m.rootMidi = chunk->note;
    m.pitchFraction = chunk->pitchFraction;
    if (chunk->loops.empty()) return m;
    const auto& first = chunk->loops.front();
    const bool inside = first.first <= first.last && (std::int64_t) first.last < source.info().frames;
    if (inside)
    {
        m.loop = std::make_pair ((std::int64_t) first.first, (std::int64_t) first.last + 1);
        m.loopType = first.type;
        m.playCount = first.playCount;
    }
    if (notes)
    {
        const auto n = chunk->loops.size();
        if (n > 1) notes->push_back ("The original has " + std::to_string (n) + " loops; "
                                     + (inside ? "only the first was written." : "none was written: the first lies outside its audio."));
        else if (! inside) notes->push_back ("The original's loop lies outside its audio, so it was not written.");
    }
    return m;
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
                                             const contracts::PinOwner& owner, const contracts::CancelToken& cancel, std::atomic<int>* renders,
                                             std::vector<std::string>* notes)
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
    auto* store = dynamic_cast<RenderCache*> (&cache);   // F's own store also records what each render is for
    auto remember = [&] (const contracts::RenderKey& k)
    {
        // The subject maps the entry onto cache_entries (owner_kind, owner_id) in the database mirror. It is
        // bookkeeping: an export never fails because it could not be recorded.
        if (store && ! p.info.unsavedOf) (void) store->setSubject (k, p.info.ref);   // an unsaved sound has no row to point to
    };
    const std::string expectedRecipe = isVirtual ? p.info.recipeHash : std::string (contracts::conversionOnlyRecipeHash);
    auto checkKey = [&] (const contracts::RenderKey& k, const std::string& pcmHash, const std::string& recipeHash) -> Result<void>
    {
        if (k.sourcePcmHash != pcmHash || k.recipeHash != recipeHash)
            return fail (errc::renderMismatch, "the renderer's key names another source or recipe (" + k.sourcePcmHash + ", " + k.recipeHash
                                               + ") than this item's (" + pcmHash + ", " + recipeHash + ")");
        return {};
    };

    // ADR-0030: a virtual sample whose output rate is not its source's is rendered in two steps through C4:
    // render() at the render's own rate in 32-bit float, without dither or word-length reduction, then that
    // render through convert() for rate, word length and dither (dither last). Both are C6 entries pinned
    // for `owner`, each under its own key. Everything else is one render() or convert() call, as before.
    const bool twoStep = isVirtual && settings.sampleRate > 0 && settings.sampleRate != (double) pcm.sampleRate;
    contracts::RenderSettings first = settings;
    // SV-ENG-002: an original that is only converted keeps what its own smpl chunk states (an edited sound states
    // what its recipe holds). Read before the lookup, so the notes are the same when the conversion is a cached one.
    if (! isVirtual) first.metadata = convertedMetadata (*source, notes);
    else if (! twoStep) first.sourceRoot = p.info.sourceRoot;   // D-59: the source's root, where the recipe holds none
    if (twoStep)
    {
        first.sampleRate = 0;          // as rendered: the source's rate (C4)
        first.channels = 0;            // as rendered: the recipe's channels; any channel change is convert()'s
        first.floatOutput = true;
        first.bitDepth = 32;
        first.ditherMode = "none";
        first.writeRecipeMetadata = false;   // an intermediate file; the second step writes them, mapped to its rate
    }
    // The key from the renderer (C4 1.2), never formed here. A 1.1 renderer answers unsupported_operation,
    // and that is this item's error.
    auto key = isVirtual ? renderer.keyFor (pcm, *recipe, first) : renderer.conversionKeyFor (pcm, first);
    if (! key) return key.error();
    if (auto ok = checkKey (*key, pcm.pcmHash, expectedRecipe); ! ok) return ok.error();
    // On a miss C6 calls this, and checks that the render's key is the one looked up (render_mismatch).
    auto entry = cache.acquire (*key, contracts::CacheArea::cache, owner, [&] (const std::filesystem::path& dir) -> Result<contracts::RenderResult>
    {
        if (renders) ++*renders;
        if (! isVirtual) return renderer.convert (*source, first, dir, cancel);
        auto made = renderer.render (*source, *recipe, first, dir, cancel);
        if (made && ! twoStep && made->metadataNotWritten)   // never silently (SV-ENG-001)
            return fail (errc::renderMismatch, "the render does not carry the loop points or root note its recipe asks for");
        return made;
    });
    if (! entry) return entry;
    remember (*key);
    if (! twoStep) return entry;

    // The second step reads the first render through C1, like any source; it stays pinned for `owner`, so
    // it cannot be evicted meanwhile. Its PCM hash is what the conversion is keyed on.
    ItemInfo rendered = p.info;
    rendered.sourcePath = entry->file;
    rendered.container = "wav";
    auto openedRender = openPcm (rendered);
    if (! openedRender) return openedRender.error();
    const std::unique_ptr<contracts::PcmSource> firstPcm = std::move (*openedRender);
    const auto& firstInfo = firstPcm->info();
    contracts::RenderSettings second = settings;
    second.metadata = renderer.recipeMetadata (*recipe, p.info.sourceRoot);   // from the recipe, not the first render: that may be a cached one
    auto key2 = renderer.conversionKeyFor (firstInfo, second);
    if (! key2) return key2.error();
    if (auto ok = checkKey (*key2, firstInfo.pcmHash, contracts::conversionOnlyRecipeHash); ! ok) return ok.error();
    auto converted = cache.acquire (*key2, contracts::CacheArea::cache, owner, [&] (const std::filesystem::path& dir) -> Result<contracts::RenderResult>
    {
        if (renders) ++*renders;
        return renderer.convert (*firstPcm, second, dir, cancel);
    });
    if (! converted) return converted;
    remember (*key2);
    return converted;
}

std::vector<std::string> RenderingItemSource::notesFor (const PlannedItem& p) const
{
    const auto it = notes_.find (p.index);
    return it == notes_.end() ? std::vector<std::string>() : it->second;
}

Result<std::unique_ptr<InputFile>> RenderingItemSource::open (const PlannedItem& p)
{
    if (! p.info.online) return fail (errc::sourceMissing, "source is offline");
    if (p.method == PlannedItem::Method::copy) return fs_.openRead (p.info.sourcePath);
    const contracts::CancelToken& cancel = cancel_ ? *cancel_ : never_;
    auto& notes = notes_[p.index];
    notes.clear();
    auto entry = renderToCache (p, target_, cache_, renderer_, openPcm_, recipes_, owner_, cancel, &renders_, &notes);
    if (! entry) return entry.error();
    return fs_.openRead (entry->file);   // pinned for this job, so it cannot be evicted while it is copied
}

} // namespace sv::exp
