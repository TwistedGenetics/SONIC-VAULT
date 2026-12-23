#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/NameParser.h"
#include "sv/search/SmartQuery.h"
#include "sv/search/TypedQuery.h"
#include <algorithm>
#include <memory>

using namespace svtest;
using namespace sv::search;
namespace lib = sv::library;

// SV-BETA-013: what is typed in the search field never hides a file by its own name.
namespace {
struct Fixture
{
    TempDir dir;
    std::unique_ptr<sv::db::Database> db;
    std::unique_ptr<lib::Vocabulary> vocab;
    std::unique_ptr<Engine> engine;
    std::vector<std::string> names { "Test123.wav", "Test_Loop_123.wav", "TR909.wav", "Juno106_Pad.wav", "808_Bass_01_F.wav", "808_Bass_02_G.wav", "26.E.wav",
                                     "Reese_F#1.wav", "Stab_Bb.wav", "Stab_Db3.wav", "Sub_Eb0.wav", "Amen_Break_172.wav", "Amen_Break_140.wav", "Kick_01.wav", "Amen 170.wav",
                                     "Hi-Hat_Open.wav", "Zebra.wav" };
    Fixture()
    {
        const auto root = dir.path / "Lib";
        unsigned seed = 1;
        for (auto& n : names) writeWav (root / n, noise (0.3, n.rfind ("Amen_Break", 0) == 0 ? 1.5 : 0.2, 44100, seed++), 44100, 1);   // a break lasts longer than a hit
        const auto file = dir.path / "lib.sqlite";
        { auto d = sv::db::openLibraryDatabase (file); lib::registerLibrary (*d, root); }
        { lib::Scanner s (file); s.start(); s.wait(); }
        db = sv::db::openLibraryDatabase (file);
        vocab = std::make_unique<lib::Vocabulary> (lib::Vocabulary::load (*db));
        engine = std::make_unique<Engine> (*db, *vocab);
        REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files") == (std::int64_t) names.size());
    }
    std::int64_t id (const std::string& name) { return db->scalarInt ("SELECT id FROM sample_files WHERE filename = '" + name + "'"); }
    std::vector<std::string> find (const std::string& text, TypedOptions o = {}, const std::function<void (Query&)>& scope = {})
    {
        auto q = engine->withExactNames (parseTyped (*vocab, text, o).query);
        if (scope) scope (q);
        std::vector<std::string> out;
        for (auto& r : engine->run (q)) out.push_back (r.filename);
        CHECK (engine->count (q) == (std::int64_t) out.size());
        for (std::size_t i = 0; i < out.size(); ++i) CHECK (engine->indexOf (q, id (out[i])) == (std::int64_t) i);
        return out;
    }
};
bool has (const std::vector<std::string>& v, const std::string& s) { return std::find (v.begin(), v.end(), s) != v.end(); }
std::vector<std::string> kinds (const ParsedQuery& p) { std::vector<std::string> k; for (auto& c : p.chips) k.push_back (c.kind); return k; }
} // namespace

TEST_CASE ("SV-BETA-013: every file is found, first, by typing its name, in both modes", "[search][owner]")
{
    Fixture f;
    TypedOptions text; text.mode = TypedMode::text;
    for (auto& n : f.names)
    {
        CAPTURE (n);
        const auto stem = n.substr (0, n.rfind ('.'));
        for (auto typed : { stem, n, sv::toLower (stem) })
        {
            CAPTURE (typed);
            const auto smart = f.find (typed), plain = f.find (typed, text), quoted = f.find ("\"" + typed + "\"");
            REQUIRE_FALSE (smart.empty()); CHECK (smart[0] == n);
            REQUIRE_FALSE (plain.empty()); CHECK (plain[0] == n);
            REQUIRE_FALSE (quoted.empty()); CHECK (quoted[0] == n);
        }
    }
}

