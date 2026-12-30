// Review 09 section 3 (ADR-0041): no slice marker may point to a sample whose current recipe is of schema 1.1, or one that this version cannot
// read. Every path that writes a recipe version or a link is tried here, with the switch for 1.1 on, in temporary libraries only. The inventory of
// the paths is in docs/research/editor/D69-B.md. The invariant is read with plain SQL, not with the code under test.
#include "OrgSupport.h"
#include "sv/core/Json.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/Slices.h"
#include "sv/virtual/VirtualSamples.h"
#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <sqlite3.h>
#include <thread>

using namespace sv::virt;
using sv::editor::RecipeStore;
using sv::recipe::Recipe;
using sv::recipe::SliceTail;

namespace {

const WriteGuard noGuard {};
std::string text (std::int64_t v) { return std::to_string (v); }

/** RecipeStoreSlices with 1.1 allowed: the app once the switch is on. */
struct Slices11 final : SliceRecipeStore
{
    Result<std::int64_t> createSlice (sv::db::Database& db, std::int64_t source, const std::string& name, const Recipe& r, std::int64_t sliced) override
    { auto v = RecipeStore (db, true).create (source, name, r, sliced); if (! v) return v.error(); return v->id; }
    Result<void> saveVersion (sv::db::Database& db, std::int64_t id, const Recipe& r, const std::string& note) override
    { auto v = RecipeStore (db, true).save (id, r, note); if (! v) return v.error(); return {}; }
};

/** All rows of the tables a slice write can touch, the undo history included. */
std::string dump (sv::db::Database& db)
{
    std::string out;
    for (const char* table : { "recipes", "virtual_samples", "virtual_recipe_history", "virtual_slices", "collection_nodes", "collection_items", "command_journal", "sample_files" })
    {
        std::string sql = "SELECT ";
        { auto st = db.prepare (std::string ("SELECT group_concat('quote(\"' || name || '\")', ' || ''|'' || ') FROM pragma_table_info('") + table + "')"); st.step(); sql += st.text (0); }
        auto st = db.prepare (sql + " FROM \"" + table + "\" ORDER BY 1");
        out += std::string ("== ") + table + "\n";
        while (st.step()) out += st.text (0) + "\n";
    }
    return out;
}

/** Markers that point to a sample whose current recipe is not a 1.0 recipe that reads. */
std::int64_t violations (sv::db::Database& db)
{
    auto st = db.prepare ("SELECT r.schema_version, r.json FROM virtual_slices s JOIN virtual_samples v ON v.id = s.slice_virtual_id JOIN recipes r ON r.id = v.recipe_id");
    std::int64_t n = 0;
    while (st.step())
    {
        const auto r = sv::recipe::parse (st.text (1));
        if (st.text (0) != "1.0.0" || ! r.ok() || r.recipe->schemaVersion != "1.0.0") ++n;
    }
    return n;
}

struct Library
{
    svtest::TempDir dir;
    std::filesystem::path file = dir.path / "library.sqlite";
    std::unique_ptr<sv::db::Database> db;
    std::int64_t source = 0, sliced = 0;
    std::vector<std::int64_t> slices;
    std::int64_t fitted = 0;             // an edit of schema 1.1 that no marker points to
    Recipe base;
    Slices11 store;

    Library()
    {
        db = sv::db::openLibraryDatabase (file);
        svault::generateRows (*db, 20, 7);
        source = db->scalarInt ("SELECT min(id) FROM sample_files");
        base = sv::recipe::makeNeutral ({ db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + text (source)), "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 2, 88200 });
        auto v = RecipeStore (*db, true).create (source, "Amen Break", base);
        ORG_REQUIRE_OK (v);
        sliced = v->id;
        Organiser o (*db);
        std::vector<SliceMarker> marks (3); marks[1].startFrame = 22050; marks[2].startFrame = 55125;
        ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, sliced, marks));
        auto made = makeSlices (o, noGuard, store, sliced, { part (0), part (1), part (2) });
        ORG_REQUIRE_OK (made);
        slices = made->created;
        auto f = RecipeStore (*db, true).create (source, "Amen at 140", fit (base));
        ORG_REQUIRE_OK (f);
        fitted = f->id;
        REQUIRE (violations (*db) == 0);
    }
    Recipe part (int i) const { auto r = base; const std::int64_t at[] = { 0, 22050, 55125, 88200 }; r.region.startFrame = at[i]; r.region.endFrame = at[i + 1]; return r; }
    static Recipe fit (Recipe r) { const auto a = r.region.startFrame, b = r.region.endFrame; sv::recipe::setSlices (r, { a, (a + b) / 2 }, 170, 140, SliceTail::gap); return r; }
    std::int64_t stored (const Recipe& r) { auto id = RecipeStore (*db, true).put (r); ORG_REQUIRE_OK (id); return *id; }
    /** Rows as another program would have left them: written without this version's protection. */
    void asAnotherProgram (const std::string& sql)
    {
        auto raw = sv::db::Database::open (file);
        std::vector<std::string> guards;
        { auto st = raw->prepare ("SELECT name FROM sqlite_temp_master WHERE type = 'trigger'"); while (st.step()) guards.push_back (st.text (0)); }
        for (auto& g : guards) raw->exec ("DROP TRIGGER temp." + g);
        raw->exec (sql);
    }
    /** A recipe row of a later version, or damaged: `from`'s text with one member more. */
    std::int64_t foreignRecipe (const Recipe& from, const std::string& version)
    {
        auto json = sv::recipe::canonicalJson (from);
        json.replace (json.find ("\"1.0.0\""), 7, "\"" + version + "\"");
        json.replace (json.find ("\"time\":{"), 8, "\"time\":{\"of_a_later_version\":1,");
        db->prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (randomblob(32), ?1, '9.0.0', ?2, 'now')").bind (1, version).bind (2, json).exec();
        return db->lastInsertId();
    }
};

