#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/search/Search.h"
#include "sv/library/Library.h"
#include "sv/db/Database.h"
#include <algorithm>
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
