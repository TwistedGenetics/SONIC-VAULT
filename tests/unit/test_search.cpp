#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/search/Search.h"
#include "sv/library/Library.h"
#include "sv/db/Database.h"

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
