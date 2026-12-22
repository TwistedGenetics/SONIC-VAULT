#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/library/Library.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/VirtualSamples.h"
#include <chrono>
#include <set>

// SV-ENG-005: the organisation's undo history is kept in the database and names samples by sample_files.id alone. SQLite
// gives the highest id out again once its row is gone, so a step could bring an unrelated file into a collection, in this
// session or a later one. A removed sample's id is never given out again (app_meta 'sample_id_floor').
using namespace sv::virt;
namespace fs = std::filesystem;

namespace {
struct Libraries
{
    svtest::TempDir dir;
    fs::path file = dir.path / "data" / "library.sqlite";
    Libraries()
    {
        unsigned seed = 31;
        for (const char* n : { "First", "Second", "Third", "Fourth" }) svault::generateLibrary (dir.path / n, 3, seed++);
    }
    std::int64_t add (const std::string& name)
    {
        std::int64_t id = 0;
        { auto db = sv::db::openLibraryDatabase (file); id = sv::library::registerLibrary (*db, dir.path / name); }
        sv::library::Scanner s (file);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        return id;
    }
};
std::set<std::int64_t> samplesOf (sv::db::Database& db, std::int64_t library)
{
    std::set<std::int64_t> ids;
    auto st = db.prepare ("SELECT id FROM sample_files WHERE library_id = ?1");
    st.bind (1, library);
    while (st.step()) ids.insert (st.int64 (0));
    return ids;
}
NodeId collection (Organiser& o)
{
    NewNode n; n.kind = NodeKind::collection; n.name = "Crate";
    auto r = o.create (n);
    ORG_REQUIRE_OK (r);
    return *r;
}
std::int64_t floorOf (sv::db::Database& db) { return db.scalarInt ("SELECT CAST(value AS INTEGER) FROM app_meta WHERE key = 'sample_id_floor'", -1); }
bool apart (const std::set<std::int64_t>& a, const std::set<std::int64_t>& b)
{
    for (auto id : a) if (b.count (id)) return false;
    return true;
}
} // namespace

