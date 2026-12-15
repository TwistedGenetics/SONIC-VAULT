#include <catch2/catch_test_macros.hpp>
#include "sv/db/Database.h"
#include "sv/core/Util.h"
#include <filesystem>
#include <fstream>
#include <map>
#include <sqlite3.h>
#include <string>

namespace fs = std::filesystem;

namespace {
struct TempDir
{
    fs::path path;
    TempDir() { path = fs::temp_directory_path() / ("sv-test-" + sv::newUuid()); fs::create_directories (path); }
    ~TempDir() { std::error_code ec; fs::remove_all (path, ec); }
};
}

TEST_CASE ("Fresh database migrates to the latest schema and seeds the taxonomy", "[db]")
{
    TempDir t;
    sv::db::MigrationReport r;
    auto db = sv::db::openLibraryDatabase (t.path / "library.sqlite", &r);
    CHECK (r.fromVersion == 0);
    CHECK (r.toVersion == sv::db::builtinMigrations().back().version);
    CHECK_FALSE (r.backup.has_value());
    CHECK (db->scalarInt ("SELECT count(*) FROM taxonomy WHERE kind='category'") >= 80);
    CHECK (db->scalarInt ("SELECT count(*) FROM taxonomy WHERE kind='genre' AND slug IN ('jungle','uk-garage','speed-garage')") == 3);
    CHECK (db->scalarInt ("SELECT count(*) FROM taxonomy WHERE icon_key='category.drums'") == 1);
    CHECK (db->scalarText ("PRAGMA journal_mode") == "wal");
    CHECK (db->scalarInt ("PRAGMA foreign_keys") == 1);
    CHECK (db->checkIntegrity (false).ok);
    CHECK (db->scalarInt ("SELECT count(*) FROM schema_migrations WHERE checksum = 'filled-in-by-migration-runner'") == 0);

    // Reopening is a no-op.
    db.reset();
    sv::db::MigrationReport r2;
    auto again = sv::db::openLibraryDatabase (t.path / "library.sqlite", &r2);
    CHECK (r2.fromVersion == r2.toVersion);
    CHECK_FALSE (r2.backup.has_value());
}

TEST_CASE ("Upgrading an existing database takes a backup and keeps collection items (AP-07)", "[db]")
{
    TempDir t;
    const auto file = t.path / "library.sqlite";
    {
        auto db = sv::db::Database::open (file);
        sv::db::migrate (*db, t.path / "backups", 1);
        REQUIRE (sv::db::schemaVersion (*db) == 1);
        // A populated v1 database: a library, a sample, a folder node holding it.
        db->exec ("INSERT INTO volumes (id, name) VALUES (1, 'SSD');"
                  "INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'L', 'Lib', 1, '', 'now');"
                  "INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0);"
                  "INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
                  "  VALUES (1, 'S', 1, 1, 'kick.wav', 'kick.wav', 'wav', 10, 1, 'now', 'now');"
                  "INSERT INTO collection_nodes (id, uuid, kind, name, colour, sort_key, created_at, updated_at) VALUES (1, 'N', 'folder', 'Kicks', '#33B9A9', 'a', 'now', 'now');"
                  "INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) VALUES (1, 'original', 1, 'a', 'now');");
    }
    sv::db::MigrationReport r;
    auto db = sv::db::openLibraryDatabase (file, &r);
    CHECK (r.fromVersion == 1);
    CHECK (r.toVersion == sv::db::builtinMigrations().back().version);
    REQUIRE (r.backup.has_value());
    CHECK (fs::exists (*r.backup));
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_items") == 1);
    CHECK (db->scalarText ("SELECT colour FROM collection_nodes WHERE id = 1") == "#33B9A9");
    CHECK (db->scalarInt ("SELECT collapsed FROM collection_nodes WHERE id = 1") == 0);
    CHECK (db->checkIntegrity (false).ok);

    // New in 0002: groups and icons.
    db->exec ("INSERT INTO icons (id, kind, sha256, created_at) VALUES (1, 'custom', '" + std::string (64, 'a') + "', 'now');"
              "INSERT INTO collection_nodes (uuid, kind, name, icon_id, sort_key, created_at, updated_at) VALUES ('G', 'group', 'My projects', 1, 'a', 'now', 'now');");
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_nodes WHERE kind = 'group'") == 1);

    // The backup is a complete v1 database.
    auto old = sv::db::Database::open (*r.backup, sv::db::Database::Mode::readOnly);
    CHECK (sv::db::schemaVersion (*old) == 1);
    CHECK (old->scalarInt ("SELECT count(*) FROM collection_items") == 1);
}

