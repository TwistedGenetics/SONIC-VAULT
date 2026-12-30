// Review 10, package B (ADR-0041): Save of a break and its slice markers is one transaction and one undo step, and a fitted slice is saved as a
// new sample. The functions here are the ones the app's editor window calls (EditorDocument), on temporary libraries. Written before the change.
#include "EditorTestSupport.h"
#include "sv/db/Database.h"
#include "sv/editor/EditorDocument.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/Slices.h"
#include <catch2/catch_test_macros.hpp>

using namespace sv::editor;
namespace vt = sv::virt;
namespace rc = sv::recipe;

namespace {

std::string text (std::int64_t v) { return std::to_string (v); }

struct Store final : vt::SliceRecipeStore       // as the app's, with 1.1 allowed: what must not happen is refused by the rule, not by the switch
{
    sv::Result<std::int64_t> createSlice (sv::db::Database& db, std::int64_t src, const std::string& name, const rc::Recipe& r, std::int64_t of) override
    { auto v = RecipeStore (db, true).create (src, name, r, of); if (! v) return v.error(); return v->id; }
    sv::Result<void> saveVersion (sv::db::Database& db, std::int64_t id, const rc::Recipe& r, const std::string& note) override
    { auto v = RecipeStore (db, true).save (id, r, note); if (! v) return v.error(); return {}; }
};

std::string dump (sv::db::Database& db, std::vector<std::string> tables = { "recipes", "virtual_samples", "virtual_recipe_history", "virtual_slices", "collection_nodes", "collection_items", "command_journal" })
{
    std::string out;
    for (const auto& table : tables)
    {
        auto cols = db.prepare ("SELECT group_concat('quote(\"' || name || '\")', ' || ''|'' || ') FROM pragma_table_info('" + table + "')");
        cols.step();
        auto st = db.prepare ("SELECT " + cols.text (0) + " FROM \"" + table + "\" ORDER BY 1");
        out += "== " + table + "\n";
        while (st.step()) out += st.text (0) + "\n";
    }
    return out;
}
const std::vector<std::string> sliceTables { "virtual_samples", "virtual_recipe_history", "virtual_slices" };

vt::SliceMarker at (std::int64_t f) { vt::SliceMarker m; m.startFrame = f; return m; }

struct Lib
{
    svtest::TempDir tmp;
    std::filesystem::path wav = tmp.path / "lib" / "Amen_170.wav";
    std::unique_ptr<sv::db::Database> db;
    std::unique_ptr<vt::Organiser> org;
    std::unique_ptr<EditorDocument> doc;
    Store store;
    std::vector<std::int64_t> slices;
    std::string wavBefore;

    Lib()
    {
        std::filesystem::create_directories (tmp.path / "lib");
        svtest::editor::writeWav16 (wav, svtest::editor::integerSignal ("lcg", 44100, 2, 17), 44100, 2);
        wavBefore = svtest::editor::fileSha256 (wav);
        db = sv::db::openLibraryDatabase (tmp.path / "library.sqlite");
        db->exec ("INSERT INTO volumes (id, name) VALUES (1, 'SSD');"
                  "INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'L', 'Lib', 1, '', 'now');"
                  "INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0);"
                  "INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
                  "  VALUES (7, '9d4b1e2c-0f6a-5b7d-8c9e-1a2b3c4d5e6f', 1, 1, 'Amen_170.wav', 'Amen_170.wav', 'wav', 10, 1, 'now', 'now');");
        org = std::make_unique<vt::Organiser> (*db);
        doc = open (std::nullopt);
    }
    ~Lib() { CHECK (svtest::editor::fileSha256 (wav) == wavBefore); }