TEST_CASE ("SV-BETA-013: a number or note inside a longer word is part of the word, never a filter", "[search][owner]")
{
    Fixture f;
    for (auto* w : { "Test123", "TR909", "Juno106", "808_Bass_01_F", "808_Bass", "SP1200", "S950", "26.E", "Reese_F#1", "Stab_Bb", "Sub_Eb0" })
    {
        CAPTURE (w);
        const auto p = parseTyped (*f.vocab, w);
        CHECK (p.chips.empty());
        CHECK_FALSE (p.query.bpmMin); CHECK_FALSE (p.query.pitchClass); CHECK (p.query.categories.empty());
        CHECK (p.query.text == w);
    }
    // The parts stand together: not every file with "test" and "123" somewhere.
    CHECK (f.find ("Test123") == std::vector<std::string> { "Test123.wav" });
    CHECK (f.find ("808_Bass") == std::vector<std::string> { "808_Bass_01_F.wav", "808_Bass_02_G.wav" });
    // An identifier in a tag or a note, which are indexed as written.
    lib::addTag (*f.db, f.id ("Zebra.wav"), "TR808");
    lib::setNotes (*f.db, f.id ("Kick_01.wav"), "from the SP1200 session");
    CHECK (f.find ("TR808") == std::vector<std::string> { "Zebra.wav" });
    CHECK (f.find ("sp1200") == std::vector<std::string> { "Kick_01.wav" });
}

TEST_CASE ("SV-BETA-013: explicit tempo, ranges, notes and categories are still filters", "[search][owner]")
{
    Fixture f;
    auto tempo = [&] (const char* t) { auto q = parseTyped (*f.vocab, t).query; return std::pair (q.bpmMin.value_or (-1), q.bpmMax.value_or (-1)); };
    CHECK (tempo ("breaks 165-180") == std::pair (165.0, 180.0));
    CHECK (tempo ("breaks 165 - 180") == std::pair (165.0, 180.0));
    CHECK (tempo ("breaks 165 to 180") == std::pair (165.0, 180.0));
    CHECK (tempo ("165\xE2\x80\x93" "180") == std::pair (165.0, 180.0));
    CHECK (tempo ("165-180bpm") == std::pair (165.0, 180.0));
    CHECK (tempo ("170bpm") == std::pair (168.0, 172.0));
    CHECK (tempo ("170 bpm") == std::pair (168.0, 172.0));
    CHECK (tempo ("around 170") == std::pair (160.0, 180.0));
    CHECK (tempo ("breaks 170") == std::pair (165.0, 175.0));
    CHECK (tempo ("909") == std::pair (-1.0, -1.0));
    CHECK (tempo ("take 12") == std::pair (-1.0, -1.0));
    auto note = [&] (const char* t) { return parseTyped (*f.vocab, t).query.pitchClass.value_or (-1); };
    CHECK (note ("bass F") == 5); CHECK (note ("bass F#") == 6); CHECK (note ("bass Bb") == 10); CHECK (note ("bass Eb") == 3);
    CHECK (note ("F#1") == 6); CHECK (note ("pad Gm") == 7); CHECK (note ("F") == -1); CHECK (note ("bass f") == -1);
    // Category and tempo together are strict: both must hold.
    CHECK (f.find ("breaks 165-180") == std::vector<std::string> { "Amen_Break_172.wav" });
    CHECK (has (f.find ("amen 170"), "Amen 170.wav"));
    CHECK_FALSE (has (f.find ("amen 170"), "Amen_Break_140.wav"));
    CHECK (kinds (parseTyped (*f.vocab, "jungle bass & breaks around 170")) == std::vector<std::string> { "category", "category", "tempo", "genre" });
    CHECK_FALSE (parseTyped (*f.vocab, "hi-hat").query.categories.empty());
}

TEST_CASE ("SV-BETA-013: quotes and Text mode search for the words themselves; an open quote does too", "[search][owner]")
{
    Fixture f;
    TypedOptions text; text.mode = TypedMode::text;
    CHECK (parseTyped (*f.vocab, "\"bass F 170\"").chips.empty());
    CHECK (parseTyped (*f.vocab, "\"bass F 170").chips.empty());
    CHECK (parseTyped (*f.vocab, "\xE2\x80\x9C" "bass 170" "\xE2\x80\x9D").chips.empty());
    CHECK (parseTyped (*f.vocab, "bass F 170", text).chips.empty());
    CHECK (f.find ("\"Loop 123\"") == std::vector<std::string> { "Test_Loop_123.wav" });
    CHECK (f.find ("123 loop", text) == std::vector<std::string> { "Test_Loop_123.wav" });      // words in any order
    CHECK (f.find ("\"123 loop\"").empty());                                                    // quoted: in this order
    const auto mixed = parseTyped (*f.vocab, "\"bass\" 170");
    CHECK (kinds (mixed) == std::vector<std::string> { "tempo" });
}