/** The call is refused with a reason, and no row of any table is different. */
template <typename Fn> void refusedWithoutChange (sv::db::Database& db, Fn&& fn)
{
    const auto was = dump (db);
    const auto r = fn();
    INFO (orgtest::why (r));
    CHECK_FALSE (r.ok());
    if (! r.ok()) CHECK_FALSE (r.error().message.empty());
    CHECK (dump (db) == was);
    CHECK (violations (db) == 0);
    CHECK_FALSE (db.inTransaction());
}

} // namespace

TEST_CASE ("Slice links: a linked slice never gets a 1.1 recipe, by Save, by an earlier version or in Recently deleted", "[organisation][slices][links]")
{
    Library l;
    RecipeStore store (*l.db, true);
    refusedWithoutChange (*l.db, [&] { return store.save (l.slices[1], Library::fit (l.part (1))); });
    // the same recipe on a sample of its own: Save as New Sample. No marker and no current version changes
    const auto current = l.db->scalarText ("SELECT group_concat(id || ':' || recipe_id) FROM (SELECT id, recipe_id FROM virtual_samples ORDER BY id)");
    const auto markers = l.db->scalarText ("SELECT group_concat(start_frame || ':' || slice_virtual_id) FROM virtual_slices");
    auto fresh = store.create (l.source, "Amen Break S02 at 140", Library::fit (l.part (1)));
    ORG_REQUIRE_OK (fresh);
    CHECK (l.db->scalarText ("SELECT group_concat(id || ':' || recipe_id) FROM (SELECT id, recipe_id FROM virtual_samples WHERE id <> " + text (fresh->id) + " ORDER BY id)") == current);
    CHECK (l.db->scalarText ("SELECT group_concat(start_frame || ':' || slice_virtual_id) FROM virtual_slices") == markers);
    CHECK (l.db->scalarInt ("SELECT count(*) FROM virtual_slices WHERE slice_virtual_id = " + text (fresh->id)) == 0);
    CHECK (*store.recipe (fresh->recipeId) == Library::fit (l.part (1)));
    ORG_REQUIRE_OK (store.save (fresh->id, Library::fit (l.part (2))));          // and it can go on in 1.1

    // a 1.1 version in a linked slice's list (another program's) cannot be made the current one
    const auto later = l.stored (Library::fit (l.part (0)));
    l.db->prepare ("INSERT INTO virtual_recipe_history (virtual_id, seq, recipe_id, saved_at) VALUES (?1, 7, ?2, 'now')").bind (1, l.slices[0]).bind (2, later).exec();
    const auto version = store.recipe (later);
    ORG_REQUIRE_OK (version);
    refusedWithoutChange (*l.db, [&] { return store.save (l.slices[0], *version, "an earlier version"); });
    // in Recently deleted the marker still points to it
    Organiser o (*l.db);
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { l.slices[1] }));
    refusedWithoutChange (*l.db, [&] { return store.save (l.slices[1], Library::fit (l.part (1))); });
    ORG_REQUIRE_OK (putBackVirtualSamples (o, noGuard, { l.slices[1] }));
    ORG_REQUIRE_OK (store.save (l.slices[1], [&] { auto r = l.part (1); r.level.gainDb = -3; return r; }()));      // 1.0 as before
    CHECK (violations (*l.db) == 0);
    // a linked sample whose recipe row comes later (as in Redo) is checked when the row comes
    try
    {
        sv::db::Transaction t (*l.db);
        l.db->exec ("PRAGMA defer_foreign_keys = ON");
        l.db->exec ("UPDATE virtual_samples SET recipe_id = 5000 WHERE id = " + text (l.slices[2]));
        l.db->exec ("INSERT INTO recipes SELECT 5000, randomblob(32), schema_version, render_version, json, created_at FROM recipes WHERE id = " + text (later));
        t.commit();
        FAIL_CHECK ("the recipe was put under a linked slice");
    }
    catch (const sv::db::Error&) {}
    CHECK (violations (*l.db) == 0);
}

TEST_CASE ("Slice links: Make slices and new slice versions never store 1.1, and never go over a slice that is not 1.0", "[organisation][slices][links]")
{
    Library l;
    Organiser o (*l.db);
    auto other = RecipeStore (*l.db, true).create (l.source, "Second", l.base);
    ORG_REQUIRE_OK (other);
    std::vector<SliceMarker> marks (3); marks[1].startFrame = 22050; marks[2].startFrame = 55125;
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, other->id, marks));
    refusedWithoutChange (*l.db, [&] { return makeSlices (o, noGuard, l.store, other->id, { l.part (0), Library::fit (l.part (1)), l.part (2) }); });
    refusedWithoutChange (*l.db, [&] { return saveSliceVersions (o, noGuard, l.store, l.sliced, { { 22050, Library::fit (l.part (1)) } }); });
    {   // one of two is 1.1: neither is stored
        auto good = l.part (0); good.level.gainDb = -1;
        refusedWithoutChange (*l.db, [&] { return saveSliceVersions (o, noGuard, l.store, l.sliced, { { 0, good }, { 55125, Library::fit (l.part (2)) } }); });
    }
    const auto good = [&] { auto r = l.part (1); r.level.gainDb = -2; return r; }();
    for (const bool readable : { true, false })
    {   // another program left the slice at 1.1, or at a recipe that this version cannot read: it stays as it is
        const auto foreign = readable ? l.stored (Library::fit (l.part (1))) : l.foreignRecipe (l.part (1), "1.9.0");
        const auto was = l.db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + text (l.slices[1]));
        l.asAnotherProgram ("UPDATE virtual_samples SET recipe_id = " + text (foreign) + " WHERE id = " + text (l.slices[1]));
        const auto now = dump (*l.db);
        CHECK_FALSE (saveSliceVersions (o, noGuard, l.store, l.sliced, { { 22050, good } }).ok());
        auto next = *sliceMarkers (*l.db, l.sliced);
        ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, l.sliced, next));                      // nothing changed: nothing written, nothing refused
        CHECK (dump (*l.db) == now);
        SliceMarker more; more.startFrame = 70000; next.push_back (more);
        CHECK_FALSE (saveSliceMarkers (o, noGuard, l.sliced, next).ok());                    // the library is not as it may be: it is not written on
        CHECK (dump (*l.db) == now);
        l.asAnotherProgram ("UPDATE virtual_samples SET recipe_id = " + text (was) + " WHERE id = " + text (l.slices[1]));
    }
    ORG_REQUIRE_OK (saveSliceVersions (o, noGuard, l.store, l.sliced, { { 22050, good } }));
    CHECK (violations (*l.db) == 0);
}

