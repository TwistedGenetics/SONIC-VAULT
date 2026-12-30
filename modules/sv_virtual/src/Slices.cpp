#include "sv/virtual/Slices.h"
#include "sv/virtual/OrganisationWorker.h"
#include "sv/db/Database.h"
#include "sv/core/Util.h"
#include "sv/recipe/RecipeIO.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>

namespace sv::virt {

namespace {
constexpr const char* markerTable = "virtual_slices";
constexpr const char* historyTable = "virtual_recipe_history";

std::string quote (std::string_view s) { return "“" + std::string (s) + "”"; }

struct Stored
{
    SliceMarker m;
    std::string createdAt;
};

struct Sliced
{
    std::int64_t id = 0, sourceSampleId = 0;
    std::string name;
    bool trashed = false;
};

bool hasMarkerTable (db::Database& db)
{
    return db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'virtual_slices'") > 0;
}

Error noMarkerTable()
{
    return fail (errc::schemaUnsupported, "Slice markers need the library database at schema 13 (migration 13, slice markers).");
}

Result<Sliced> slicedSample (db::Database& db, std::int64_t virtualId)
{
    auto st = db.prepare ("SELECT id, source_sample_id, name, trashed_at IS NOT NULL FROM virtual_samples WHERE id = ?1");
    st.bind (1, virtualId);
    if (! st.step()) return fail (errc::notFound, "No virtual sample with id " + std::to_string (virtualId) + ".");
    return Sliced { st.int64 (0), st.int64 (1), st.text (2), st.int32 (3) != 0 };
}

std::vector<Stored> readStored (db::Database& db, std::int64_t virtualId)
{
    auto st = db.prepare ("SELECT seq, start_frame, detector, sensitivity, strength, slice_virtual_id, created_at FROM virtual_slices"
                          " WHERE virtual_id = ?1 ORDER BY seq");
    st.bind (1, virtualId);
    std::vector<Stored> out;
    while (st.step())
    {
        Stored s;
        s.m.seq = st.int64 (0);
        s.m.startFrame = st.int64 (1);
        s.m.detector = st.text (2);
        s.m.sensitivity = st.optReal (3);
        s.m.strength = st.optReal (4);
        s.m.sliceVirtualId = st.optInt (5);
        s.createdAt = st.text (6);
        out.push_back (std::move (s));
    }
    return out;
}

std::optional<Error> refusedByGuard (const WriteGuard& guard)
{
    if (! guard) return std::nullopt;
    if (auto why = guard()) return fail (errc::notAllowed, *why);
    return std::nullopt;
}

/** The checks every write starts with: the guard (SV-R26), the schema, the sliced sample (not trashed). */
Result<Sliced> writable (Organiser& organiser, const WriteGuard& guard, std::int64_t virtualId)
{
    if (auto refused = refusedByGuard (guard)) return *refused;
    try
    {
        auto& db = organiser.database();
        if (! hasMarkerTable (db)) return noMarkerTable();
        auto s = slicedSample (db, virtualId);
        if (! s) return s.error();
        if (s->trashed) return fail (errc::notAllowed, quote (s->name) + " is in Recently deleted. Put it back before changing its slices.");
        return s;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

bool inUnitRange (const std::optional<double>& v) { return ! v || (std::isfinite (*v) && *v >= 0.0 && *v <= 1.0); }

std::optional<Error> invalidMarker (const SliceMarker& m)
{
    const std::string at = "The slice marker at frame " + std::to_string (m.startFrame);
    if (m.startFrame < 0) return fail (errc::invalidArgument, "A slice marker cannot be at a negative frame (" + std::to_string (m.startFrame) + ").");
    if (! validSliceDetector (m.detector)) return fail (errc::invalidArgument, at + " has an unknown detector " + quote (m.detector) + ".");
    if (! inUnitRange (m.sensitivity)) return fail (errc::invalidArgument, at + " has a sensitivity outside 0 to 1.");
    if (! inUnitRange (m.strength)) return fail (errc::invalidArgument, at + " has a strength outside 0 to 1.");
    return std::nullopt;
}

/** Valid markers in source order, or why not: each marker valid, frames unique, at most maxSliceMarkers. */
Result<std::vector<SliceMarker>> checkedSet (std::vector<SliceMarker> markers)
{
    if (markers.size() > maxSliceMarkers)
        return fail (errc::invalidArgument, std::to_string (markers.size()) + " slice markers are more than " + std::to_string (maxSliceMarkers) + ".");
    for (auto& m : markers)
        if (auto e = invalidMarker (m)) return *e;
    std::stable_sort (markers.begin(), markers.end(), [] (const SliceMarker& a, const SliceMarker& b) { return a.startFrame < b.startFrame; });
    for (std::size_t i = 1; i < markers.size(); ++i)
        if (markers[i].startFrame == markers[i - 1].startFrame)
            return fail (errc::invalidArgument, "Two slice markers are at frame " + std::to_string (markers[i].startFrame) + ".");
    return markers;
}

std::string sliceName (db::Database& db, std::int64_t id)
{
    auto st = db.prepare ("SELECT name FROM virtual_samples WHERE id = ?1");
    st.bind (1, id);
    return st.step() ? st.text (0) : std::string ("virtual sample " + std::to_string (id));
}

/** Replaces every marker of the sample by `next` (in source order; seq renumbered). created_at is kept for
    a frame that had a marker before, so an unchanged set writes identical rows (and records no step). */
Result<void> writeMarkers (db::Database& db, std::int64_t virtualId, const std::vector<Stored>& previous, const std::vector<SliceMarker>& next,
                   const std::map<std::int64_t, std::string>& createdOverride = {})
{
    const auto same = [] (const Stored& a, const SliceMarker& b) { return a.m.startFrame == b.startFrame && a.m.detector == b.detector && a.m.sensitivity == b.sensitivity
                                                                          && a.m.strength == b.strength && a.m.sliceVirtualId == b.sliceVirtualId; };
    if (createdOverride.empty() && std::equal (previous.begin(), previous.end(), next.begin(), next.end(), same)) return {};      // nothing to write
    // the triggers refuse a link to an edit that cannot be read; asked here first, so that the reason names the slice
    for (auto& m : next)
        if (m.sliceVirtualId)
            if (auto reads = linkedRecipeReads (db, *m.sliceVirtualId); ! reads) return reads;
    std::map<std::int64_t, std::string> created;
    for (auto& p : previous) created[p.m.startFrame] = p.createdAt;
    for (auto& [frame, at] : createdOverride) created[frame] = at;
    db.prepare ("DELETE FROM virtual_slices WHERE virtual_id = ?1").bind (1, virtualId).exec();
    auto ins = db.prepare ("INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, sensitivity, strength, slice_virtual_id, created_at)"
                           " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8)");
    const std::string now = nowIso();
    std::int64_t seq = 0;
    for (auto& m : next)
    {
        auto it = created.find (m.startFrame);
        ins.reset();
        ins.bind (1, virtualId).bind (2, seq++).bind (3, m.startFrame).bind (4, m.detector).bindOpt (5, m.sensitivity).bindOpt (6, m.strength)
           .bindOpt (7, m.sliceVirtualId).bind (8, it != created.end() ? it->second : now);
        ins.exec();
    }
    return {};
}

std::int64_t highestId (db::Database& db, const char* table)
{
    return db.scalarInt (std::string ("SELECT COALESCE(max(id), 0) FROM ") + table);
}

/** The recipe row `recipeId` holds exactly `r` (recipes.hash is the SHA-256 of its canonical JSON). */
bool storedRecipeIs (db::Database& db, std::int64_t recipeId, const recipe::Recipe& r)
{
    const auto hash = recipe::recipeHashBytes (r);
    auto st = db.prepare ("SELECT hash FROM recipes WHERE id = ?1");
    st.bind (1, recipeId);
    if (! st.step()) return false;
    const auto stored = st.blob (0);
    return stored.size() == hash.size() && std::equal (hash.begin(), hash.end(), stored.begin());
}

/** Review 09 section 3: only recipes of schema 1.0 go on a slice that a marker points to. */
std::optional<Error> notForASlice (const recipe::Recipe& r)
{
    if (r.schemaVersion == recipe::currentSchemaVersion && ! recipe::usesSchema11 (r)) return std::nullopt;
    return Error { "slice_recipe_version", db::sliceLinkRefused };
}

Error storeMisbehaved (const std::string& what) { return fail (errc::conflict, "The recipe store " + what + "; nothing was changed."); }

/** A new saved version changes only these columns of the virtual sample (editor::RecipeStore::save). */
bool onlyVersionColumnsChanged (const RowImage& before, const RowImage& after)
{
    static const std::set<std::string> version { "recipe_id", "out_duration_ms", "out_root_midi", "out_bpm", "out_channels", "updated_at" };
    if (before.size() != after.size()) return false;
    for (std::size_t i = 0; i < before.size(); ++i)
        if (before[i].first != after[i].first || (! version.count (before[i].first) && ! (before[i].second == after[i].second))) return false;
    return true;
}
} // namespace

// ---- rules -----------------------------------------------------------------------------------------
bool validSliceDetector (std::string_view d)
{
    if (d == "user" || d == "beat_grid" || d == "equal") return true;
    // A versioned method id, stricter than migration 13's GLOB '[a-z]*.[a-z]*/[0-9]*' (everything accepted
    // here passes it): words of lower-case letters, digits, '_' or '-', each starting with a letter, at least
    // two of them joined by '.', then '/' and a version of digits joined by '.'.
    if (d.empty() || d.size() > 64) return false;
    const auto slash = d.find ('/');
    if (slash == std::string_view::npos) return false;
    const auto id = d.substr (0, slash), version = d.substr (slash + 1);
    int words = 0;
    for (std::size_t i = 0; i <= id.size();)
    {
        const auto end = std::min (id.find ('.', i), id.size());
        const auto w = id.substr (i, end - i);
        if (w.empty() || w[0] < 'a' || w[0] > 'z') return false;
        for (char c : w) if (! ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
        ++words;
        i = end + 1;
    }
    if (words < 2) return false;
    if (version.empty() || version.front() == '.' || version.back() == '.') return false;
    for (std::size_t i = 0; i < version.size(); ++i)
    {
        const char c = version[i];
        if (c == '.' ? version[i - 1] == '.' : (c < '0' || c > '9')) return false;
    }
    return true;
}

bool automaticSliceDetector (std::string_view d) { return d != "user" && validSliceDetector (d); }

std::string defaultSliceName (std::string_view slicedName, std::int64_t seq)
{
    char digits[32];
    std::snprintf (digits, sizeof digits, "%02lld", (long long) (seq + 1));
    return std::string (slicedName) + " S" + digits;
}

WriteGuard refuseWhileRunning (const OrganisationWorker& worker)
{
    return [&worker]() -> std::optional<std::string>
    {
        if (! worker.running()) return std::nullopt;
        return std::string ("An organisation backup, check, restore or large undo is running. Wait for it to finish.");
    };
}

// ---- 1. reading ------------------------------------------------------------------------------------
Result<std::vector<SliceMarker>> sliceMarkers (db::Database& db, std::int64_t virtualId)
{
    try
    {
        if (! hasMarkerTable (db)) return noMarkerTable();
        if (auto s = slicedSample (db, virtualId); ! s) return s.error();
        std::vector<SliceMarker> out;
        for (auto& s : readStored (db, virtualId)) out.push_back (std::move (s.m));
        return out;
    }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
}

// ---- 2. saving the editor's set ---------------------------------------------------------------------
Result<void> saveSliceMarkers (Organiser& organiser, const WriteGuard& guard, std::int64_t virtualId, const std::vector<SliceMarker>& markers)
{
    auto sliced = writable (organiser, guard, virtualId);
    if (! sliced) return sliced.error();
    auto next = checkedSet (markers);
    if (! next) return next.error();
    auto& db = organiser.database();
    return organiser.record ("Edit slice markers of " + quote (sliced->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touchGroup (markerTable, virtualId);
        const auto previous = readStored (db, virtualId);
        std::map<std::int64_t, std::int64_t> linked;            // frame -> slice
        for (auto& p : previous) if (p.m.sliceVirtualId) linked[p.m.startFrame] = *p.m.sliceVirtualId;
        std::set<std::int64_t> frames;
        for (auto& m : *next) frames.insert (m.startFrame);
        for (auto& [frame, slice] : linked)
            if (! frames.count (frame))
                return fail (errc::notAllowed, "The slice marker at frame " + std::to_string (frame) + " made the slice " + quote (sliceName (db, slice))
                                               + ". It cannot be moved or removed here: save a new version of that slice to move it, or delete the slice first.");
        for (auto& m : *next)
        {
            auto it = linked.find (m.startFrame);
            m.sliceVirtualId = it != linked.end() ? std::optional<std::int64_t> (it->second) : std::nullopt;
        }
        return writeMarkers (db, virtualId, previous, *next);
    });
}

// ---- 3. replacing the automatic markers ------------------------------------------------------------------
Result<ReplacedMarkers> replaceDetectedMarkers (Organiser& organiser, const WriteGuard& guard, std::int64_t virtualId,
                                                const std::vector<SliceMarker>& detected)
{
    auto sliced = writable (organiser, guard, virtualId);
    if (! sliced) return sliced.error();
    for (auto& d : detected)
        if (d.detector == "user")
            return fail (errc::invalidArgument, "The detected slice marker at frame " + std::to_string (d.startFrame) + " is marked as placed by a person (\"user\").");
    auto found = checkedSet (detected);
    if (! found) return found.error();
    auto& db = organiser.database();
    ReplacedMarkers report;
    auto r = organiser.record ("Detect slice markers of " + quote (sliced->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touchGroup (markerTable, virtualId);
        const auto previous = readStored (db, virtualId);
        std::vector<SliceMarker> next;
        std::set<std::int64_t> keptFrames;
        for (auto& p : previous)
        {
            // Rule 4: a person's marker and a marker that has a slice are never removed by detection.
            if (p.m.detector == "user" || p.m.sliceVirtualId) { next.push_back (p.m); keptFrames.insert (p.m.startFrame); ++report.kept; }
            else ++report.removed;
        }
        for (auto& d : *found)
        {
            if (keptFrames.count (d.startFrame)) { ++report.skipped; continue; }
            SliceMarker m = d;
            m.sliceVirtualId.reset();
            next.push_back (std::move (m));
            ++report.added;
        }
        if (next.size() > maxSliceMarkers)
            return fail (errc::invalidArgument, std::to_string (next.size()) + " slice markers are more than " + std::to_string (maxSliceMarkers) + ".");
        std::stable_sort (next.begin(), next.end(), [] (const SliceMarker& a, const SliceMarker& b) { return a.startFrame < b.startFrame; });
        return writeMarkers (db, virtualId, previous, next);
    });
    if (! r) return r.error();
    return report;
}

// ---- 4. making slices -------------------------------------------------------------------------------------
Result<MadeSlices> makeSlices (Organiser& organiser, const WriteGuard& guard, SliceRecipeStore& store, std::int64_t virtualId,
                               const std::vector<recipe::Recipe>& sliceRecipes)
{
    auto sliced = writable (organiser, guard, virtualId);
    if (! sliced) return sliced.error();
    std::map<std::int64_t, const recipe::Recipe*> byStart;
    for (auto& r : sliceRecipes)
        if (auto no = notForASlice (r)) return *no;
    for (auto& r : sliceRecipes)
        if (! byStart.emplace (r.region.startFrame, &r).second)
            return fail (errc::invalidArgument, "Two slice recipes start at frame " + std::to_string (r.region.startFrame) + ".");
    auto& db = organiser.database();
    MadeSlices made;
    auto r = organiser.record ("Make slices of " + quote (sliced->name), [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touchGroup (markerTable, virtualId);
        const auto markers = readStored (db, virtualId);
        std::set<std::int64_t> frames;
        for (auto& m : markers) frames.insert (m.m.startFrame);
        for (auto& [start, recipe] : byStart)
            if (! frames.count (start))
                return fail (errc::invalidArgument, "The slice starting at frame " + std::to_string (start) + " has no saved marker. Save the slice markers first.");
        for (auto& m : markers)
            if (! m.m.sliceVirtualId && ! byStart.count (m.m.startFrame))
                return fail (errc::invalidArgument, "No recipe was given for the slice at frame " + std::to_string (m.m.startFrame) + ".");
        auto link = db.prepare ("UPDATE virtual_slices SET slice_virtual_id = ?1 WHERE virtual_id = ?2 AND start_frame = ?3");
        RowReader reader (db);
        const auto slicedRow = reader.read ("virtual_samples", virtualId);
        for (auto& m : markers)
        {
            if (m.m.sliceVirtualId) { ++made.skipped; continue; }       // making slices twice: no duplicates
            const recipe::Recipe& recipe = *byStart.at (m.m.startFrame);
            const std::string name = defaultSliceName (sliced->name, m.m.seq);
            const auto highestVirtual = highestId (db, "virtual_samples"), highestRecipe = highestId (db, "recipes");
            // The new sample's saved versions are recorded as created by this step: none may exist yet.
            if (db.prepare ("SELECT 1 FROM virtual_recipe_history WHERE virtual_id > ?1 LIMIT 1").bind (1, highestVirtual).step())
                return fail (errc::conflict, "Saved versions exist for a virtual sample that does not; nothing was changed.");
            auto id = store.createSlice (db, sliced->sourceSampleId, name, recipe, virtualId);
            if (! id) return id.error();
            if (! (reader.read ("virtual_samples", virtualId) == slicedRow)) return storeMisbehaved ("changed the sliced sample");
            // What the store wrote must be exactly one new virtual sample, its first saved version and at most
            // one new recipe, which holds the recipe given.
            if (*id <= highestVirtual) return storeMisbehaved ("did not create a new virtual sample");
            {
                auto count = db.prepare ("SELECT count(*) FROM virtual_samples WHERE id > ?1");
                count.bind (1, highestVirtual);
                if (! count.step() || count.int64 (0) != 1) return storeMisbehaved ("created more than one virtual sample for one slice");
            }
            auto row = db.prepare ("SELECT source_sample_id, variation_of_id, name, recipe_id, trashed_at IS NULL FROM virtual_samples WHERE id = ?1");
            row.bind (1, *id);
            if (! row.step()) return storeMisbehaved ("did not create a new virtual sample");
            const auto recipeId = row.int64 (3);
            if (row.int64 (0) != sliced->sourceSampleId || row.optInt (1) != std::optional<std::int64_t> (virtualId) || row.text (2) != name || row.int32 (4) != 1)
                return storeMisbehaved ("did not make the slice from the sliced sample's source, with its lineage and name");
            if (! storedRecipeIs (db, recipeId, recipe)) return storeMisbehaved ("did not store the slice's recipe");
            {
                auto hist = db.prepare ("SELECT seq, recipe_id FROM virtual_recipe_history WHERE virtual_id = ?1");
                hist.bind (1, *id);
                if (! hist.step() || hist.int64 (0) != 1 || hist.int64 (1) != recipeId || hist.step())
                    return storeMisbehaved ("did not record the slice's first saved version");
            }
            {
                auto recipes = db.prepare ("SELECT count(*), COALESCE(max(id), 0) FROM recipes WHERE id > ?1");
                recipes.bind (1, highestRecipe);
                if (! recipes.step()) return storeMisbehaved ("could not be checked");
                const auto newRecipes = recipes.int64 (0);
                if (newRecipes > 1 || (newRecipes == 1 && recipes.int64 (1) != recipeId)) return storeMisbehaved ("stored recipes the slice does not use");
                if (newRecipes == 1) rec.inserted ("recipes", recipeId);
            }
            rec.inserted ("virtual_samples", *id);
            rec.insertedGroup (historyTable, *id);
            link.reset();
            link.bind (1, *id).bind (2, virtualId).bind (3, m.m.startFrame);
            link.exec();
            made.created.push_back (*id);
        }
        return {};
    });
    if (! r) return r.error();
    return made;
}

// ---- moving a marker that has a slice: a new version of the slice ------------------------------------------
std::string sliceVersionsLabel (db::Database& db, std::int64_t virtualId, const std::vector<SliceVersion>& versions)
{
    if (versions.size() != 1) return "Save new versions of " + std::to_string (versions.size()) + " slices";
    auto st = db.prepare ("SELECT slice_virtual_id FROM virtual_slices WHERE virtual_id = ?1 AND start_frame = ?2");
    st.bind (1, virtualId).bind (2, versions[0].markerFrame);
    return st.step() && ! st.isNull (0) ? "Save a new version of " + quote (sliceName (db, st.int64 (0))) : std::string ("Save a new slice version");
}

Result<void> saveSliceVersions (Organiser& organiser, const WriteGuard& guard, SliceRecipeStore& store, std::int64_t virtualId,
                                const std::vector<SliceVersion>& versions, const std::string& note)
{
    auto sliced = writable (organiser, guard, virtualId);
    if (! sliced) return sliced.error();
    if (versions.empty()) return {};
    std::set<std::int64_t> seen;
    for (auto& v : versions)
    {
        if (auto no = notForASlice (v.recipe)) return *no;
        if (! seen.insert (v.markerFrame).second)
            return fail (errc::invalidArgument, "The slice marker at frame " + std::to_string (v.markerFrame) + " is given twice.");
        if (v.recipe.region.startFrame < 0) return fail (errc::invalidArgument, "A slice marker cannot be at a negative frame.");
    }
    auto& db = organiser.database();
    std::string label;
    try { label = sliceVersionsLabel (db, virtualId, versions); }
    catch (const db::Error& e) { return fail (errc::database, e.what()); }
    return organiser.record (label, [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touchGroup (markerTable, virtualId);
        const auto previous = readStored (db, virtualId);
        std::map<std::int64_t, std::size_t> at;                 // frame -> index into previous
        for (std::size_t i = 0; i < previous.size(); ++i) at[previous[i].m.startFrame] = i;
        std::vector<SliceMarker> next;
        for (auto& p : previous) next.push_back (p.m);
        std::map<std::int64_t, std::string> created;            // a moved marker keeps its created_at
        for (auto& v : versions)
        {
            auto it = at.find (v.markerFrame);
            if (it == at.end()) return fail (errc::notFound, "There is no slice marker at frame " + std::to_string (v.markerFrame) + ".");
            auto& m = next[it->second];
            if (! m.sliceVirtualId)
                return fail (errc::notAllowed, "The slice marker at frame " + std::to_string (v.markerFrame) + " has no slice yet. Make its slice first.");
            if (v.recipe.region.startFrame != m.startFrame)
            {
                m.startFrame = v.recipe.region.startFrame;
                m.detector = "user";
                m.sensitivity.reset();
                m.strength.reset();
                created[m.startFrame] = previous[it->second].createdAt;
            }
        }
        std::stable_sort (next.begin(), next.end(), [] (const SliceMarker& a, const SliceMarker& b) { return a.startFrame < b.startFrame; });
        for (std::size_t i = 1; i < next.size(); ++i)
            if (next[i].startFrame == next[i - 1].startFrame)
                return fail (errc::invalidArgument, "Two slice markers would be at frame " + std::to_string (next[i].startFrame) + ".");
        RowReader reader (db);
        const auto slicedRow = reader.read ("virtual_samples", virtualId);
        for (auto& v : versions)
        {
            const std::int64_t slice = *previous[at.at (v.markerFrame)].m.sliceVirtualId;
            if (auto now = linkedRecipeReads (db, slice); ! now) return now.error();       // a later app's edit of the slice is not saved over
            rec.touch ("virtual_samples", slice);
            rec.touchGroup (historyTable, slice);
            const auto rowBefore = reader.read ("virtual_samples", slice);
            const auto historyBefore = reader.readGroup (historyTable, slice);
            const auto highestRecipe = highestId (db, "recipes");
            if (auto saved = store.saveVersion (db, slice, v.recipe, note); ! saved) return saved.error();
            if (! (reader.read ("virtual_samples", virtualId) == slicedRow)) return storeMisbehaved ("changed the sliced sample");
            // What the store wrote must be a new version of this slice only: its recipe columns, one more
            // saved version, at most one new recipe, which holds the recipe given.
            const auto rowAfter = reader.read ("virtual_samples", slice);
            const auto historyAfter = reader.readGroup (historyTable, slice);
            if (! rowBefore || ! rowAfter) return storeMisbehaved ("removed the slice");
            ChangeSet written;     // the same table rules as every recorded step (ChangeSet.h)
            written.rows.push_back ({ "virtual_samples", slice, rowBefore, rowAfter });
            written.groups.push_back ({ historyTable, slice, historyBefore, historyAfter });
            if (! checkTableRules (written) || ! onlyVersionColumnsChanged (*rowBefore, *rowAfter))
                return storeMisbehaved ("changed more of the slice than a new version");
            const bool versionAdded = historyAfter.size() == historyBefore.size() + 1;
            if (! versionAdded && historyAfter.size() != historyBefore.size()) return storeMisbehaved ("changed the slice's saved versions");
            if (! versionAdded && ! (*rowBefore == *rowAfter)) return storeMisbehaved ("changed the slice without saving a version");
            auto current = db.prepare ("SELECT recipe_id FROM virtual_samples WHERE id = ?1");
            current.bind (1, slice);
            if (! current.step() || ! storedRecipeIs (db, current.int64 (0), v.recipe)) return storeMisbehaved ("did not save the slice's new recipe");
            if (versionAdded)
            {
                const auto& added = historyAfter.back();
                auto cell = [&] (const char* col) -> std::optional<std::int64_t>
                {
                    for (auto& [k, c] : added) if (k == col && c.type == Cell::Type::integer) return c.i;
                    return std::nullopt;
                };
                std::int64_t lastSeq = 0;
                for (auto& row : historyBefore) for (auto& [k, c] : row) if (k == "seq" && c.type == Cell::Type::integer) lastSeq = std::max (lastSeq, c.i);
                if (cell ("seq") != std::optional<std::int64_t> (lastSeq + 1) || cell ("recipe_id") != std::optional<std::int64_t> (current.int64 (0)))
                    return storeMisbehaved ("did not record the new version as the slice's next saved version");
            }
            auto recipes = db.prepare ("SELECT count(*), COALESCE(max(id), 0) FROM recipes WHERE id > ?1");
            recipes.bind (1, highestRecipe);
            if (! recipes.step()) return storeMisbehaved ("could not be checked");
            const auto newRecipes = recipes.int64 (0);
            if (newRecipes > 1 || (newRecipes == 1 && recipes.int64 (1) != current.int64 (0))) return storeMisbehaved ("stored recipes the slice does not use");
            if (newRecipes == 1) rec.inserted ("recipes", recipes.int64 (1));
        }
        return writeMarkers (db, virtualId, previous, next, created);
    });
}

} // namespace sv::virt
