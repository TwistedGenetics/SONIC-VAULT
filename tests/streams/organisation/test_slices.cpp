#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/OrganisationWorker.h"
#include "sv/virtual/Slices.h"
#include "sv/virtual/UndoSession.h"
#include "sv/virtual/UndoneSlices.h"
#include "sv/editor/RecipeStore.h"
#include "sv/library/Library.h"
#include "sv/recipe/RecipeIO.h"
#include <chrono>
#include <cmath>
#include <future>
#include <thread>

using namespace sv::virt;
using orgtest::OrgDb;

// D-40 / ADR-0031: slice markers of a virtual sample (migration 13's virtual_slices) and slices made from
// them, written only by sv_virtual. Every database here goes through the real sv_db migration chain to the
// newest schema (13 or later). The recipe store is Stream C's real editor::RecipeStore, through the adapter
// the editor passes (Slices.h); the dumps below read the tables with plain SQL, independent of sv_virtual.
namespace {

// The adapter Stream C's editor passes (Slices.h), around its content-addressed recipe store.
struct RecipeStoreSlices final : SliceRecipeStore
{
    int creates = 0, saves = 0;
    Result<std::int64_t> createSlice (sv::db::Database& db, std::int64_t source, const std::string& name, const sv::recipe::Recipe& r, std::int64_t sliced) override
    {
        ++creates;
        auto v = sv::editor::RecipeStore (db).create (source, name, r, sliced);
        if (! v) return v.error();
        return v->id;
    }
    Result<void> saveVersion (sv::db::Database& db, std::int64_t id, const sv::recipe::Recipe& r, const std::string& note) override
    {
        ++saves;
        auto v = sv::editor::RecipeStore (db).save (id, r, note);
        if (! v) return v.error();
        return {};
    }
};

constexpr std::int64_t sourceFrames = 441000;   // 10 s at 44.1 kHz (the synthetic sample's recipe source)

/** A sliced virtual sample made through the real recipe store: a neutral recipe over the whole source. */
struct Fixture
{
    OrgDb t { true, 20 };
    std::int64_t source = 0, sliced = 0;
    sv::recipe::Recipe base;
    RecipeStoreSlices store;
    Fixture()
    {
        REQUIRE (sv::db::schemaVersion (*t.db) >= 13);
        source = t.samples (1)[0];
        const auto uuid = t.db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source));
        base = sv::recipe::makeNeutral ({ uuid, "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 2, sourceFrames });
        auto v = sv::editor::RecipeStore (*t.db).create (source, "Amen Break", base);
        if (! v) FAIL (v.error().message);
        sliced = v->id;
    }
    /** EditSession::sliceRecipes() for these starts: region [start i, start i+1), the last to the region end. */
    std::vector<sv::recipe::Recipe> recipes (const std::vector<std::int64_t>& starts) const
    {
        std::vector<sv::recipe::Recipe> out;
        for (std::size_t i = 0; i < starts.size(); ++i)
        {
            auto r = base;
            r.region.startFrame = starts[i];
            r.region.endFrame = i + 1 < starts.size() ? starts[i + 1] : base.region.endFrame;
            out.push_back (r);
        }
        return out;
    }
};

SliceMarker marker (std::int64_t frame, std::string detector = "user", std::optional<double> sensitivity = {}, std::optional<double> strength = {})
{
    SliceMarker m;
    m.startFrame = frame;
    m.detector = std::move (detector);
    m.sensitivity = sensitivity;
    m.strength = strength;
    return m;
}

std::vector<std::int64_t> frames (const std::vector<SliceMarker>& ms)
{
    std::vector<std::int64_t> f;
    for (auto& m : ms) f.push_back (m.startFrame);
    return f;
}

/** Every row of the tables slice commands touch, all columns, in key order (ids included): equal dumps
    mean exactly equal rows. */
std::string dumpSliceTables (sv::db::Database& db)
{
    std::string out;
    for (const char* table : { "recipes", "virtual_samples", "virtual_recipe_history", "virtual_slices", "collection_items", "sample_files" })
    {
        std::vector<std::string> cols;
        { auto st = db.prepare (std::string ("SELECT name FROM pragma_table_info('") + table + "') ORDER BY cid"); while (st.step()) cols.push_back (st.text (0)); }
        std::string sql = "SELECT ";
        for (std::size_t i = 0; i < cols.size(); ++i) sql += (i ? " || '|' || " : "") + std::string ("quote(\"") + cols[i] + "\")";
        sql += std::string (" FROM \"") + table + "\" ORDER BY 1";
        auto st = db.prepare (sql);
        out += std::string ("== ") + table + "\n";
        while (st.step()) out += st.text (0) + "\n";
    }
    return out;
}

std::int64_t journalSteps (sv::db::Database& db) { return db.scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'organisation.change'"); }

std::int64_t count (sv::db::Database& db, const std::string& sql) { return db.scalarInt (sql); }

const WriteGuard noGuard {};

} // namespace

TEST_CASE ("Slices: detector ids and default names", "[organisation][slices]")
{
    for (auto d : { "user", "beat_grid", "equal", "tg.onset.flux/1", "tg.onset.flux/12", "a.b/1", "tg.eval.onset/1.0.2", "x9.y_z-1/3" })
    {
        INFO (d);
        CHECK (validSliceDetector (d));
        CHECK (automaticSliceDetector (d) == (std::string_view (d) != "user"));
    }
    for (auto d : { "", "User", "onset/1", "tg.onset", "tg.onset/", "tg.onset/x", "tg..onset/1", ".tg.onset/1", "tg.onset./1", "Tg.onset/1",
                    "tg.onset/1.", "tg.onset/1..2", "tg.on set/1", "9g.onset/1", "tg.onset/1/2" })
    {
        INFO (d);
        CHECK_FALSE (validSliceDetector (d));
        CHECK_FALSE (automaticSliceDetector (d));
    }
    // Everything accepted here passes migration 13's CHECK.
    Fixture f;
    std::int64_t frame = 0;
    for (auto d : { "user", "beat_grid", "equal", "tg.onset.flux/1", "a.b/1", "tg.eval.onset/1.0.2", "x9.y_z-1/3" })
    {
        INFO (d);
        CHECK_NOTHROW (f.t.db->prepare ("INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, created_at) VALUES (?1, ?2, ?2, ?3, 'now')")
                           .bind (1, f.sliced).bind (2, frame++).bind (3, std::string (d)).exec());
    }
    CHECK (defaultSliceName ("Amen Break", 0) == "Amen Break S01");
    CHECK (defaultSliceName ("Amen Break", 8) == "Amen Break S09");
    CHECK (defaultSliceName ("Amen Break", 9) == "Amen Break S10");
    CHECK (defaultSliceName ("Amen Break", 98) == "Amen Break S99");
    CHECK (defaultSliceName ("Amen Break", 99) == "Amen Break S100");
    CHECK (defaultSliceName ("Amen Break", 1233) == "Amen Break S1234");
}

TEST_CASE ("Slices: reading and saving the editor's markers (seq in source order, validation, linked markers stay)", "[organisation][slices]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    ORG_REQUIRE_OK (sliceMarkers (db, f.sliced));
    CHECK (sliceMarkers (db, f.sliced)->empty());
    CHECK (sliceMarkers (db, 999999).error().code == errc::notFound);
    CHECK (saveSliceMarkers (o, noGuard, 999999, { marker (0) }).error().code == errc::notFound);

    // Saved out of order: stored in source order, seq 0, 1, 2, ...
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (88200, "tg.onset.flux/1", 0.5, 0.9), marker (0), marker (44100, "equal") }));
    auto ms = *sliceMarkers (db, f.sliced);
    REQUIRE (ms.size() == 3);
    CHECK (frames (ms) == std::vector<std::int64_t> { 0, 44100, 88200 });
    for (std::size_t i = 0; i < ms.size(); ++i) CHECK (ms[i].seq == (std::int64_t) i);
    CHECK (ms[2].detector == "tg.onset.flux/1");
    CHECK (ms[2].sensitivity == 0.5);
    CHECK (ms[2].strength == 0.9);
    CHECK (ms[0].detector == "user");
    CHECK_FALSE (ms[0].sensitivity);
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_slices WHERE virtual_id = " + std::to_string (f.sliced)) == 3);
    // Markers are not render input: the sliced sample's recipe and row do not change.
    const auto slicedRow = db.scalarText ("SELECT recipe_id || '|' || updated_at FROM virtual_samples WHERE id = " + std::to_string (f.sliced));

    // Refusals change nothing and record nothing.
    const auto tables = dumpSliceTables (db);
    const auto steps = journalSteps (db);
    struct Bad { std::vector<SliceMarker> set; const char* why; };
    for (const auto& bad : { Bad { { marker (-1) }, "negative" }, Bad { { marker (10), marker (10, "equal") }, "repeated" },
                             Bad { { marker (10, "onset") }, "detector" }, Bad { { marker (10, "tg.onset.flux/1", 1.5) }, "sensitivity" },
                             Bad { { marker (10, "tg.onset.flux/1", {}, -0.1) }, "strength" },
                             Bad { { marker (10, "tg.onset.flux/1", std::nan ("")) }, "nan" } })
    {
        INFO (bad.why);
        auto r = saveSliceMarkers (o, noGuard, f.sliced, bad.set);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::invalidArgument);
    }
    {
        std::vector<SliceMarker> tooMany;
        for (std::size_t i = 0; i <= maxSliceMarkers; ++i) tooMany.push_back (marker ((std::int64_t) i * 10));
        CHECK (saveSliceMarkers (o, noGuard, f.sliced, tooMany).error().code == errc::invalidArgument);
    }
    CHECK (dumpSliceTables (db) == tables);
    CHECK (journalSteps (db) == steps);

    // The same set again records nothing.
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, ms));
    CHECK (dumpSliceTables (db) == tables);
    CHECK (journalSteps (db) == steps);

    // Every marker gets its slice.
    ORG_REQUIRE_OK (makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 44100, 88200 })));
    ms = *sliceMarkers (db, f.sliced);
    REQUIRE (ms[1].sliceVirtualId);
    const auto linked = *ms[1].sliceVirtualId;

    // A marker that has a slice cannot be moved or removed by saving; the other markers can.
    const auto withSlices = dumpSliceTables (db);
    auto moved = ms;
    moved[1].startFrame = 50000;
    auto r = saveSliceMarkers (o, noGuard, f.sliced, moved);
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == errc::notAllowed);
    CHECK (r.error().message.find ("Amen Break S02") != std::string::npos);
    CHECK (saveSliceMarkers (o, noGuard, f.sliced, { ms[0], ms[2] }).error().code == errc::notAllowed);
    CHECK (dumpSliceTables (db) == withSlices);
    // Its detector may change; the link is kept by frame (the editor's sliceVirtualId is ignored).
    auto edited = ms;
    edited[1].detector = "user";
    edited[1].sliceVirtualId.reset();
    edited[0].sliceVirtualId = 12345;
    edited.push_back (marker (100000));
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, edited));
    ms = *sliceMarkers (db, f.sliced);
    REQUIRE (ms.size() == 4);
    CHECK (ms[1].detector == "user");
    CHECK (ms[1].sliceVirtualId == linked);
    CHECK (ms[3].startFrame == 100000);
    CHECK (db.scalarText ("SELECT recipe_id || '|' || updated_at FROM virtual_samples WHERE id = " + std::to_string (f.sliced)) == slicedRow);
}