TEST_CASE ("Slice links: plain SQL on any connection of the app is refused too", "[organisation][slices][links]")
{
    Library l;
    const auto r11 = l.stored (Library::fit (l.part (1))), later = l.foreignRecipe (l.part (1), "1.9.0");
    const auto s = text (l.slices[1]), at = " WHERE slice_virtual_id = " + s;
    auto second = sv::db::Database::open (l.file);          // as the workers open it
    for (auto* db : { l.db.get(), second.get() })
        for (const auto& sql : { "UPDATE virtual_samples SET recipe_id = " + text (r11) + " WHERE id = " + s,
                                 "UPDATE virtual_samples SET recipe_id = " + text (later) + " WHERE id = " + s,
                                 "UPDATE virtual_slices SET slice_virtual_id = " + text (l.fitted) + at,
                                 "INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, slice_virtual_id, created_at) VALUES (" + text (l.sliced) + ", 9, 9, 'user', " + text (l.fitted) + ", 'now')",
                                 "INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, slice_virtual_id, created_at) VALUES (" + text (l.sliced) + ", 9, 9, 'user', 99999, 'now')",
                                 "INSERT OR REPLACE INTO recipes SELECT id, hash, '1.1.0', render_version, json, created_at FROM recipes WHERE id = (SELECT recipe_id FROM virtual_samples WHERE id = " + s + ")",
                                 "UPDATE OR REPLACE virtual_samples SET id = " + s + " WHERE id = " + text (l.fitted),
                                 "INSERT OR REPLACE INTO virtual_samples SELECT " + s + ", uuid || 'x', source_sample_id, " + text (r11) + ", name, NULL, NULL, NULL, NULL, NULL, NULL, 0, NULL, NULL, created_at, updated_at, NULL"
                                 " FROM virtual_samples WHERE id = " + s })
        {
            INFO (sql);
            const auto was = dump (*l.db);
            bool refused = false;
            try { sv::db::Transaction t (*db); db->exec (sql); if (violations (*db) > 0) FAIL_CHECK ("the link was made"); t.commit(); }
            catch (const sv::db::Error&) { refused = true; }
            CHECK ((refused || violations (*l.db) == 0));
            CHECK (violations (*l.db) == 0);
            if (refused) CHECK (dump (*l.db) == was);
        }
}

