#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/search/InterfaceCounts.h"
#include "sv/search/Search.h"
#include "sv/search/SmartQuery.h"
#include "Synthetic.h"
#include "sv/library/Library.h"
#include "sv/db/Database.h"
#include <algorithm>
#include <map>
#include <set>

using namespace svtest;
namespace lib = sv::library;

TEST_CASE ("Query text becomes filters and chips", "[search]")
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, fs::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    const auto v = lib::Vocabulary::load (*db);

    auto a = sv::search::parseQueryText (v, "jungle bass & breaks around 170");
    REQUIRE (a.query.bpmMin); CHECK (*a.query.bpmMin == 160); CHECK (*a.query.bpmMax == 180);
    CHECK (a.query.categories.size() == 2);       // bass, breakbeat
    CHECK (a.query.genres.size() == 1);           // jungle
    REQUIRE (a.chips.size() == 3);
    CHECK (a.chips[0].label == "Bass, Breakbeat");
    CHECK (a.chips[1].label == "Tempo 160\xE2\x80\x93" "180");
    CHECK (a.chips[2].label == "Genre: Jungle");
    CHECK (a.query.text.empty());

    auto b = sv::search::parseQueryText (v, "dark reese F# 165-175");
    CHECK (b.query.pitchClass == 6);
    CHECK (b.query.bpmMin == 165); CHECK (b.query.bpmMax == 175);
    CHECK (b.query.text == "dark");               // characteristics stay free text in Phase 1

    CHECK (sv::search::ftsExpression ("amen \"break\"") == "\"amen\"* AND \"break\"*");
}

TEST_CASE ("Search finds scanned samples by text, category, tempo and note", "[search][scan]")
{
    TempDir t;
    const auto root = t.path / "Lib";
    WavOptions o; o.acidTempo = 172.0f;
    writeWav (root / "Breaks" / "Amen_Break_172.wav", noise (0.5, 1.0, 44100, 2), 44100, 1, o);
    writeWav (root / "Bass" / "Reese_Bass_F#.wav", sine (46.25, 0.5, 1.0, 44100), 44100, 1);
    writeWav (root / "Drums" / "Kick_01.wav", sine (55, 0.5, 0.2, 44100), 44100, 1);
    const auto dbFile = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root); }
    lib::Scanner s (dbFile); s.start(); s.wait();
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto v = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, v);

    auto all = sv::search::parseQueryText (v, "");
    CHECK (e.count (all.query) == 3);
    const auto rows = e.run (all.query);
    REQUIRE (rows.size() == 3);
    CHECK (rows[0].filename == "Amen_Break_172.wav");     // sorted by name
    CHECK (rows[0].categorySlug == "loop.break");
    CHECK (rows[0].bpm == 172.0);

    CHECK (e.count (sv::search::parseQueryText (v, "breaks 165-180").query) == 1);
    CHECK (e.count (sv::search::parseQueryText (v, "bass F#").query) == 1);
    CHECK (e.count (sv::search::parseQueryText (v, "kick").query) == 1);
    CHECK (e.count (sv::search::parseQueryText (v, "amen").query) == 1);
    CHECK (e.count (sv::search::parseQueryText (v, "bass G").query) == 0);

    auto q = sv::search::parseQueryText (v, "").query;
    q.libraryId = 1; q.folderRelPath = "Bass";
    CHECK (e.count (q) == 1);
    lib::setFavourite (*db, rows[1].id, true);
    q = sv::search::parseQueryText (v, "").query; q.favouritesOnly = true;
    CHECK (e.count (q) == 1);
}