TEST_CASE ("Slices: replacing the automatic markers keeps every user marker and every marker that has a slice (rule 4)", "[organisation][slices]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0), marker (10000, "tg.onset.flux/1", 0.4, 0.8), marker (20000, "beat_grid"),
                                                              marker (30000, "user"), marker (40000, "equal") }));
    // Every marker gets a slice; then the slices of 10000 and 40000 are deleted again, so those two markers
    // are automatic and unlinked, while 0 and 30000 (user) and 20000 (beat_grid) keep theirs.
    ORG_REQUIRE_OK (makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 10000, 20000, 30000, 40000 })));
    for (auto frame : { 10000, 40000 })
        db.exec ("DELETE FROM virtual_samples WHERE id = (SELECT slice_virtual_id FROM virtual_slices WHERE start_frame = " + std::to_string (frame) + ")");
    auto before = *sliceMarkers (db, f.sliced);
    REQUIRE (before.size() == 5);
    CHECK_FALSE (before[1].sliceVirtualId);
    CHECK_FALSE (before[4].sliceVirtualId);
    REQUIRE (before[2].sliceVirtualId);

    // "user" is not a detection: refused, nothing changes.
    const auto tables = dumpSliceTables (db);
    CHECK (replaceDetectedMarkers (o, noGuard, f.sliced, { marker (5000, "user") }).error().code == errc::invalidArgument);
    CHECK (replaceDetectedMarkers (o, noGuard, f.sliced, { marker (5000, "tg.onset.flux/1"), marker (5000, "tg.onset.flux/1") }).error().code == errc::invalidArgument);
    CHECK (dumpSliceTables (db) == tables);

    auto r = replaceDetectedMarkers (o, noGuard, f.sliced, { marker (30000, "tg.onset.flux/2", 0.7, 0.3), marker (15000, "tg.onset.flux/2", 0.7, 0.6),
                                                             marker (20000, "tg.onset.flux/2", 0.7, 0.9), marker (45000, "tg.onset.flux/2", 0.7, 0.2) });
    ORG_REQUIRE_OK (r);
    CHECK (r->removed == 2);     // 10000 (onset) and 40000 (equal): automatic, no slice
    CHECK (r->kept == 3);        // 0 and 30000 (user), 20000 (has a slice; beat_grid)
    CHECK (r->added == 2);       // 15000, 45000
    CHECK (r->skipped == 2);     // 30000 and 20000: a kept marker is there
    auto after = *sliceMarkers (db, f.sliced);
    CHECK (frames (after) == std::vector<std::int64_t> { 0, 15000, 20000, 30000, 45000 });
    for (std::size_t i = 0; i < after.size(); ++i) CHECK (after[i].seq == (std::int64_t) i);
    CHECK (after[2].detector == "beat_grid");                    // the kept marker is unchanged, link and all
    CHECK (after[2].sliceVirtualId == before[2].sliceVirtualId);
    CHECK (after[3].detector == "user");
    CHECK (after[1].detector == "tg.onset.flux/2");
    CHECK (after[1].strength == 0.6);

    // Undo and redo restore the exact rows.
    const auto detected = dumpSliceTables (db);
    ORG_REQUIRE_OK (o.undo());
    CHECK (dumpSliceTables (db) == tables);
    ORG_REQUIRE_OK (o.redo());
    CHECK (dumpSliceTables (db) == detected);
}

