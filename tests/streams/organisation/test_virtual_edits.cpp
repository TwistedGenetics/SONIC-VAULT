#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/UndoSession.h"
#include "sv/library/Library.h"

using namespace sv::virt;
using orgtest::OrgDb;

// D-51 for Stream B: a virtual sample's own metadata (AV-7), one undo step for compound organisation actions
// (screens 04 and 05), references from a backup that stay unmatched, and D-09's independent copies made
// through Stream C's real recipe store (RecipeStoreAdapters.h, the code the app runs). Every database goes
// through the real sv_db migration chain to the newest schema (13 or later); dumps read the tables with
// plain SQL, independent of sv_virtual.
namespace {

const WriteGuard noGuard {};

struct Fixture
{
    OrgDb t { true, 20 };
    std::int64_t source = 0;
    sv::recipe::Recipe base;
    Fixture()
    {
        REQUIRE (sv::db::schemaVersion (*t.db) >= 13);
        source = t.samples (1)[0];
        const auto uuid = t.db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source));
        base = sv::recipe::makeNeutral ({ uuid, "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 2, 441000 });
    }
    std::int64_t make (const std::string& name, std::int64_t start = 0)
    {
        auto r = base;
        r.region.startFrame = start;
        auto v = sv::editor::RecipeStore (*t.db).create (source, name, r);
        if (! v) FAIL (v.error().message);
        return v->id;
    }
};

/** Every row of the tables these commands may touch, all columns, in key order (ids included). */
std::string dump (sv::db::Database& db)
{
    std::string out;
    for (const char* table : { "recipes", "virtual_samples", "virtual_recipe_history", "virtual_slices", "collection_nodes", "collection_items",
                               "collection_pending_items", "saved_queries", "sample_files" })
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

std::int64_t steps (sv::db::Database& db) { return db.scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'organisation.change'"); }

NodeId folder (Organiser& o, const std::string& name, NodeKind kind = NodeKind::folder, std::optional<NodeId> parent = {})
{
    NewNode n; n.kind = kind; n.name = name; n.parent = parent;
    auto r = o.create (n);
    if (! r) FAIL ("create " << name << ": " << r.error().message);
    return *r;
}

} // namespace

TEST_CASE ("AV-7: a virtual sample's name, rating, favourite, colour and notes are edited as undoable steps", "[organisation][virtual][av7]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    const auto v = f.make ("Amen S01");
    const auto other = f.make ("Amen S02", 1000);
    const auto a = folder (o, "Chops"), b = folder (o, "Live set");
    ORG_REQUIRE_OK (o.addItems (a, { { ItemRef::Kind::virtualSample, v } }));
    ORG_REQUIRE_OK (o.addItems (b, { { ItemRef::Kind::virtualSample, v } }));    // linked: in 2 places

    auto info = virtualSampleInfo (db, v);
    ORG_REQUIRE_OK (info);
    CHECK (info->name == "Amen S01");
    CHECK (info->sourceSampleId == f.source);
    CHECK_FALSE (info->sourceFilename.empty());
    CHECK_FALSE (info->rating);
    CHECK_FALSE (info->favourite);
    CHECK (info->versions == 1);
    CHECK (info->references == 2);
    CHECK_FALSE (info->trashed);
    CHECK (virtualSampleInfo (db, 999999).error().code == errc::notFound);

    const auto s0 = dump (db);
    const auto updatedAt = info->updatedAt;
    struct Step { VirtualSampleEdit e; const char* label; };
    std::vector<Step> script;
    { VirtualSampleEdit e; e.name = "Amen kick"; script.push_back ({ e, "Rename “Amen S01”" }); }
    { VirtualSampleEdit e; e.rating = std::optional<int> (4); script.push_back ({ e, "Rate “Amen kick”" }); }
    { VirtualSampleEdit e; e.favourite = true; script.push_back ({ e, "Add “Amen kick” to favourites" }); }
    { VirtualSampleEdit e; e.colour = std::optional<std::string> ("#f2ae45"); script.push_back ({ e, "Change the colour of “Amen kick”" }); }
    { VirtualSampleEdit e; e.notes = std::optional<std::string> ("Tight, use for the intro"); script.push_back ({ e, "Edit the notes of “Amen kick”" }); }
    { VirtualSampleEdit e; e.rating = std::optional<int> (0); e.favourite = false; script.push_back ({ e, "Edit “Amen kick”" }); }
    std::vector<std::string> states { s0 };
    for (auto& s : script)
    {
        INFO (s.label);
        ORG_REQUIRE_OK (editVirtualSample (o, noGuard, v, s.e));
        CHECK (o.undoLabel() == s.label);
        states.push_back (dump (db));
        CHECK (states.back() != states[states.size() - 2]);
    }
    info = virtualSampleInfo (db, v);
    CHECK (info->name == "Amen kick");
    CHECK_FALSE (info->rating);              // cleared again by the last step
    CHECK_FALSE (info->favourite);
    CHECK (info->colour == "#F2AE45");       // stored upper case
    CHECK (info->notes == "Tight, use for the intro");
    CHECK (info->updatedAt == updatedAt);    // metadata does not make it "the newest" version for the editor
    CHECK (db.scalarText ("SELECT name FROM virtual_samples WHERE id = " + std::to_string (other)) == "Amen S02");

    // Undo and redo restore the exact rows, step by step, twice.
    for (int round = 0; round < 2; ++round)
    {
        INFO ("round " << round);
        for (std::size_t i = script.size(); i > 0; --i) { ORG_REQUIRE_OK (o.undo()); CHECK (dump (db) == states[i - 1]); }
        for (std::size_t i = 1; i <= script.size(); ++i) { ORG_REQUIRE_OK (o.redo()); CHECK (dump (db) == states[i]); }
    }
    CHECK (db.checkIntegrity (false).ok);

    // The same value again, or nothing at all: no step.
    const auto n = steps (db);
    { VirtualSampleEdit e; e.name = "Amen kick"; ORG_REQUIRE_OK (editVirtualSample (o, noGuard, v, e)); }
    ORG_REQUIRE_OK (editVirtualSample (o, noGuard, v, VirtualSampleEdit {}));
    CHECK (steps (db) == n);

    // Refused, changing nothing.
    const auto now = dump (db);
    auto refused = [&] (VirtualSampleEdit e, const char* code, std::int64_t id = 0)
    {
        auto r = editVirtualSample (o, noGuard, id ? id : v, e);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == code);
    };
    { VirtualSampleEdit e; e.name = "   "; refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.name = std::string (201, 'x'); refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.name = "tab\there"; refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.name = std::string ("\xC3\x28"); refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.rating = std::optional<int> (6); refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.rating = std::optional<int> (-1); refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.colour = std::optional<std::string> ("red"); refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.notes = std::optional<std::string> (std::string (4001, 'n')); refused (e, errc::invalidArgument); }
    { VirtualSampleEdit e; e.name = "x"; refused (e, errc::notFound, 999999); }
    {
        VirtualSampleEdit e; e.name = "Blocked";
        auto r = editVirtualSample (o, [] { return std::optional<std::string> ("a backup check or restore is running. Wait for it to finish, or stop it."); }, v, e);
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::notAllowed);
    }
    CHECK (dump (db) == now);
    CHECK (steps (db) == n);

