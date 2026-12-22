// sv_export_db: the item catalogue over the library database, and the render store's mirror into
// cache_entries and cache_pins (ADR-0028; migration 12, proposed as schema/proposed/F-render-cache.sql).
// Both run on a real library: sources scanned by Phase 1's scanner into a database made by sv_db. The
// mirror is checked without cache_pins (the schema on a stream branch) and with it (the proposal applied
// here, or migration 12 when it is built in, as on the integration branch).
#include "ExportTestSupport.h"
#include "SourceGuard.h"
#include "sv/core/Hash.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "sv/export/CacheMirror.h"
#include "sv/export/DatabaseCatalogue.h"
#include "sv/export/RenderCache.h"
#include "sv/library/Library.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <fstream>
#include <iterator>
#include <set>

using namespace svtest::exp;

namespace {

/** A library of two scanned originals, and one virtual sample (rows written as Stream C's RecipeStore
 *  writes them; C's module is not on this branch). */
struct Library
{
    svtest::TempDir tmp;
    fs::path root, dbFile;
    std::unique_ptr<sv::db::Database> db;
    std::int64_t kick = 0, pad = 0, virt = 0;
    std::string recipeHash;
    std::map<std::string, std::string> before;
    std::optional<SourceGuard> sources;   // rule 1: hashed again when the fixture goes

    Library()
    {
        root = tmp.path / "Samples";
        svtest::WavOptions smpl;  smpl.smplRoot = 36;
        svtest::WavOptions b24;   b24.bits = 24;
        svtest::writeWav (root / "Drums" / "Kick.wav", svtest::sine (55, 0.8, 0.2, 44100), 44100, 1, smpl);
        svtest::writeWav (root / "Pads" / "Pad 48k.wav", svtest::sine (220, 0.5, 0.3, 48000, 2), 48000, 2, b24);
        before = snapshot (root); sources.emplace (root);
        dbFile = tmp.path / "library.sqlite";
        {
            auto d = sv::db::openLibraryDatabase (dbFile);
            sv::library::registerLibrary (*d, root, "Samples");
        }
        sv::library::ScanOptions opts;
        opts.threads = 1;
        sv::library::Scanner scanner (dbFile, opts);
        scanner.start();
        scanner.wait();
        db = sv::db::openLibraryDatabase (dbFile);
        kick = id ("Drums/Kick.wav");
        pad = id ("Pads/Pad 48k.wav");
        REQUIRE (kick > 0);
        REQUIRE (pad > 0);
        const std::string json = "{\"schema\":\"recipe/1.0.0\",\"gain_db\":-6}";
        recipeHash = sv::sha256Hex (json);
        const auto hashBytes = bytesOf (recipeHash);
        db->prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?1, '1.0.0', '0.3.0', ?2, '2026-12-14T12:00:00.000Z')")
            .bindBlob (1, hashBytes.data(), hashBytes.size()).bind (2, json).exec();
        const auto recipeId = db->lastInsertId();
        db->prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, created_at, updated_at)"
                     " VALUES ('0190c2a1-7e00-7000-8000-0000000000aa', ?1, ?2, 'Kick quieter', '2026-12-14T12:00:00.000Z', '2026-12-14T12:00:00.000Z')")
            .bind (1, kick).bind (2, recipeId).exec();
        virt = db->lastInsertId();
    }
    std::int64_t id (const std::string& rel)
    {
        auto st = db->prepare ("SELECT id FROM sample_files WHERE rel_path = ?1");
        st.bind (1, rel);
        return st.step() ? st.int64 (0) : 0;
    }
    static std::vector<unsigned char> bytesOf (const std::string& hex)
    {
        std::vector<unsigned char> out;
        for (std::size_t i = 0; i + 1 < hex.size(); i += 2) out.push_back ((unsigned char) std::stoi (hex.substr (i, 2), nullptr, 16));
        return out;
    }
    bool hasPinsTable() { return db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'cache_pins'") > 0; }
    /** cache_pins as migration 12 will define it: the proposal applied here, unless it is built in already. */
    void ensurePinsTable()
    {
        if (hasPinsTable()) return;
        std::ifstream in (svtest::sourceDir() / "schema" / "proposed" / "F-render-cache.sql");
        REQUIRE (in.good());
        db->exec (std::string ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>()));
        REQUIRE (hasPinsTable());
    }
};