    std::unique_ptr<EditorDocument> open (std::optional<std::int64_t> id, bool schema11 = true)
    {
        auto info = EditorDocument::sourceInfo (*db, 7, wav);
        REQUIRE (info);
        auto pcm = EditorDocument::decode (*info);
        REQUIRE (pcm);
        auto d = EditorDocument::open (*db, *info, *pcm, id, openRuleInForce, schema11);
        REQUIRE (d);
        return std::move (*d);
    }
    void edit (double gain) { auto r = doc->controller().recipe(); r.level.gainDb = gain; REQUIRE (doc->controller().openRecipe (r, "gain").kind != Applied::Kind::refused); REQUIRE (doc->modified()); }
    rc::Recipe part (std::int64_t a, std::int64_t b) const { auto r = doc->controller().recipe(); r.region.startFrame = a; r.region.endFrame = b; return r; }
    /** The break saved, with markers at 0, 11025 and 22050 and their three slices. */
    void chopped()
    {
        edit (-1);
        REQUIRE (doc->save (*org, {}, store, { {}, {}, std::vector { at (0), at (11025), at (22050) } }).ok());
        auto made = vt::makeSlices (*org, {}, store, doc->virtualSample()->id, { part (0, 11025), part (11025, 22050), part (22050, 44100) });
        REQUIRE (made.ok());
        slices = made->created;
        REQUIRE (slices.size() == 3);
    }
    std::int64_t recipeOf (std::int64_t id) { return db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + text (id)); }
    /** As another program, or a fault of the disk, would leave slice i: a recipe that this app cannot use there. */
    void damage (std::size_t i, const std::string& version, const std::string& json)
    {
        auto raw = sv::db::Database::open (tmp.path / "library.sqlite");
        sv::db::unguardSliceLinks (*raw);
        raw->exec ("PRAGMA ignore_check_constraints = ON");       // a text that is not JSON: the schema refuses it, a fault of the disk does not ask
        raw->prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (randomblob(32), ?1, '9.0.0', ?2, 'now')").bind (1, version).bind (2, json).exec();
        raw->prepare ("UPDATE virtual_samples SET recipe_id = ?1 WHERE id = ?2").bind (1, raw->lastInsertId()).bind (2, slices[i]).exec();
    }
};

rc::Recipe fitted (rc::Recipe r)
{
    const auto a = r.region.startFrame, b = r.region.endFrame;
    rc::setSlices (r, { a, (a + b) / 2 }, 170, 140, rc::SliceTail::gap);
    return r;
}

/** Refused with a reason; no row of any table is another one, and the document is as unsaved as it was. */
template <typename Fn> void refusedWithoutChange (Lib& l, Fn&& fn)
{
    const auto was = dump (*l.db);
    const auto id = l.doc->virtualSample() ? l.doc->virtualSample()->id : 0;
    const auto versions = l.doc->versions().size();
    const bool modified = l.doc->modified();
    const auto top = l.org->undoTopId();
    const auto r = fn();
    CHECK_FALSE (r.ok());
    if (! r.ok()) { INFO (r.error().message); CHECK_FALSE (r.error().message.empty()); }
    CHECK (dump (*l.db) == was);
    CHECK_FALSE (l.db->inTransaction());
    CHECK ((l.doc->virtualSample() ? l.doc->virtualSample()->id : 0) == id);
    CHECK (l.doc->versions().size() == versions);
    CHECK (l.doc->modified() == modified);
    CHECK (l.org->undoTopId() == top);
}

} // namespace

TEST_CASE ("slice save: a damaged link refuses the whole Save, the break's version too", "[editor][document][slice-save]")
{
    struct Damage { const char* name; std::string version; std::function<std::string (std::string)> json; };
    const auto put = [] (std::string s, const std::string& from, const std::string& to) { s.replace (s.find (from), from.size(), to); return s; };
    const std::vector<Damage> all {
        { "a member of a later version", "1.9.0", [&] (std::string s) { return put (put (s, "\"1.0.0\"", "\"1.9.0\""), "\"time\":{", "\"time\":{\"later\":1,"); } },
        { "1.0 with a member nobody knows", "1.0.0", [&] (std::string s) { return put (s, "\"time\":{", "\"time\":{\"later\":1,"); } },
        { "cut off", "1.0.0", [] (std::string s) { return s.substr (0, s.size() / 2); } },
        { "no text", "1.0.0", [] (std::string) { return std::string ("{}"); } },
    };
    for (const auto& d : all)
    {
        INFO (d.name);
        Lib l;
        l.chopped();
        l.damage (1, d.version, d.json (rc::canonicalJson (l.part (11025, 22050))));
        l.edit (-3);
        // a new marker: the set is written again, and the damaged link with it. That is refused, so the break is not saved either
        refusedWithoutChange (l, [&] { return l.doc->save (*l.org, {}, l.store, { {}, {}, std::vector { at (0), at (11025), at (22050), at (30000) } }); });
        // the damaged slice's own marker moved
        refusedWithoutChange (l, [&] { return l.doc->save (*l.org, {}, l.store, { { { 11025, l.part (12000, 22050) } }, "moved", std::nullopt }); });
        // its neighbour gets a version, which goes well, and then the markers are refused
        refusedWithoutChange (l, [&] { return l.doc->save (*l.org, {}, l.store, { { { 22050, l.part (22050, 40000) } }, "moved", std::vector { at (0), at (11025), at (22050), at (40000) } }); });
        // nothing about the slices changes: the break alone can be saved, and the damaged slice stays as it is
        const auto foreign = l.recipeOf (l.slices[1]);
        REQUIRE (l.doc->save (*l.org, {}, l.store, { {}, {}, std::vector { at (0), at (11025), at (22050) } }).ok());
        CHECK_FALSE (l.doc->modified());
        CHECK (l.doc->versions().size() == 2);
        CHECK (l.recipeOf (l.slices[1]) == foreign);
    }
}