    // In Recently deleted: refused.
    db.prepare ("UPDATE virtual_samples SET trashed_at = 'now' WHERE id = ?1").bind (1, other).exec();
    { VirtualSampleEdit e; e.rating = std::optional<int> (3); refused (e, errc::notAllowed, other); }

    // Undo refuses when the row was changed elsewhere since (here: renamed by Stream C's editor).
    { VirtualSampleEdit e; e.rating = std::optional<int> (5); ORG_REQUIRE_OK (editVirtualSample (o, noGuard, v, e)); }
    db.prepare ("UPDATE virtual_samples SET rating = 2 WHERE id = ?1").bind (1, v).exec();
    const auto changed = dump (db);
    auto u = o.undo();
    REQUIRE_FALSE (u.ok());
    CHECK (u.error().code == errc::conflict);
    CHECK (dump (db) == changed);

    // Through the app's single Edit > Undo.
    ORG_REQUIRE_OK (o.discardLastUndo());
    UndoSession session (o, UndoSession::OtherStack { [] { return false; }, [] { return false; }, [] { return false; }, [] { return false; },
                                                      [] { return std::string(); }, [] { return std::string(); }, [] {} });
    const auto beforeSession = dump (db);
    ORG_REQUIRE_OK (session.organisation ([&] { VirtualSampleEdit e; e.notes = std::optional<std::string> {}; return editVirtualSample (o, noGuard, v, e); }));
    CHECK (session.undoLabel() == "Edit the notes of “Amen kick”");
    ORG_REQUIRE_OK (session.undo());
    CHECK (dump (db) == beforeSession);
}