/** A C6 render function writing `bytes` bytes for the key, as C4 names its output. */
RenderCache::RenderInto writer (const RenderKey& k, std::size_t bytes = 400)
{
    return [=] (const fs::path& dir) -> sv::Result<RenderResult>
    {
        std::string content;
        while (content.size() < bytes) content += sv::contracts::renderKeyDigest (k);
        content.resize (bytes);
        RenderResult r;
        r.key = k;
        r.file = dir / (sv::contracts::renderKeyDigest (k) + ".wav");
        std::ofstream (r.file, std::ios::binary) << content;
        r.outputSha256 = sv::sha256Hex (content);
        return r;
    };
}

struct MirrorRow { std::string ownerKind; std::int64_t ownerId = 0; std::string kind, keyHex, rel; std::int64_t bytes = 0, pinned = 0; std::string algo; };

std::map<std::string, MirrorRow> renderRows (sv::db::Database& db)
{
    std::map<std::string, MirrorRow> out;
    auto st = db.prepare ("SELECT owner_kind, owner_id, kind, lower(hex(cache_key)), rel_path, bytes, pinned, algo_version FROM cache_entries"
                          " WHERE kind IN ('preview_render', 'dragout_render')");
    while (st.step())
        out[st.text (3)] = { st.text (0), st.int64 (1), st.text (2), st.text (3), st.text (4), st.int64 (5), st.int64 (6), st.text (7) };
    return out;
}

std::set<std::pair<std::string, std::string>> pinsOf (sv::db::Database& db, const std::string& keyHex)
{
    std::set<std::pair<std::string, std::string>> out;
    auto st = db.prepare ("SELECT p.owner_kind, p.owner_ref FROM cache_pins p JOIN cache_entries e ON e.id = p.cache_entry_id WHERE lower(hex(e.cache_key)) = ?1");
    st.bind (1, keyHex);
    while (st.step()) out.insert ({ st.text (0), st.text (1) });
    return out;
}

} // namespace

TEST_CASE ("database catalogue: originals and virtual samples described from the library database", "[export][database][catalogue]")
{
    Library lib;
    DatabaseCatalogue cat (*lib.db);

    auto kick = cat.describe ({ ItemRef::Kind::sample, lib.kick });
    REQUIRE_OK (kick);
    const auto file = lib.root / "Drums" / "Kick.wav";
    std::error_code ec;
    CHECK (fs::equivalent (kick->sourcePath, file, ec));
    CHECK (kick->name == "Kick");
    CHECK (kick->originalFileName == "Kick.wav");
    CHECK (kick->container == "wav");
    CHECK (kick->sourcePcmHash == pcmHashOf (file));                                   // the scanner's hash is C1's
    CHECK (kick->sourceContentHash == sv::contracts::hashText (contentHashHex (file)));
    CHECK (kick->sampleRate == 44100);
    CHECK (kick->bitDepth == 16);
    CHECK_FALSE (kick->isFloat);
    CHECK (kick->channels == 1);
    CHECK (kick->frames == 8820);
    CHECK (kick->bytes == (std::uint64_t) fs::file_size (file));
    CHECK (kick->online);
    CHECK (kick->recipeHash.empty());

    auto pad = cat.describe ({ ItemRef::Kind::sample, lib.pad });
    REQUIRE_OK (pad);
    CHECK (pad->sampleRate == 48000);
    CHECK (pad->bitDepth == 24);
    CHECK (pad->channels == 2);

    auto v = cat.describe ({ ItemRef::Kind::virtualSample, lib.virt });
    REQUIRE_OK (v);
    CHECK (v->ref == ItemRef { ItemRef::Kind::virtualSample, lib.virt });
    CHECK (v->name == "Kick quieter");
    CHECK (v->recipeHash == lib.recipeHash);
    CHECK (v->sourcePath == kick->sourcePath);                                          // the source's description
    CHECK (v->sourcePcmHash == kick->sourcePcmHash);

    CHECK (cat.describe ({ ItemRef::Kind::sample, 999999 }).error().code == errc::notFound);
    CHECK (cat.describe ({ ItemRef::Kind::virtualSample, 999999 }).error().code == errc::notFound);
    lib.db->prepare ("UPDATE sample_files SET status = 'missing' WHERE id = ?1").bind (1, lib.pad).exec();
    CHECK_FALSE (cat.describe ({ ItemRef::Kind::sample, lib.pad })->online);
    CHECK (snapshot (lib.root) == lib.before);                                          // reads only
}