TEST_CASE ("Slice links: Undo, Redo, copies, folders, backups and imports keep the rule", "[organisation][slices][links]")
{
    Library l;
    Organiser o (*l.db);
    RecipeStoreCopier copier; o.setVirtualSampleCopier (&copier);
    {   // a new 1.0 version, its marker staying where it is: Redo sets the recipe before its row is there again
        auto louder = l.part (1); louder.level.gainDb = -4;
        ORG_REQUIRE_OK (saveSliceVersions (o, noGuard, l.store, l.sliced, { { 22050, louder } }));
    }
    const auto slice = l.slices[1], r10 = l.db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + text (slice));
    const auto r11 = l.stored (Library::fit (l.part (1))), later = l.foreignRecipe (l.part (1), "1.9.0"), damaged = l.foreignRecipe (l.part (1), "1.0.0");
    const auto was = dump (*l.db);
    // every step of the slices, all the way back and forth
    int n = 0; while (o.canUndo()) { ORG_REQUIRE_OK (o.undo()); ++n; CHECK (violations (*l.db) == 0); }
    while (o.canRedo()) { ORG_REQUIRE_OK (o.redo()); --n; CHECK (violations (*l.db) == 0); }
    CHECK (n == 0);
    CHECK (dump (*l.db) == was);

    // steps in the history that another program wrote: each would put a recipe that is not 1.0 on a linked slice, or a link on a 1.1 edit
    auto image = [&] (const std::string& table, std::int64_t id) { return *readRow (*l.db, table, id); };
    auto with = [] (RowImage row, const std::string& column, std::int64_t v) { for (auto& [k, c] : row) if (k == column) { c = {}; c.type = Cell::Type::integer; c.i = v; } return row; };
    RowReader reader (*l.db);
    std::vector<ChangeSet> steps;
    for (const auto bad : { r11, later, damaged })
    {
        ChangeSet cs; cs.label = "another recipe";
        cs.rows.push_back ({ "virtual_samples", slice, with (image ("virtual_samples", slice), "recipe_id", bad), image ("virtual_samples", slice) });
        steps.push_back (cs);
    }
    {
        ChangeSet cs; cs.label = "another link";
        GroupChange g { "virtual_slices", l.sliced, reader.readGroup ("virtual_slices", l.sliced), reader.readGroup ("virtual_slices", l.sliced) };
        g.before[1] = with (g.before[1], "slice_virtual_id", l.fitted);
        cs.groups.push_back (g);
        steps.push_back (cs);
    }
    for (const auto& cs : steps)
    {
        INFO (cs.label);
        refusedWithoutChange (*l.db, [&] { return apply (*l.db, cs, Direction::revert); });
        ChangeSet turned = cs;                                      // as Redo
        for (auto& r : turned.rows) std::swap (r.before, r.after);
        for (auto& g : turned.groups) std::swap (g.before, g.after);
        refusedWithoutChange (*l.db, [&] { return apply (*l.db, turned, Direction::reapply); });
        l.db->prepare ("INSERT INTO command_journal (session_uuid, command, payload_json, inverse_json, at, undone) VALUES ('x', 'organisation.change', ?1, '{}', 'now', 0)").bind (1, sv::json::write (cs.toJson())).exec();
        Organiser again (*l.db);
        refusedWithoutChange (*l.db, [&] { return again.undo(); });
        l.db->exec ("DELETE FROM command_journal WHERE id = (SELECT max(id) FROM command_journal)");
    }
    CHECK (l.db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + text (slice)) == r10);

    // copies have no marker; what they are copied from keeps its own
    const auto links = l.db->scalarText ("SELECT group_concat(virtual_id || ':' || start_frame || ':' || slice_virtual_id) FROM virtual_slices");
    NewNode nn; nn.name = "Chops";
    const auto folder = o.create (nn);
    ORG_REQUIRE_OK (folder);
    const auto ref = [] (std::int64_t id) { return ItemRef { ItemRef::Kind::virtualSample, id }; };
    ORG_REQUIRE_OK (o.addItems (*folder, { ref (l.sliced), ref (slice) }));
    ORG_REQUIRE_OK (o.duplicate (*folder));
    auto copy = copier.independentCopy (*l.db, slice);
    ORG_REQUIRE_OK (copy);
    ORG_REQUIRE_OK (RecipeStore (*l.db, true).save (*copy, Library::fit (l.part (1))));
    CHECK (l.db->scalarText ("SELECT group_concat(virtual_id || ':' || start_frame || ':' || slice_virtual_id) FROM virtual_slices") == links);
    CHECK (violations (*l.db) == 0);

    // organisation backup and a collection: out, the folder deleted, in again
    ORG_REQUIRE_OK (o.addItems (*folder, { ref (l.fitted), ref (*copy) }));
    ORG_REQUIRE_OK (writeBackupFile (o, l.dir.path / "organisation.json", {}));
    auto bytes = exportCollection (o, *folder, {});
    ORG_REQUIRE_OK (bytes);
    ORG_REQUIRE_OK (o.remove (*folder));
    CHECK (violations (*l.db) == 0);
    auto backup = readBackupFile (l.dir.path / "organisation.json");
    ORG_REQUIRE_OK (backup);
    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    RestoreOptions ro; ro.mode = RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = l.dir.path / "safety.json"; ro.iconFolder = l.dir.path;
    ORG_REQUIRE_OK (restore (o, *plan, ro));
    auto read = readCollection (*bytes);
    ORG_REQUIRE_OK (read);
    auto in = planCollectionImport (o, *read);
    ORG_REQUIRE_OK (in);
    CollectionImportOptions io; io.iconFolder = l.dir.path;
    ORG_REQUIRE_OK (importCollection (o, *in, io));
    CHECK (violations (*l.db) == 0);
    CHECK (l.db->scalarText ("SELECT group_concat(virtual_id || ':' || start_frame || ':' || slice_virtual_id) FROM virtual_slices") == links);
    CHECK (l.db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + text (slice)) == r10);

    // a backup of the whole database, opened again, has the same protection
    l.db->backupTo (l.dir.path / "copy" / "library.sqlite");
    auto restored = sv::db::openLibraryDatabase (l.dir.path / "copy" / "library.sqlite");
    refusedWithoutChange (*restored, [&] { return RecipeStore (*restored, true).save (slice, Library::fit (l.part (1))); });
}

TEST_CASE ("Slice links: a slice whose marker is gone for good may become 1.1, and no Undo brings the link back", "[organisation][slices][links]")
{
    Library l;
    Organiser o (*l.db);
    RecipeStore store (*l.db, true);
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { l.sliced }));
    refusedWithoutChange (*l.db, [&] { return store.save (l.slices[0], Library::fit (l.part (0))); });     // Put Back would bring the marker back
    ORG_REQUIRE_OK (deleteVirtualSamplesNow (o, noGuard, { l.sliced }));
    CHECK (l.db->scalarInt ("SELECT count(*) FROM virtual_slices") == 0);
    ORG_REQUIRE_OK (store.save (l.slices[0], Library::fit (l.part (0))));
    while (o.canUndo()) if (! o.undo().ok()) break;
    CHECK (violations (*l.db) == 0);
    while (o.canRedo()) if (! o.redo().ok()) break;
    CHECK (violations (*l.db) == 0);
}

TEST_CASE ("Slice links: two connections at once, one links and one saves 1.1; never both", "[organisation][slices][links]")
{
    Library l;
    std::atomic<int> linked { 0 }, saved { 0 };
    for (int round = 0; round < 40; ++round)
    {
        auto v = RecipeStore (*l.db, true).create (l.source, "Free " + text (round), l.part (1));
        ORG_REQUIRE_OK (v);
        l.db->prepare ("UPDATE virtual_slices SET slice_virtual_id = NULL WHERE virtual_id = ?1 AND seq = 1").bind (1, l.sliced).exec();
        std::atomic<int> ready { 0 };
        const auto together = [&] { ++ready; while (ready < 2) std::this_thread::yield(); };
        std::thread a ([&]
        {
            auto db = sv::db::Database::open (l.file);
            together();
            try { sv::db::Transaction t (*db); db->prepare ("UPDATE virtual_slices SET slice_virtual_id = ?1 WHERE virtual_id = ?2 AND seq = 1").bind (1, v->id).bind (2, l.sliced).exec(); t.commit(); ++linked; }
            catch (const sv::db::Error&) {}
        });
        std::thread b ([&]
        {
            auto db = sv::db::Database::open (l.file);
            together();
            if (RecipeStore (*db, true).save (v->id, Library::fit (l.part (1))).ok()) ++saved;
        });
        a.join(); b.join();
        CHECK (violations (*l.db) == 0);
    }
    CHECK (linked + saved == 40);        // exactly one of the two, every time
}

// ---- Review 10: what "readable" means, damage that is there already, and connections of every kind --------------------------------------