TEST_CASE ("slice save: the first Save and Save As leave no sample behind without its markers", "[editor][document][slice-save]")
{
    Lib l;
    refusedWithoutChange (l, [&] { return l.doc->save (*l.org, {}, l.store, { {}, {}, std::vector { at (0), at (500), at (500) } }); });
    l.edit (-2);
    refusedWithoutChange (l, [&] { return l.doc->save (*l.org, {}, l.store, { {}, {}, std::vector { at (0), at (-5) } }); });
    for (const bool variation : { false, true })
        refusedWithoutChange (l, [&] { return l.doc->saveNewWithMarkers (*l.org, {}, "Copy", variation, { at (0), at (500), at (500) }); });
    const auto busy = [] () -> std::optional<std::string> { return "a backup is running"; };
    refusedWithoutChange (l, [&] { return l.doc->save (*l.org, busy, l.store, { {}, {}, std::vector { at (0) } }); });
    auto copy = l.doc->saveNewWithMarkers (*l.org, {}, "Copy", false, { at (0), at (500) });
    REQUIRE (copy.ok());
    CHECK (l.doc->virtualSample()->id == copy->id);
    CHECK (vt::sliceMarkers (*l.db, copy->id)->size() == 2);
    CHECK_FALSE (l.doc->modified());
}

TEST_CASE ("slice save: a failure at the very end, in the undo journal, changes nothing", "[editor][document][slice-save]")
{
    Lib l;
    l.chopped();
    l.edit (-3);
    l.db->exec ("CREATE TEMP TRIGGER journal_full BEFORE INSERT ON main.command_journal BEGIN SELECT RAISE(ABORT, 'disk full'); END");
    const auto markers = std::vector { at (0), at (11025), at (22050), at (30000) };
    refusedWithoutChange (l, [&] { return l.doc->save (*l.org, {}, l.store, { { { 22050, l.part (22050, 30000) } }, "moved", markers }); });
    refusedWithoutChange (l, [&] { return l.doc->saveNewWithMarkers (*l.org, {}, "Copy", false, { at (0), at (500) }); });
    l.db->exec ("DROP TRIGGER temp.journal_full");
    REQUIRE (l.doc->save (*l.org, {}, l.store, { { { 22050, l.part (22050, 30000) } }, "moved", markers }).ok());
    CHECK_FALSE (l.doc->modified());
}

TEST_CASE ("slice save: versions and markers are one undo step", "[editor][document][slice-save]")
{
    Lib l;
    l.chopped();
    const auto before = dump (*l.db, { "virtual_slices" });
    const auto sliceWas = l.recipeOf (l.slices[2]);
    const auto steps = l.org->undoCount();
    l.edit (-3);
    REQUIRE (l.doc->save (*l.org, {}, l.store, { { { 22050, l.part (22050, 30000) } }, "moved", std::vector { at (0), at (11025), at (22050), at (30000) } }).ok());
    const auto after = dump (*l.db, sliceTables);
    CHECK (l.org->undoCount() == steps + 1);
    CHECK (l.org->undoLabel() == "Save a new version of “Amen_170 S03”");
    CHECK (l.recipeOf (l.slices[2]) != sliceWas);
    const auto broken = l.recipeOf (l.doc->virtualSample()->id);
    for (int i = 0; i < 2; ++i)
    {
        REQUIRE (l.org->undo().ok());
        CHECK (dump (*l.db, { "virtual_slices" }) == before);
        CHECK (l.recipeOf (l.slices[2]) == sliceWas);
        CHECK (l.recipeOf (l.doc->virtualSample()->id) == broken);      // the break's own version stays, as always
        REQUIRE (l.org->redo().ok());
        CHECK (dump (*l.db, sliceTables) == after);
    }
    // only markers, and only the recipe
    REQUIRE (l.doc->save (*l.org, {}, l.store, { {}, {}, std::vector { at (0), at (11025), at (22050), at (31000) } }).ok());
    CHECK (l.org->undoCount() == steps + 2);
    CHECK (l.org->undoLabel() == "Edit slice markers of “Amen_170”");
    l.edit (-4);
    REQUIRE (l.doc->save (*l.org, {}, l.store, { {}, {}, std::vector { at (0), at (11025), at (22050), at (31000) } }).ok());
    CHECK (l.org->undoCount() == steps + 2);
}