// SV-R43: searching every library at once. Two libraries (as on two drives), a reference library
// with a track, and a disabled library: the all-libraries scope finds samples from every enabled
// library with the same filters and music rule as a single library; the library and folder scopes
// narrow it; sorting works across the boundary.
TEST_CASE ("All libraries: one search over every enabled library, with the same filters and music rule; library and folder scopes narrow it (SV-R43)", "[search][scope]")
{
    TempDir dir;
    const auto internal = dir.path / "Internal" / "Samples", external = dir.path / "External SSD" / "Breaks",
               reference = dir.path / "External SSD" / "Reference", old = dir.path / "Old";
    writeWav (internal / "Kicks" / "Kick_Deep_01.wav", sine (55, 0.8, 0.3, 8000), 8000, 1);
    writeWav (internal / "Bass" / "Reese_F#_174.wav", sine (46.25, 0.5, 1.0, 8000), 8000, 1);
    writeWav (external / "Amen" / "Kick_Amen_170.wav", sine (60, 0.8, 0.2, 8000), 8000, 1);
    writeWav (external / "Think" / "Think_Break_136.wav", sine (80, 0.5, 2.0, 8000), 8000, 1);
    writeWav (reference / "Artist - Kick It (Original Mix).wav", sine (110, 0.3, 120, 4000), 4000, 1);
    writeWav (old / "Kick_Old.wav", sine (55, 0.8, 0.3, 8000), 8000, 1);
    const auto dbFile = dir.path / "lib.sqlite";
    std::int64_t idExt = 0, idOld = 0;
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        lib::registerLibrary (*db, internal, "Internal");
        idExt = lib::registerLibrary (*db, external, "External");
        lib::setLibraryPurpose (*db, lib::registerLibrary (*db, reference, "Reference"), "reference");
        idOld = lib::registerLibrary (*db, old, "Old");
    }
    { lib::ScanOptions o; o.threads = 2; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    lib::setLibraryEnabled (*db, idOld, false);
    const auto vocab = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    auto names = [&] (sv::search::Query q)
    {
        std::set<std::string> out;
        q.expectedMatches = e.count (q);
        for (auto& r : e.run (q)) out.insert (r.filename);
        return out;
    };
    auto query = [&] (const std::string& text) { return sv::search::parseQueryText (vocab, text).query; };
    // All libraries: both drives, no music (the track's title says "Kick"), not the disabled library.
    CHECK (names (query ("kick")) == std::set<std::string> { "Kick_Deep_01.wav", "Kick_Amen_170.wav" });
    CHECK (names (query ("")).size() == 4);
    // Library scope, then folder scope, with the same text.
    auto q = query ("kick");
    q.libraryId = idExt;
    CHECK (names (q) == std::set<std::string> { "Kick_Amen_170.wav" });
    q = query ("");
    q.libraryId = idExt; q.folderRelPath = "Think";
    CHECK (names (q) == std::set<std::string> { "Think_Break_136.wav" });
    // Filters (tempo, note) apply across libraries.
    CHECK (names (query ("170")).count ("Kick_Amen_170.wav") == 1);
    // Sorting by name runs across the library boundary.
    auto sorted = query ("");
    sorted.sort = sv::search::Query::Sort::name;
    sorted.expectedMatches = e.count (sorted);
    std::vector<std::string> order;
    std::set<std::int64_t> libraries;
    for (auto& r : e.run (sorted)) { order.push_back (r.filename); libraries.insert (r.libraryId); }
    CHECK (std::is_sorted (order.begin(), order.end(), [] (const std::string& a, const std::string& b) { return sv::toLower (a) < sv::toLower (b); }));
    CHECK (libraries.size() == 2);
    // Music stays findable on purpose across all libraries.
    CHECK (names (query ("tracks")) == std::set<std::string> { "Artist - Kick It (Original Mix).wav" });
}