TEST_CASE ("Slices: making slices creates independent virtual samples through the recipe store, linked to their markers; twice makes no duplicates", "[organisation][slices]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    const std::vector<std::int64_t> starts { 0, 50000, 110000, 300000 };
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0), marker (50000, "tg.onset.flux/1", 0.5, 1.0), marker (110000, "equal"), marker (300000, "beat_grid") }));
    const auto slicedRecipe = db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (f.sliced));
    const auto beforeMaking = dumpSliceTables (db);
    const auto steps = journalSteps (db);

    // Refused, changing nothing: a recipe for a frame with no marker; a marker without a recipe; two recipes at one start.
    CHECK (makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 50000, 110000, 300000, 400000 })).error().code == errc::invalidArgument);
    CHECK (makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 50000, 110000 })).error().code == errc::invalidArgument);
    {
        auto twice = f.recipes (starts);
        twice.push_back (twice[0]);
        CHECK (makeSlices (o, noGuard, f.store, f.sliced, twice).error().code == errc::invalidArgument);
    }
    // An invalid recipe is refused by the store: everything made before it is rolled back.
    {
        auto broken = f.recipes (starts);
        broken[2].region.endFrame = sourceFrames + 1;
        auto r = makeSlices (o, noGuard, f.store, f.sliced, broken);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == "invalid_recipe");
    }
    CHECK (dumpSliceTables (db) == beforeMaking);
    CHECK (journalSteps (db) == steps);

    const auto recipes = f.recipes (starts);
    auto made = makeSlices (o, noGuard, f.store, f.sliced, recipes);
    ORG_REQUIRE_OK (made);
    REQUIRE (made->count() == 4);
    CHECK (made->skipped == 0);
    CHECK (journalSteps (db) == steps + 1);
    CHECK (o.undoLabel() == "Make slices of “Amen Break”");
    const auto ms = *sliceMarkers (db, f.sliced);
    for (std::size_t i = 0; i < 4; ++i)
    {
        INFO ("slice " << i);
        const auto id = made->created[i];
        CHECK (ms[i].sliceVirtualId == id);
        auto st = db.prepare ("SELECT v.source_sample_id, v.variation_of_id, v.name, lower(hex(r.hash)), v.out_duration_ms, v.out_channels, v.out_root_midi IS NULL,"
                              " v.out_bpm IS NULL, (SELECT count(*) FROM virtual_recipe_history h WHERE h.virtual_id = v.id AND h.seq = 1 AND h.recipe_id = v.recipe_id),"
                              " (SELECT count(*) FROM virtual_recipe_history h WHERE h.virtual_id = v.id) FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.id = ?1");
        st.bind (1, id);
        REQUIRE (st.step());
        CHECK (st.int64 (0) == f.source);                     // same source sample
        CHECK (st.int64 (1) == f.sliced);                     // lineage: variation of the sliced sample
        CHECK (st.text (2) == defaultSliceName ("Amen Break", (std::int64_t) i));
        CHECK (st.text (3) == sv::recipe::recipeHash (recipes[i]));   // the recipe given, content-addressed
        const auto end = i + 1 < 4 ? starts[i + 1] : sourceFrames;
        CHECK (st.int64 (4) == std::llround ((double) (end - starts[i]) * 1000.0 / 44100.0));        // derived as RecipeStore derives it
        CHECK (st.int64 (5) == 2);
        CHECK (st.int32 (6) == 1);
        CHECK (st.int32 (7) == 1);
        CHECK (st.int64 (8) == 1);                            // first saved version, seq 1
        CHECK (st.int64 (9) == 1);
    }
    // The sliced sample is unchanged: same recipe, no new version.
    CHECK (db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (f.sliced)) == slicedRecipe);
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (f.sliced)) == 1);

    // Twice: nothing new, nothing recorded.
    const auto afterMaking = dumpSliceTables (db);
    const auto creates = f.store.creates;
    auto again = makeSlices (o, noGuard, f.store, f.sliced, recipes);
    ORG_REQUIRE_OK (again);
    CHECK (again->count() == 0);
    CHECK (again->skipped == 4);
    CHECK (f.store.creates == creates);
    CHECK (dumpSliceTables (db) == afterMaking);
    CHECK (journalSteps (db) == steps + 1);

    // A new marker later: only it gets a slice (its name follows its place, S03).
    auto withNew = ms;
    withNew.push_back (marker (80000));
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, withNew));
    auto third = makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 50000, 80000, 110000, 300000 }));
    ORG_REQUIRE_OK (third);
    REQUIRE (third->count() == 1);
    CHECK (third->skipped == 4);
    CHECK (db.scalarText ("SELECT name FROM virtual_samples WHERE id = " + std::to_string (third->created[0])) == "Amen Break S03");
    CHECK (count (db, "SELECT count(*) FROM virtual_samples WHERE variation_of_id = " + std::to_string (f.sliced)) == 5);
}