TEST_CASE ("A database with a tampered migration record is refused", "[db]")
{
    TempDir t;
    const auto file = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); db->exec ("UPDATE schema_migrations SET checksum = 'x' WHERE version = 2"); }
    CHECK_THROWS_AS (sv::db::openLibraryDatabase (file), sv::db::Error);
}

TEST_CASE ("The pinned SQLite has the WAL-reset fix: 3.51.3 or later (KI-73)", "[db][sqlite]")
{
    // KI-73: SQLite 3.7.0 to 3.51.2 can corrupt a WAL database when two connections in separate threads write or
    // checkpoint at the same instant (sqlite.org wal.html section 11; fixed in walCheckpoint, 3.51.3). Sonic Vault's
    // interface, scanner and idle-checkpoint connections match that pattern, so a build with the pinned amalgamation
    // must never link an affected release. This does not reproduce the race (a timing race); it stops a pin back into
    // the affected range. Backports to 3.44.6 and 3.50.7 also carry the fix and are refused here too (not verified).
    // A build with the system SQLite (SV_USE_SYSTEM_SQLITE: local development only, KI-17) is skipped, never passed.
    INFO ("linked SQLite " << sqlite3_libversion() << ", " << sqlite3_sourceid());
#if defined(SQLITE_ENABLE_STAT4)   // defined for the pinned amalgamation's target only (third_party/CMakeLists.txt)
    CHECK (sqlite3_libversion_number() >= 3051003);
    CHECK (std::string (SQLITE_VERSION) == sqlite3_libversion());   // the header compiled against is the library linked
#else
    SKIP ("the system SQLite " << sqlite3_libversion() << " is linked (local development only, KI-17); CI checks the pinned amalgamation");
#endif
}

TEST_CASE ("A database newer than this build is refused", "[db]")
{
    TempDir t;
    const auto file = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (file);
      db->exec ("INSERT INTO schema_migrations (version, name, checksum, applied_at) VALUES (99, 'future', 'x', 'now')"); }
    CHECK_THROWS_AS (sv::db::openLibraryDatabase (file), sv::db::Error);
}

TEST_CASE ("Triggers protect user values, rejected labels and recipes (I-7)", "[db][invariant]")
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    db->exec ("INSERT INTO volumes (id, name) VALUES (1, 'SSD');"
              "INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'L', 'Lib', 1, '', 'now');"
              "INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0);"
              "INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
              "  VALUES (1, 'S', 1, 1, 'a.wav', 'a.wav', 'wav', 10, 1, 'now', 'now');"
              "INSERT INTO sample_attributes (sample_id, attr_key, value_num, source, updated_at) VALUES (1, 'bpm', 170, 'user_override', 'now');");
    CHECK_THROWS (db->exec ("UPDATE sample_attributes SET value_num = 85, source = 'dsp' WHERE sample_id = 1"));
    CHECK_NOTHROW (db->exec ("UPDATE sample_attributes SET value_num = 172, source = 'user_override' WHERE sample_id = 1"));
    const auto taxon = db->scalarInt ("SELECT id FROM taxonomy WHERE slug = 'bass'");
    db->exec ("INSERT INTO sample_labels (sample_id, taxon_id, state, source, updated_at) VALUES (1, " + std::to_string (taxon) + ", 'rejected', 'user_override', 'now')");
    CHECK_THROWS (db->exec ("UPDATE sample_labels SET state = 'active', source = 'filename' WHERE sample_id = 1"));
}