namespace {
struct Damage { const char* name; std::string json; };
/** Texts in a row that says 1.0.0 which this app cannot read as a recipe. */
std::vector<Damage> damagedTexts (const Recipe& r)
{
    const auto good = sv::recipe::canonicalJson (r);
    const auto with = [&] (const std::string& from, const std::string& to) { auto s = good; const auto at = s.find (from); REQUIRE (at != std::string::npos); s.replace (at, from.size(), to); return s; };
    return { { "cut off", good.substr (0, good.size() - 20) }, { "not JSON", "damaged" }, { "empty", "" }, { "an empty object", "{}" }, { "a list", "[" + good + "]" },
             { "a member nobody knows", with ("\"time\":{", "\"time\":{\"later\":1,") }, { "a member missing", with ("\"region\":{", "\"regio\":{") },
             { "a number as text", with ("\"start_frame\":22050", "\"start_frame\":\"22050\"") }, { "a region that ends before it starts", with ("\"start_frame\":22050", "\"start_frame\":9900000") },
             { "text after the end", good + "x" }, { "the version twice", with ("{", "{\"schema_version\":\"1.0.0\",") } };
}
/** The schema itself refuses text that is not JSON (json_valid): such a row can only come from a fault of the disk. It is imitated with that check off. */
std::int64_t addRecipe (sv::db::Database& db, const std::string& version, const std::string& json)
{
    db.exec ("PRAGMA ignore_check_constraints = ON");
    db.prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (randomblob(32), ?1, '1.0.0', ?2, 'now')").bind (1, version).bind (2, json).exec();
    db.exec ("PRAGMA ignore_check_constraints = OFF");
    return db.lastInsertId();
}
bool refusedSql (sv::db::Database& db, const std::string& sql)
{
    try { sv::db::Transaction t (db); db.exec (sql); t.commit(); return false; }
    catch (const sv::db::Error&) { return true; }
}
} // namespace

TEST_CASE ("Slice links: a recipe that calls itself 1.0 and cannot be read is refused by the database itself", "[organisation][slices][links]")
{
    Library l;
    const auto s = text (l.slices[1]);
    const auto good = addRecipe (*l.db, "1.0.0", sv::recipe::canonicalJson (l.part (1)));
    auto second = sv::db::Database::open (l.file);
    for (const auto& d : damagedTexts (l.part (1)))
    {
        INFO (d.name);
        REQUIRE_FALSE (sv::recipe::parse (d.json).ok());
        const auto bad = addRecipe (*l.db, "1.0.0", d.json);
        auto free = RecipeStore (*l.db, true).create (l.source, "Free", l.base);
        ORG_REQUIRE_OK (free);
        l.db->exec ("UPDATE virtual_samples SET recipe_id = " + text (bad) + " WHERE id = " + text (free->id));     // no marker points to it: not this rule's matter
        const auto was = dump (*l.db);
        for (auto* db : { l.db.get(), second.get() })
        {
            CHECK (refusedSql (*db, "UPDATE virtual_samples SET recipe_id = " + text (bad) + " WHERE id = " + s));
            CHECK (refusedSql (*db, "UPDATE virtual_slices SET slice_virtual_id = " + text (free->id) + " WHERE slice_virtual_id = " + s));
            CHECK (refusedSql (*db, "INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, slice_virtual_id, created_at) VALUES (" + text (l.sliced) + ", 9, 9, 'user', " + text (free->id) + ", 'now')"));
            // the recipe's row after the slice's, as in Redo
            CHECK (refusedSql (*db, "PRAGMA defer_foreign_keys = ON; UPDATE virtual_samples SET recipe_id = 7000 WHERE id = " + s
                                    + "; INSERT INTO recipes SELECT 7000, randomblob(32), schema_version, render_version, json, created_at FROM recipes WHERE id = " + text (bad)));
        }
        CHECK (dump (*l.db) == was);
    }
    // a version in the column that is not the text's, either way
    auto fit = sv::recipe::canonicalJson (Library::fit (l.part (1)));
    CHECK (refusedSql (*l.db, "UPDATE virtual_samples SET recipe_id = " + text (addRecipe (*l.db, "1.0.0", fit)) + " WHERE id = " + s));
    CHECK (refusedSql (*l.db, "UPDATE virtual_samples SET recipe_id = " + text (addRecipe (*l.db, "1.1.0", sv::recipe::canonicalJson (l.part (1)))) + " WHERE id = " + s));
    CHECK (violations (*l.db) == 0);
    CHECK_FALSE (refusedSql (*l.db, "UPDATE virtual_samples SET recipe_id = " + text (good) + " WHERE id = " + s));
}

TEST_CASE ("Slice links: a library that is damaged already stays as it is, and can be repaired by hand", "[organisation][slices][links]")
{
    std::vector<Damage> all;
    { Library l; all = damagedTexts (l.part (1)); all.push_back ({ "1.1", sv::recipe::canonicalJson (Library::fit (l.part (1))) }); }
    for (const auto& d : all)
    {
        INFO (d.name);
        Library l;
        Organiser o (*l.db);
        const auto bad = addRecipe (*l.db, d.name == std::string ("1.1") ? "1.1.0" : "1.0.0", d.json);
        l.asAnotherProgram ("UPDATE virtual_samples SET recipe_id = " + text (bad) + " WHERE id = " + text (l.slices[1]));
        const auto now = dump (*l.db);
        const auto same = [&] (bool ok) { CHECK_FALSE (ok); CHECK (dump (*l.db) == now); };
        auto louder = l.part (1); louder.level.gainDb = -4;
        same (RecipeStore (*l.db, true).save (l.slices[1], louder).ok());                    // Save over it
        same (RecipeStore (*l.db).save (l.slices[1], l.part (1)).ok());
        same (saveSliceVersions (o, noGuard, l.store, l.sliced, { { 22050, louder } }).ok());
        auto marks = *sliceMarkers (*l.db, l.sliced);
        SliceMarker more; more.startFrame = 70000;
        marks.push_back (more);
        const auto refused = saveSliceMarkers (o, noGuard, l.sliced, marks);
        same (refused.ok());
        INFO (orgtest::why (refused));
        CHECK (refused.error().message.find ("Amen Break S02") != std::string::npos);       // the reason names the slice
        more.detector = "equal"; more.startFrame = 71000;
        same (replaceDetectedMarkers (o, noGuard, l.sliced, { more }).ok());
        RecipeStoreCopier copier;
        if (d.name != std::string ("1.1")) same (copier.independentCopy (*l.db, l.slices[1]).ok());
        // opening the file again changes nothing and does not refuse the library
        { auto again = sv::db::openLibraryDatabase (l.file); CHECK (dump (*again) == now); }
        // the way out is a person's: delete that slice for good. Its marker stays, free, and the set can be changed again
        ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { l.slices[1] }));
        ORG_REQUIRE_OK (deleteVirtualSamplesNow (o, noGuard, { l.slices[1] }));
        CHECK (violations (*l.db) == 0);
        ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, l.sliced, marks));
        CHECK (violations (*l.db) == 0);
    }
}