TEST_CASE ("Slices: undo and redo of every slice command restore the exact rows", "[organisation][slices][undo]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    const auto s0 = dumpSliceTables (db);
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0), marker (60000, "tg.onset.flux/1", 0.5, 0.7), marker (120000) }));
    const auto s1 = dumpSliceTables (db);
    ORG_REQUIRE_OK (replaceDetectedMarkers (o, noGuard, f.sliced, { marker (90000, "tg.onset.flux/1", 0.6, 0.5) }));
    const auto s2 = dumpSliceTables (db);
    const auto made = makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 90000, 120000 }));
    ORG_REQUIRE_OK (made);
    REQUIRE (made->count() == 3);
    const auto s3 = dumpSliceTables (db);
    // Move the middle marker: a new version of its slice and of the previous slice (whose end moved).
    auto moved = f.recipes ({ 0, 95000, 120000 });
    ORG_REQUIRE_OK (saveSliceVersions (o, noGuard, f.store, f.sliced, { SliceVersion { 90000, moved[1] }, SliceVersion { 0, moved[0] } }, "moved"));
    const auto s4 = dumpSliceTables (db);
    CHECK (s4 != s3);
    CHECK (o.undoLabel() == "Save new versions of 2 slices");

    // The step journal is version 2 (groups, recipes) and reads back to the same change.
    auto last = o.lastChange();
    ORG_REQUIRE_OK (last);
    CHECK (last->toJson()["version"].asNumber() == 2);
    CHECK (sv::json::write (ChangeSet::fromJson (last->toJson())->toJson()) == sv::json::write (last->toJson()));

    for (int round = 0; round < 2; ++round)
    {
        INFO ("round " << round);
        ORG_REQUIRE_OK (o.undo()); CHECK (dumpSliceTables (db) == s3);
        ORG_REQUIRE_OK (o.undo()); CHECK (dumpSliceTables (db) == s2);
        ORG_REQUIRE_OK (o.undo()); CHECK (dumpSliceTables (db) == s1);
        ORG_REQUIRE_OK (o.undo()); CHECK (dumpSliceTables (db) == s0);
        CHECK_FALSE (o.canUndo());
        ORG_REQUIRE_OK (o.redo()); CHECK (dumpSliceTables (db) == s1);
        ORG_REQUIRE_OK (o.redo()); CHECK (dumpSliceTables (db) == s2);
        ORG_REQUIRE_OK (o.redo()); CHECK (dumpSliceTables (db) == s3);
        ORG_REQUIRE_OK (o.redo()); CHECK (dumpSliceTables (db) == s4);
        CHECK_FALSE (o.canRedo());
    }
    CHECK (db.checkIntegrity (false).ok);
    CHECK (db.scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);

    // The versions: the moved slice and its neighbour each have a second saved version; the first stays.
    const auto slice1 = made->created[1], slice0 = made->created[0];
    for (auto id : { slice0, slice1 })
        CHECK (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (id)) == 2);
    CHECK (db.scalarText ("SELECT note FROM virtual_recipe_history WHERE seq = 2 AND virtual_id = " + std::to_string (slice1)) == "moved");
    const auto ms = *sliceMarkers (db, f.sliced);
    CHECK (frames (ms) == std::vector<std::int64_t> { 0, 95000, 120000 });
    CHECK (ms[1].detector == "user");            // moved: placed by a person now
    CHECK_FALSE (ms[1].strength);
    CHECK (ms[1].sliceVirtualId == slice1);
    CHECK (ms[0].sliceVirtualId == slice0);

    // Edit > Undo reaches slice steps through the app's UndoSession like any organisation step.
    UndoSession session (o, UndoSession::OtherStack { [] { return false; }, [] { return false; }, [] { return false; }, [] { return false; },
                                                      [] { return std::string(); }, [] { return std::string(); }, [] {} });
    ORG_REQUIRE_OK (session.organisation ([&] { return saveSliceMarkers (o, noGuard, f.sliced, { ms[0], ms[1], ms[2], marker (200000) }); }));
    CHECK (session.undoLabel() == "Edit slice markers of “Amen Break”");
    ORG_REQUIRE_OK (session.undo());
    CHECK (dumpSliceTables (db) == s4);
}

TEST_CASE ("Slices: undoing a slice step is refused, changing nothing, when its slices changed since", "[organisation][slices][undo]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    NewNode n; n.name = "Chops";
    const auto folder = *o.create (n);
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0), marker (100000) }));
    auto made = makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 100000 }));
    ORG_REQUIRE_OK (made);

    SECTION ("the slice was saved again in the editor (a new version outside this step)")
    {
        auto r = f.recipes ({ 0, 100000 })[1];
        r.level.gainDb = -3.0;
        ORG_REQUIRE_OK (sv::editor::RecipeStore (db).save (made->created[1], r));
    }
    SECTION ("the slice was put in a folder (outside the undo history, as another part of the app might)")
    {
        db.prepare ("INSERT INTO collection_items (node_id, item_kind, virtual_id, sort_key, added_at) VALUES (?1, 'virtual', ?2, 'zz', 'now')")
            .bind (1, folder.value).bind (2, made->created[0]).exec();
    }
    SECTION ("the slice was auditioned (play history)")
    {
        db.prepare ("INSERT INTO play_history (item_kind, virtual_id, played_at) VALUES ('virtual', ?1, 'now')").bind (1, made->created[1]).exec();
    }
    SECTION ("the slice was renamed")
    {
        db.prepare ("UPDATE virtual_samples SET name = 'Kick chop' WHERE id = ?1").bind (1, made->created[0]).exec();
    }
    SECTION ("a marker was added outside the step")
    {
        db.prepare ("INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, created_at) VALUES (?1, 2, 200000, 'user', 'now')").bind (1, f.sliced).exec();
    }
    const auto now = dumpSliceTables (db);
    REQUIRE (o.undoLabel() == "Make slices of “Amen Break”");
    auto u = o.undo();
    REQUIRE_FALSE (u.ok());
    CHECK (u.error().code == errc::conflict);
    CHECK (dumpSliceTables (db) == now);
}