TEST_CASE ("Change records: an existing virtual sample changes only its recipe version or its own metadata", "[organisation][virtual][av7]")
{
    auto parse = [] (const std::string& before, const std::string& after)
    {
        return ChangeSet::fromJson (*sv::json::parse ("{\"format\":\"sonic-vault/organisation-change\",\"label\":\"x\",\"version\":2,\"rows\":[{\"table\":\"virtual_samples\",\"rowid\":1,"
                                                      "\"before\":" + before + ",\"after\":" + after + "}]}"));
    };
    const std::string base = "{\"id\":1,\"uuid\":\"u\",\"source_sample_id\":1,\"name\":\"a\",\"rating\":null,\"notes\":null,\"variation_of_id\":null,\"trashed_at\":null,\"created_at\":\"c\"}";
    ORG_REQUIRE_OK (parse (base, "{\"id\":1,\"uuid\":\"u\",\"source_sample_id\":1,\"name\":\"b\",\"rating\":3,\"notes\":\"n\",\"variation_of_id\":null,\"trashed_at\":null,\"created_at\":\"c\"}"));
    // Recently deleted (doc 10 §2) marks and unmarks trashed_at.
    ORG_REQUIRE_OK (parse (base, "{\"id\":1,\"uuid\":\"u\",\"source_sample_id\":1,\"name\":\"a\",\"rating\":null,\"notes\":null,\"variation_of_id\":null,\"trashed_at\":\"t\",\"created_at\":\"c\"}"));
    for (const char* refused : { "{\"id\":1,\"uuid\":\"v\",\"source_sample_id\":1,\"name\":\"a\",\"rating\":null,\"notes\":null,\"variation_of_id\":null,\"trashed_at\":null,\"created_at\":\"c\"}",
                                 "{\"id\":1,\"uuid\":\"u\",\"source_sample_id\":2,\"name\":\"a\",\"rating\":null,\"notes\":null,\"variation_of_id\":null,\"trashed_at\":null,\"created_at\":\"c\"}",
                                 "{\"id\":1,\"uuid\":\"u\",\"source_sample_id\":1,\"name\":\"a\",\"rating\":null,\"notes\":null,\"variation_of_id\":5,\"trashed_at\":null,\"created_at\":\"c\"}",
                                 "{\"id\":1,\"uuid\":\"u\",\"source_sample_id\":1,\"name\":\"a\",\"rating\":null,\"notes\":null,\"variation_of_id\":null,\"trashed_at\":null,\"created_at\":\"d\"}" })
    {
        INFO (refused);
        CHECK (parse (base, refused).error().code == errc::damaged);
    }
    CHECK (parse (base, "null").error().code == errc::damaged);       // an existing virtual sample is never deleted by a step
}