TEST_CASE ("slice save: a fitted slice is saved as a new sample, never over the slice", "[editor][document][slice-save]")
{
    Lib l;
    l.chopped();
    const auto slice = l.slices[1], was = l.recipeOf (slice);
    const auto links = dump (*l.db, { "virtual_slices" });
    for (const bool allowed : { false, true })
    {
        INFO ("1.1 may be written: " << allowed);
        l.doc = l.open (slice, allowed);
        CHECK_FALSE (l.doc->onlyAsNewSample().has_value());
        const auto fit = fitted (l.doc->controller().recipe());
        REQUIRE (l.doc->controller().openRecipe (fit, "Fit to 140").kind != Applied::Kind::refused);
        REQUIRE (l.doc->onlyAsNewSample().has_value());
        refusedWithoutChange (l, [&] { return l.doc->save(); });
        refusedWithoutChange (l, [&] { return l.doc->save (*l.org, {}, l.store, { {}, {}, std::vector { at (11025) } }); });
        if (! allowed)
        {   // the switch: off in the app. Nothing of 1.1 is written anywhere
            refusedWithoutChange (l, [&] { return l.doc->saveAs ("Amen S02 at 140"); });
            refusedWithoutChange (l, [&] { return l.doc->saveNewWithMarkers (*l.org, {}, "Amen S02 at 140", false, { at (11025) }); });
            CHECK (l.db->scalarInt ("SELECT count(*) FROM recipes WHERE schema_version <> '1.0.0'") == 0);
            continue;
        }
        auto made = l.doc->saveNewWithMarkers (*l.org, {}, "Amen S02 at 140", false, { at (11025), at (15000) });
        REQUIRE (made.ok());
        CHECK (made->id != slice);
        CHECK_FALSE (l.doc->modified());
        CHECK_FALSE (l.doc->onlyAsNewSample().has_value());
        CHECK (l.recipeOf (slice) == was);
        CHECK (l.db->scalarInt ("SELECT count(*) FROM virtual_slices WHERE slice_virtual_id = " + text (made->id)) == 0);
        CHECK (l.db->scalarText ("SELECT group_concat(start_frame || ':' || slice_virtual_id) FROM virtual_slices WHERE slice_virtual_id IS NOT NULL ORDER BY 1")
               == "0:" + text (l.slices[0]) + ",11025:" + text (l.slices[1]) + ",22050:" + text (l.slices[2]));
        // opened again it is the same edit, and it goes on as 1.1 under its own name
        l.doc = l.open (made->id);
        CHECK (rc::canonicalJson (l.doc->controller().recipe()) == rc::canonicalJson (fit));
        auto next = fit;
        rc::setSlices (next, *fit.time.slicePoints, 170, 150, rc::SliceTail::gap);
        REQUIRE (l.doc->controller().openRecipe (next, "Fit to 150").kind != Applied::Kind::refused);
        CHECK (l.doc->save().ok());
        // back at the slice: a 1.0 edit of it is saved over it as ever
        l.doc = l.open (slice);
        l.edit (-6);
        CHECK (l.doc->save().ok());
        CHECK (l.recipeOf (slice) != was);
    }
}

TEST_CASE ("slice save: 'Slices to N samples' is two operations: Save, then the slices, each whole by itself and with a step of its own", "[editor][document][slice-save]")
{
    Lib l;
    l.edit (-1);
    const auto markers = std::vector { at (0), at (11025), at (22050) };
    const auto steps = l.org->undoCount();
    REQUIRE (l.doc->save (*l.org, {}, l.store, { {}, {}, markers }).ok());
    const auto broken = l.doc->virtualSample()->id;
    const auto saved = dump (*l.db);
    CHECK (l.org->undoCount() == steps + 1);
    // the second fails at its last write: no slice is there, and the break stays saved with its markers
    l.db->exec ("CREATE TEMP TRIGGER journal_full BEFORE INSERT ON main.command_journal BEGIN SELECT RAISE(ABORT, 'disk full'); END");
    const std::vector parts { l.part (0, 11025), l.part (11025, 22050), l.part (22050, 44100) };
    CHECK_FALSE (vt::makeSlices (*l.org, {}, l.store, broken, parts).ok());
    CHECK (dump (*l.db) == saved);
    CHECK_FALSE (l.doc->modified());
    l.db->exec ("DROP TRIGGER temp.journal_full");
    REQUIRE (vt::makeSlices (*l.org, {}, l.store, broken, parts).ok());
    CHECK (l.org->undoCount() == steps + 2);
    // one Undo takes the slices only, the next one the markers
    REQUIRE (l.org->undo().ok());
    CHECK (vt::sliceMarkers (*l.db, broken)->size() == 3);
    CHECK (l.db->scalarInt ("SELECT count(*) FROM virtual_slices WHERE slice_virtual_id IS NOT NULL") == 0);
    REQUIRE (l.org->undo().ok());
    CHECK (vt::sliceMarkers (*l.db, broken)->empty());
}