TEST_CASE ("Slices: deleting a slice keeps its marker and clears the link; deleting the sliced sample deletes its markers and keeps the slices", "[organisation][slices]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0), marker (70000, "tg.onset.flux/1", 0.5, 0.5), marker (140000) }));
    auto made = makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 70000, 140000 }));
    ORG_REQUIRE_OK (made);

    // A slice deleted (as Stream C's code or the trash would, with SQL): its marker stays, unlinked.
    db.prepare ("DELETE FROM virtual_samples WHERE id = ?1").bind (1, made->created[1]).exec();
    auto ms = *sliceMarkers (db, f.sliced);
    REQUIRE (ms.size() == 3);
    CHECK (ms[1].startFrame == 70000);
    CHECK (ms[1].detector == "tg.onset.flux/1");
    CHECK_FALSE (ms[1].sliceVirtualId);
    CHECK (ms[0].sliceVirtualId == made->created[0]);
    // ... so it can be moved, removed or detected away now, and making slices makes it again (one new slice).
    auto remade = makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 70000, 140000 }));
    ORG_REQUIRE_OK (remade);
    CHECK (remade->count() == 1);
    CHECK (remade->skipped == 2);

    // The sliced sample deleted: its markers go, its slices stay (independent; lineage cleared).
    const auto slices = std::vector<std::int64_t> { made->created[0], remade->created[0], made->created[2] };
    db.prepare ("DELETE FROM virtual_samples WHERE id = ?1").bind (1, f.sliced).exec();
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_slices") == 0);
    CHECK (sliceMarkers (db, f.sliced).error().code == errc::notFound);
    for (auto id : slices)
    {
        INFO (id);
        CHECK (db.scalarInt ("SELECT count(*) FROM virtual_samples WHERE id = " + std::to_string (id)) == 1);
        CHECK (db.scalarInt ("SELECT variation_of_id IS NULL FROM virtual_samples WHERE id = " + std::to_string (id)) == 1);
        CHECK (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (id)) == 1);
    }
    // A step that recorded the deleted sample's markers can no longer be undone or redone: refused, nothing changes.
    const auto now = dumpSliceTables (db);
    auto u = o.undo();
    REQUIRE_FALSE (u.ok());
    CHECK (u.error().code == errc::conflict);
    CHECK (dumpSliceTables (db) == now);
}

TEST_CASE ("Slices: a sliced sample in Recently deleted, an older schema and a misbehaving recipe store are refused, changing nothing", "[organisation][slices]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0), marker (200000) }));
    const auto tables = dumpSliceTables (db);
    const auto steps = journalSteps (db);

    // A store that writes more than it should, or less.
    struct Rogue final : SliceRecipeStore
    {
        enum class Mode { extraRow, changesSliced, wrongLineage, noHistory, otherRecipe } mode;
        explicit Rogue (Mode m) : mode (m) {}
        Result<std::int64_t> createSlice (sv::db::Database& db, std::int64_t source, const std::string& name, const sv::recipe::Recipe& r, std::int64_t sliced) override
        {
            auto other = r;
            if (mode == Mode::otherRecipe) other.level.gainDb = -6.0;
            auto v = sv::editor::RecipeStore (db).create (source, name, other, mode == Mode::wrongLineage ? std::nullopt : std::optional<std::int64_t> (sliced));
            if (! v) return v.error();
            if (mode == Mode::extraRow) { auto w = sv::editor::RecipeStore (db).create (source, name + " extra", r); (void) w; }
            if (mode == Mode::changesSliced) db.prepare ("UPDATE virtual_samples SET name = 'changed' WHERE id = ?1").bind (1, sliced).exec();
            if (mode == Mode::noHistory) db.prepare ("DELETE FROM virtual_recipe_history WHERE virtual_id = ?1").bind (1, v->id).exec();
            return v->id;
        }
        Result<void> saveVersion (sv::db::Database&, std::int64_t, const sv::recipe::Recipe&, const std::string&) override { return {}; }
    };
    for (auto mode : { Rogue::Mode::extraRow, Rogue::Mode::changesSliced, Rogue::Mode::wrongLineage, Rogue::Mode::noHistory, Rogue::Mode::otherRecipe })
    {
        INFO ((int) mode);
        Rogue rogue (mode);
        auto r = makeSlices (o, noGuard, rogue, f.sliced, f.recipes ({ 0, 200000 }));
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::conflict);
        CHECK (dumpSliceTables (db) == tables);
        CHECK (journalSteps (db) == steps);
    }
    // A store that saves no new version when asked for one, or one that does nothing.
    {
        ORG_REQUIRE_OK (makeSlices (o, noGuard, f.store, f.sliced, f.recipes ({ 0, 200000 })));
        const auto made = dumpSliceTables (db);
        Rogue rogue (Rogue::Mode::extraRow);   // saveVersion writes nothing
        auto r = saveSliceVersions (o, noGuard, rogue, f.sliced, { SliceVersion { 200000, f.recipes ({ 0, 210000 })[1] } });
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::conflict);
        CHECK (dumpSliceTables (db) == made);
        // Versions refused for: no such marker, a marker without a slice, the same marker twice, a collision.
        ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0), marker (200000), marker (300000) }));
        const auto three = dumpSliceTables (db);
        CHECK (saveSliceVersions (o, noGuard, f.store, f.sliced, { SliceVersion { 12345, f.base } }).error().code == errc::notFound);
        CHECK (saveSliceVersions (o, noGuard, f.store, f.sliced, { SliceVersion { 300000, f.recipes ({ 0, 300000 })[1] } }).error().code == errc::notAllowed);
        CHECK (saveSliceVersions (o, noGuard, f.store, f.sliced, { SliceVersion { 0, f.base }, SliceVersion { 0, f.base } }).error().code == errc::invalidArgument);
        CHECK (saveSliceVersions (o, noGuard, f.store, f.sliced, { SliceVersion { 200000, f.recipes ({ 0, 300000 })[1] } }).error().code == errc::invalidArgument);
        CHECK (dumpSliceTables (db) == three);
    }

    // In Recently deleted: every write refused; reading still works.
    db.prepare ("UPDATE virtual_samples SET trashed_at = 'now' WHERE id = ?1").bind (1, f.sliced).exec();
    const auto trashed = dumpSliceTables (db);
    CHECK (saveSliceMarkers (o, noGuard, f.sliced, { marker (0) }).error().code == errc::notAllowed);
    CHECK (replaceDetectedMarkers (o, noGuard, f.sliced, {}).error().code == errc::notAllowed);
    CHECK (makeSlices (o, noGuard, f.store, f.sliced, {}).error().code == errc::notAllowed);
    CHECK (saveSliceVersions (o, noGuard, f.store, f.sliced, { SliceVersion { 0, f.base } }).error().code == errc::notAllowed);
    ORG_REQUIRE_OK (sliceMarkers (db, f.sliced));
    CHECK (dumpSliceTables (db) == trashed);

    // A database before migration 13 (the real runner to 12): schema_unsupported.
    auto old = sv::db::Database::openInMemory();
    sv::db::migrate (*old, std::filesystem::temp_directory_path(), 12);
    REQUIRE (sv::db::schemaVersion (*old) == 12);
    Organiser oo (*old);
    CHECK (sliceMarkers (*old, 1).error().code == errc::schemaUnsupported);
    CHECK (saveSliceMarkers (oo, noGuard, 1, { marker (0) }).error().code == errc::schemaUnsupported);
}