// Stream B's finding (Phase 1 code): status and content-type values were written into the SQL text
// between quotes, so a value holding a quote or SQL changed the query (a quote was a syntax error;
// "x') OR 1=1 --" matched every file). They are bound as parameters now: such a value is data and
// matches nothing; legitimate values still match, also with every other parameter in use (FTS ?1,
// folder ?2, indexOf's ?9, the values from ?10).
TEST_CASE ("Status and content-type values are bound as data: a quote or SQL in them matches nothing, raises no error and changes nothing", "[search]")
{
    TempDir t;
    const auto root = t.path / "Lib";
    writeWav (root / "Breaks" / "Amen_Break_172.wav", noise (0.5, 0.3, 44100, 2), 44100, 1);
    writeWav (root / "Drums" / "Kick_01.wav", sine (55, 0.5, 0.2, 44100), 44100, 1);
    writeWav (root / "Keys" / "Pad_C3.wav", sine (130.81, 0.3, 0.5, 44100), 44100, 1);
    const auto dbFile = t.path / "lib.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root); }
    lib::Scanner s (dbFile); s.start(); s.wait();
    REQUIRE (s.lastError().empty());
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto v = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, v);
    const auto id = [&] (const char* name) { return db->scalarInt (std::string ("SELECT id FROM sample_files WHERE filename = '") + name + "'"); };
    const auto amen = id ("Amen_Break_172.wav"), kick = id ("Kick_01.wav");
    db->exec ("UPDATE sample_files SET status = 'missing' WHERE id = " + std::to_string (kick));
    db->exec ("UPDATE sample_files SET content_type_user = 'loop' WHERE id = " + std::to_string (amen));
    const auto table = [&] { return db->scalarText ("SELECT group_concat(id || ':' || status || ':' || COALESCE(content_type, '') || ':' || COALESCE(content_type_user, ''), ';')"
                                                    " FROM (SELECT * FROM sample_files ORDER BY id)"); };
    const auto before = table();
    REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files") == 3);

    // Legitimate values match as before.
    sv::search::Query missing; missing.statuses = { "missing" };
    CHECK (e.count (missing) == 1);
    REQUIRE (e.run (missing).size() == 1);
    CHECK (e.run (missing)[0].id == kick);
    CHECK (e.indexOf (missing, kick) == std::optional<std::int64_t> (0));
    sv::search::Query loops; loops.contentTypes = { "loop" };
    CHECK (e.count (loops) == 1);
    sv::search::Query all; all.statuses = { "analysed", "missing" }; all.contentTypes = { "loop" };
    all.text = "amen"; all.libraryId = db->scalarInt ("SELECT id FROM libraries"); all.folderRelPath = std::string ("Breaks");
    CHECK (e.count (all) == 1);
    CHECK (e.indexOf (all, amen) == std::optional<std::int64_t> (0));
    REQUIRE (e.sqlWithParams (all, true).params == std::vector<std::string> { "analysed", "missing", "loop" });
    CHECK (e.sql (all, true).find ("'missing'") == std::string::npos);    // values are not in the text

    // Hostile values are data.
    for (const std::string& bad : { std::string ("x') OR 1=1 --"), std::string ("analysed' OR '1'='1"), std::string ("it's"),
                                   std::string ("'); DROP TABLE sample_files; --"), std::string ("analysed\" OR \"1\"=\"1"), std::string ("%"), std::string ("?1") })
    {
        INFO ("value: " << bad);
        sv::search::Query st; st.statuses = { bad };
        sv::search::Query ty; ty.contentTypes = { bad };
        for (auto* q : { &st, &ty })
        {
            std::int64_t n = -1;
            CHECK_NOTHROW (n = e.count (*q));
            CHECK (n == 0);
            std::vector<sv::search::Row> rows { sv::search::Row() };
            CHECK_NOTHROW (rows = e.run (*q));
            CHECK (rows.empty());
            std::optional<std::int64_t> at = 0;
            CHECK_NOTHROW (at = e.indexOf (*q, amen));
            CHECK_FALSE (at);
        }
        // Beside a legitimate value it matches nothing and leaves that value working.
        sv::search::Query mixed; mixed.statuses = { bad, "missing" };
        std::int64_t n = -1;
        CHECK_NOTHROW (n = e.count (mixed));
        CHECK (n == 1);
    }
    CHECK (table() == before);
    CHECK (db->scalarInt ("SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'sample_files'") == 1);
}