TEST_CASE ("cache mirror: cache_entries and cache_pins follow the render store's index", "[export][database][mirror]")
{
    Library lib;
    const bool withPins = GENERATE (false, true);
    INFO ((withPins ? "with cache_pins (migration 12 or its proposal)" : "with the schema as built"));
    if (withPins) lib.ensurePinsTable();
    const bool pinsTable = lib.hasPinsTable();    // false on a stream branch; true where migration 12 is built in
    // A row the mirror must never touch: another kind of cache entry.
    lib.db->exec ("INSERT INTO cache_entries (owner_kind, owner_id, kind, cache_key, rel_path, bytes, algo_version, pinned, created_at, last_used_at)"
                  " VALUES ('original', 1, 'peaks_overview', x'00112233445566778899aabbccddeeff', 'peaks/1', 10, 'peaks/1', 0, '2026-12-14T12:00:00.000Z', '2026-12-14T12:00:00.000Z')");

    RenderCacheConfig cfg;
    cfg.cacheRoot = lib.tmp.path / "Caches";
    cfg.keptRoot = lib.tmp.path / "Rendered";
    cfg.indexDir = lib.tmp.path / "AppData";
    cfg.libraryRoots = { lib.root };
    auto opened = RenderCache::open (cfg);
    REQUIRE_OK (opened);
    RenderCache& store = **opened;

    const std::string kickPcm = pcmHashOf (lib.root / "Drums" / "Kick.wav");
    const RenderKey conversion { kickPcm, sv::contracts::conversionOnlyRecipeHash, sv::sha256Hex ("44k1-16"), "renderer/0-test" };   // of the kick
    const RenderKey render { kickPcm, lib.recipeHash, sv::sha256Hex ("as-rendered"), "renderer/0-test" };                            // of the virtual sample
    const RenderKey secondStep { sv::contracts::hashText (std::string (32, '7')), sv::contracts::conversionOnlyRecipeHash, sv::sha256Hex ("44k1-16"), "renderer/0-test" };
    const RenderKey stranger { sv::contracts::hashText (std::string (32, '9')), sv::contracts::conversionOnlyRecipeHash, sv::sha256Hex ("x"), "renderer/0-test" };
    const PinOwner job { PinOwner::Kind::exportJob, "job-1" }, pack { PinOwner::Kind::packProject, "pack-uuid" };
    REQUIRE_OK (store.acquire (conversion, CacheArea::cache, job, writer (conversion)));
    REQUIRE_OK (store.acquire (conversion, CacheArea::cache, pack, writer (conversion)));
    REQUIRE_OK (store.acquire (render, CacheArea::cache, job, writer (render)));
    REQUIRE_OK (store.release (render, job));
    REQUIRE_OK (store.acquire (secondStep, CacheArea::cache, pack, writer (secondStep)));
    REQUIRE_OK (store.setSubject (secondStep, ItemRef { ItemRef::Kind::virtualSample, lib.virt }));   // as export records an ADR-0030 second step
    REQUIRE_OK (store.acquire (stranger, CacheArea::cache, job, writer (stranger)));
    REQUIRE_OK (store.acquire (conversion, CacheArea::kept, pack, writer (conversion)));              // a drag-out of the same render

    const std::string idConversion = sv::contracts::renderKeyDigest (conversion), idRender = sv::contracts::renderKeyDigest (render);
    const std::string idSecond = sv::contracts::renderKeyDigest (secondStep), idStranger = sv::contracts::renderKeyDigest (stranger);
    const std::string keptKey = sv::sha256Hex ("sv-render-cache/kept\n" + idConversion);

    auto rep = mirrorRenderCache (store, *lib.db, "2026-12-14T12:30:00.000Z");
    REQUIRE_OK (rep);
    CHECK (rep->pinsTable == pinsTable);
    CHECK (rep->entries == 4);
    CHECK (rep->unattributed == std::vector<std::string> { idStranger });               // no original or virtual sample: left out
    CHECK (rep->removed == 0);
    auto rows = renderRows (*lib.db);
    REQUIRE (rows.size() == 4);
    REQUIRE (rows.count (idConversion));
    CHECK (rows[idConversion].ownerKind == "original");                                  // found from the key: the kick's PCM
    CHECK (rows[idConversion].ownerId == lib.kick);
    CHECK (rows[idConversion].kind == "preview_render");                                 // ADR-0028
    CHECK (rows[idConversion].rel.rfind ("Renders/", 0) == 0);
    CHECK (rows[idConversion].bytes == 400);
    CHECK (rows[idConversion].algo == "renderer/0-test");
    CHECK (rows[idConversion].pinned == 1);
    REQUIRE (rows.count (idRender));
    CHECK (rows[idRender].ownerKind == "virtual");                                        // found from the recipe hash and source PCM
    CHECK (rows[idRender].ownerId == lib.virt);
    CHECK (rows[idRender].pinned == 0);
    REQUIRE (rows.count (idSecond));
    CHECK (rows[idSecond].ownerKind == "virtual");                                        // the recorded subject
    CHECK (rows[idSecond].ownerId == lib.virt);
    CHECK (rows[idSecond].pinned == 1);
    REQUIRE (rows.count (keptKey));
    CHECK (rows[keptKey].kind == "dragout_render");
    CHECK (rows[keptKey].ownerId == lib.kick);
    CHECK (rows[keptKey].pinned == 1);
    CHECK (rows[keptKey].rel.rfind ("Renders/", 0) != 0);                                 // relative to the kept folder
    if (pinsTable)
    {
        CHECK (rep->pins == 4);
        CHECK (pinsOf (*lib.db, idConversion) == std::set<std::pair<std::string, std::string>> { { "export_job", "job-1" }, { "pack_project", "pack-uuid" } });
        CHECK (pinsOf (*lib.db, idSecond) == std::set<std::pair<std::string, std::string>> { { "pack_project", "pack-uuid" } });
        CHECK (pinsOf (*lib.db, idRender).empty());
    }

    // Again, with nothing changed: the same rows, none added or removed.
    auto again = mirrorRenderCache (store, *lib.db, "2026-12-14T12:31:00.000Z");
    REQUIRE_OK (again);
    CHECK (again->removed == 0);
    CHECK (renderRows (*lib.db).size() == 4);

    // The job ends: its pins go; the pack project's stay.
    CHECK (store.releaseOwner (job) == 2);                                                // the conversion and the stranger
    REQUIRE_OK (mirrorRenderCache (store, *lib.db, "2026-12-14T12:32:00.000Z"));
    CHECK (renderRows (*lib.db)[idConversion].pinned == 1);
    if (pinsTable) CHECK (pinsOf (*lib.db, idConversion) == std::set<std::pair<std::string, std::string>> { { "pack_project", "pack-uuid" } });
    CHECK (store.releaseOwner (pack) == 3);                                               // the conversion, the second step and the kept copy
    REQUIRE_OK (mirrorRenderCache (store, *lib.db, "2026-12-14T12:33:00.000Z"));
    rows = renderRows (*lib.db);
    CHECK (rows[idConversion].pinned == 0);
    CHECK (rows[idSecond].pinned == 0);
    CHECK (rows[keptKey].pinned == 1);                                                     // kept renders stay pinned (D-10)
    if (pinsTable) CHECK (lib.db->scalarInt ("SELECT count(*) FROM cache_pins") == 0);

    // Clearing the cache area evicts the three unpinned cache entries the mirror holds (and the stranger).
    CHECK (store.clearCacheArea().evicted == 4);
    auto cleared = mirrorRenderCache (store, *lib.db, "2026-12-14T12:34:00.000Z");
    REQUIRE_OK (cleared);
    CHECK (cleared->removed == 3);
    rows = renderRows (*lib.db);
    CHECK (rows.size() == 1);
    CHECK (rows.count (keptKey) == 1);
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM cache_entries WHERE kind = 'peaks_overview'") == 1);   // never touched
    CHECK (snapshot (lib.root) == lib.before);
}