TEST_CASE ("Organiser::batch: compound actions are one undo step; a failure records nothing", "[organisation][batch]")
{
    OrgDb t (true, 0);
    auto& db = *t.db;
    Organiser o (db);
    const auto group = folder (o, "My projects", NodeKind::group);
    const auto target = folder (o, "Live sets", NodeKind::folder, group);
    const auto smart = o.createSmartFolder ("Breaks", group, orgtest::textQuery ("break"));
    ORG_REQUIRE_OK (smart);
    const auto s0 = orgtest::dumpTables (db);
    const auto n0 = steps (db);

    // Screen 05: editing a smart folder's name, rules, place and colour is one step.
    ORG_REQUIRE_OK (o.batch ("Edit smart folder “Breaks”", [&]() -> Result<void>
    {
        if (auto r = o.rename (*smart, "Rolling breaks"); ! r) return r;
        if (auto r = o.setSmartQuery (*smart, orgtest::textQuery ("rolling break")); ! r) return r;
        if (auto r = o.move (*smart, target, std::nullopt); ! r) return r;
        return o.setColour (*smart, "#33B9A9");
    }));
    CHECK (steps (db) == n0 + 1);
    CHECK (o.undoLabel() == "Edit smart folder “Breaks”");
    const auto s1 = orgtest::dumpTables (db);
    CHECK (o.node (*smart)->name == "Rolling breaks");
    CHECK (o.node (*smart)->parent == target);
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (db) == s0);
    ORG_REQUIRE_OK (o.redo());
    CHECK (orgtest::dumpTables (db) == s1);

    // Screen 04: an ⌥-dragged copy placed in one step (duplicate, then move).
    std::optional<NodeId> copy;
    ORG_REQUIRE_OK (o.batch ("Copy “Rolling breaks”", [&]() -> Result<void>
    {
        auto c = o.duplicate (*smart);
        if (! c) return c.error();
        copy = *c;
        return o.move (*c, group, 0);
    }));
    REQUIRE (copy);
    CHECK (o.node (*copy)->parent == group);
    CHECK (steps (db) == n0 + 2);
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (db) == s1);
    CHECK_FALSE (o.node (*copy).ok());

    // An error returned by fn rolls back everything done before it; nothing is recorded.
    auto r = o.batch ("Half done", [&]() -> Result<void>
    {
        if (auto x = o.rename (*smart, "Gone"); ! x) return x;
        return fail (errc::invalidArgument, "stop");
    });
    REQUIRE_FALSE (r.ok());
    CHECK (orgtest::dumpTables (db) == s1);
    CHECK (steps (db) == n0 + 2);   // the undone copy step stays in the journal as a redo step until the next step
    // An operation that fails inside is rolled back alone, and fn may go on; a batch inside joins the outer one.
    ORG_REQUIRE_OK (o.batch ("Tidy up", [&]() -> Result<void>
    {
        CHECK_FALSE (o.rename (*smart, "").ok());                  // refused: nothing changed
        return o.batch ("inner", [&] { return o.rename (*smart, "Tidy"); });
    }));
    CHECK (o.undoLabel() == "Tidy up");
    CHECK (o.node (*smart)->name == "Tidy");
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (db) == s1);
}