// SV-R26 (Stream A, 14 December 2026): the Review badge and the sidebar's numbers used to be counted on
// the message thread at every refresh and sidebar rebuild (214,388 rows: 184-250 ms and 395-407 ms,
// Stream B's measurement). The app now makes them with countForInterface on a worker's own read-only
// connection. Here: on such a connection they are what the Phase 1 sidebar showed, counted independently
// below, and a stop ends the work between queries. (That the app never makes them on the message thread
// is checked by the app's evidence self-test.)
TEST_CASE ("Interface counts (the Review badge and the sidebar's numbers) are made on a read-only connection, as the Phase 1 sidebar counted them, and stop between queries (SV-R26)", "[search][counts]")
{
    TempDir dir;
    const auto a = dir.path / "Drives" / "Samples", b = dir.path / "Drives" / "Breaks", off = dir.path / "Old";
    writeWav (a / "Kicks" / "Kick_Deep_01.wav", sine (55, 0.8, 0.3, 8000), 8000, 1);
    writeWav (a / "Kicks" / "Acoustic" / "Kick_Room_02.wav", sine (60, 0.8, 0.3, 8000), 8000, 1);
    writeWav (a / "Bass" / "Reese_F#_174.wav", sine (46.25, 0.5, 1.0, 8000), 8000, 1);
    writeWav (a / "Misc_Thing.wav", sine (300, 0.4, 0.4, 8000), 8000, 1);
    writeWav (b / "Amen" / "Kick_Amen_170.wav", sine (60, 0.8, 0.2, 8000), 8000, 1);
    writeWav (b / "Amen" / "Chops" / "Amen_Chop_170.wav", sine (70, 0.8, 0.5, 8000), 8000, 1);
    writeWav (off / "Kick_Old.wav", sine (55, 0.8, 0.3, 8000), 8000, 1);
    const auto dbFile = dir.path / "lib.sqlite";
    std::int64_t idOff = 0;
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        lib::registerLibrary (*db, a, "Samples");
        lib::registerLibrary (*db, b, "Breaks");
        idOff = lib::registerLibrary (*db, off, "Old");
    }
    { lib::ScanOptions o; o.threads = 2; lib::Scanner s (dbFile, o); s.start(); s.wait(); REQUIRE (s.lastError().empty()); }
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        lib::setLibraryEnabled (*db, idOff, false);
        db->exec ("UPDATE sample_files SET status = 'trashed' WHERE filename = 'Misc_Thing.wav'");
        // Organisation: a group holding a project with two folders (items with everything inside), and a smart folder.
        const std::string now = "2026-12-14T10:00:00Z";
        auto node = [&] (std::optional<std::int64_t> parent, const char* kind, const char* name, const char* key)
        {
            db->prepare ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, sort_key, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?6)")
                .bind (1, sv::newUuid()).bindOpt (2, parent).bind (3, kind).bind (4, name).bind (5, key).bind (6, now).exec();
            return db->lastInsertId();
        };
        auto add = [&] (std::int64_t nodeId, const char* like)
        {
            db->prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) SELECT ?1, 'original', id, 'a', ?2 FROM sample_files WHERE filename LIKE ?3")
                .bind (1, nodeId).bind (2, now).bind (3, like).exec();
        };
        const auto group = node (std::nullopt, "group", "My projects", "a1");
        const auto project = node (group, "song_project", "Track 001", "a2");
        add (node (project, "folder", "Kicks", "a3"), "Kick%");
        add (node (project, "folder", "Breaks", "a4"), "Amen%");
        node (project, "folder", "Empty", "a5");
        const auto smart = node (std::nullopt, "smart_folder", "Kicks everywhere", "a6");
        db->prepare ("INSERT INTO saved_queries (node_id, name, query_json, created_at, updated_at) VALUES (?1, 'Kicks everywhere', '{\"text\":\"kick\"}', ?2, ?2)")
            .bind (1, smart).bind (2, now).exec();
    }

    // Counted independently of countForInterface: rows read once and tallied here.
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto vocab = lib::Vocabulary::load (*db);
    sv::search::Engine engine (*db, vocab);
    sv::search::Query reviewQuery;
    reviewQuery.needsReview = true;
    const auto review = engine.count (reviewQuery);
    std::map<std::int64_t, bool> enabled;
    { auto st = db->prepare ("SELECT id, enabled FROM libraries"); while (st.step()) enabled[st.int64 (0)] = st.int32 (1) == 1; }
    struct File { std::int64_t library; std::string folder, status; };
    std::vector<File> files;
    { auto st = db->prepare ("SELECT s.library_id, x.rel_path, s.status FROM sample_files s JOIN folders x ON x.id = s.folder_id"); while (st.step()) files.push_back ({ st.int64 (0), st.text (1), st.text (2) }); }
    std::int64_t all = 0;
    std::map<std::int64_t, std::int64_t> libraries, folders, collections;
    for (const auto& f : files)
        if (f.status != "trashed") { ++libraries[f.library]; if (enabled[f.library]) ++all; }
    {
        auto st = db->prepare ("SELECT id, library_id, rel_path FROM folders WHERE rel_path <> ''");
        while (st.step())
        {
            std::int64_t n = 0;                          // the Phase 1 folder count: every file in it or below (any status)
            for (const auto& f : files)
                if (f.library == st.int64 (1) && (f.folder == st.text (2) || f.folder.rfind (st.text (2) + "/", 0) == 0)) ++n;
            folders[st.int64 (0)] = n;
        }
    }
    {
        std::map<std::int64_t, std::optional<std::int64_t>> parent;
        std::map<std::int64_t, std::string> kind;
        { auto st = db->prepare ("SELECT id, parent_id, kind FROM collection_nodes"); while (st.step()) { parent[st.int64 (0)] = st.optInt (1); kind[st.int64 (0)] = st.text (2); } }
        std::vector<std::int64_t> itemNodes;
        { auto st = db->prepare ("SELECT node_id FROM collection_items"); while (st.step()) itemNodes.push_back (st.int64 (0)); }
        for (const auto& [id, k] : kind)
        {
            if (k == "group" || k == "smart_folder") continue;
            std::int64_t n = 0;
            for (auto at : itemNodes)
                for (std::optional<std::int64_t> up = at; up; up = parent[*up])
                    if (*up == id) { ++n; break; }
            collections[id] = n;
        }
    }
    const auto smartId = db->scalarInt ("SELECT id FROM collection_nodes WHERE kind = 'smart_folder'");
    const auto smartCount = engine.count (sv::search::parseQueryText (vocab, "kick").query);
    REQUIRE (all == 5);                                  // 7 files: one trashed, one in the disabled library
    REQUIRE (smartCount == 3);                           // the kicks of the enabled libraries
    REQUIRE (collections.size() == 4);                   // the project and its three folders

    // A library is folded in the sidebar after its scan; its folders are counted once it is expanded.
    db->exec ("UPDATE folders SET collapsed = 0 WHERE rel_path = ''");
    auto ro = sv::db::Database::open (dbFile, sv::db::Database::Mode::readOnly);
    const auto c = sv::search::countForInterface (*ro, true, true);
    CHECK (c.reviewCounted);
    CHECK (c.review == review);
    CHECK (c.sidebarCounted);
    CHECK (c.all == all);
    CHECK (c.libraries == libraries);
    CHECK (c.folders == folders);
    CHECK (c.collections == collections);
    CHECK (c.smartFolders == std::map<std::int64_t, std::int64_t> { { smartId, smartCount } });
    // Only the parts asked for.
    const auto onlyReview = sv::search::countForInterface (*ro, false, true);
    CHECK ((onlyReview.reviewCounted && ! onlyReview.sidebarCounted && onlyReview.review == review && onlyReview.folders.empty()));
    const auto onlySidebar = sv::search::countForInterface (*ro, true, false);
    CHECK ((onlySidebar.sidebarCounted && ! onlySidebar.reviewCounted && onlySidebar.review == -1 && onlySidebar.all == all));
    // A library folded in the sidebar shows no folders, so they are not counted (as in Phase 1); the rest is.
    {
        const auto breaks = db->scalarInt ("SELECT id FROM libraries WHERE name = 'Breaks'");
        db->prepare ("UPDATE folders SET collapsed = 1 WHERE library_id = ?1 AND rel_path = ''").bind (1, breaks).exec();
        const auto folded = sv::search::countForInterface (*ro, true, false);
        std::map<std::int64_t, std::int64_t> shown;
        auto st = db->prepare ("SELECT id FROM folders WHERE library_id <> ?1 AND rel_path <> ''");
        st.bind (1, breaks);
        while (st.step()) shown[st.int64 (0)] = folders.at (st.int64 (0));
        CHECK (folded.folders == shown);
        CHECK (folded.libraries == libraries);
        CHECK (folded.all == all);
        db->prepare ("UPDATE folders SET collapsed = 0 WHERE library_id = ?1 AND rel_path = ''").bind (1, breaks).exec();
    }
    // A stop ends the work between queries: what was made is kept, the unfinished part is not counted.
    int checks = 0;
    const auto stopped = sv::search::countForInterface (*ro, true, true, [&] { return ++checks > 1; });
    CHECK (stopped.reviewCounted);
    CHECK_FALSE (stopped.sidebarCounted);
    CHECK (stopped.folders.empty());
    CHECK (checks == 2);
}

