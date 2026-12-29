#include "sv/virtual/UndoneSlices.h"
#include "sv/db/Database.h"
#include <algorithm>
#include <map>
#include <set>

namespace sv::virt {
namespace {

struct Found
{
    UndoneSlices what;
    std::size_t last = 0;                      // its last undone step, counted in the order Redo takes them
    std::vector<RowImage> expected;            // the rows its first such step left behind
};

SliceMarker markerOf (const RowImage& row)
{
    SliceMarker m;
    for (const auto& [column, cell] : row)
    {
        const auto real = [&]() -> std::optional<double>
        {
            if (cell.type == Cell::Type::real) return cell.r;
            if (cell.type == Cell::Type::integer) return (double) cell.i;
            return std::nullopt;
        };
        if (column == "start_frame") m.startFrame = cell.i;
        else if (column == "detector") m.detector = cell.s;
        else if (column == "sensitivity") m.sensitivity = real();
        else if (column == "strength") m.strength = real();
        else if (column == "seq") m.seq = cell.i;
        else if (column == "slice_virtual_id" && cell.type == Cell::Type::integer) m.sliceVirtualId = cell.i;
    }
    return m;
}

Result<std::vector<Found>> find (const UndoSession& session, const Organiser& org, std::vector<std::set<std::int64_t>>* touchedBy = nullptr)
{
    auto& db = const_cast<Organiser&> (org).database();
    std::map<std::int64_t, Found> all;
    const auto steps = session.redoSteps();
    for (std::size_t i = 0; i < steps.size(); ++i)
    {
        std::set<std::int64_t> touched;
        if (steps[i])
        {
            auto cs = org.step (*steps[i]);
            if (! cs) return cs.error();
            for (const auto& g : cs->groups)
            {
                if (g.table != "virtual_slices") continue;
                touched.insert (g.virtualId);
                auto [it, isNew] = all.try_emplace (g.virtualId);
                if (isNew) it->second.expected = g.before;
                it->second.last = i;
                it->second.what.markers.clear();
                for (const auto& row : g.after) it->second.what.markers.push_back (markerOf (row));
            }
            for (const auto& r : cs->rows)          // the name of a sample that the undone step had made
                if (r.table == "virtual_samples" && r.after && all.count (r.rowid))
                    for (const auto& [column, cell] : *r.after) if (column == "name") all[r.rowid].what.name = cell.s;
        }
        if (touchedBy != nullptr) touchedBy->push_back (std::move (touched));
    }
    std::vector<Found> out;
    try
    {
        for (auto& [id, f] : all)
        {
            std::set<std::int64_t> now;
            auto q = db.prepare ("SELECT start_frame FROM virtual_slices WHERE virtual_id = ?1");
            q.bind (1, id);
            while (q.step()) now.insert (q.int64 (0));
            auto s = db.prepare ("SELECT name, trashed_at IS NULL FROM virtual_samples WHERE id = ?1");
            s.bind (1, id);
            if (s.step()) { f.what.name = s.text (0); f.what.sampleThere = s.int64 (1) != 0; }
            f.what.virtualId = id;
            f.what.missing = (std::size_t) std::count_if (f.what.markers.begin(), f.what.markers.end(), [&] (const auto& m) { return now.count (m.startFrame) == 0; });
            if (f.what.missing > 0) out.push_back (std::move (f));
        }
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return out;
}

/** Redo up to `last` is only about these samples. */
bool onlyThese (const std::vector<std::set<std::int64_t>>& touchedBy, std::size_t last, const std::set<std::int64_t>& ids)
{
    for (std::size_t i = 0; i <= last; ++i)
        if (touchedBy[i].empty() || std::any_of (touchedBy[i].begin(), touchedBy[i].end(), [&] (auto id) { return ids.count (id) == 0; })) return false;
    return true;
}

const char* const changed = "The slices were changed by something else since they were undone. Nothing was restored.";
} // namespace

Result<std::vector<UndoneSlices>> undoneSlices (const UndoSession& session, const Organiser& org)
{
    std::vector<std::set<std::int64_t>> touchedBy;
    auto found = find (session, org, &touchedBy);
    if (! found) return found.error();
    std::vector<UndoneSlices> out;
    for (auto& f : *found)
    {
        f.what.plainRedo = onlyThese (touchedBy, f.last, { f.what.virtualId });
        out.push_back (std::move (f.what));
    }
    return out;
}

Result<void> restoreUndoneSlices (UndoSession& session, Organiser& org, const WriteGuard& guard)
{
    std::vector<std::set<std::int64_t>> touchedBy;
    auto found = find (session, org, &touchedBy);
    if (! found) return found.error();
    if (found->empty()) return {};
    std::set<std::int64_t> ids;
    std::size_t last = 0;
    for (const auto& f : *found) { ids.insert (f.what.virtualId); last = std::max (last, f.last); }
    if (onlyThese (touchedBy, last, ids)) return session.redoMany (last + 1);

    // An unrelated undone change lies in the way: it stays undone, the markers alone come back.
    RowReader reader (org.database());
    for (const auto& f : *found)
    {
        if (! f.what.sampleThere)
            return fail (errc::notAllowed, "The edited sample \"" + f.what.name + "\" itself was undone, with other changes in between. Use Edit > Redo to bring it back.");
        if (reader.readGroup ("virtual_slices", f.what.virtualId) != f.expected) return fail (errc::conflict, changed);
    }
    return session.organisation ([&]
    {
        return org.batch ("Restore slices", [&]() -> Result<void>
        {
            for (const auto& f : *found) if (auto r = saveSliceMarkers (org, guard, f.what.virtualId, f.what.markers); ! r) return r;
            return {};
        });
    });
}

Result<void> redoUndoneSlices (UndoSession& session, Organiser& org, std::int64_t virtualId)
{
    std::vector<std::set<std::int64_t>> touchedBy;
    auto found = find (session, org, &touchedBy);
    if (! found) return found.error();
    for (const auto& f : *found)
        if (f.what.virtualId == virtualId)
            return onlyThese (touchedBy, f.last, { virtualId }) ? session.redoMany (f.last + 1)
                                                                : Result<void> (fail (errc::notAllowed, "Other undone changes lie in between. Use Edit > Redo."));
    return {};
}

} // namespace sv::virt
