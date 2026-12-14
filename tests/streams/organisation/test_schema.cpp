#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/CollectionStore.h"
#include "sv/library/NameParser.h"
#include "sv/search/SmartQuery.h"

using namespace sv::virt;
using orgtest::OrgDb;

// The proposed migration (schema/proposed/B-organisation.sql), applied on top of schema 7 the way the
// migration runner applies a numbered migration: foreign keys off, one transaction, foreign_key_check.
// After integration (0009 built in) the real runner applies it, and the later schemas are checked to
// carry it (OrgSupport.h: the tests run both ways).
TEST_CASE ("Proposed schema B-organisation applies to a fresh database at every base schema from 7", "[organisation][schema]")
{
    const int base = GENERATE (from_range (orgtest::baseVersions()));
    CAPTURE (base);
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, std::filesystem::temp_directory_path(), base);
    REQUIRE (sv::db::schemaVersion (*db) == base);
    orgtest::applyProposed (*db);
    CHECK (db->checkIntegrity (false).ok);
    const auto caps = probeCapabilities (*db);
    CHECK (caps.collectionKind);
    CHECK (caps.savedSearchOrder);
    CHECK (caps.pendingItems);
    CHECK (db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'index' AND name IN ('idx_nodes_parent', 'idx_saved_searches_order', 'idx_pending_items_node')") == 3);
    CHECK (db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'trigger' AND name LIKE 'trg_nodes_%' OR name LIKE 'trg_items_container_%'") == 6);
    // The new kind is accepted; unknown kinds still are not.
    db->exec ("INSERT INTO collection_nodes (uuid, kind, name, sort_key, created_at, updated_at) VALUES ('c1', 'collection', 'Crate', 'V', 'now', 'now')");
    CHECK_THROWS (db->exec ("INSERT INTO collection_nodes (uuid, kind, name, sort_key, created_at, updated_at) VALUES ('c2', 'playlist', 'x', 'W', 'now', 'now')"));
    CHECK_THROWS (db->exec ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at) VALUES (1, 'V', 'not json', 'x', 'now')"));
}

TEST_CASE ("Proposed schema B-organisation keeps every existing organisation row unchanged, at every base schema from 7", "[organisation][schema]")
{
    // Rows made before the migration: every base before 9 (7 and 8, both before and after integration).
    const int base = GENERATE (from_range (orgtest::basesBefore9()));
    CAPTURE (base);
    OrgDb t (false, 50, 7, base);
    REQUIRE (sv::db::schemaVersion (*t.db) == base);
    Organiser o (*t.db);
    NewNode g; g.kind = NodeKind::group; g.name = "My projects";
    const auto group = *o.create (g);
    NewNode s; s.kind = NodeKind::songProject; s.name = "Track"; s.parent = group; s.tempoBpm = 174; s.colour = "#33B9A9"; s.description = "notes";
    const auto song = *o.create (s);
    ORG_REQUIRE_OK (o.setIcon (song, *o.builtinIcon ("genre.jungle")));
    ORG_REQUIRE_OK (o.setCollapsed (song, true));
    NewNode f; f.name = "Kicks"; f.parent = song;
    const auto kicks = *o.create (f);
    ORG_REQUIRE_OK (o.addItems (kicks, { { ItemRef::Kind::sample, t.samples (2)[0] }, { ItemRef::Kind::sample, t.samples (2)[1] } }));
    ORG_REQUIRE_OK (o.createSmartFolder ("Breaks", group, orgtest::textQuery ("breaks 165-180")));
    for (auto n : { "Zebra", "alpha", "Mid" }) REQUIRE (o.saveSearch (n, orgtest::textQuery (n)).ok());
    t.db->prepare ("INSERT INTO pack_projects (node_id, pack_name, naming_template, export_settings_json, updated_at) VALUES (?1, 'P', '{n}', '{}', 'now')").bind (1, song.value).exec();
    t.db->prepare ("INSERT INTO export_jobs (uuid, source_node_id, destination_path, settings_json, state) VALUES ('j', ?1, '/x', '{}', 'completed')").bind (1, kicks.value).exec();
    // Phase 1 showcase keys and a Phase 1 smart folder definition.
    t.db->exec ("UPDATE collection_items SET sort_key = 'a'");
    const std::string tables = orgtest::dumpTables (*t.db);
    const std::string tree = orgtest::dumpTree (*t.db);

    orgtest::applyProposed (*t.db);
    CHECK (t.db->checkIntegrity (false).ok);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
    // Every node, item, icon and pack row is as it was (saved_queries gains only sort_key).
    std::string after = orgtest::dumpTables (*t.db);
    auto section = [] (const std::string& dump, const std::string& table)
    {
        const auto a = dump.find ("== " + table + "\n");
        const auto b = dump.find ("== ", a + 3);
        return dump.substr (a, b == std::string::npos ? std::string::npos : b - a);
    };
    for (auto table : { "collection_nodes", "collection_items", "icons", "pack_projects" }) CHECK (section (after, table) == section (tables, table));
    CHECK (t.db->scalarText ("SELECT group_concat(name, ',') FROM (SELECT name FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key)") == "alpha,Mid,Zebra");
    CHECK (t.db->scalarInt ("SELECT count(*) FROM saved_queries WHERE node_id IS NOT NULL AND sort_key IS NOT NULL") == 0);
    CHECK (t.db->scalarInt ("SELECT source_node_id FROM export_jobs") == kicks.value);
    // The tree reads the same through the organiser, which now sees the new capabilities.
    Organiser o2 (*t.db);
    CHECK (o2.capabilities().collectionKind);
    CHECK (o2.node (song)->collapsed);
    CHECK (o2.items (kicks)->size() == 2);
    CHECK (orgtest::dumpTree (*t.db).substr (0, tree.find ("saved ")) == tree.substr (0, tree.find ("saved ")));
}

namespace {
std::string section (const std::string& dump, const std::string& table)
{
    const auto a = dump.find ("== " + table + "\n");
    if (a == std::string::npos) return {};
    const auto b = dump.find ("== ", a + 3);
    return dump.substr (a, b == std::string::npos ? std::string::npos : b - a);
}

std::string rows (sv::db::Database& db, const std::string& table)
{
    std::vector<std::string> cols;
    { auto st = db.prepare ("SELECT name FROM pragma_table_info('" + table + "') ORDER BY cid"); while (st.step()) cols.push_back (st.text (0)); }
    std::string sql = "SELECT ";
    for (std::size_t i = 0; i < cols.size(); ++i) sql += (i ? " || '|' || " : "") + std::string ("quote(\"") + cols[i] + "\")";
    auto st = db.prepare (sql + " FROM \"" + table + "\" ORDER BY rowid");
    std::string out;
    while (st.step()) out += st.text (0) + "\n";
    return out;
}

// What a migration must leave as it was: every organisation table except saved_queries (which gains
// sort_key), and the tables 0008 and Phase 1 own.
void checkUnchanged (sv::db::Database& db, const std::string& before, const std::string& linksBefore)
{
    const auto after = orgtest::dumpTables (db);
    for (auto table : { "collection_nodes", "collection_items", "icons", "pack_projects", "virtual_samples" })
    {
        INFO (table);
        CHECK (section (after, table) == section (before, table));
    }
    CHECK (rows (db, "library_links") == linksBefore);
}

void checkMigrated (sv::db::Database& db)
{
    CHECK (sv::db::schemaVersion (db) == 9);
    auto integrity = db.checkIntegrity (false);
    std::string problems;
    for (auto& p : integrity.problems) problems += p + "\n";
    INFO (problems);
    CHECK (integrity.ok);
    CHECK (db.scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
    CHECK (db.scalarText ("SELECT group_concat(version, ',') FROM (SELECT version FROM schema_migrations ORDER BY version)") == "1,2,3,4,5,6,7,8,9");
    CHECK (db.scalarText ("SELECT checksum FROM schema_migrations WHERE version = 9") == sv::sha256Hex (orgtest::proposedSql()));
    CHECK (db.scalarText ("SELECT name FROM schema_migrations WHERE version = 9") == "0009_organisation");
    if (const auto* m = orgtest::builtinMigration9())
    {
        // After integration: the built-in 0009 is the proposal, byte for byte.
        CHECK (m->name == "0009_organisation");
        CHECK (m->sql == orgtest::proposedSql());
    }
    const auto caps = probeCapabilities (db);
    CHECK (caps.collectionKind);
    CHECK (caps.savedSearchOrder);
    CHECK (caps.pendingItems);
}
} // namespace

TEST_CASE ("Migration 9: 7->9 (through the real 0008) and 8->9, applied as a numbered migration, with integrity and foreign-key checks", "[organisation][schema][migration9]")
{
    const int base = GENERATE (7, 8);
    CAPTURE (base);
    // On this branch's build 0008 is the newest built-in migration; after integration 0009 and later are.
    const int latest = sv::db::builtinMigrations().back().version;
    REQUIRE ((orgtest::migration9BuiltIn() ? latest >= 9 : latest == 8));
    svtest::TempDir dir;
    OrgDb t (false, 60, 7, base);
    REQUIRE (sv::db::schemaVersion (*t.db) == base);
    // An organisation made at the base schema, with rows of other streams' tables that reference it.
    {
        Organiser o (*t.db);
        NewNode g; g.kind = NodeKind::group; g.name = "My projects";
        const auto group = *o.create (g);
        NewNode s; s.kind = NodeKind::songProject; s.name = "Track"; s.parent = group; s.tempoBpm = 174; s.colour = "#33B9A9"; s.keyText = "F minor";
        const auto song = *o.create (s);
        ORG_REQUIRE_OK (o.setIcon (song, *o.builtinIcon ("genre.jungle")));
        NewNode f; f.name = "Kicks"; f.parent = song;
        const auto kicks = *o.create (f);
        std::vector<ItemRef> refs;
        for (auto id : t.samples (5)) refs.push_back ({ ItemRef::Kind::sample, id });
        ORG_REQUIRE_OK (o.addItems (kicks, refs));
        ORG_REQUIRE_OK (o.setCollapsed (song, true));
        ORG_REQUIRE_OK (o.createSmartFolder ("Breaks", group, orgtest::textQuery ("breaks 165-180")));
        for (auto n : { "Zebra", "alpha", "Mid" }) REQUIRE (o.saveSearch (n, orgtest::textQuery (n)).ok());
        t.db->prepare ("INSERT INTO pack_projects (node_id, pack_name, naming_template, export_settings_json, updated_at) VALUES (?1, 'P', '{n}', '{}', 'now')").bind (1, song.value).exec();
    }
    if (base == 7)
    {
        // The real runner takes the database from 7 to 8 first, with its backup.
        const auto report = sv::db::migrate (*t.db, dir.path, 8);
        REQUIRE (report.fromVersion == 7);
        REQUIRE (report.toVersion == 8);
    }
    // A row in 0008's table, which migration 9 must leave alone.
    t.db->exec ("INSERT INTO library_links (library_id, item_rel, kind, target_kind, target_path, state, first_seen_at, last_seen_at, last_resolved_at)"
                " SELECT id, 'Breaks link', 'folder_link', 'folder', '/elsewhere/Breaks', 'available', 'now', 'now', 'now' FROM libraries LIMIT 1");
    REQUIRE (t.db->scalarInt ("SELECT count(*) FROM library_links") == 1);
    const std::string before = orgtest::dumpTables (*t.db);
    const std::string linksBefore = rows (*t.db, "library_links");

    orgtest::applyAsMigration9 (*t.db);
    checkMigrated (*t.db);
    checkUnchanged (*t.db, before, linksBefore);
    CHECK (t.db->scalarText ("SELECT group_concat(name, ',') FROM (SELECT name FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key)") == "alpha,Mid,Zebra");
    // The organisation works on the migrated database, collections included.
    Organiser o (*t.db);
    NewNode c; c.kind = NodeKind::collection; c.name = "Crate";
    ORG_REQUIRE_OK (o.create (c));
    CHECK (o.children (std::nullopt)->size() == 2);
    if (! orgtest::migration9BuiltIn())
    {
        // A build without migration 9 refuses the migrated database instead of opening it.
        CHECK_THROWS_WITH (sv::db::migrate (*t.db, dir.path), Catch::Matchers::ContainsSubstring ("newer than this build"));
    }
    else
    {
        // After integration the runner takes the database on from 9 to the newest schema, and the
        // organisation rows and 0008's rows stay exactly as they were.
        const std::string organisationAt9 = orgtest::dumpTables (*t.db);
        const auto onward = sv::db::migrate (*t.db, dir.path);
        CHECK (onward.fromVersion == 9);
        CHECK (onward.toVersion == latest);
        CHECK (orgtest::dumpTables (*t.db) == organisationAt9);
        CHECK (rows (*t.db, "library_links") == linksBefore);
        CHECK (t.db->checkIntegrity (false).ok);
        CHECK (t.db->scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
    }
}

TEST_CASE ("Migration 9 on the released schema-7 library (library-532f7f9): 7->8 by the real runner, then 9, keeping every organisation row", "[organisation][schema][migration9]")
{
    const auto fixture = svtest::sourceDir() / "tests" / "fixtures" / "legacy" / "library-532f7f9-schema7.sqlite";
    REQUIRE (std::filesystem::exists (fixture));
    const auto fixtureHash = sv::sha256Hex (orgtest::readText (fixture));
    svtest::TempDir dir;
    const auto file = dir.path / "library.sqlite";
    std::filesystem::copy_file (fixture, file);
    sv::db::MigrationReport report;
    std::unique_ptr<sv::db::Database> db;
    if (! orgtest::migration9BuiltIn())
        db = sv::db::openLibraryDatabase (file, &report);
    else
    {
        // After integration openLibraryDatabase goes on to the newest schema: the same steps, stopped at 8.
        db = sv::db::Database::open (file);
        report = sv::db::migrate (*db, file.parent_path() / "backups", 8);
        sv::db::seedTaxonomy (*db);
    }
    REQUIRE (report.fromVersion == 7);
    REQUIRE (report.toVersion == 8);
    REQUIRE (report.backup);
    // What the released library holds: a song project with two originals and a virtual sample.
    REQUIRE (db->scalarInt ("SELECT count(*) FROM collection_nodes") == 2);
    REQUIRE (db->scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'virtual'") == 1);
    const std::string before = orgtest::dumpTables (*db);
    const std::string linksBefore = rows (*db, "library_links");

    orgtest::applyAsMigration9 (*db);
    checkMigrated (*db);
    checkUnchanged (*db, before, linksBefore);
    CHECK (db->scalarText ("SELECT key_text FROM collection_nodes WHERE uuid = '22222222-2222-4222-8222-222222222222'") == "F minor");
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'original'") == 2);
    // The Organiser reads the upgraded tree; the virtual sample keeps its single reference (D-09).
    Organiser o (*db);
    const auto top = o.children (std::nullopt);
    ORG_REQUIRE_OK (top);
    REQUIRE_FALSE (top->empty());
    std::int64_t virtualId = db->scalarInt ("SELECT virtual_id FROM collection_items WHERE item_kind = 'virtual'");
    CHECK (*o.virtualReferences (virtualId) == 1);
    // The source fixture itself is never changed.
    CHECK (sv::sha256Hex (orgtest::readText (fixture)) == fixtureHash);
}

TEST_CASE ("Migration 9 fails safe: a failure part-way rolls everything back, and a second application changes nothing", "[organisation][schema][migration9]")
{
    const int base = GENERATE (7, 8);
    CAPTURE (base);
    svtest::TempDir dir;
    OrgDb t (false, 40, 5, base);
    if (base == 7) REQUIRE (sv::db::migrate (*t.db, dir.path, 8).toVersion == 8);
    {
        Organiser o (*t.db);
        NewNode gn; gn.kind = NodeKind::group; gn.name = "My projects";
        const auto g = *o.create (gn);
        NewNode fn; fn.name = "Kicks"; fn.parent = g;
        const auto f = *o.create (fn);
        ORG_REQUIRE_OK (o.addItems (f, { { ItemRef::Kind::sample, t.samples (3)[0] }, { ItemRef::Kind::sample, t.samples (3)[1] } }));
        ORG_REQUIRE_OK (o.saveSearch ("Zebra", orgtest::textQuery ("zebra")));
    }
    auto snapshot = [&]
    {
        std::string out = orgtest::dumpTables (*t.db);
        auto st = t.db->prepare ("SELECT type || ' ' || name || ' ' || COALESCE(sql, '') FROM sqlite_master ORDER BY type, name");
        while (st.step()) out += st.text (0) + "\n";
        return out;
    };
    const auto before = snapshot();
    const auto versionBefore = sv::db::schemaVersion (*t.db);

    // The script with a failing statement at its end, applied as the runner applies a migration.
    const auto sql = orgtest::proposedSql() + "\nINSERT INTO no_such_table VALUES (1);\n";
    t.db->exec ("PRAGMA foreign_keys = OFF");
    {
        bool failed = false;
        try
        {
            sv::db::Transaction tx (*t.db);
            t.db->exec (sql);
            tx.commit();
        }
        catch (const std::exception&) { failed = true; }
        CHECK (failed);
    }
    t.db->exec ("PRAGMA foreign_keys = ON");
    CHECK (sv::db::schemaVersion (*t.db) == versionBefore);
    CHECK (snapshot() == before);
    CHECK (t.db->checkIntegrity (false).ok);
    CHECK_FALSE (probeCapabilities (*t.db).collectionKind);

    if (orgtest::migration9BuiltIn())
    {
        // After integration, the real runner failing inside 0009 (before it is recorded) rolls back
        // the whole upgrade too.
        struct HookGuard { ~HookGuard() { sv::db::setMigrationHookForTests ({}); } } guard;
        sv::db::setMigrationHookForTests ([] (int version) { if (version == 9) throw std::runtime_error ("injected failure inside migration 9"); });
        CHECK_THROWS (sv::db::migrate (*t.db, dir.path, 9));
        sv::db::setMigrationHookForTests ({});
        CHECK (sv::db::schemaVersion (*t.db) == versionBefore);
        CHECK (snapshot() == before);
        CHECK (t.db->checkIntegrity (false).ok);
    }

    // Applied once it succeeds; applied a second time it fails and changes nothing.
    orgtest::applyAsMigration9 (*t.db);
    CHECK (sv::db::schemaVersion (*t.db) == 9);
    const auto migrated = snapshot();
    CHECK_THROWS (orgtest::applyAsMigration9 (*t.db));
    CHECK (snapshot() == migrated);
    // The script itself, run a second time as the runner runs one (both before and after integration).
    t.db->exec ("PRAGMA foreign_keys = OFF");
    {
        bool failed = false;
        try
        {
            sv::db::Transaction tx (*t.db);
            t.db->exec (orgtest::proposedSql());
            tx.commit();
        }
        catch (const std::exception&) { failed = true; }
        CHECK (failed);
    }
    t.db->exec ("PRAGMA foreign_keys = ON");
    CHECK (snapshot() == migrated);
    if (orgtest::migration9BuiltIn())
    {
        // ...and the runner asked for 9 again has nothing to do.
        const auto again = sv::db::migrate (*t.db, dir.path, 9);
        CHECK (again.fromVersion == 9);
        CHECK (again.toVersion == 9);
        CHECK_FALSE (again.backup);
        CHECK (snapshot() == migrated);
    }
    CHECK (sv::db::schemaVersion (*t.db) == 9);
    CHECK (t.db->checkIntegrity (false).ok);
}

namespace {
// The organisation as the person sees it, independent of columns a migration adds: nodes, items and
// saved searches (name, node, definition), in id order.
std::string organisationRows (sv::db::Database& db)
{
    std::string out;
    for (auto sql : { "SELECT id || '|' || uuid || '|' || COALESCE(parent_id, '') || '|' || kind || '|' || name || '|' || COALESCE(colour, '') || '|' || COALESCE(icon_id, '')"
                      " || '|' || collapsed || '|' || sort_key || '|' || COALESCE(trashed_at, '') FROM collection_nodes ORDER BY id",
                      "SELECT id || '|' || node_id || '|' || item_kind || '|' || COALESCE(sample_id, '') || '|' || COALESCE(virtual_id, '') || '|' || sort_key FROM collection_items ORDER BY id",
                      "SELECT id || '|' || COALESCE(node_id, '') || '|' || name || '|' || query_json FROM saved_queries ORDER BY id" })
    {
        auto st = db.prepare (sql);
        while (st.step()) out += st.text (0) + "\n";
        out += "--\n";
    }
    return out;
}
} // namespace

TEST_CASE ("Migration 9: organisation steps recorded before it (7 and 8) undo and redo after it, exactly", "[organisation][schema][migration9]")
{
    const int base = GENERATE (7, 8);
    CAPTURE (base);
    svtest::TempDir dir;
    OrgDb t (false, 60, 9, base);
    REQUIRE (sv::db::schemaVersion (*t.db) == base);
    const std::string before = organisationRows (*t.db);
    std::size_t steps = 0;
    {
        Organiser o (*t.db);
        NewNode g; g.kind = NodeKind::group; g.name = "My projects";
        const auto group = *o.create (g); ++steps;
        NewNode f; f.name = "Kicks"; f.parent = group;
        const auto kicks = *o.create (f); ++steps;
        std::vector<ItemRef> refs;
        for (auto id : t.samples (4)) refs.push_back ({ ItemRef::Kind::sample, id });
        auto added = o.addItems (kicks, refs); ++steps;
        ORG_REQUIRE_OK (added);
        REQUIRE (added->added.size() == 4);
        REQUIRE (o.saveSearch ("Zebra", orgtest::textQuery ("zebra")).ok()); ++steps;
        sv::search::SmartQuery any; any.text = "reese"; any.bpmMin = 170; any.bpmMax = 176; any.match = sv::search::SmartQuery::Match::any;
        ORG_REQUIRE_OK (o.createSmartFolder ("Reese or 170-176", group, any)); ++steps;
        ORG_REQUIRE_OK (o.setColour (kicks, std::string ("#33B9A9"))); ++steps;
        ORG_REQUIRE_OK (o.rename (kicks, "Kicks 2")); ++steps;
        ORG_REQUIRE_OK (o.moveItems ({ added->added[3] }, kicks, 0)); ++steps;     // reorder: the last item first
    }
    const std::string after = organisationRows (*t.db);
    REQUIRE (after != before);
    if (base == 7) REQUIRE (sv::db::migrate (*t.db, dir.path, 8).toVersion == 8);
    orgtest::applyAsMigration9 (*t.db);
    REQUIRE (sv::db::schemaVersion (*t.db) == 9);
    CHECK (organisationRows (*t.db) == after);

    // A new Organiser (a later session) finds every step and can take each one back, then forward again.
    Organiser o (*t.db);
    REQUIRE (o.undoCount() == steps);
    std::size_t undone = 0;
    while (o.canUndo())
    {
        INFO ("undo " << undone << ": " << o.undoLabel());
        auto r = o.undo();
        ORG_REQUIRE_OK (r);
        ++undone;
    }
    CHECK (undone == steps);
    CHECK (organisationRows (*t.db) == before);
    std::size_t redone = 0;
    while (o.canRedo())
    {
        INFO ("redo " << redone << ": " << o.redoLabel());
        auto r = o.redo();
        ORG_REQUIRE_OK (r);
        ++redone;
    }
    CHECK (redone == steps);
    CHECK (organisationRows (*t.db) == after);
    CHECK (t.db->checkIntegrity (false).ok);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") == 0);
    // The saved search recorded before the migration comes back without an order key (the step never
    // had one; columns a migration adds are not part of a recorded step). It is listed, and ordering it
    // gives it a key.
    const auto zebra = t.db->scalarInt ("SELECT id FROM saved_queries WHERE node_id IS NULL AND name = 'Zebra'");
    REQUIRE (zebra > 0);
    REQUIRE (o.saveSearch ("Alpha", orgtest::textQuery ("alpha")).ok());
    // (A NULL key sorts first, so Zebra is listed before Alpha; moving it after Alpha must give it a key.)
    CHECK (t.db->scalarText ("SELECT group_concat(name, ',') FROM (SELECT name FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key, id)") == "Zebra,Alpha");
    ORG_REQUIRE_OK (o.moveSavedSearch (zebra, 1));
    CHECK (t.db->scalarText ("SELECT group_concat(name, ',') FROM (SELECT name FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key, id)") == "Alpha,Zebra");
    CHECK (t.db->scalarInt ("SELECT count(*) FROM saved_queries WHERE node_id IS NULL AND sort_key IS NULL") == 0);
}

TEST_CASE ("Migration 9 keeps smart folders' rules (All, Any, Phase 1 words) and their results; its kind rules hold on the migrated tree", "[organisation][schema][migration9]")
{
    const int base = GENERATE (7, 8);
    CAPTURE (base);
    svtest::TempDir dir;
    OrgDb t (false, 3000, 11, base);       // the data of the D-38 test, where these rules have matches
    std::vector<NodeId> smart;
    NodeId group, folder;
    {
        Organiser o (*t.db);
        NewNode g; g.kind = NodeKind::group; g.name = "Smart folders";
        group = *o.create (g);
        NewNode f; f.name = "Kicks"; f.parent = group;
        folder = *o.create (f);
        ORG_REQUIRE_OK (o.addItems (folder, { { ItemRef::Kind::sample, t.samples (1)[0] } }));
        sv::search::SmartQuery all; all.categories = { "bass.reese" };
        sv::search::SmartQuery any = all; any.bpmMin = 170; any.bpmMax = 176; any.match = sv::search::SmartQuery::Match::any;
        smart.push_back (*o.createSmartFolder ("All", group, all));
        smart.push_back (*o.createSmartFolder ("Any", group, any));
    }
    // A Phase 1 smart folder: the words only, stored without a version, as Phase 1 wrote it.
    t.db->prepare ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, collapsed, sort_key, created_at, updated_at) VALUES ('p1-smart', ?1, 'smart_folder', 'Breaks', 0, 'z', 'now', 'now')")
        .bind (1, group.value).exec();
    const NodeId phase1 { t.db->lastInsertId() };
    t.db->prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) VALUES (?1, 'Breaks', '{\"text\":\"bass\"}', 'now', 'now')").bind (1, phase1.value).exec();
    smart.push_back (phase1);

    auto snapshot = [&]
    {
        const auto vocab = sv::library::Vocabulary::load (*t.db);
        auto store = makeDatabaseStore (*t.db, vocab);
        std::vector<std::pair<std::string, std::vector<std::int64_t>>> out;
        for (auto n : smart)
        {
            std::vector<std::int64_t> ids;
            auto items = store->items (n);
            ORG_REQUIRE_OK (items);
            for (auto& r : *items) ids.push_back (r.id);
            out.push_back ({ t.db->scalarText ("SELECT query_json FROM saved_queries WHERE node_id = " + std::to_string (n.value)), ids });
        }
        return out;
    };
    std::vector<std::string> definitions;
    for (auto n : smart) definitions.push_back (t.db->scalarText ("SELECT query_json FROM saved_queries WHERE node_id = " + std::to_string (n.value)));
    // This branch's search engine reads 0008's library_links, so on a schema-7 database the results are
    // taken after the real runner's 7->8, just before migration 9.
    if (base == 7) REQUIRE (sv::db::migrate (*t.db, dir.path, 8).toVersion == 8);
    const auto before = snapshot();
    REQUIRE_FALSE (before[0].second.empty());
    REQUIRE (before[1].second.size() > before[0].second.size());     // Any (Reese, or 170-176 BPM) is wider than All (Reese)
    REQUIRE_FALSE (before[2].second.empty());
    orgtest::applyAsMigration9 (*t.db);
    REQUIRE (sv::db::schemaVersion (*t.db) == 9);
    const auto after = snapshot();
    for (std::size_t i = 0; i < smart.size(); ++i)
    {
        INFO (i);
        CHECK (after[i].first == definitions[i]);           // the stored definition, byte for byte, since the base schema
        CHECK (after[i].second == before[i].second);        // the same samples in the same order
    }
    Organiser o (*t.db);
    CHECK (o.smartQuery (smart[1])->match == sv::search::SmartQuery::Match::any);
    CHECK (o.smartQuery (smart[2])->text == "bass");

    // The migration's kind rules hold on rows that existed before it, whoever writes them.
    const auto sample = std::to_string (t.samples (2)[1]);
    CHECK_THROWS (t.db->exec ("INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) VALUES (" + std::to_string (group.value) + ", 'original', " + sample + ", 'm', 'now')"));
    CHECK_THROWS (t.db->exec ("INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) VALUES (" + std::to_string (smart[0].value) + ", 'original', " + sample + ", 'm', 'now')"));
    CHECK_THROWS (t.db->exec ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, collapsed, sort_key, created_at, updated_at) VALUES ('x', " + std::to_string (smart[2].value) + ", 'folder', 'x', 0, 'm', 'now', 'now')"));
    CHECK_THROWS (t.db->exec ("UPDATE collection_nodes SET parent_id = id WHERE id = " + std::to_string (folder.value)));
    CHECK_THROWS (t.db->exec ("UPDATE collection_items SET node_id = " + std::to_string (group.value) + " WHERE node_id = " + std::to_string (folder.value)));
    // ...and refusals change nothing.
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_items WHERE node_id = " + std::to_string (folder.value)) == 1);
    CHECK (t.db->checkIntegrity (false).ok);
}
