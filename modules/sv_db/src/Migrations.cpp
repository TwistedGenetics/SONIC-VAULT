#include "sv/db/Database.h"
#include "sv/core/Embedded.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <functional>

SV_DECLARE_EMBEDDED (schema)

namespace sv::db {

const std::vector<Migration>& builtinMigrations()
{
    static const std::vector<Migration> list = [] {
        std::vector<Migration> m;
        m.push_back ({ 1, "0001_initial", std::string (embedded::schema::text ("sonic_vault.sql")) });
        m.push_back ({ 2, "0002_groups_and_icons", std::string (embedded::schema::text ("0002_groups_and_icons.sql")) });
        m.push_back ({ 3, "0003_content_type_and_library_management", std::string (embedded::schema::text ("0003_content_type_and_library_management.sql")) });
        m.push_back ({ 4, "0004_analysis_stages", std::string (embedded::schema::text ("0004_analysis_stages.sql")) });
        m.push_back ({ 5, "0005_user_resets_and_acknowledgements", std::string (embedded::schema::text ("0005_user_resets_and_acknowledgements.sql")) });
        m.push_back ({ 6, "0006_pitch_class_and_storage_kind", std::string (embedded::schema::text ("0006_pitch_class_and_storage_kind.sql")) });
        m.push_back ({ 7, "0007_discovery_record", std::string (embedded::schema::text ("0007_discovery_record.sql")) });
        m.push_back ({ 8, "0008_library_links", std::string (embedded::schema::text ("0008_library_links.sql")) });
        m.push_back ({ 9, "0009_organisation", std::string (embedded::schema::text ("0009_organisation.sql")) });
        m.push_back ({ 10, "0010_ml_registry_and_provenance", std::string (embedded::schema::text ("0010_ml_registry_and_provenance.sql")) });
        m.push_back ({ 11, "0011_near_duplicates", std::string (embedded::schema::text ("0011_near_duplicates.sql")) });
        m.push_back ({ 12, "0012_render_cache", std::string (embedded::schema::text ("0012_render_cache.sql")) });
        m.push_back ({ 13, "0013_slice_markers", std::string (embedded::schema::text ("0013_slice_markers.sql")) });
        m.push_back ({ 14, "0014_audio_hash_successions", std::string (embedded::schema::text ("0014_audio_hash_successions.sql")) });
        for (auto& x : m) if (x.sql.empty()) throw Error ("migration script missing from build: " + x.name);
        return m;
    }();
    return list;
}

namespace { std::function<void (int)> migrationHook; }
void setMigrationHookForTests (std::function<void (int version)> hook) { migrationHook = std::move (hook); }

int schemaVersion (Database& db)
{
    if (db.scalarInt ("SELECT count(*) FROM sqlite_master WHERE type='table' AND name='schema_migrations'") == 0) return 0;
    return (int) db.scalarInt ("SELECT max(version) FROM schema_migrations", 0);
}

MigrationReport migrate (Database& db, const std::filesystem::path& backupFolder, int targetVersion)
{
    const auto& all = builtinMigrations();
    MigrationReport r;
    r.fromVersion = r.toVersion = schemaVersion (db);
    const int latest = all.back().version;
    if (r.fromVersion > latest)
        throw Error ("the database uses schema version " + std::to_string (r.fromVersion) + ", newer than this build ("
                     + std::to_string (latest) + "); refusing to open it so no data is lost");

    // Applied migrations must be byte-identical to this build's scripts.
    if (r.fromVersion > 0)
    {
        auto st = db.prepare ("SELECT version, checksum FROM schema_migrations ORDER BY version");
        while (st.step())
        {
            const int v = st.int32 (0);
            auto it = std::find_if (all.begin(), all.end(), [&] (const Migration& m) { return m.version == v; });
            if (it == all.end() || sha256Hex (it->sql) != st.text (1))
                throw Error ("schema migration " + std::to_string (v) + " recorded in the database does not match this build");
        }
    }

    std::vector<const Migration*> pending;
    for (auto& m : all) if (m.version > r.fromVersion && m.version <= targetVersion) pending.push_back (&m);
    if (pending.empty()) { guardSliceLinks (db); return r; }
    unguardSliceLinks (db);

    if (r.fromVersion > 0)
    {
        auto name = db.path().stem().string() + "-v" + std::to_string (r.fromVersion) + "-" + nowIso() + ".sqlite";
        std::replace (name.begin(), name.end(), ':', '-');
        r.backup = backupFolder / name;
        db.backupTo (*r.backup);
        // Stream 1, D-53 (for the lead's review): nothing is migrated until the backup has been read back: it opens, it
        // passes SQLite's integrity check and it is at the version being left. Otherwise it is removed and the upgrade stops.
        // Opened for reading and writing, and nothing is written: the copy is in WAL mode as the library is, and only a
        // connection that may write removes the -wal and -shm files it makes when it closes (a read-only one left them
        // beside the backup).
        std::string problem;
        try
        {
            auto copy = Database::open (*r.backup, Database::Mode::readWrite);
            if (schemaVersion (*copy) != r.fromVersion) problem = "it is not at schema " + std::to_string (r.fromVersion);
            else if (const auto integrity = copy->checkIntegrity (false); ! integrity.ok) problem = integrity.problems.empty() ? std::string ("integrity check failed") : integrity.problems.front();
        }
        catch (const std::exception& e) { problem = e.what(); }
        if (! problem.empty())
        {
            std::error_code ec;
            std::filesystem::remove (*r.backup, ec);
            throw Error ("the backup made before upgrading could not be verified (" + problem + "); nothing was changed");
        }
    }

    db.exec ("PRAGMA foreign_keys = OFF");
    try
    {
        Transaction t (db);
        for (const Migration* m : pending)
        {
            db.exec (m->sql);
            if (migrationHook) migrationHook (m->version);
            const std::string sum = sha256Hex (m->sql);
            if (m->version == 1)
                db.prepare ("UPDATE schema_migrations SET checksum = ?1, applied_at = ?2 WHERE version = 1")
                    .bind (1, sum).bind (2, nowIso()).exec();
            else
                db.prepare ("INSERT INTO schema_migrations (version, name, checksum, applied_at) VALUES (?1, ?2, ?3, ?4)")
                    .bind (1, m->version).bind (2, m->name).bind (3, sum).bind (4, nowIso()).exec();
        }
        if (db.scalarInt ("SELECT count(*) FROM pragma_foreign_key_check") != 0)
            throw Error ("foreign key check failed after migration");
        t.commit();
    }
    catch (...)
    {
        db.exec ("PRAGMA foreign_keys = ON");
        guardSliceLinks (db);
        throw;
    }
    db.exec ("PRAGMA foreign_keys = ON");
    guardSliceLinks (db);
    r.toVersion = schemaVersion (db);
    return r;
}

static std::string slugify (std::string_view s)
{
    std::string out;
    bool dash = false;
    for (char c : toLower (s))
    {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { if (dash && ! out.empty()) out += '-'; out += c; dash = false; }
        else dash = true;
    }
    return out;
}

int seedTaxonomy (Database& db)
{
    if (db.scalarInt ("SELECT count(*) FROM taxonomy") > 0) return 0;
    const auto text = embedded::schema::text ("taxonomy.json");
    json::ParseError pe;
    const auto doc = json::parse (text, &pe);
    if (! doc) throw Error ("taxonomy.json: " + pe.message);

    Transaction t (db);
    auto ins = db.prepare ("INSERT INTO taxonomy (kind, parent_id, slug, name, synonyms, builtin, sort_order, icon_key) "
                           "VALUES (?1, ?2, ?3, ?4, ?5, 1, ?6, ?7)");
    int count = 0, order = 0;
    std::function<void (const json::Value&, std::optional<std::int64_t>, const std::string&)> addCats;
    addCats = [&] (const json::Value& list, std::optional<std::int64_t> parent, const std::string& prefix)
    {
        for (auto& n : list.items())
        {
            const std::string slug = prefix.empty() ? n["slug"].asString() : prefix + "." + n["slug"].asString();
            ins.bind (1, "category").bindOpt (2, parent).bind (3, slug).bind (4, n["name"].asString());
            if (n["syn"].isArray()) ins.bind (5, json::write (n["syn"])); else ins.bindNull (5);
            ins.bind (6, order++);
            if (! parent) ins.bind (7, "category." + slug); else ins.bindNull (7);
            ins.exec();
            ++count;
            addCats (n["children"], db.lastInsertId(), slug);
        }
    };
    addCats ((*doc)["categories"], std::nullopt, {});
    for (const char* kind : { "characteristic", "genre" })
    {
        const auto& list = (*doc)[std::string (kind) == "genre" ? "genres" : "characteristics"];
        for (auto& n : list.items())
        {
            const std::string name = n.isString() ? n.asString() : n["name"].asString();
            const std::string slug = slugify (name);
            ins.bind (1, kind).bindNull (2).bind (3, slug).bind (4, name).bindNull (5).bind (6, order++);
            if (std::string (kind) == "genre") ins.bind (7, "genre." + slug); else ins.bindNull (7);
            ins.exec();
            ++count;
        }
    }
    t.commit();
    return count;
}

// ---- row ids that are never given out again (SV-ENG-005, ADR-0036) ----------------------------------------
namespace {
struct KeptTable { const char* table; const char* key; };
KeptTable keptTable (KeptIds t)
{
    return t == KeptIds::samples ? KeptTable { "sample_files", "sample_id_floor" } : KeptTable { "virtual_samples", "virtual_sample_id_floor" };
}
std::optional<std::int64_t> idFloor (Database& db, KeptIds t)
{
    auto st = db.prepare ("SELECT CAST(value AS INTEGER) FROM app_meta WHERE key = ?1");
    st.bind (1, keptTable (t).key);
    if (! st.step()) return std::nullopt;
    return st.int64 (0);
}
std::int64_t highestId (Database& db, KeptIds t) { return db.scalarInt (std::string ("SELECT max(id) FROM ") + keptTable (t).table); }
void setIdFloor (Database& db, KeptIds t, std::int64_t id)
{
    db.prepare ("INSERT INTO app_meta (key, value) VALUES (?1, ?2) ON CONFLICT (key) DO UPDATE SET value = excluded.value")
        .bind (1, keptTable (t).key).bind (2, std::to_string (id)).exec();
}
// The highest id the organisation undo history names (sv_virtual ChangeSet: rows[] with before and after images of whole
// rows, groups[] by virtual sample). A step that cannot be read can never be undone, so it is left out; so is a number no
// row id reaches.
std::int64_t highestIdInHistory (Database& db, KeptIds t)
{
    const std::string from = " FROM command_journal j, json_tree(j.payload_json) t WHERE j.command = 'organisation.change'"
                             " AND json_valid(j.payload_json) AND t.type = 'integer' AND t.value BETWEEN 1 AND 9007199254740991 AND ";
    if (t == KeptIds::samples) return db.scalarInt ("SELECT max(t.value)" + from + "t.key IN ('sample_id', 'source_sample_id')");
    const auto named = db.scalarInt ("SELECT max(t.value)" + from + "t.key IN ('virtual_id', 'virtualId', 'slice_virtual_id', 'variation_of_id')");
    const auto rows = db.scalarInt ("SELECT max(json_extract(r.value, '$.rowid')) FROM command_journal j, json_each(j.payload_json, '$.rows') r"
                                    " WHERE j.command = 'organisation.change' AND json_valid(j.payload_json) AND r.type = 'object'"
                                    " AND json_extract(r.value, '$.table') = 'virtual_samples'"
                                    " AND json_extract(r.value, '$.rowid') BETWEEN 1 AND 9007199254740991");
    return std::max (named, rows);
}
} // namespace

std::int64_t nextRowId (Database& db, KeptIds t) { return std::max (highestId (db, t), idFloor (db, t).value_or (0)) + 1; }

void keepIdsBack (Database& db, KeptIds t)
{
    const auto floor = idFloor (db, t);
    const auto highest = highestId (db, t);
    if (! floor || highest > *floor) setIdFloor (db, t, std::max (highest, floor.value_or (0)));
}

void ensureIdFloors (Database& db)
{
    const KeptIds tables[] = { KeptIds::samples, KeptIds::virtualSamples };
    if (std::all_of (std::begin (tables), std::end (tables), [&] (KeptIds t) { return idFloor (db, t).has_value(); })) return;
    Transaction t (db);
    for (const auto k : tables)
        if (! idFloor (db, k)) setIdFloor (db, k, std::max (highestId (db, k), highestIdInHistory (db, k)));
    t.commit();
}

std::unique_ptr<Database> openLibraryDatabase (const std::filesystem::path& file, MigrationReport* report)
{
    std::filesystem::create_directories (file.parent_path());
    auto db = Database::open (file);
    auto r = migrate (*db, file.parent_path() / "backups");
    seedTaxonomy (*db);
    ensureIdFloors (*db);
    if (report) *report = r;
    return db;
}

} // namespace sv::db