TEST_CASE ("References from a backup that stay unmatched can be removed, undoably", "[organisation][backup][pending]")
{
    OrgDb t (true, 5);
    auto& db = *t.db;
    Organiser o (db);
    REQUIRE (o.capabilities().pendingItems);
    const auto f = folder (o, "Restored");
    for (int i = 0; i < 3; ++i)
        db.prepare ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at) VALUES (?1, ?2, ?3, 'not found', 'now')")
            .bind (1, f.value).bind (2, std::string (1, (char) ('a' + i)))
            .bind (3, "{\"kind\":\"original\",\"filename\":\"Lost_" + std::to_string (i) + ".wav\",\"library\":\"Archive\",\"relPath\":\"Lost_" + std::to_string (i) + ".wav\"}").exec();
    auto pending = o.pendingItems (f);
    REQUIRE (pending->size() == 3);
    const auto before = dump (db);
    ORG_REQUIRE_OK (o.removePendingItems ({ (*pending)[0].id, (*pending)[2].id }));
    CHECK (o.undoLabel() == "Remove 2 samples not found after restore");
    REQUIRE (o.pendingItems (f)->size() == 1);
    CHECK ((*o.pendingItems (f))[0].id == (*pending)[1].id);
    const auto after = dump (db);
    ORG_REQUIRE_OK (o.undo());
    CHECK (dump (db) == before);
    ORG_REQUIRE_OK (o.redo());
    CHECK (dump (db) == after);
    CHECK (o.removePendingItems ({ 999999 }).error().code == errc::notFound);
    CHECK (dump (db) == after);

    // Removing a folder's sample reference: one step, audio and catalogue untouched (sample_files is in the dump).
    const auto ids = t.samples (2);
    ORG_REQUIRE_OK (o.addItems (f, { { ItemRef::Kind::sample, ids[0] }, { ItemRef::Kind::sample, ids[1] } }));
    const auto withItems = dump (db);
    ORG_REQUIRE_OK (o.removeItems ({ (*o.items (f))[0].itemId }));
    CHECK (o.items (f)->size() == 1);
    ORG_REQUIRE_OK (o.undo());
    CHECK (dump (db) == withItems);
}