TEST_CASE ("database catalogue: originals carry their known attributes and Phase 1 measurements; virtual samples none of them",
           "[export][database][catalogue]")
{
    Library lib;
    // The user's values (rule 4: they are what the library holds; the catalogue reads, never decides)
    lib.db->prepare ("INSERT OR REPLACE INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, updated_at)"
                     " VALUES (?1, 'root_note', 40, 'known', 'user_override', '2026-12-15T09:00:00.000Z')").bind (1, lib.kick).exec();
    lib.db->prepare ("INSERT OR REPLACE INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, updated_at)"
                     " VALUES (?1, 'bpm', 174, 'known', 'user_override', '2026-12-15T09:00:00.000Z')").bind (1, lib.pad).exec();
    lib.db->prepare ("INSERT OR REPLACE INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, updated_at)"
                     " VALUES (?1, 'one_shot', 0, 'known', 'user_override', '2026-12-15T09:00:00.000Z')").bind (1, lib.pad).exec();
    lib.db->prepare ("INSERT OR REPLACE INTO sample_attributes (sample_id, attr_key, value_text, value_state, source, updated_at)"
                     " VALUES (?1, 'key', 'F minor', 'unknown', 'user_override', '2026-12-15T09:00:00.000Z')").bind (1, lib.pad).exec();   // not 'known'
    DatabaseCatalogue cat (*lib.db);
    auto kick = cat.describe ({ ItemRef::Kind::sample, lib.kick });
    REQUIRE_OK (kick);
    CHECK (kick->rootMidi == 40);
    auto pad = cat.describe ({ ItemRef::Kind::sample, lib.pad });
    REQUIRE_OK (pad);
    CHECK (pad->tempo == 174.0);
    CHECK (pad->type == std::string ("loop"));
    CHECK_FALSE (pad->key.has_value());                                                 // only 'known' values

    // Phase 1 measured the sources: the catalogue gives exactly the stored values, and leaves absent ones absent.
    auto st = lib.db->prepare ("SELECT true_peak_dbtp, dc_offset, clipped_samples, lead_silence_ms, loudness_max_momentary FROM sample_features WHERE sample_id = ?1");
    st.bind (1, lib.kick);
    REQUIRE (st.step());
    REQUIRE (kick->measured.has_value());
    CHECK (kick->measured->truePeakDbtp == st.optReal (0));
    CHECK (kick->measured->dcOffset == st.optReal (1));
    CHECK (kick->measured->clippedSamples == (st.isNull (2) ? std::nullopt : std::optional<std::int64_t> (st.int64 (2))));
    CHECK (kick->measured->leadSilenceMs == st.optReal (3));
    CHECK (kick->measured->loudnessMaxMomentary == st.optReal (4));
    CHECK ((kick->measured->truePeakDbtp.has_value() || kick->measured->clippedSamples.has_value()));   // Phase 1 measured something

    auto v = cat.describe ({ ItemRef::Kind::virtualSample, lib.virt });
    REQUIRE_OK (v);
    CHECK_FALSE (v->rootMidi.has_value());
    CHECK_FALSE (v->tempo.has_value());
    CHECK_FALSE (v->type.has_value());
    CHECK_FALSE (v->measured.has_value());
    CHECK (snapshot (lib.root) == lib.before);
}