TEST_CASE ("Slices: change records of slice steps keep to the table rules", "[organisation][slices]")
{
    auto parse = [] (const std::string& text) { return ChangeSet::fromJson (*sv::json::parse (text)); };
    const std::string head = "{\"format\":\"sonic-vault/organisation-change\",\"label\":\"x\",";
    // Groups and recipes need version 2.
    CHECK (parse (head + "\"version\":1,\"rows\":[],\"groups\":[]}").error().code == errc::damaged);
    CHECK (parse (head + "\"version\":1,\"rows\":[{\"table\":\"recipes\",\"rowid\":1,\"before\":null,\"after\":{\"id\":1}}]}").error().code == errc::damaged);
    ORG_REQUIRE_OK (parse (head + "\"version\":2,\"rows\":[{\"table\":\"recipes\",\"rowid\":1,\"before\":null,\"after\":{\"id\":1}}]}"));
    CHECK (parse (head + "\"version\":3,\"rows\":[]}").error().code == errc::newerVersion);
    // A recipe is never changed or removed by a step; an existing virtual sample gets a new recipe version (or, since
    // D-51's AV-7, its own metadata: test_virtual_edits.cpp), never a new source or identity.
    CHECK (parse (head + "\"version\":2,\"rows\":[{\"table\":\"recipes\",\"rowid\":1,\"before\":{\"id\":1},\"after\":null}]}").error().code == errc::damaged);
    CHECK (parse (head + "\"version\":2,\"rows\":[{\"table\":\"virtual_samples\",\"rowid\":1,\"before\":{\"id\":1,\"source_sample_id\":1,\"recipe_id\":1},"
                         "\"after\":{\"id\":1,\"source_sample_id\":2,\"recipe_id\":1}}]}").error().code == errc::damaged);
    ORG_REQUIRE_OK (parse (head + "\"version\":2,\"rows\":[{\"table\":\"virtual_samples\",\"rowid\":1,\"before\":{\"id\":1,\"name\":\"a\",\"recipe_id\":1},"
                                  "\"after\":{\"id\":1,\"name\":\"a\",\"recipe_id\":2}}]}"));
    // Saved versions are only added; a group holds rows of its own virtual sample only.
    const std::string row1 = "{\"virtual_id\":5,\"seq\":1,\"recipe_id\":1}", row2 = "{\"virtual_id\":5,\"seq\":2,\"recipe_id\":2}";
    ORG_REQUIRE_OK (parse (head + "\"version\":2,\"rows\":[],\"groups\":[{\"table\":\"virtual_recipe_history\",\"virtualId\":5,\"before\":[" + row1 + "],\"after\":[" + row1 + "," + row2 + "]}]}"));
    CHECK (parse (head + "\"version\":2,\"rows\":[],\"groups\":[{\"table\":\"virtual_recipe_history\",\"virtualId\":5,\"before\":[" + row1 + "," + row2 + "],\"after\":[" + row1 + "]}]}").error().code == errc::damaged);
    CHECK (parse (head + "\"version\":2,\"rows\":[],\"groups\":[{\"table\":\"virtual_slices\",\"virtualId\":6,\"before\":[],\"after\":[" + row1 + "]}]}").error().code == errc::damaged);
    CHECK (parse (head + "\"version\":2,\"rows\":[],\"groups\":[{\"table\":\"virtual_labels\",\"virtualId\":5,\"before\":[],\"after\":[]}]}").error().code == errc::damaged);
    CHECK (parse (head + "\"version\":2,\"rows\":[],\"groups\":[{\"table\":\"virtual_slices\",\"virtualId\":1e300,\"before\":[],\"after\":[]}]}").error().code == errc::damaged);
    // Organisation steps without slices keep writing version 1, byte for byte as before.
    OrgDb t (true, 0);
    Organiser o (t.db.operator*());
    NewNode n; n.name = "Breaks";
    ORG_REQUIRE_OK (o.create (n));
    CHECK (o.lastChange()->toJson()["version"].asNumber() == 1);
    CHECK (sv::json::write (o.lastChange()->toJson()).find ("groups") == std::string::npos);
}