TEST_CASE ("D-09: copies of virtual samples are independent, made by Stream C's real recipe store; undo and redo are exact", "[organisation][virtual][d09]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    RecipeStoreCopier copier;
    o.setVirtualSampleCopier (&copier);
    const auto v = f.make ("Reese_Fsharp");
    { VirtualSampleEdit e; e.rating = std::optional<int> (4); e.notes = std::optional<std::string> ("dark"); ORG_REQUIRE_OK (editVirtualSample (o, noGuard, v, e)); }
    const auto group = folder (o, "My projects", NodeKind::group);
    const auto bass = folder (o, "Bass", NodeKind::folder, group);
    ORG_REQUIRE_OK (o.addItems (bass, { { ItemRef::Kind::virtualSample, v }, { ItemRef::Kind::sample, f.source } }));
    const auto recipesBefore = db.scalarInt ("SELECT count(*) FROM recipes");
    const auto s0 = dump (db);

    // Duplicate the folder: the copy holds a new virtual sample with the same recipe row, its own first version
    // and the original's metadata; the original is untouched.
    auto copy = o.duplicate (bass);
    ORG_REQUIRE_OK (copy);
    const auto items = *o.items (*copy);
    REQUIRE (items.size() == 2);
    const auto c = items[0].ref.id;
    CHECK (items[0].ref.kind == ItemRef::Kind::virtualSample);
    CHECK (c != v);
    CHECK (items[0].links == 1);
    CHECK ((*o.items (bass))[0].links == 1);
    CHECK (db.scalarInt ("SELECT count(*) FROM recipes") == recipesBefore);                    // content-addressed: same recipe
    CHECK (db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (c))
           == db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (v)));
    auto ci = virtualSampleInfo (db, c);
    CHECK (ci->name == "Reese_Fsharp");
    CHECK (ci->rating == 4);
    CHECK (ci->notes == "dark");
    CHECK (ci->versions == 1);
    CHECK (ci->uuid != virtualSampleInfo (db, v)->uuid);
    const auto s1 = dump (db);
    for (int round = 0; round < 2; ++round)
    {
        ORG_REQUIRE_OK (o.undo());
        CHECK (dump (db) == s0);
        ORG_REQUIRE_OK (o.redo());
        CHECK (dump (db) == s1);
    }

    // ⌥-dragging the item into another folder copies it independently too (D-09's default); move keeps it.
    const auto live = folder (o, "Live", NodeKind::folder, group);
    ORG_REQUIRE_OK (o.moveItems ({ (*o.items (bass))[0].itemId }, live, std::nullopt, true));
    const auto copied = (*o.items (live))[0].ref.id;
    CHECK (copied != v);
    ORG_REQUIRE_OK (o.moveItems ({ (*o.items (bass))[0].itemId }, live, std::nullopt, false));
    CHECK ((*o.items (live))[1].ref.id == v);

    // A linked reference (D-09's third operation) shares the virtual sample; "convert to independent" gives one
    // place its own copy, and the other keeps the original. One undo step each; undo and redo exact.
    const auto set = folder (o, "Set", NodeKind::folder, group);
    const auto linkFrom = (*o.items (live))[1].itemId;          // v
    ORG_REQUIRE_OK (o.moveItems ({ linkFrom }, set, std::nullopt, true, VirtualCopy::linked));
    const auto linkedItem = (*o.items (set))[0];
    CHECK (linkedItem.ref.id == v);
    CHECK (linkedItem.links == 2);
    CHECK (o.makeIndependent ((*o.items (live))[0].itemId).error().code == errc::notAllowed);   // the earlier copy: used once
    CHECK (o.makeIndependent (999999).error().code == errc::notFound);
    {
        ORG_REQUIRE_OK (o.addItems (set, { { ItemRef::Kind::sample, f.source } }));
        CHECK (o.makeIndependent ((*o.items (set))[1].itemId).error().code == errc::notAllowed);  // an original
        ORG_REQUIRE_OK (o.undo());
    }
    const auto linked = dump (db);
    ORG_REQUIRE_OK (o.makeIndependent (linkedItem.itemId));
    CHECK (o.undoLabel() == "Make “Reese_Fsharp” independent");
    const auto own = (*o.items (set))[0];
    CHECK (own.ref.id != v);
    CHECK (own.links == 1);
    CHECK ((*o.items (live))[1].ref.id == v);
    CHECK ((*o.items (live))[1].links == 1);
    CHECK (virtualSampleInfo (db, own.ref.id)->versions == 1);
    const auto independent = dump (db);
    ORG_REQUIRE_OK (o.undo());
    CHECK (dump (db) == linked);
    ORG_REQUIRE_OK (o.redo());
    CHECK (dump (db) == independent);
    for (int i = 0; i < 3; ++i) ORG_REQUIRE_OK (o.undo());   // make independent, link, the folder "Set"

    // Editing the copy later (a new version in the editor) makes undoing the copy impossible: refused, nothing changes.
    ORG_REQUIRE_OK (o.undo());   // the move
    auto edited = f.base; edited.level.gainDb = -3.0;
    ORG_REQUIRE_OK (sv::editor::RecipeStore (db).save (copied, edited));
    const auto now = dump (db);
    auto u = o.undo();
    REQUIRE_FALSE (u.ok());
    CHECK (u.error().code == errc::conflict);
    CHECK (dump (db) == now);
}

