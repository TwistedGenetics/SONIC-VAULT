// Recipe schema 1.1 (ADR-0041): the verdicts and canonical texts of an independent reference (jsonschema and Python); every 1.0 recipe keeps its bytes and
// hash, compared with the kept 1.0 reader and writer; the switch that keeps the app from writing 1.1; and the slice stage of the renderer.
#include "EditorTestSupport.h"
#include "compat10/RecipeIO.h"
#include "sv/db/Database.h"
#include "sv/dsp/SliceFit.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Renderer.h"
#include "sv/render/SliceStage.h"
#include <catch2/catch_test_macros.hpp>
#include <cstring>
#include <set>

using namespace sv::recipe;
using namespace svtest::editor;

namespace {

Recipe neutral (std::int64_t frames = 88200)
{
    return makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", "xxh3-128:5f2c9a1e0b7d4c3a9e8f1d2b3c4a5e6f", 44100, 2, frames });
}
Recipe sliced (SliceTail tail = SliceTail::gap)
{
    auto r = neutral();
    setSlices (r, { 0, 11025, 22050, 44100, 66150 }, 136, 170, tail);
    return r;
}
std::string firstCode (const std::vector<sv::Error>& e) { return e.empty() ? "" : e[0].code; }

} // namespace

TEST_CASE ("recipe 1.1: verdicts, canonical texts and hashes equal the Python reference; the 1.0 reader refuses every valid one", "[editor][recipe][v11]")
{
    const auto data = readJson (dataDir() / "recipe_v11.json");
    int valid = 0, invalid = 0;
    for (const auto& c : data["cases"].items())
    {
        INFO (c["name"].asString() << ": " << c["reason"].asString());
        const auto r = parse (c["text"].asString());
        CHECK (r.ok() == c["valid"].asBool());
        const auto old = sv::recipe10::parse (c["text"].asString());
        if (! c["valid"].asBool()) { ++invalid; continue; }
        ++valid;
        REQUIRE (r.ok());
        CHECK_FALSE (old.ok());
        CHECK_FALSE (c["valid10"].asBool());
        const auto text = canonicalJson (*r.recipe);
        CHECK (text == c["canonical"].asString());
        CHECK (recipeHash (*r.recipe) == c["sha256"].asString());
        const auto again = parse (text);
        REQUIRE (again.ok());
        CHECK (*again.recipe == *r.recipe);
        CHECK (usesSchema11 (*r.recipe));
    }
    CHECK (valid == 11);
    CHECK (invalid == 39);
}