TEST_CASE ("SV-R26: slice writes are refused while an organisation job runs on the worker, changing nothing", "[organisation][slices][worker]")
{
    svtest::TempDir dir;
    const auto file = dir.path / "library.sqlite";
    auto db = sv::db::openLibraryDatabase (file);   // the real migration chain; seeds the taxonomy
    REQUIRE (sv::db::schemaVersion (*db) >= 13);
    svault::generateRows (*db, 10, 5);
    const auto source = db->scalarInt ("SELECT min(id) FROM sample_files");
    const auto uuid = db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source));
    const auto base = sv::recipe::makeNeutral ({ uuid, "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
    const auto sliced = sv::editor::RecipeStore (*db).create (source, "Think Break", base)->id;
    Organiser o (*db);
    RecipeStoreSlices store;
    auto recipe = [&] (std::int64_t start, std::int64_t end) { auto r = base; r.region.startFrame = start; r.region.endFrame = end; return r; };

    OrganisationWorker worker (file);
    const WriteGuard guard = refuseWhileRunning (worker);
    {
        auto written = std::make_shared<std::promise<Result<void>>>();   // shared: the worker's callback may outlive this scope
        auto w = written->get_future();
        worker.backup (dir.path / "org.svorg.json", BackupOptions {}, [written] (Result<void> r) { written->set_value (std::move (r)); });
        REQUIRE (w.wait_for (std::chrono::minutes (2)) == std::future_status::ready);
        ORG_REQUIRE_OK (w.get());
    }
    ORG_REQUIRE_OK (saveSliceMarkers (o, guard, sliced, { marker (0), marker (22050) }));   // no job: allowed
    const auto tables = dumpSliceTables (*db);
    const auto steps = journalSteps (*db);

    // A check job held inside its progress callback until the test lets it go. The state is shared with the
    // job, and the releaser (declared after the worker, so destroyed first) lets the job go even when a
    // REQUIRE below fails, so the worker's destructor never waits for ever.
    struct Hold { std::promise<void> entered, release; std::shared_future<void> released; bool first = true; };
    auto hold = std::make_shared<Hold>();
    hold->released = hold->release.get_future().share();
    auto entered = hold->entered.get_future();
    auto checked = std::make_shared<std::promise<Result<RestorePlan>>>();
    auto checkedFuture = checked->get_future();
    struct Releaser { std::shared_ptr<Hold> h; bool done = false; void now() { if (! done) { done = true; h->release.set_value(); } } ~Releaser() { now(); } } releaser { hold };
    worker.check (dir.path / "org.svorg.json", [hold] (std::size_t, std::size_t) { if (hold->first) { hold->first = false; hold->entered.set_value(); hold->released.wait(); } },
                  [checked] (Result<RestorePlan> r) { checked->set_value (std::move (r)); });
    REQUIRE (entered.wait_for (std::chrono::minutes (2)) == std::future_status::ready);
    REQUIRE (worker.running());

    auto refused = [&] (const auto& r)
    {
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::notAllowed);
        CHECK (r.error().message.find ("Wait for it to finish") != std::string::npos);
    };
    refused (saveSliceMarkers (o, guard, sliced, { marker (0), marker (11025) }));
    refused (replaceDetectedMarkers (o, guard, sliced, { marker (30000, "tg.onset.flux/1") }));
    refused (makeSlices (o, guard, store, sliced, { recipe (0, 22050), recipe (22050, 44100) }));
    refused (saveSliceVersions (o, guard, store, sliced, { SliceVersion { 0, recipe (0, 30000) } }));
    // The app's own guard (AppModel::writesBlocked) is used the same way.
    refused (saveSliceMarkers (o, [] { return std::optional<std::string> ("a backup check or restore is running. Wait for it to finish, or stop it."); },
                               sliced, { marker (5) }));
    CHECK (store.creates == 0);
    CHECK (dumpSliceTables (*db) == tables);
    CHECK (journalSteps (*db) == steps);
    ORG_REQUIRE_OK (sliceMarkers (*db, sliced));                // reading is never refused

    releaser.now();
    REQUIRE (checkedFuture.wait_for (std::chrono::minutes (2)) == std::future_status::ready);
    ORG_REQUIRE_OK (checkedFuture.get());
    for (int i = 0; i < 200 && worker.running(); ++i) std::this_thread::sleep_for (std::chrono::milliseconds (10));
    REQUIRE_FALSE (worker.running());
    auto made = makeSlices (o, guard, store, sliced, { recipe (0, 22050), recipe (22050, 44100) });   // the job ended: allowed again
    ORG_REQUIRE_OK (made);
    CHECK (made->count() == 2);
}

TEST_CASE ("INV-01: slice commands, undo and redo change no file in a library", "[organisation][slices][inv01]")
{
    svtest::TempDir dir;
    const auto root = dir.path / "Samples SSD";
    svtest::WavOptions acid;
    acid.acidTempo = 170.0f;
    svtest::writeWav (root / "Breaks" / "Amen_Break_170.wav", svtest::noise (0.5, 2.0, 44100, 3), 44100, 1, acid);
    svtest::writeWav (root / "Breaks" / "Think_Break_136.wav", svtest::noise (0.4, 1.5, 44100, 4), 44100, 1);
    svtest::writeWav (root / "Drums" / "Kick_01.wav", svtest::sine (60, 0.7, 0.3, 44100), 44100, 1);
    const auto before = orgtest::hashTree (root);
    REQUIRE (before.size() == 3);

    const auto dbFile = dir.path / "data" / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); sv::library::registerLibrary (*db, root); }
    { sv::library::Scanner s (dbFile); s.start(); s.wait(); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    REQUIRE (sv::db::schemaVersion (*db) >= 13);
    REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files") == 3);
    const auto source = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Amen_Break_170.wav'");
    const auto uuid = db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source));
    const auto base = sv::recipe::makeNeutral ({ uuid, "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 88200 });
    const auto sliced = sv::editor::RecipeStore (*db).create (source, "Amen", base)->id;
    auto recipe = [&] (std::int64_t start, std::int64_t end) { auto r = base; r.region.startFrame = start; r.region.endFrame = end; return r; };
    Organiser o (*db);
    RecipeStoreSlices store;

    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, sliced, { marker (0), marker (22050) }));
    ORG_REQUIRE_OK (replaceDetectedMarkers (o, noGuard, sliced, { marker (44100, "tg.onset.flux/1", 0.5, 0.8), marker (66150, "tg.onset.flux/1", 0.5, 0.4) }));
    ORG_REQUIRE_OK (makeSlices (o, noGuard, store, sliced, { recipe (0, 22050), recipe (22050, 44100), recipe (44100, 66150), recipe (66150, 88200) }));
    ORG_REQUIRE_OK (saveSliceVersions (o, noGuard, store, sliced, { SliceVersion { 44100, recipe (40000, 66150) }, SliceVersion { 22050, recipe (22050, 40000) } }));
    for (int i = 0; i < 4; ++i) ORG_REQUIRE_OK (o.undo());
    for (int i = 0; i < 4; ++i) ORG_REQUIRE_OK (o.redo());
    db->prepare ("DELETE FROM virtual_samples WHERE id = ?1").bind (1, sliced).exec();

    CHECK (orgtest::hashTree (root) == before);
}