TEST_CASE ("Online backup produces an identical, valid copy", "[db]")
{
    TempDir t;
    auto db = sv::db::openLibraryDatabase (t.path / "a.sqlite");
    db->backupTo (t.path / "copy.sqlite");
    auto copy = sv::db::Database::open (t.path / "copy.sqlite", sv::db::Database::Mode::readOnly);
    CHECK (copy->checkIntegrity (false).ok);
    CHECK (copy->scalarInt ("SELECT count(*) FROM taxonomy") == db->scalarInt ("SELECT count(*) FROM taxonomy"));
}

// Round 4 installation blocker: every migration script in the source tree must be compiled into
// the build, in order, byte for byte; otherwise a build could report an older schema than its own
// commit and refuse a library its scripts already upgraded.
TEST_CASE ("The build contains every migration script in schema/, and its schema version is the latest", "[db]")
{
    const fs::path dir = fs::path (SV_SOURCE_DIR) / "schema" / "migrations";
    int highest = 1;                                           // 1 = schema/sonic_vault.sql
    std::map<int, std::string> files;
    for (const auto& e : fs::directory_iterator (dir))
    {
        const auto name = e.path().filename().string();
        if (e.path().extension() != ".sql" || name.size() < 5) continue;
        const int v = std::stoi (name.substr (0, 4));
        files[v] = e.path().stem().string();
        highest = std::max (highest, v);
    }
    const auto& built = sv::db::builtinMigrations();
    REQUIRE (! built.empty());
    CHECK (built.back().version == highest);
    CHECK ((int) built.size() == highest);
    for (std::size_t i = 0; i < built.size(); ++i)
    {
        INFO (built[i].name);
        CHECK (built[i].version == (int) i + 1);
        if (built[i].version > 1)
        {
            REQUIRE (files.count (built[i].version) == 1);
            CHECK (files[built[i].version] == built[i].name);
            std::ifstream in (dir / (built[i].name + ".sql"), std::ios::binary);
            const std::string onDisk ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
            CHECK (onDisk == built[i].sql);                    // also catches CRLF conversion of the scripts
        }
    }
    // A fresh database ends at that version.
    TempDir t;
    auto db = sv::db::openLibraryDatabase (t.path / "library.sqlite");
    CHECK (sv::db::schemaVersion (*db) == highest);
}

TEST_CASE ("The interface's connection never runs a WAL checkpoint in its commits; a background connection does (D-42, SV-R26)", "[db]")
{
    // A checkpoint syncs the WAL, copies its pages into the database file and syncs that, inside the
    // COMMIT that triggers it. The interface's connection must never do that work in its writes
    // (setInteractive). Measured: the frames left in the WAL after 1,200 one-page commits, read by a
    // passive checkpoint from a second connection. Automatic checkpoints (every 1,000 frames) let the
    // WAL restart, so fewer than 1,000 remain; with none, every frame is still there.
    TempDir t;
    const auto file = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (file); }
    auto framesLeft = [&] (bool interactive)
    {
        auto w = sv::db::Database::open (file);
        if (interactive) w->setInteractive();
        w->exec ("CREATE TABLE IF NOT EXISTS d42_frames (k INTEGER PRIMARY KEY, v BLOB)");
        w->exec ("PRAGMA wal_checkpoint(TRUNCATE)");                   // start from an empty WAL
        for (int i = 0; i < 1200; ++i)
        {
            sv::db::Transaction tx (*w);
            w->exec ("INSERT OR REPLACE INTO d42_frames (k, v) VALUES (1, randomblob(100))");
            tx.commit();
        }
        auto other = sv::db::Database::open (file);
        auto st = other->prepare ("PRAGMA wal_checkpoint(PASSIVE)");   // columns: busy, frames in the WAL, frames checkpointed
        REQUIRE (st.step());
        return st.int64 (1);
    };
    const auto interfaceFrames = framesLeft (true), backgroundFrames = framesLeft (false);
    INFO ("frames left in the WAL: interface connection " << interfaceFrames << ", background connection " << backgroundFrames);
    CHECK (interfaceFrames >= 1200);         // no commit of the interface's checkpointed
    CHECK (backgroundFrames < 1000);         // control: the same commits on a background connection did
}