TEST_CASE ("SV-BETA-013: each filter chip is removed on its own and its words become text", "[search][owner]")
{
    Fixture f;
    const std::string typed = "bass breaks 172 F#";
    const auto all = parseTyped (*f.vocab, typed);
    REQUIRE (all.chips.size() == 4);
    for (auto& chip : all.chips)
    {
        CAPTURE (chip.label, chip.id);
        REQUIRE_FALSE (chip.id.empty());
        TypedOptions o; o.removed = { chip.id };
        const auto p = parseTyped (*f.vocab, typed, o);
        REQUIRE (p.chips.size() == 3);
        for (auto& c : p.chips) CHECK (c.id != chip.id);
        CHECK_FALSE (p.query.text.empty());
    }
    TypedOptions none;
    for (auto& chip : all.chips) none.removed.insert (chip.id);
    CHECK (parseTyped (*f.vocab, typed, none).chips.empty());
    TypedOptions o; o.removed = { parseTyped (*f.vocab, "amen 170").chips.back().id };
    CHECK (f.find ("amen 170", o) == std::vector<std::string> { "Amen 170.wav" });
}

TEST_CASE ("SV-BETA-013: what is browsed still applies to an exact name; offline files can be hidden", "[search][owner]")
{
    Fixture f;
    lib::setFavourite (*f.db, f.id ("Kick_01.wav"), true);
    CHECK (f.find ("Test123", {}, [] (Query& q) { q.favouritesOnly = true; }).empty());
    CHECK (f.find ("Kick_01", {}, [] (Query& q) { q.favouritesOnly = true; }) == std::vector<std::string> { "Kick_01.wav" });
    CHECK (f.find ("Test123", {}, [] (Query& q) { q.hideOffline = true; }).size() == 1);
    f.db->exec ("UPDATE libraries SET state = 'offline'");
    CHECK (f.find ("Test123").size() == 1);
    CHECK_FALSE (f.engine->run (f.engine->withExactNames (parseTyped (*f.vocab, "Test123").query))[0].libraryOnline);
    CHECK (f.find ("Test123", {}, [] (Query& q) { q.hideOffline = true; }).empty());
    // Typing inside a smart folder narrows it: the folder's rules hold, and the exact name inside it is not hidden.
    Query folder = parseQueryText (*f.vocab, "bass").query;
    auto inside = [&] (const char* t) { auto q = folder; q.also = { parseTyped (*f.vocab, t).query }; q = f.engine->withExactNames (q); std::vector<std::string> v; for (auto& r : f.engine->run (q)) v.push_back (r.filename); CHECK (f.engine->count (q) == (std::int64_t) v.size()); return v; };
    CHECK (inside ("808_Bass_01_F") == std::vector<std::string> { "808_Bass_01_F.wav" });
    CHECK (inside ("Test123").empty());
}

TEST_CASE ("SV-BETA-013: stored smart folders and saved searches read and list exactly as before", "[search][owner]")
{
    Fixture f;
    // Written by earlier builds, with the filters they had then (the reference, written out by hand).
    struct Stored { const char* json; std::optional<double> low, high; std::optional<int> pitch; std::size_t categories; const char* text; };
    const Stored stored[] = {
        { "{\"text\":\"Test123\"}", 118.0, 128.0, std::nullopt, 0, "test" },
        { "{\"version\":1,\"text\":\"808_Bass_01_F\"}", std::nullopt, std::nullopt, 5, 1, "01" },
        { "{\"version\":1,\"text\":\"breaks 165-180\"}", 165.0, 180.0, std::nullopt, 1, "" },
        { "{\"version\":1,\"text\":\"amen\",\"bpmMin\":170,\"bpmMax\":176}", 170.0, 176.0, std::nullopt, 1, "amen" },
        { "{\"version\":2,\"text\":\"\\\"dark\\\" reese F#\",\"match\":\"any\"}", std::nullopt, std::nullopt, 6, 1, "dark" } };
    for (auto& s : stored)
    {
        CAPTURE (s.json);
        const auto sq = parseSmartQuery (s.json);
        REQUIRE (sq.query);
        CHECK_FALSE (sq.query->textExact);
        auto c = compile (*sq.query, *f.db, *f.vocab);
        REQUIRE (c.ok());
        const auto q = c.anyOf.empty() ? c.query : c.anyOf[0];
        CHECK (q.bpmMin == s.low); CHECK (q.bpmMax == s.high); CHECK (q.pitchClass == s.pitch);
        CHECK (q.categories.size() == s.categories); CHECK (q.text == s.text);
        CHECK (q.match.empty()); CHECK (q.exactText.empty()); CHECK (q.exactIds.empty());
        CHECK (parseSmartQuery (sv::json::write (toJson (*sq.query))).query == sq.query);
    }
    // The SQL of a stored query is untouched by the new fields.
    const auto sql = f.engine->sql (parseQueryText (*f.vocab, "amen 170").query, false);
    CHECK (sql.find (" AND (s.id IN (") == std::string::npos);      // no group for exact names
    CHECK (sql.find ("(s.id NOT IN (") == std::string::npos);       // nothing put first
    CHECK (sql.find ("ORDER BY s.filename COLLATE NOCASE LIMIT") != std::string::npos);
}