TEST_CASE ("Slice links: a stored recipe whose text is damaged is not taken for the one with its hash", "[organisation][slices][links]")
{
    Library l;
    RecipeStore store (*l.db, true);
    auto r = l.part (1); r.level.gainDb = -7;
    const auto id = l.stored (r);
    for (const auto& name : [&] { std::vector<std::string> n; auto st = l.db->prepare ("SELECT name FROM sqlite_master WHERE type = 'trigger' AND tbl_name = 'recipes'"); while (st.step()) n.push_back (st.text (0)); return n; }())
        l.db->exec ("DROP TRIGGER \"" + name + "\"");
    l.db->exec ("PRAGMA ignore_check_constraints = ON; UPDATE recipes SET json = substr(json, 1, 40) WHERE id = " + text (id) + "; PRAGMA ignore_check_constraints = OFF");
    refusedWithoutChange (*l.db, [&] { return store.put (r); });
    refusedWithoutChange (*l.db, [&] { return store.create (l.source, "On a damaged row", r); });
    refusedWithoutChange (*l.db, [&] { return store.save (l.slices[1], r); });
    refusedWithoutChange (*l.db, [&] { return store.save (l.fitted, r); });
}

TEST_CASE ("Slice links: every way to a connection that can write has the rule", "[organisation][slices][links]")
{
    Library l;
    const auto r11 = l.stored (Library::fit (l.part (1)));
    const auto bad = "UPDATE virtual_samples SET recipe_id = " + text (r11) + " WHERE id = " + text (l.slices[1]);
    // opened before the library had any table: another connection makes them, as at the first start
    const auto fresh = l.dir.path / "fresh" / "library.sqlite";
    std::filesystem::create_directories (fresh.parent_path());
    auto early = sv::db::Database::open (fresh);
    {
        auto other = sv::db::openLibraryDatabase (fresh);
        other->exec ("ATTACH '" + l.file.string() + "' AS lib; PRAGMA foreign_keys = OFF;"
                     "INSERT INTO recipes SELECT * FROM lib.recipes; INSERT INTO virtual_samples SELECT * FROM lib.virtual_samples; INSERT INTO virtual_slices SELECT * FROM lib.virtual_slices;");
    }
    early->exec ("PRAGMA foreign_keys = OFF");
    CHECK (refusedSql (*early, bad));
    CHECK (refusedSql (*early, bad));            // also after the first refusal, which rolled everything back
    early.reset();
    CHECK (refusedSql (*sv::db::Database::open (fresh), bad));
    // a backup, a migrated file and a connection of another thread
    l.db->backupTo (l.dir.path / "copy.sqlite");
    CHECK (refusedSql (*sv::db::Database::open (l.dir.path / "copy.sqlite"), bad));
    CHECK (refusedSql (*sv::db::openLibraryDatabase (l.file), bad));
    bool there = false;
    std::thread ([&] { there = refusedSql (*sv::db::Database::open (l.file), bad); }).join();
    CHECK (there);
    {   // the interface's connection, inside a Batch, inside a nested transaction, and after a rollback
        auto db = sv::db::openLibraryDatabase (l.file);
        db->setInteractive();
        CHECK (refusedSql (*db, bad));
        { sv::db::Transaction t (*db); CHECK (refusedSql (*db, bad)); CHECK (refusedSql (*db, bad)); }
        CHECK (refusedSql (*db, bad));
        try { sv::db::Batch b (*db); db->prepare (bad).exec(); b.commit(); FAIL_CHECK ("a Batch wrote it"); } catch (const sv::db::Error&) {}
    }
    auto reader = sv::db::Database::open (l.file, sv::db::Database::Mode::readOnly);
    CHECK (refusedSql (*reader, "UPDATE virtual_samples SET name = 'x'"));
    CHECK (violations (*l.db) == 0);
}

TEST_CASE ("Slice links: a break with 1,000 slices: what the full reading costs (no limit, for the record)", "[organisation][slices][links]")
{
    Library l;
    Organiser o (*l.db);
    auto many = RecipeStore (*l.db, true).create (l.source, "Many", l.base);
    ORG_REQUIRE_OK (many);
    std::vector<SliceMarker> marks;
    std::vector<Recipe> parts;
    for (int i = 0; i < 1000; ++i) { SliceMarker m; m.startFrame = i * 88; marks.push_back (m); auto r = l.base; r.region.startFrame = i * 88; r.region.endFrame = i == 999 ? 88200 : (i + 1) * 88; parts.push_back (r); }
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, many->id, marks));
    const auto ms = [] (const std::function<void()>& f) { const auto t = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count(); };
    const auto make = ms ([&] { ORG_REQUIRE_OK (makeSlices (o, noGuard, l.store, many->id, parts)); });
    SliceMarker more; more.startFrame = 44; marks.push_back (more);
    const auto save = ms ([&] { ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, many->id, marks)); });
    sv::db::unguardSliceLinks (*l.db);
    ORG_REQUIRE_OK (o.undo());
    const auto without = ms ([&] { ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, many->id, marks)); });
    std::printf ("slice links: 1,000 slices made in %.0f ms; one marker more in %.0f ms, without the triggers %.0f ms\n", make, save, without);
}