TEST_CASE ("Undone slices: found in the journal, restored whole or not at all (SV-ENG-047)", "[organisation][slices][undo][undone]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    UndoSession s (o, UndoSession::OtherStack { [] { return false; }, [] { return false; }, [] { return false; }, [] { return false; },
                                                [] { return std::string(); }, [] { return std::string(); }, [] {} });
    auto save = [&] (std::vector<SliceMarker> m) { ORG_REQUIRE_OK (s.organisation ([&] { return saveSliceMarkers (o, noGuard, f.sliced, m); })); };
    auto group = [&] (const char* name) { ORG_REQUIRE_OK (s.organisation ([&]() -> Result<void> { NewNode n; n.name = name; auto r = o.create (n); if (! r) return r.error(); return {}; })); };
    auto now = [&] { return frames (*sliceMarkers (db, f.sliced)); };
    using F = std::vector<std::int64_t>;
    save ({ marker (0), marker (100) });
    CHECK (undoneSlices (s, o)->empty());

    SECTION ("one step: Redo alone")
    {
        ORG_REQUIRE_OK (s.undo());
        const auto u = *undoneSlices (s, o);
        REQUIRE (u.size() == 1);
        CHECK (u[0].virtualId == f.sliced); CHECK (u[0].name == "Amen Break"); CHECK (u[0].missing == 2); CHECK (u[0].plainRedo); CHECK (u[0].sampleThere);
        ORG_REQUIRE_OK (restoreUndoneSlices (s, o, noGuard));
        CHECK (now() == F { 0, 100 });
        CHECK_FALSE (s.canRedo());
        CHECK (undoneSlices (s, o)->empty());
        ORG_REQUIRE_OK (s.undo());                    // an ordinary step again
        CHECK (now().empty());
    }
    SECTION ("several steps, back and forward: the newest state")
    {
        save ({ marker (0), marker (100), marker (200) });
        save ({ marker (0), marker (300) });
        ORG_REQUIRE_OK (s.undo()); ORG_REQUIRE_OK (s.undo()); ORG_REQUIRE_OK (s.undo()); ORG_REQUIRE_OK (s.redo());
        CHECK (undoneSlices (s, o)->at (0).missing == 1);
        ORG_REQUIRE_OK (restoreUndoneSlices (s, o, noGuard));
        CHECK (now() == F { 0, 300 });
    }
    SECTION ("fewer slices saved is no Undo; undoing that asks nothing either")
    {
        save ({ marker (0) });
        CHECK (undoneSlices (s, o)->empty());
        ORG_REQUIRE_OK (s.undo());
        CHECK (undoneSlices (s, o)->empty());
    }
    SECTION ("an unrelated undone step in between stays undone")
    {
        group ("Other");
        save ({ marker (0), marker (100), marker (200) });
        ORG_REQUIRE_OK (s.undo()); ORG_REQUIRE_OK (s.undo());
        CHECK_FALSE (undoneSlices (s, o)->at (0).plainRedo);
        CHECK_FALSE (redoUndoneSlices (s, o, f.sliced).ok());
        CHECK (now() == F { 0, 100 });
        ORG_REQUIRE_OK (restoreUndoneSlices (s, o, noGuard));
        CHECK (now() == F { 0, 100, 200 });
        CHECK (db.scalarInt ("SELECT count(*) FROM collection_nodes WHERE name = 'Other'") == 0);
    }
    SECTION ("changed by something else since: refused, nothing written, Redo still in the list")
    {
        const bool between = GENERATE (false, true);
        if (between) group ("Other");
        save ({ marker (0), marker (100), marker (200) });
        ORG_REQUIRE_OK (s.undo());
        if (between) ORG_REQUIRE_OK (s.undo());
        db.exec ("INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, created_at) VALUES (" + std::to_string (f.sliced) + ", 2, 777, 'user', 'now')");
        const auto before = dumpSliceTables (db);
        const auto steps = s.redoSteps();
        const auto r = restoreUndoneSlices (s, o, noGuard);
        REQUIRE_FALSE (r.ok());
        CHECK (dumpSliceTables (db) == before);
        CHECK (s.redoSteps() == steps);
        CHECK (undoneSlices (s, o)->size() == 1);
    }
    SECTION ("a newer change ends Redo: nothing is asked, nothing is overwritten")
    {
        ORG_REQUIRE_OK (s.undo());
        save ({ marker (50) });
        CHECK (undoneSlices (s, o)->empty());
        ORG_REQUIRE_OK (restoreUndoneSlices (s, o, noGuard));
        CHECK (now() == F { 50 });
    }
    SECTION ("two edited samples, steps mixed: both come back, in any depth")
    {
        auto other = sv::editor::RecipeStore (db).create (f.source, "Second", f.base);
        REQUIRE (other.ok());
        ORG_REQUIRE_OK (s.organisation ([&] { return saveSliceMarkers (o, noGuard, other->id, { marker (0), marker (5000) }); }));
        save ({ marker (0), marker (100), marker (200) });
        ORG_REQUIRE_OK (s.undo()); ORG_REQUIRE_OK (s.undo());
        const auto u = *undoneSlices (s, o);
        REQUIRE (u.size() == 2);
        for (const auto& one : u) CHECK (one.plainRedo == (one.virtualId == other->id));       // the first sample's step lies behind the second's
        ORG_REQUIRE_OK (redoUndoneSlices (s, o, other->id));                                    // closing one editor: its own only
        CHECK (now() == F { 0, 100 });
        CHECK (frames (*sliceMarkers (db, other->id)) == F { 0, 5000 });
        ORG_REQUIRE_OK (restoreUndoneSlices (s, o, noGuard));
        CHECK (now() == F { 0, 100, 200 });
    }
    SECTION ("a newer version saved elsewhere meanwhile is kept, as the current one")
    {
        ORG_REQUIRE_OK (s.undo());
        auto newer = f.base; newer.level.gainDb = -3.0;
        ORG_REQUIRE_OK (sv::editor::RecipeStore (db).save (f.sliced, newer));
        const auto recipe = db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (f.sliced));
        ORG_REQUIRE_OK (restoreUndoneSlices (s, o, noGuard));
        CHECK (now() == F { 0, 100 });
        CHECK (db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (f.sliced)) == recipe);
        CHECK (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (f.sliced)) == 2);
    }
    SECTION ("the edited sample is in Recently deleted: nothing is put into it")
    {
        group ("Other");
        save ({ marker (0), marker (100), marker (200) });
        ORG_REQUIRE_OK (s.undo()); ORG_REQUIRE_OK (s.undo());
        db.exec ("UPDATE virtual_samples SET trashed_at = 'now' WHERE id = " + std::to_string (f.sliced));
        const auto before = dumpSliceTables (db);
        CHECK_FALSE (restoreUndoneSlices (s, o, noGuard).ok());
        CHECK (dumpSliceTables (db) == before);
    }
    SECTION ("another session's undone steps are not this session's")
    {
        ORG_REQUIRE_OK (s.undo());
        UndoSession later (o, UndoSession::OtherStack { [] { return false; }, [] { return false; }, [] { return false; }, [] { return false; },
                                                        [] { return std::string(); }, [] { return std::string(); }, [] {} });
        CHECK (undoneSlices (later, o)->empty());
    }
}
