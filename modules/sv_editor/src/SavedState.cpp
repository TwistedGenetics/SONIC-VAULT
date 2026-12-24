#include "sv/editor/SavedState.h"
#include "sv/core/Hash.h"
#include "sv/db/Database.h"
#include "sv/virtual/Slices.h"
#include <exception>

namespace sv::editor {

InLibrary inLibrary (db::Database& db, std::int64_t id, const std::string& uuid, const recipe::Recipe& recipe, const std::string& recipeHash,
                     const std::vector<SliceMarker>& markers)
{
    using State = InLibrary::State;
    InLibrary out;
    try
    {
        auto s = db.prepare ("SELECT r.hash FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.id = ?1 AND v.uuid = ?2 AND v.trashed_at IS NULL");
        s.bind (1, id).bind (2, uuid);
        if (! s.step()) { out.state = State::gone; return out; }
        const auto h = s.blob (0);
        out.recipeHash = toHex (h.data(), h.size());
        if (out.recipeHash != recipeHash) { out.state = State::otherRecipe; return out; }
        const auto stored = virt::sliceMarkers (db, id);
        if (! stored) { out.recipeHash.clear(); return out; }
        const auto inside = [&] (std::int64_t f) { return f > recipe.region.startFrame && f < recipe.region.endFrame; };
        std::vector<SliceMarker> a, b;
        for (const auto& m : *stored) if (inside (m.startFrame)) a.push_back ({ m.startFrame, m.detector, m.sensitivity, m.strength, std::nullopt });
        for (const auto& m : markers) if (inside (m.frame)) b.push_back ({ m.frame, m.detector, m.sensitivity, m.strength, std::nullopt });
        out.state = a == b ? State::same : State::otherMarkers;
        return out;
    }
    catch (const std::exception&) { return {}; }
}

} // namespace sv::editor