// ---- Review 11, section 4: statements outside any transaction, on a connection that was opened before the library had its slice markers ----

namespace {
/** A statement on its own, outside a transaction of ours, as exec() or as a prepared one. */
bool refusedDirect (sv::db::Database& db, const std::string& sql, bool prepared)
{
    try { if (prepared) db.prepare (sql).exec(); else db.exec (sql); return false; }
    catch (const sv::db::Error&) { return true; }
}
/** The library `l` once more in a new file, whose first connection was there before any table was. */
struct Early
{
    std::filesystem::path file;
    std::unique_ptr<sv::db::Database> db;
    explicit Early (const std::filesystem::path& folder) : file (folder / "library.sqlite") { std::filesystem::create_directories (folder); db = sv::db::Database::open (file); db->exec ("PRAGMA foreign_keys = OFF"); }
    void filledFrom (const std::filesystem::path& library)
    {
        auto other = sv::db::openLibraryDatabase (file);
        other->exec ("PRAGMA foreign_keys = OFF; ATTACH '" + library.string() + "' AS lib; INSERT INTO recipes SELECT * FROM lib.recipes;"
                     "INSERT INTO virtual_samples SELECT * FROM lib.virtual_samples; INSERT INTO virtual_slices SELECT * FROM lib.virtual_slices;");
    }
};
std::string tableSql (sv::db::Database& db, const std::string& name) { return db.scalarText ("SELECT sql FROM sqlite_master WHERE type = 'table' AND name = '" + name + "'") + ";"; }
int denyThirdTrigger (void*, int action, const char* name, const char*, const char*, const char*)
{ return action == SQLITE_CREATE_TEMP_TRIGGER && std::string (name) == "sv_slice_made" ? SQLITE_DENY : SQLITE_OK; }
} // namespace

TEST_CASE ("Slice links: a statement outside any transaction has the rule too, on a connection that is older than the tables", "[organisation][slices][links][direct]")
{
    Library l;
    const auto s = text (l.slices[1]);
    const auto r11 = l.stored (Library::fit (l.part (1))), damaged = addRecipe (*l.db, "1.0.0", "{}");
    const auto good = l.stored ([&] { auto r = l.part (1); r.level.gainDb = -5; return r; }());
    int n = 0;
    for (const auto& bad : { "UPDATE virtual_samples SET recipe_id = " + text (r11) + " WHERE id = " + s,
                             "UPDATE virtual_samples SET recipe_id = " + text (damaged) + " WHERE id = " + s,
                             "UPDATE virtual_slices SET slice_virtual_id = " + text (l.fitted) + " WHERE slice_virtual_id = " + s,
                             "INSERT INTO virtual_slices (virtual_id, seq, start_frame, detector, slice_virtual_id, created_at) VALUES (" + text (l.sliced) + ", 9, 9, 'user', " + text (l.fitted) + ", 'now')" })
        for (const bool prepared : { false, true })
        {
            INFO (bad << (prepared ? " (prepared)" : ""));
            Early e (l.dir.path / ("early" + text (n++)));
            e.filledFrom (l.file);
            const auto was = dump (*l.db);
            CHECK (refusedDirect (*e.db, bad, prepared));
            CHECK (refusedDirect (*e.db, bad, ! prepared));
            CHECK (violations (*e.db) == 0);
            CHECK_FALSE (refusedDirect (*e.db, "UPDATE virtual_samples SET recipe_id = " + text (good) + " WHERE id = " + s, prepared));     // 1.0 as ever
            CHECK_FALSE (e.db->inTransaction());
            CHECK (dump (*l.db) == was);
        }
}

TEST_CASE ("Slice links: outside a transaction, one text that makes the tables and a wrong link stops at the link", "[organisation][slices][links][direct]")
{
    Library l;
    const auto r11 = l.stored (Library::fit (l.part (1)));
    Early e (l.dir.path / "one");
    e.db->exec ("ATTACH '" + l.file.string() + "' AS lib");
    std::string all;
    for (const char* t : { "recipes", "virtual_samples", "virtual_slices" }) all += tableSql (*l.db, t) + "INSERT INTO main." + t + " SELECT * FROM lib." + t + ";";
    CHECK (refusedDirect (*e.db, all + " UPDATE main.virtual_samples SET recipe_id = " + text (r11) + " WHERE id = " + text (l.slices[1]) + "; UPDATE main.virtual_samples SET name = 'after'", false));
    CHECK (e.db->scalarInt ("SELECT count(*) FROM main.virtual_slices") == 3);           // what came before it stays, as with every text outside a transaction
    CHECK (e.db->scalarInt ("SELECT count(*) FROM main.virtual_samples WHERE name = 'after'") == 0);
    e.db->exec ("DETACH lib");
    CHECK (violations (*e.db) == 0);
}

