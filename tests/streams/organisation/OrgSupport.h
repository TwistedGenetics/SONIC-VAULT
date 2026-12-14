#pragma once
// Helpers for Stream B's tests: databases at schema 7 with and without the proposed organisation
// migration, synthetic sample rows (no audio) and a canonical dump of the organisation tables for
// exact before/after comparisons. Independent of sv_virtual's own readers: the dump reads the tables
// with plain SQL.
#include "TestSupport.h"
#include "Synthetic.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/search/SmartQuery.h"
#include <algorithm>
#include <fstream>
#include <functional>
#include <optional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

/** REQUIRE that a Result succeeded, printing its error code and message when it did not. */
#define ORG_REQUIRE_OK(...) do { const auto& orgResult_ = (__VA_ARGS__); INFO ("result: " << orgtest::why (orgResult_)); REQUIRE (orgResult_.ok()); } while (false)

namespace orgtest {

inline std::string readText (const std::filesystem::path& p)
{
    std::ifstream in (p, std::ios::binary);
    std::ostringstream s;
    s << in.rdbuf();
    return s.str();
}

/** "ok", or the error's code and message: a failed REQUIRE on a Result then says why it failed (the
    Windows run of 46804164705 showed only "REQUIRE( r.ok() )" with no reason). */
template <typename R>
std::string why (const R& r) { return r.ok() ? std::string ("ok") : r.error().code + ": " + r.error().message; }

inline std::string proposedSql() { return readText (svtest::sourceDir() / "schema" / "proposed" / "B-organisation.sql"); }

inline sv::search::SmartQuery textQuery (std::string text) { sv::search::SmartQuery q; q.text = std::move (text); return q; }

// ---- Migration 9: the proposal on this branch, the built-in 0009 after integration -----------------------
// On stream B's branch the build's newest migration is 0008 and the helpers apply the proposal themselves.
// At integration the lead copies the proposal to schema/migrations/0009_organisation.sql and registers it
// in sv_db (rehearsal 2 wired 0009 to 0012). The helpers then never apply the proposal a second time: a
// database at 9 or later already has it, and an older one is taken to exactly 9 by the real runner,
// after checking that the built-in 0009 is the proposal byte for byte. The tests run both ways.

/** This build's migration 9, or nothing while it is only the proposal. */
inline const sv::db::Migration* builtinMigration9()
{
    for (auto& m : sv::db::builtinMigrations()) if (m.version == 9) return &m;
    return nullptr;
}
inline bool migration9BuiltIn() { return builtinMigration9() != nullptr; }

/** After integration: the built-in 0009 must be schema/proposed/B-organisation.sql, byte for byte. */
inline void requireBuiltinIsProposal()
{
    const auto* m = builtinMigration9();
    if (! m) return;
    const auto sql = proposedSql();
    if (sql.empty()) throw std::runtime_error ("schema/proposed/B-organisation.sql not found");
    if (m->name != "0009_organisation" || m->sql != sql)
        throw std::runtime_error ("the built-in migration 9 (" + m->name + ") is not schema/proposed/B-organisation.sql byte for byte");
}

/** The real runner from the database's version to exactly 9 (after integration only). */
inline void migrateTo9 (sv::db::Database& db)
{
    requireBuiltinIsProposal();
    svtest::TempDir backups;                        // the runner backs up an existing database first
    const auto report = sv::db::migrate (db, backups.path, 9);
    if (report.toVersion != 9) throw std::runtime_error ("the runner did not take the database to schema 9");
}

/** The schema versions the proposed migration is tested on: 7 (the current released schema) and every
    later built-in migration of this build (8 once Stream A's 0008 is on develop), so the proposal is
    shown to apply on top of each. After integration this includes 9 and later, where it is already in. */
inline std::vector<int> baseVersions()
{
    std::vector<int> v;
    for (auto& m : sv::db::builtinMigrations()) if (m.version >= 7) v.push_back (m.version);
    return v;
}

/** The base versions before migration 9 (7 and 8): where applying it changes something. */
inline std::vector<int> basesBefore9()
{
    std::vector<int> v;
    for (auto b : baseVersions()) if (b < 9) v.push_back (b);
    return v;
}

/** Applies the proposed migration the way sv::db::migrate applies a numbered one. After integration:
    nothing on a database at 9 or later (0009 is in), the real runner to 9 on an older one. */
inline void applyProposed (sv::db::Database& db)
{
    if (migration9BuiltIn())
    {
        requireBuiltinIsProposal();
        if (sv::db::schemaVersion (db) < 9) migrateTo9 (db);
        return;
    }
    const auto sql = proposedSql();
    if (sql.empty()) throw std::runtime_error ("schema/proposed/B-organisation.sql not found");
    db.exec ("PRAGMA foreign_keys = OFF");
    try
    {
        sv::db::Transaction t (db);
        db.exec (sql);
        if (db.scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") != 0) throw sv::db::Error ("foreign key check failed after the proposed migration");
        t.commit();
    }
    catch (...) { db.exec ("PRAGMA foreign_keys = ON"); throw; }
    db.exec ("PRAGMA foreign_keys = ON");
}

/** Applies the proposal exactly as sv::db::migrate applies a numbered migration, recorded as version 9
    ("0009_organisation", with the script's SHA-256), so schemaVersion() is 9 afterwards. A build
    without migration 9 then refuses to open the database (newer than the build), as it should; tests
    that reopen a database through openLibraryDatabase use applyProposed instead. After integration it is
    the real runner from schema 8 to exactly 9 (the same script, so the same checksum), and it refuses a
    database that is not at 8. */
inline void applyAsMigration9 (sv::db::Database& db)
{
    if (migration9BuiltIn())
    {
        const int from = sv::db::schemaVersion (db);
        if (from != 8) throw std::runtime_error ("migration 9 applies to a schema-8 database; this one is at " + std::to_string (from));
        migrateTo9 (db);
        return;
    }
    const auto sql = proposedSql();
    if (sql.empty()) throw std::runtime_error ("schema/proposed/B-organisation.sql not found");
    db.exec ("PRAGMA foreign_keys = OFF");
    try
    {
        sv::db::Transaction t (db);
        db.exec (sql);
        db.prepare ("INSERT INTO schema_migrations (version, name, checksum, applied_at) VALUES (9, '0009_organisation', ?1, ?2)")
            .bind (1, sv::sha256Hex (sql)).bind (2, sv::nowIso()).exec();
        if (db.scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") != 0) throw sv::db::Error ("foreign key check failed after migration 9");
        t.commit();
    }
    catch (...) { db.exec ("PRAGMA foreign_keys = ON"); throw; }
    db.exec ("PRAGMA foreign_keys = ON");
}

/** A database at the current schema (7), with the taxonomy, optionally the proposed migration, and
    `rows` synthetic analysed samples (names, labels, tempo, notes, content hashes; no audio files).
    After integration "without the proposal" is a database at schema 8 at most (the fallbacks of a
    database before migration 9 stay tested), and "with" is the newest schema, as the application has. */
struct OrgDb
{
    std::unique_ptr<sv::db::Database> db;
    std::vector<svault::SyntheticRow> truth;
    explicit OrgDb (bool proposed, int rows = 120, unsigned seed = 7, int baseVersion = 1 << 30)
    {
        db = sv::db::Database::openInMemory();
        if (! proposed && migration9BuiltIn()) baseVersion = std::min (baseVersion, 8);
        sv::db::migrate (*db, std::filesystem::temp_directory_path(), baseVersion);
        sv::db::seedTaxonomy (*db);
        if (proposed) applyProposed (*db);
        if (rows > 0) truth = svault::generateRows (*db, rows, seed);
    }
    std::vector<std::int64_t> samples (int n) const
    {
        std::vector<std::int64_t> ids;
        auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT ?1");
        st.bind (1, n);
        while (st.step()) ids.push_back (st.int64 (0));
        return ids;
    }
};

/** Every organisation row, columns in table order, rows by id: equal dumps mean equal tables. */
inline std::string dumpTables (sv::db::Database& db)
{
    std::string out;
    for (const char* table : { "collection_nodes", "collection_items", "saved_queries", "icons", "collection_pending_items", "pack_projects", "virtual_samples" })
    {
        if (db.scalarInt (std::string ("SELECT count(*) FROM sqlite_master WHERE type='table' AND name='") + table + "'") == 0) continue;
        std::vector<std::string> cols;
        { auto st = db.prepare (std::string ("SELECT name FROM pragma_table_info('") + table + "') ORDER BY cid"); while (st.step()) cols.push_back (st.text (0)); }
        std::string sql = "SELECT ";
        for (std::size_t i = 0; i < cols.size(); ++i) sql += (i ? " || '|' || " : "") + std::string ("quote(\"") + cols[i] + "\")";
        sql += std::string (" FROM \"") + table + "\" ORDER BY rowid";
        auto st = db.prepare (sql);
        out += std::string ("== ") + table + "\n";
        while (st.step()) out += st.text (0) + "\n";
    }
    return out;
}

/** The organisation as the user sees it, independent of row ids and timestamps of creation: the tree
    by uuid in order, with kinds, names, colours, icon keys, collapsed state and items (by sample
    content hash and path), smart folder rules and saved searches in order. */
inline std::string dumpTree (sv::db::Database& db)
{
    std::ostringstream o;
    std::function<void (std::optional<std::int64_t>, int)> walk = [&] (std::optional<std::int64_t> parent, int depth)
    {
        auto st = db.prepare ("SELECT n.id, n.uuid, n.kind, n.name, COALESCE(n.description,''), COALESCE(n.colour,''), COALESCE(i.builtin_key, i.sha256, ''),"
                              " n.collapsed, COALESCE(n.tempo_bpm, ''), COALESCE(n.key_text, ''), n.sort_key, n.created_at, n.updated_at"
                              " FROM collection_nodes n LEFT JOIN icons i ON i.id = n.icon_id WHERE n.parent_id IS ?1 ORDER BY n.sort_key, n.id");
        if (parent) st.bind (1, *parent); else st.bindNull (1);
        std::vector<std::int64_t> kids;
        while (st.step())
        {
            o << std::string ((std::size_t) depth * 2, ' ') << st.text (1) << " " << st.text (2) << " \"" << st.text (3) << "\" desc=" << st.text (4)
              << " colour=" << st.text (5) << " icon=" << st.text (6) << " collapsed=" << st.int32 (7) << " tempo=" << st.text (8) << " key=" << st.text (9)
              << " sort=" << st.text (10) << " created=" << st.text (11) << " updated=" << st.text (12) << "\n";
            const auto id = st.int64 (0);
            auto it = db.prepare ("SELECT c.item_kind, COALESCE(hex(s.content_hash), ''), COALESCE(s.rel_path, ''), COALESCE(v.uuid, ''), c.sort_key, COALESCE(c.display_name, '')"
                                  " FROM collection_items c LEFT JOIN sample_files s ON s.id = c.sample_id LEFT JOIN virtual_samples v ON v.id = c.virtual_id"
                                  " WHERE c.node_id = ?1 ORDER BY c.sort_key, c.id");
            it.bind (1, id);
            while (it.step())
                o << std::string ((std::size_t) depth * 2 + 4, ' ') << "item " << it.text (0) << " " << it.text (1) << " " << it.text (2) << " " << it.text (3)
                  << " sort=" << it.text (4) << " name=" << it.text (5) << "\n";
            auto q = db.prepare ("SELECT query_json FROM saved_queries WHERE node_id = ?1");
            q.bind (1, id);
            if (q.step()) o << std::string ((std::size_t) depth * 2 + 4, ' ') << "query " << q.text (0) << "\n";
            if (db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE name = 'collection_pending_items'") > 0)
            {
                auto p = db.prepare ("SELECT reference_json, sort_key FROM collection_pending_items WHERE node_id = ?1 ORDER BY sort_key, id");
                p.bind (1, id);
                while (p.step()) o << std::string ((std::size_t) depth * 2 + 4, ' ') << "pending " << p.text (0) << " sort=" << p.text (1) << "\n";
            }
            kids.push_back (id);
        }
        for (auto k : kids) walk (k, depth + 1);
    };
    walk (std::nullopt, 0);
    const bool ordered = db.scalarInt ("SELECT count(*) FROM pragma_table_info('saved_queries') WHERE name = 'sort_key'") > 0;
    auto s = db.prepare (ordered ? "SELECT name, query_json FROM saved_queries WHERE node_id IS NULL ORDER BY sort_key, id"
                                 : "SELECT name, query_json FROM saved_queries WHERE node_id IS NULL ORDER BY name, id");
    while (s.step()) o << "saved \"" << s.text (0) << "\" " << s.text (1) << "\n";
    return o.str();
}

/** SHA-256 of every file under root (relative path -> hash). */
inline std::map<std::string, std::string> hashTree (const std::filesystem::path& root)
{
    std::map<std::string, std::string> out;
    for (auto& e : std::filesystem::recursive_directory_iterator (root))
        if (e.is_regular_file()) out[sv::relativeUtf8 (e.path(), root)] = sv::sha256Hex (readText (e.path()));
    return out;
}

} // namespace orgtest