TEST_CASE ("recipe 1.0 is untouched: every example and stored recipe has the same verdict, text and hash as with the 1.0 code", "[editor][recipe][v11][compat11]")
{
    std::vector<std::pair<std::string, std::string>> texts;
    for (const auto* dir : { "examples", "examples/invalid" })
        for (const auto& e : fs::directory_iterator (svtest::sourceDir() / "schema" / dir))
            if (e.path().extension() == ".json") texts.emplace_back (e.path().string(), readText (e.path()));
    CHECK (texts.size() == 16);
    const auto corpus = readJson (dataDir() / "recipe_corpus.json"), canonical = readJson (dataDir() / "recipe_canonical.json");
    for (const auto& c : corpus["cases"].items()) texts.emplace_back (c["name"].asString(), c["text"].asString());
    for (const auto& c : canonical["examples"].items())
        if (! (c["valid"].isBool() && ! c["valid"].asBool())) texts.emplace_back ("canonical " + c["file"].asString(), c["canonical"].asString());
    int same = 0, accepted = 0;
    for (const auto& [name, text] : texts)
    {
        INFO (name);
        const auto now = parse (text);
        const auto then = sv::recipe10::parse (text);
        REQUIRE (now.ok() == then.ok());
        CHECK (now.warnings.size() == then.warnings.size());
        ++same;
        if (! now.ok()) continue;
        ++accepted;
        CHECK_FALSE (usesSchema11 (*now.recipe));
        CHECK (now.recipe->schemaVersion == then.recipe->schemaVersion);
        CHECK (canonicalJson (*now.recipe) == sv::recipe10::canonicalJson (*then.recipe));
        CHECK (recipeHash (*now.recipe) == sv::recipe10::recipeHash (*then.recipe));
    }
    // what the app makes itself
    const auto made = canonicalJson (neutral());
    CHECK (made == sv::recipe10::canonicalJson (sv::recipe10::makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", "xxh3-128:5f2c9a1e0b7d4c3a9e8f1d2b3c4a5e6f", 44100, 2, 88200 })));
    CHECK (made.find ("\"schema_version\":\"1.0.0\"") != std::string::npos);
    std::printf ("recipe 1.0: %d texts, %d accepted; same verdict, text and hash as the 1.0 code\n", same, accepted);
    CHECK (accepted > 70);
}

TEST_CASE ("recipe 1.1 is used exactly when slices are, and everything that shapes the sound is in the hash", "[editor][recipe][v11]")
{
    const auto before = neutral();
    auto r = sliced();
    CHECK (validate (r).empty());
    CHECK (r.schemaVersion == "1.1.0");
    std::set<std::string> hashes { recipeHash (before), recipeHash (r) };
    auto other = [&] (auto change) { auto x = sliced(); change (x); INFO (canonicalJson (x)); CHECK (validate (x).empty()); CHECK (hashes.insert (recipeHash (x)).second); };
    other ([] (Recipe& x) { x.time.tail = SliceTail::repeat; });
    other ([] (Recipe& x) { (*x.time.slicePoints)[1] = 11026; });
    other ([] (Recipe& x) { x.time.slicePoints->pop_back(); });
    other ([] (Recipe& x) { x.time.targetBpm = 170.01; });
    other ([] (Recipe& x) { x.time.sourceBpm = 136.01; });
    other ([] (Recipe& x) { x.source.sampleRate = 48000; });
    other ([] (Recipe& x) { x.region.endFrame = 88199; });
    other ([] (Recipe& x) { x.time.mode = TimeMode::ratio; x.time.ratio = 0.8; x.time.sourceBpm.reset(); x.time.targetBpm.reset(); });
    // the algorithm's version is in it, and no other one is accepted
    CHECK (canonicalJson (r).find ("\"stretcher\":\"tg.slicefit/1\"") != std::string::npos);
    r.engine.algorithms.stretcher = "tg.slicefit/3";
    CHECK_FALSE (validate (r).empty());
    r.engine.algorithms.stretcher = "tg.slicefit/2";                       // Review 11: known since then, with the tail gap only
    CHECK (validate (r).empty());
    CHECK (hashes.insert (recipeHash (r)).second);
    r.time.tail = SliceTail::repeat;
    CHECK_FALSE (validate (r).empty());
    // taken off again: the bytes of before
    r = sliced();
    clearSlices (r);
    CHECK (canonicalJson (r) == canonicalJson (before));
    // markers to points
    CHECK (slicePointsOf ({ 100, 200, false, false }, { 50, 100, 101, 150, 199, 200, 300 }) == std::vector<std::int64_t> { 100, 101, 150, 199 });
    CHECK (slicePointsOf ({ 100, 200, false, false }, {}) == std::vector<std::int64_t> { 100 });
}

TEST_CASE ("recipe 1.1 cannot be written by the app: the switch is off, and the store refuses and leaves the library as it was", "[editor][recipe][v11][switch]")
{
    STATIC_REQUIRE_FALSE (writeSchema11);
    svtest::TempDir tmp;
    auto db = sv::db::openLibraryDatabase (tmp.path / "library.sqlite");
    db->exec ("INSERT INTO volumes (id, name) VALUES (1, 'SSD');"
              "INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'L', 'Lib', 1, '', 'now');"
              "INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0);"
              "INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
              "  VALUES (7, '4bf21da7-2d14-5401-b704-60a0eaa88772', 1, 1, 'a.wav', 'a.wav', 'wav', 10, 1, 'now', 'now');");
    auto rows = [&] { return db->scalarInt ("SELECT (SELECT count(*) FROM recipes) * 10000 + (SELECT count(*) FROM virtual_samples) * 100 + (SELECT count(*) FROM virtual_recipe_history)"); };
    sv::editor::RecipeStore app (*db);                      // as the app makes it
    const auto plain = app.create (7, "Plain", neutral());
    REQUIRE (plain.ok());
    const auto had = rows();
    for (const auto& r : { app.put (sliced()).ok() ? std::string() : app.put (sliced()).error().code,
                           app.create (7, "Sliced", sliced()).ok() ? std::string() : app.create (7, "Sliced", sliced()).error().code,
                           app.save (plain->id, sliced()).ok() ? std::string() : app.save (plain->id, sliced()).error().code })
        CHECK (r == "recipe_version_off");
    CHECK (rows() == had);
    CHECK (app.virtualSample (plain->id)->recipeId == plain->recipeId);
    CHECK_FALSE (db->inTransaction());

    // a library of a test's own: stored as 1.1, with the length it has at the new tempo; and read by the app's store
    sv::editor::RecipeStore test (*db, true);
    const auto v = test.create (7, "Sliced", sliced());
    REQUIRE (v.ok());
    CHECK (db->scalarInt ("SELECT schema_version = '1.1.0' FROM recipes WHERE id = " + std::to_string (v->recipeId)) == 1);
    CHECK (db->scalarInt ("SELECT out_duration_ms FROM virtual_samples WHERE id = " + std::to_string (v->id)) == 1600);
    REQUIRE (app.recipe (v->recipeId).ok());
    CHECK (*app.recipe (v->recipeId) == sliced());
}

TEST_CASE ("slice stage: the renderer still refuses every slice recipe; the stage renders it alone", "[editor][render][v11]")
{
    using namespace sv::render;
    const std::int64_t frames = 30000;
    SourcePcm pcm { 44100, { {}, {} } };
    const auto s = integerSignal ("lcg", frames, 2, 9);
    for (std::size_t i = 0; i < s.size(); ++i) pcm.channels[i % 2].push_back ((float) (s[i] / 32768.0));
    auto r = makeNeutral ({ "4bf21da7-2d14-5401-b704-60a0eaa88772", pcmHash (pcm), 44100, 2, frames });
    r.region.startFrame = 1000;                             // a crop, with points of its own coordinates
    r.region.endFrame = 29000;
    setSlices (r, slicePointsOf (r.region, { 500, 9000, 17001, 29000 }), 100, 125, SliceTail::repeat);
    REQUIRE (*r.time.slicePoints == std::vector<std::int64_t> { 1000, 9000, 17001 });

    const auto refused = renderAudio (pcm, r);              // not connected
    REQUIRE_FALSE (refused.ok());
    CHECK (refused.error().code == "unsupported_stage");
    MemoryPcmSource source (pcm);
    CHECK_FALSE (FileRenderer().keyFor (source.info(), r, {}).ok());

    for (const double target : { 125.0, 80.0, 100.0 })
    {
        r.time.targetBpm = target;
        REQUIRE (checkSliceStage (r).empty());
        std::vector<std::vector<double>> region;
        for (const auto& c : pcm.channels) region.emplace_back (c.begin() + 1000, c.begin() + 29000);
        auto out = region;
        std::vector<std::string> methods;
        REQUIRE (applySliceStage (r, out, methods).ok());
        CHECK ((std::int64_t) out[0].size() == *sliceStageFrames (r));
        CHECK ((std::int64_t) out[0].size() == (std::int64_t) std::nearbyint (28000 * (100 / target)));
        CHECK (methods == (target == 100 ? std::vector<std::string> {} : std::vector<std::string> { "tg.slicefit/1" }));
        // the mapping: each point to its frame, where its own sound is
        std::int64_t before = -1;
        for (std::int64_t p = 1000; p <= 29000; p += 97)
        {
            const auto o = sliceStageOutputOf (r, p);
            REQUIRE (o.has_value());
            CHECK (*o >= before);
            before = *o;
        }
        for (const auto p : *r.time.slicePoints)
        {
            const auto o = *sliceStageOutputOf (r, p);
            CHECK (sliceStageSourceOf (r, o) == p);
            CHECK (out[1][(std::size_t) o + 40] == (double) pcm.channels[1][(std::size_t) p + 40]);
        }
        CHECK (sliceStageOutputOf (r, 29000) == (std::int64_t) out[0].size());
        CHECK (sliceStageSourceOf (r, (std::int64_t) out[0].size()) == 29000);
        CHECK_FALSE (sliceStageOutputOf (r, 999).has_value());
        CHECK_FALSE (sliceStageSourceOf (r, (std::int64_t) out[0].size() + 1).has_value());
    }

    // refused: combinations whose mapping is not verified, old points after a crop, and what the method refuses
    auto code = [&] (auto change)
    {
        auto x = r; x.time.targetBpm = 125; change (x);
        std::vector<std::vector<double>> audio (2, std::vector<double> ((std::size_t) (x.region.endFrame - x.region.startFrame), 0.25));
        const auto had = audio;
        std::vector<std::string> methods;
        const auto why = checkSliceStage (x);
        const auto done = applySliceStage (x, audio, methods);
        CHECK (done.ok() == why.empty());
        CHECK (audio == had);
        CHECK (methods.empty());
        CHECK_FALSE (sliceStageFrames (x).has_value());
        return firstCode (why);
    };
    CHECK (code ([] (Recipe& x) { x.region.reverse = true; }) == "slices_combination");
    CHECK (code ([] (Recipe& x) { x.pitch.transposeSemitones = 2; }) == "slices_combination");
    CHECK (code ([] (Recipe& x) { x.pitch.fineCents = -5; }) == "slices_combination");
    CHECK (code ([] (Recipe& x) { x.loop = { true, 2000, 9000, {}, {}, {} }; }) == "slices_combination");
    CHECK (code ([] (Recipe& x) { x.region.startFrame = 1001; }) == "invalid_recipe");
    CHECK (code ([] (Recipe& x) { x.region.endFrame = 17001; }) == "invalid_recipe");
    CHECK (code ([] (Recipe& x) { x.time.targetBpm = 201; }) == "slices_ratio");
    CHECK (code ([] (Recipe& x) { x.time.slicePoints = std::vector<std::int64_t> { 1000, 9000, 9001 }; }) == "slices_too_close");
    CHECK (code ([] (Recipe& x) { x = neutral(); }) == "unsupported_stage");
    // a source of another rate is not the recipe's source: the points are never read at another rate
    auto info = source.info();
    info.sampleRate = 48000;
    CHECK_FALSE (checkSource (info, r).ok());
}