TEST_CASE ("Slice links: outside a transaction, a statement that was compiled before the markers came has the rule when it runs", "[organisation][slices][links][direct]")
{
    Library l;
    const auto s = text (l.slices[1]);
    const auto r11 = l.stored (Library::fit (l.part (1)));
    const auto file = l.dir.path / "old.sqlite";
    l.db->backupTo (file);
    const auto table = tableSql (*l.db, "virtual_slices");
    {   // as an older library, before it had slice markers
        auto raw = sv::db::Database::open (file);
        sv::db::unguardSliceLinks (*raw);
        raw->exec ("PRAGMA foreign_keys = OFF; DROP TABLE virtual_slices");
    }
    auto early = sv::db::Database::open (file);
    auto names = early->prepare ("SELECT id FROM virtual_samples ORDER BY id");
    REQUIRE (names.step());                                          // a list that is being read all the while
    std::int64_t read = 1;
    auto stale = early->prepare ("UPDATE virtual_samples SET recipe_id = ?1 WHERE id = ?2");
    {
        auto other = sv::db::Database::open (file);
        other->exec ("PRAGMA foreign_keys = OFF; ATTACH '" + l.file.string() + "' AS lib; " + table + " INSERT INTO main.virtual_slices SELECT * FROM lib.virtual_slices");
    }
    while (names.step()) ++read;
    CHECK (read == early->scalarInt ("SELECT count(*) FROM virtual_samples"));
    bool refused = false;
    try { stale.bind (1, r11).bind (2, l.slices[1]).exec(); } catch (const sv::db::Error&) { refused = true; }
    CHECK (refused);
    CHECK (violations (*early) == 0);
    // while a list is being read
    auto again = early->prepare ("SELECT id FROM virtual_samples ORDER BY id");
    REQUIRE (again.step());
    CHECK (refusedDirect (*early, "UPDATE virtual_samples SET recipe_id = " + text (r11) + " WHERE id = " + s, true));
    read = 1; while (again.step()) ++read;
    CHECK (read == early->scalarInt ("SELECT count(*) FROM virtual_samples"));
}

TEST_CASE ("Slice links: BEGIN and ROLLBACK as plain statements do not get round the rule", "[organisation][slices][links][direct]")
{
    Library l;
    const auto bad = "UPDATE virtual_samples SET recipe_id = " + text (l.stored (Library::fit (l.part (1)))) + " WHERE id = " + text (l.slices[1]);
    for (const bool prepared : { false, true })
    {
        Early e (l.dir.path / (prepared ? "b" : "a"));
        e.db->exec ("BEGIN");                                        // the tables come while it is open
        e.filledFrom (l.file);
        CHECK (refusedDirect (*e.db, bad, prepared));
        CHECK (e.db->inTransaction());
        e.db->exec ("SAVEPOINT s");
        CHECK (refusedDirect (*e.db, bad, prepared));
        e.db->exec ("ROLLBACK TO s; RELEASE s");
        CHECK (refusedDirect (*e.db, bad, prepared));
        e.db->prepare ("ROLLBACK").exec();
        CHECK (refusedDirect (*e.db, bad, prepared));                // what was set up inside went with the ROLLBACK
        { sv::db::Transaction t (*e.db); CHECK (refusedDirect (*e.db, bad, prepared)); }
        CHECK (refusedDirect (*e.db, bad, prepared));
        CHECK (violations (*e.db) == 0);
    }
}

TEST_CASE ("Slice links: a rule that could be set only in part refuses the write, and is complete the next time", "[organisation][slices][links][direct]")
{
    Library l;
    const auto s = text (l.slices[1]);
    const auto bad = "UPDATE virtual_samples SET recipe_id = " + text (l.stored (Library::fit (l.part (1)))) + " WHERE id = " + s;
    const auto good = "UPDATE virtual_samples SET recipe_id = " + text (l.stored ([&] { auto r = l.part (1); r.level.gainDb = -5; return r; }())) + " WHERE id = " + s;
    for (const bool prepared : { false, true })
    {
        Early e (l.dir.path / (prepared ? "b" : "a"));
        e.filledFrom (l.file);
        sqlite3_set_authorizer (e.db->handle(), denyThirdTrigger, nullptr);
        const auto was = e.db->scalarText ("SELECT group_concat(id || ':' || recipe_id) FROM (SELECT * FROM virtual_samples ORDER BY id)");
        CHECK (refusedDirect (*e.db, good, prepared));               // even a good one: the rule does not stand yet
        CHECK (refusedDirect (*e.db, good, prepared));
        CHECK (refusedSql (*e.db, good));                            // and in a transaction
        CHECK (e.db->scalarText ("SELECT group_concat(id || ':' || recipe_id) FROM (SELECT * FROM virtual_samples ORDER BY id)") == was);      // reading goes on
        CHECK_FALSE (e.db->inTransaction());
        sqlite3_set_authorizer (e.db->handle(), nullptr, nullptr);
        CHECK (refusedDirect (*e.db, bad, prepared));
        CHECK_FALSE (refusedDirect (*e.db, good, prepared));
        CHECK (e.db->scalarInt ("SELECT count(*) FROM sqlite_temp_master WHERE type = 'trigger'") == 5);
        CHECK (violations (*e.db) == 0);
    }
}

TEST_CASE ("Slice links: a library whose slice tables have lost a part is not written on outside a transaction", "[organisation][slices][links][direct]")
{
    Library l;
    const auto s = text (l.slices[1]);
    const auto r11 = l.stored (Library::fit (l.part (1)));
    for (const bool column : { true, false })
    {   // the link's column has another name; or the recipes are not there at all
        INFO ((column ? "a column" : "a table"));
        Early e (l.dir.path / (column ? "c" : "t"));
        e.filledFrom (l.file);
        {
            auto raw = sv::db::Database::open (e.file);
            sv::db::unguardSliceLinks (*raw);
            raw->exec (column ? "PRAGMA foreign_keys = OFF; ALTER TABLE virtual_slices RENAME COLUMN slice_virtual_id TO lost" : "PRAGMA foreign_keys = OFF; ALTER TABLE recipes RENAME TO lost");
        }
        const auto change = "UPDATE virtual_samples SET recipe_id = " + text (r11) + " WHERE id = " + s;
        if (column) { CHECK (refusedDirect (*e.db, change, false)); CHECK (refusedDirect (*e.db, change, true)); continue; }
        // without recipes nothing can be judged yet; when they are there again the rule stands
        { auto raw = sv::db::Database::open (e.file); raw->exec ("PRAGMA foreign_keys = OFF; ALTER TABLE lost RENAME TO recipes"); }
        CHECK (refusedDirect (*e.db, change, true));
        CHECK (violations (*e.db) == 0);
    }
}
