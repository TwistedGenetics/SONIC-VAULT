#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/generators/catch_generators_range.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Organiser.h"

using namespace sv::virt;
using orgtest::OrgDb;

// The proposed migration (schema/proposed/B-organisation.sql), applied on top of schema 7 the way the
// migration runner applies a numbered migration: foreign keys off, one transaction, foreign_key_check.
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
    const int base = GENERATE (from_range (orgtest::baseVersions()));
    CAPTURE (base);
    OrgDb t (false, 50, 7, base);
    REQUIRE (sv::db::schemaVersion (*t.db) == base);
    Organiser o (*t.db);
    NewNode g; g.kind = NodeKind::group; g.name = "My projects";
    const auto group = *o.create (g);
    NewNode s; s.kind = NodeKind::songProject; s.name = "Track"; s.parent = group; s.tempoBpm = 174; s.colour = "#33B9A9"; s.description = "notes";
    const auto song = *o.create (s);
    REQUIRE (o.setIcon (song, *o.builtinIcon ("genre.jungle")).ok());
    REQUIRE (o.setCollapsed (song, true).ok());
    NewNode f; f.name = "Kicks"; f.parent = song;
    const auto kicks = *o.create (f);
    REQUIRE (o.addItems (kicks, { { ItemRef::Kind::sample, t.samples (2)[0] }, { ItemRef::Kind::sample, t.samples (2)[1] } }).ok());
    REQUIRE (o.createSmartFolder ("Breaks", group, orgtest::textQuery ("breaks 165-180")).ok());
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