TEST_CASE ("Engine::rows gives these samples as run() gives them, in the order asked (D-61)", "[search][rows]")
{
    auto db = sv::db::Database::openInMemory();
    sv::db::migrate (*db, std::filesystem::temp_directory_path());
    sv::db::seedTaxonomy (*db);
    (void) svault::generateRows (*db, 400, 3);
    db->exec ("UPDATE sample_files SET status = 'missing' WHERE id % 17 = 0");
    const auto vocabulary = sv::library::Vocabulary::load (*db);
    sv::search::Engine engine (*db, vocabulary);
    auto same = [] (const sv::search::Row& a, const sv::search::Row& b)
    {
        return a.id == b.id && a.libraryId == b.libraryId && a.filename == b.filename && a.extension == b.extension && a.folder == b.folder && a.libraryName == b.libraryName
            && a.status == b.status && a.durationMs == b.durationMs && a.sampleRate == b.sampleRate && a.bitDepth == b.bitDepth && a.channels == b.channels
            && a.categoryName == b.categoryName && a.categorySlug == b.categorySlug && a.categorySource == b.categorySource && a.categoryConfidence == b.categoryConfidence
            && a.categoryCleared == b.categoryCleared && a.bpm == b.bpm && a.rootMidi == b.rootMidi && a.pitchClassOnly == b.pitchClassOnly && a.key == b.key
            && a.rating == b.rating && a.favourite == b.favourite && a.audioHash == b.audioHash && a.libraryOnline == b.libraryOnline && a.contentType == b.contentType
            && a.contentTypeConfidence == b.contentTypeConfidence && a.isMusic == b.isMusic && a.sizeBytes == b.sizeBytes && a.mtimeNs == b.mtimeNs && a.linkAvailable == b.linkAvailable;
    };
    sv::search::SmartQuery smart;
    smart.minRating = 1;
    const auto compiled = sv::search::compile (smart, *db, vocabulary);
    REQUIRE (compiled.ok());
    sv::search::Query missing;
    missing.statuses = { "missing" };
    std::size_t rowsSeen = 0;
    for (const auto& q : { sv::search::parseQueryText (vocabulary, "bass").query, compiled.query, missing, sv::search::Query() })
    {
        const auto listed = engine.run (q);
        REQUIRE_FALSE (listed.empty());
        rowsSeen += listed.size();
        std::vector<std::int64_t> ids;
        for (const auto& r : listed) ids.push_back (r.id);
        const auto again = engine.rows (ids);
        REQUIRE (again.size() == listed.size());
        for (std::size_t i = 0; i < listed.size(); ++i) { INFO ("row " << i << ": " << listed[i].filename); CHECK (same (listed[i], again[i])); }
        // The order is the one asked for, and an id that is not in the catalogue is left out.
        const auto two = engine.rows ({ ids.back(), 999999, ids.front() });
        REQUIRE (two.size() == (ids.size() > 1 ? 2u : 1u));
        CHECK (two.front().id == ids.back());
        CHECK (two.back().id == ids.front());
    }
    CHECK (rowsSeen > 100);
    CHECK (engine.rows ({}).empty());
    CHECK (engine.rows ({ 999999 }).empty());
}
