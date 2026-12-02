#include "sv/export/Preview.h"

namespace sv::exp {

PreviewService::PreviewService (ExportFs& fs, contracts::RenderCache& cache, contracts::Renderer& renderer, PcmOpener openPcm,
                                RecipeLookup recipes, AudioTarget target, std::string packProjectUuid, const contracts::CancelToken* cancel)
    : fs_ (fs), cache_ (cache), renderer_ (renderer), openPcm_ (std::move (openPcm)), recipes_ (std::move (recipes)), target_ (std::move (target)),
      owner_ { contracts::PinOwner::Kind::packProject, std::move (packProjectUuid) }, cancel_ (cancel) {}

PreviewService::~PreviewService() { release(); }

void PreviewService::release() { (void) cache_.releaseOwner (owner_); }

Result<Preview> PreviewService::preview (const PlannedItem& p)
{
    if (p.skipped) return fail (errc::notFound, "'" + p.info.name + "' is not in the export: " + p.skipReason);
    Preview out;
    out.method = p.method;
    out.format = outputFormatFor (p, target_);
    if (p.method == PlannedItem::Method::copy)
    {
        if (! p.info.online) return fail (errc::sourceMissing, "source is offline");
        if (! fs_.exists (p.info.sourcePath)) return fail (errc::sourceMissing, "the source is not at " + pathToUtf8 (p.info.sourcePath));
        out.file = p.info.sourcePath;
        return out;
    }
    auto entry = renderToCache (p, target_, cache_, renderer_, openPcm_, recipes_, owner_, cancel_ ? *cancel_ : never_, &renders_);
    if (! entry) return entry.error();
    out.file = entry->file;
    out.cacheEntry = *entry;
    return out;
}

} // namespace sv::exp