TEST_CASE ("SV-ENG-005: Undo never puts another library's file into a collection after a library was removed", "[organisation][removed]")
{
    for (const bool restart : { false, true })
    {
        INFO ((restart ? "after a restart" : "in the same session"));
        Libraries l;
        l.add ("First");
        const auto second = l.add ("Second");
        auto db = sv::db::openLibraryDatabase (l.file);
        auto o = std::make_unique<Organiser> (*db);
        const auto crate = collection (*o);
        const auto old = samplesOf (*db, second);
        REQUIRE (old.size() == 3);
        ORG_REQUIRE_OK (o->addItems (crate, { ItemRef { ItemRef::Kind::sample, *old.begin() } }));
        const auto items = o->items (crate);
        ORG_REQUIRE_OK (items);
        ORG_REQUIRE_OK (o->removeItems ({ (*items)[0].itemId }));
        sv::library::removeLibrary (*db, second);
        if (restart) { o.reset(); db.reset(); }
        const auto third = l.add ("Third");
        if (restart) { db = sv::db::openLibraryDatabase (l.file); o = std::make_unique<Organiser> (*db); }
        CHECK (apart (old, samplesOf (*db, third)));
        const auto undone = o->undo();
        CHECK_FALSE (undone.ok());                                      // it cannot be: the file is not in the library
        CHECK (db->scalarInt ("SELECT count(*) FROM collection_items") == 0);
        CHECK (db->scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
    }
}

TEST_CASE ("SV-ENG-005: the ids of removed samples are not given out again, over several removals", "[library][removed]")
{
    Libraries l;
    l.add ("First");
    std::set<std::int64_t> used;
    std::int64_t highest = 0;
    for (const char* name : { "Second", "Third", "Fourth" })
    {
        const auto id = l.add (name);
        auto db = sv::db::openLibraryDatabase (l.file);
        const auto now = samplesOf (*db, id);
        REQUIRE (now.size() == 3);
        CHECK (apart (used, now));
        CHECK (*now.begin() > highest);
        used.insert (now.begin(), now.end());
        highest = *used.rbegin();
        const auto backup = l.dir.path / "backups" / (std::string (name) + ".sqlite");
        const auto before = floorOf (*db);
        sv::library::removeLibrary (*db, id, backup);
        CHECK (floorOf (*db) == highest);
        auto copy = sv::db::Database::open (backup, sv::db::Database::Mode::readOnly);
        CHECK (floorOf (*copy) == before);                               // the copy is as the library was
        CHECK (db->checkIntegrity (false).ok);
        CHECK (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
    }
}

TEST_CASE ("SV-ENG-005: a removal that fails part-way changes neither the samples nor the ids kept back", "[library][removed]")
{
    Libraries l;
    l.add ("First");
    const auto second = l.add ("Second");
    auto db = sv::db::openLibraryDatabase (l.file);
    const auto before = floorOf (*db);
    db->exec ("CREATE TEMP TRIGGER stop_here BEFORE DELETE ON libraries BEGIN SELECT RAISE(ABORT, 'stopped here'); END");
    CHECK_THROWS (sv::library::removeLibrary (*db, second));
    CHECK (samplesOf (*db, second).size() == 3);
    CHECK (floorOf (*db) == before);
    db->exec ("DROP TRIGGER stop_here");
    sv::library::removeLibrary (*db, second);
    CHECK (floorOf (*db) > before);
}

TEST_CASE ("SV-ENG-005: a library from an earlier build keeps back the ids its undo history names", "[organisation][removed]")
{
    Libraries l;
    l.add ("First");
    const auto second = l.add ("Second");
    std::set<std::int64_t> old;
    {
        auto db = sv::db::openLibraryDatabase (l.file);
        Organiser o (*db);
        const auto crate = collection (o);
        old = samplesOf (*db, second);
        ORG_REQUIRE_OK (o.addItems (crate, { ItemRef { ItemRef::Kind::sample, *old.rbegin() } }));
        ORG_REQUIRE_OK (o.removeItems ({ (*o.items (crate))[0].itemId }));
        sv::library::removeLibrary (*db, second);
        db->exec ("DELETE FROM app_meta WHERE key = 'sample_id_floor'");   // as an earlier build leaves it
    }
    const auto third = l.add ("Third");
    auto db = sv::db::openLibraryDatabase (l.file);
    CHECK (apart (old, samplesOf (*db, third)));
    CHECK (floorOf (*db) >= *old.rbegin());
    // An earlier build ignores the key: its insert (no id given) still works in this file.
    db->exec ("INSERT INTO sample_files (uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
              " SELECT 'by-an-earlier-build', library_id, folder_id, 'x.wav', 'x.wav', 'wav', 1, 1, 'now', 'now' FROM sample_files LIMIT 1");
    CHECK (db->checkIntegrity (false).ok);
}

TEST_CASE ("SV-ENG-005: after an earlier build added and removed files, this one still gives out no id at or below the floor", "[library][removed]")
{
    Libraries l;
    l.add ("First");
    const auto second = l.add ("Second");
    std::int64_t floor = 0;
    {
        auto db = sv::db::openLibraryDatabase (l.file);
        sv::library::removeLibrary (*db, second);
        floor = floorOf (*db);
        // The earlier build: SQLite chooses the id, and nothing is kept back when the rows go.
        const char* add = "INSERT INTO sample_files (uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
                          " SELECT lower(hex(randomblob(16))), library_id, folder_id, hex(randomblob(8)), 'x.wav', 'wav', 1, 1, 'now', 'now' FROM sample_files LIMIT 1";
        db->exec (add);
        const auto reused = db->lastInsertId();
        CHECK (reused <= floor);                                          // what that build does in between is its own (a stated limit)
        db->exec (add);
        db->exec ("DELETE FROM sample_files WHERE id = " + std::to_string (reused + 1));
    }
    const auto third = l.add ("Third");
    auto db = sv::db::openLibraryDatabase (l.file);
    CHECK (*samplesOf (*db, third).begin() > floor);
    CHECK (floorOf (*db) == floor);
}

TEST_CASE ("SV-ENG-005: a scan of 1,000 files after a removal numbers them above the ids kept back", "[library][removed]")
{
    Libraries l;
    l.add ("First");
    const auto second = l.add ("Second");
    std::int64_t highest = 0;
    {
        auto db = sv::db::openLibraryDatabase (l.file);
        highest = *samplesOf (*db, second).rbegin();
        sv::library::removeLibrary (*db, second);
    }
    const auto many = l.dir.path / "Many";
    for (int i = 0; i < 1000; ++i) svtest::writeWav (many / ("tone " + std::to_string (i) + ".wav"), svtest::saw (100.0 + i, 0.02, 0.3, 44100), 44100, 1);
    const auto t0 = std::chrono::steady_clock::now();
    const auto id = l.add ("Many");
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    auto db = sv::db::openLibraryDatabase (l.file);
    const auto ids = samplesOf (*db, id);
    CHECK (ids.size() == 1000);
    CHECK (*ids.begin() > highest);
    WARN ("scan of 1,000 files: " << ms << " ms");                       // reported, not judged: the machine is shared
}

TEST_CASE ("SV-ENG-005: a deleted virtual sample's id is not given out again", "[organisation][removed]")
{
    orgtest::OrgDb t (true, 5);
    auto& db = *t.db;
    db.prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?1, '1.0.0', '0.1.0', '{\"stages\":[]}', 'now')")
        .bindBlob (1, std::string (32, '\x01').data(), 32).exec();
    db.prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, created_at, updated_at, trashed_at) VALUES ('gone', ?1, 1, 'Gone', 'now', 'now', 'now')")
        .bind (1, t.samples (1)[0]).exec();
    const auto id = db.lastInsertId();
    Organiser o (db);
    const auto n = deleteVirtualSamplesNow (o, {}, { id });
    ORG_REQUIRE_OK (n);
    CHECK (db.scalarInt ("SELECT CAST(value AS INTEGER) FROM app_meta WHERE key = 'virtual_sample_id_floor'", -1) >= id);
}

TEST_CASE ("SV-ENG-005: Undo of an edit of a virtual sample refuses another one that has its id", "[organisation][removed]")
{
    orgtest::OrgDb t (true, 5);
    auto& db = *t.db;
    db.prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?1, '1.0.0', '0.1.0', '{\"stages\":[]}', 'now')")
        .bindBlob (1, std::string (32, '\x01').data(), 32).exec();
    db.prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, created_at, updated_at) VALUES ('first', ?1, 1, 'First', 'now', 'now')")
        .bind (1, t.samples (1)[0]).exec();
    const auto id = db.lastInsertId();
    Organiser o (db);
    ORG_REQUIRE_OK (o.record ("Rate", [&] (ChangeRecorder& rec) -> Result<void>
    {
        rec.touch ("virtual_samples", id);
        db.prepare ("UPDATE virtual_samples SET rating = 3 WHERE id = ?1").bind (1, id).exec();
        return {};
    }));
    // Ids given again by a build that did not keep them back; the other one has the same rating, by chance.
    db.prepare ("UPDATE virtual_samples SET uuid = 'second' WHERE id = ?1").bind (1, id).exec();
    CHECK_FALSE (o.undo().ok());
    CHECK (db.scalarInt ("SELECT rating FROM virtual_samples") == 3);
}