TEST_CASE ("SV-BETA-013: a search saved now lists what the search field listed; older forms stay version 1", "[search][owner]")
{
    Fixture f;
    auto listed = [&] (const Query& q) { return allResultIds (*f.engine, q); };
    for (auto* typed : { "Test123", "808_Bass_01_F", "TR909", "\"bass F 170\"", "breaks 165-180", "amen", "dark reese F#", "bass 172", "Juno106 pad", "zebra" })
    {
        CAPTURE (typed);
        const auto p = parseTyped (*f.vocab, typed);
        const auto saved = storedForm (*f.vocab, {}, p);
        const auto json = sv::json::write (toJson (saved));
        const auto back = parseSmartQuery (json);
        REQUIRE (back.query);
        CHECK (*back.query == saved);
        const auto c = compile (*back.query, *f.db, *f.vocab);
        REQUIRE (c.ok());
        CHECK (listed (c.query) == listed (p.query));
        if (readsTheSame (*f.vocab, typed)) CHECK (json.find ("\"version\":1") != std::string::npos);
    }
    CHECK (sv::json::write (toJson (storedForm (*f.vocab, {}, parseTyped (*f.vocab, "Test123")))) == "{\"version\":3,\"text\":\"Test123\",\"textMode\":\"exact\"}");
    CHECK_FALSE (parseSmartQuery ("{\"version\":2,\"text\":\"a\",\"textMode\":\"exact\"}").query);
    CHECK_FALSE (parseSmartQuery ("{\"version\":3,\"text\":\"a\",\"textMode\":\"other\"}").query);
}

// SV-ENG-009: the bare word "fx" meant Vocal effect in every query up to build 36039673 (the first category the word named).
TEST_CASE ("SV-ENG-009: fx beside a word for a voice means Vocal effect; without one Sound effects, and stored rules keep Vocal effect too", "[search][owner]")
{
    Fixture f;
    auto slugs = [&] (const Query& q)
    {
        std::vector<std::string> v;
        for (auto id : q.categories) for (auto& t : f.vocab->all()) if (t.taxonId == id) v.push_back (t.slug);
        std::sort (v.begin(), v.end());
        std::string s;
        for (auto& x : v) s += (s.empty() ? "" : ",") + x;
        return s + (q.text.empty() ? "" : " \"" + q.text + "\"");
    };
    auto stored = [&] (const char* text) { SmartQuery q; q.text = text; return slugs (compile (q, *f.db, *f.vocab).query); };
    auto typed = [&] (const char* text) { return slugs (parseTyped (*f.vocab, text).query); };
    // Beside a voice, stored: exactly what build 36039673 read (written down from that build).
    const std::pair<const char*, const char*> voice[] = { { "vocal fx", "vocals,vocals.fx" }, { "vox fx", "vocals,vocals.fx" }, { "fx vocals", "vocals,vocals.fx" }, { "choir fx", "vocals.fx \"choir\"" },
                                                          { "vocal chop fx", "vocals.chop,vocals.fx" }, { "vocal", "vocals" }, { "vocal effect", "vocals.fx" } };
    for (auto& [text, want] : voice) { CAPTURE (text); CHECK (stored (text) == want); CHECK (typed (text) == want); }
    // Without one.
    CHECK (typed ("fx") == "fx");
    CHECK (typed ("sound fx") == "fx \"sound\"");
    CHECK (typed ("mc fx") == "fx,vocals.shout");                                 // "mc" is not a word for a voice (SV-BETA-009)
    CHECK (stored ("fx") == "fx,vocals.fx");                                        // what was listed for the word stays listed
    CHECK (stored ("sound fx") == "fx,vocals.fx \"sound\"");
    CHECK (stored ("sfx") == "fx");
    // A typed "fx" that is saved is saved as what it listed.
    const auto saved = storedForm (*f.vocab, {}, parseTyped (*f.vocab, "fx"));
    CHECK (slugs (compile (saved, *f.db, *f.vocab).query) == "fx");
    CHECK (readsTheSame (*f.vocab, "vocal fx"));
    CHECK_FALSE (readsTheSame (*f.vocab, "fx"));
}