TEST_CASE ("INV-01: virtual sample edits, copies, removals and their undo change no file in a library", "[organisation][virtual][inv01]")
{
    svtest::TempDir dir;
    const auto root = dir.path / "Samples SSD";
    svtest::writeWav (root / "Bass" / "Reese_Bass_F#_174.wav", svtest::saw (46.25, 0.5, 1.0, 44100), 44100, 1);
    svtest::writeWav (root / "Breaks" / "Amen_170.wav", svtest::noise (0.5, 1.0, 44100, 3), 44100, 1);
    const auto before = orgtest::hashTree (root);
    REQUIRE (before.size() == 2);
    const auto dbFile = dir.path / "data" / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); sv::library::registerLibrary (*db, root); }
    { sv::library::Scanner s (dbFile); s.start(); s.wait(); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    REQUIRE (sv::db::schemaVersion (*db) >= 13);
    const auto source = db->scalarInt ("SELECT id FROM sample_files WHERE filename = 'Reese_Bass_F#_174.wav'");
    const auto uuid = db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source));
    const auto recipe = sv::recipe::makeNeutral ({ uuid, "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
    const auto v = sv::editor::RecipeStore (*db).create (source, "Reese_F", recipe)->id;
    Organiser o (*db);
    RecipeStoreCopier copier;
    o.setVirtualSampleCopier (&copier);
    const auto f = folder (o, "Bass");
    ORG_REQUIRE_OK (o.addItems (f, { { ItemRef::Kind::virtualSample, v }, { ItemRef::Kind::sample, source } }));
    { VirtualSampleEdit e; e.name = "Reese F"; e.rating = std::optional<int> (5); e.favourite = true; e.colour = std::optional<std::string> ("#33B9A9");
      e.notes = std::optional<std::string> ("x"); ORG_REQUIRE_OK (editVirtualSample (o, noGuard, v, e)); }
    ORG_REQUIRE_OK (o.duplicate (f));
    ORG_REQUIRE_OK (o.removeItems ({ (*o.items (f))[1].itemId }));
    for (int i = 0; i < 3; ++i) ORG_REQUIRE_OK (o.undo());
    for (int i = 0; i < 3; ++i) ORG_REQUIRE_OK (o.redo());
    ORG_REQUIRE_OK (o.remove (f));
    CHECK (orgtest::hashTree (root) == before);
}

TEST_CASE ("Recently deleted (doc 10 section 2): move, put back, folder deletion and Delete Now; undo and redo exact", "[organisation][virtual][trash]")
{
    Fixture f;
    auto& db = *f.t.db;
    Organiser o (db);
    const auto a = f.make ("Reese_F"), b = f.make ("Reese_G", 1000), c = f.make ("Reese_A", 2000);
    const auto bass = folder (o, "Bass"), set = folder (o, "Set");
    ORG_REQUIRE_OK (o.addItems (bass, { { ItemRef::Kind::virtualSample, a }, { ItemRef::Kind::virtualSample, b }, { ItemRef::Kind::sample, f.source } }));
    ORG_REQUIRE_OK (o.addItems (set, { { ItemRef::Kind::virtualSample, b } }));
    const auto s0 = dump (db);
    CHECK (recentlyDeletedVirtualSamples (db)->empty());

    // Move to Recently deleted: one step; its references stay (hidden by the app), nothing else changes.
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { a }));
    CHECK (o.undoLabel() == "Move “Reese_F” to Recently Deleted");
    auto deleted = *recentlyDeletedVirtualSamples (db);
    REQUIRE (deleted.size() == 1);
    CHECK (deleted[0].id == a);
    CHECK (deleted[0].references == 1);
    CHECK (virtualSampleInfo (db, a)->trashed);
    CHECK (o.items (bass)->size() == 3);
    { VirtualSampleEdit e; e.name = "x"; CHECK (editVirtualSample (o, noGuard, a, e).error().code == errc::notAllowed); }
    const auto s1 = dump (db);
    ORG_REQUIRE_OK (o.undo()); CHECK (dump (db) == s0);
    ORG_REQUIRE_OK (o.redo()); CHECK (dump (db) == s1);
    const auto n1 = steps (db);
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { a }));          // already there: nothing recorded
    CHECK (steps (db) == n1);
    CHECK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { 999999 }).error().code == errc::notFound);
    CHECK (moveVirtualSamplesToRecentlyDeleted (o, [] { return std::optional<std::string> ("a restore is running"); }, { b }).error().code == errc::notAllowed);

    // Put Back: one step.
    ORG_REQUIRE_OK (putBackVirtualSamples (o, noGuard, { a }));
    CHECK (o.undoLabel() == "Put Back “Reese_F”");
    CHECK (dump (db) == s0);                     // exactly as before it was moved
    CHECK_FALSE (virtualSampleInfo (db, a)->trashed);
    ORG_REQUIRE_OK (o.undo()); CHECK (dump (db) == s1);
    ORG_REQUIRE_OK (o.redo());
    CHECK (recentlyDeletedVirtualSamples (db)->empty());

    // Deleting a folder moves the virtual samples only it used to Recently deleted, in the same step: a (only in
    // Bass) goes; b (also in Set) stays; a slice its marker points at stays.
    {
        const auto sliced = f.make ("Break", 3000);
        auto slice = f.base; slice.region.startFrame = 3000; slice.region.endFrame = 4000;
        RecipeStoreSlices store;
        ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, sliced, { SliceMarker { 3000 } }));
        auto made = makeSlices (o, noGuard, store, sliced, { slice });
        ORG_REQUIRE_OK (made);
        ORG_REQUIRE_OK (o.addItems (bass, { { ItemRef::Kind::virtualSample, made->created[0] } }));
        const auto beforeDelete = dump (db);
        ORG_REQUIRE_OK (o.remove (bass));
        CHECK (o.undoLabel() == "Delete folder “Bass”");
        CHECK (virtualSampleInfo (db, a)->trashed);
        CHECK_FALSE (virtualSampleInfo (db, b)->trashed);
        CHECK_FALSE (virtualSampleInfo (db, made->created[0])->trashed);
        CHECK_FALSE (virtualSampleInfo (db, c)->trashed);         // in no folder before: untouched
        CHECK (db.scalarInt ("SELECT count(*) FROM sample_files") > 0);
        const auto afterDelete = dump (db);
        ORG_REQUIRE_OK (o.undo()); CHECK (dump (db) == beforeDelete);
        ORG_REQUIRE_OK (o.redo()); CHECK (dump (db) == afterDelete);
    }

    // Delete Now: refused for one not in Recently deleted and one an export recorded; then a is removed for good, with
    // its hidden reference and saved versions; its recipe stays; nothing is recorded; the step that moved it can
    // no longer be undone (refused, nothing changes).
    CHECK (deleteVirtualSamplesNow (o, noGuard, { b }).error().code == errc::notAllowed);
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { c }));
    db.prepare ("INSERT INTO export_jobs (uuid, destination_path, settings_json, state) VALUES ('job', '/tmp/x', '{}', 'completed')").exec();
    db.prepare ("INSERT INTO export_items (job_id, item_kind, virtual_id, method, output_rel_path, state) VALUES (last_insert_rowid(), 'virtual', ?1, 'render', 'c.wav', 'done')")
        .bind (1, c).exec();
    CHECK (deleteVirtualSamplesNow (o, noGuard, { c }).error().code == errc::notAllowed);
    const auto recipe = db.scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (a));
    const auto n2 = steps (db);
    const auto beforeNow = dump (db);
    auto gone = deleteVirtualSamplesNow (o, noGuard, { a });
    ORG_REQUIRE_OK (gone);
    CHECK (*gone == 1);
    CHECK (virtualSampleInfo (db, a).error().code == errc::notFound);
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (a)) == 0);
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_items WHERE virtual_id = " + std::to_string (a)) == 0);
    CHECK (db.scalarInt ("SELECT count(*) FROM recipes WHERE id = " + std::to_string (recipe)) == 1);
    CHECK (steps (db) == n2);
    CHECK (db.scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
    CHECK (dump (db) != beforeNow);
    auto u = o.undo();     // moving c to Recently deleted: still undoable
    ORG_REQUIRE_OK (u);
    const auto now = dump (db);
    auto u2 = o.undo();    // the folder deletion, which trashed a: a is gone, so it is refused
    REQUIRE_FALSE (u2.ok());
    CHECK (u2.error().code == errc::conflict);
    CHECK (dump (db) == now);
}
