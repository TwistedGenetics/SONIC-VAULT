// The editor inside the app (E-6), headless: a sample of a real library database opened in the editor
// (EditorDocument), saved as a virtual sample and as new versions (RecipeStore: recipes,
// virtual_samples, virtual_recipe_history), reopened exactly, a saved version opened again, saved as a
// new variation; the source file never written; audition clips made on a worker and played on the
// real-time engine without real-time violations (rule 3).
#include "EditorTestSupport.h"
#include "sv/core/Realtime.h"
#include "sv/db/Database.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/RecipeIO.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

using namespace sv::editor;
namespace rc = sv::recipe;
namespace rd = sv::render;

namespace {

struct Library
{
    svtest::TempDir tmp;
    std::filesystem::path wav;
    std::unique_ptr<sv::db::Database> db;
    Library()
    {
        std::filesystem::create_directories (tmp.path / "lib");
        wav = tmp.path / "lib" / "Amen_170.wav";
        svtest::editor::writeWav16 (wav, svtest::editor::integerSignal ("lcg", 44100, 2, 17), 44100, 2);
        db = sv::db::openLibraryDatabase (tmp.path / "library.sqlite");
        db->exec ("INSERT INTO volumes (id, name) VALUES (1, 'SSD');"
                  "INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'L', 'Lib', 1, '', 'now');"
                  "INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0);"
                  "INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns, first_seen_at, last_seen_at)"
                  "  VALUES (7, '9d4b1e2c-0f6a-5b7d-8c9e-1a2b3c4d5e6f', 1, 1, 'Amen_170.wav', 'Amen_170.wav', 'wav', 10, 1, 'now', 'now');");
    }
};

Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {})
{
    Command c;
    c.name = std::move (name);
    c.a = a;
    c.b = b;
    c.text = std::move (text);
    return c;
}

} // namespace

TEST_CASE ("editor document: open an original, save a virtual sample and versions, reopen it exactly", "[editor][document]")
{
    Library lib;
    const auto before = svtest::editor::fileSha256 (lib.wav);
    auto info = EditorDocument::sourceInfo (*lib.db, 7, lib.wav);
    REQUIRE (info);
    CHECK (info->sampleUuid == "9d4b1e2c-0f6a-5b7d-8c9e-1a2b3c4d5e6f");
    CHECK (info->fileName == "Amen_170.wav");
    auto pcm = EditorDocument::decode (*info);
    REQUIRE (pcm);
    CHECK (pcm->pcm->frames() == 44100);
    auto doc = EditorDocument::open (*lib.db, *info, *pcm);
    REQUIRE (doc);
    auto& d = **doc;
    CHECK (d.name() == "Amen_170");
    CHECK (d.titleDetail() == "(new virtual sample, not saved)");
    CHECK (d.versions().empty());
    CHECK (d.controller().view().history[0].first == "New virtual sample");
    CHECK (d.controller().recipe().source.sampleUuid == info->sampleUuid);
    CHECK (d.controller().view().refusals.empty());

    REQUIRE (d.controller().apply (cmd ("region", 2000, 40000)).kind == Applied::Kind::recipe);
    CHECK (d.modified());
    auto v1 = d.save();
    REQUIRE (v1);
    CHECK (v1->seq == 1);
    CHECK_FALSE (d.modified());
    REQUIRE (d.virtualSample());
    CHECK (d.virtualSample()->name == "Amen_170");
    CHECK (d.titleDetail() == "(virtual sample, version 1)");
    const auto hash1 = d.controller().session().recipeHash();
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM recipes") == 1);
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM virtual_samples WHERE source_sample_id = 7") == 1);
    CHECK (lib.db->scalarInt ("SELECT out_channels FROM virtual_samples") == 2);
    CHECK (lib.db->scalarText ("SELECT json FROM recipes") == rc::canonicalJson (d.controller().recipe()));

    REQUIRE (d.controller().apply (cmd ("pitch", 3, 0, "0")).kind == Applied::Kind::recipe);
    auto v2 = d.save ("pitched");
    REQUIRE (v2);
    CHECK (v2->seq == 2);
    const auto hash2 = d.controller().session().recipeHash();
    REQUIRE (d.versions().size() == 2);
    CHECK (d.versions()[0].seq == 2);
    CHECK (d.versions()[0].note == "pitched");
    // each version carries its recipe's hash, so the window marks the open one without reading or
    // hashing the stored recipes (review 03, stream A finding 3)
    CHECK (d.versions()[0].recipeHash == hash2);
    CHECK (d.versions()[1].recipeHash == hash1);
    CHECK (v2->recipeHash == hash2);
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM recipes") == 2);
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM virtual_recipe_history") == 2);
    // saving the same recipe again writes nothing
    auto again = d.save();
    REQUIRE (again);
    CHECK (again->seq == 2);
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM virtual_recipe_history") == 2);

    // a saved version opened again is one undo step in the session
    REQUIRE (d.openVersion (1));   // versions() is newest first: index 1 is seq 1
    CHECK (d.controller().session().recipeHash() == hash1);
    CHECK (d.controller().view().history.back().first == "Open version 1");
    CHECK (d.modified());
    REQUIRE (d.controller().apply (cmd ("undo")).kind == Applied::Kind::recipe);
    CHECK (d.controller().session().recipeHash() == hash2);
    CHECK_FALSE (d.openVersion (5));

    // the original opens as a new edit (SV-ENG-007, the owner's choice of 23 December 2026, D-61); the saved virtual sample, by its id, exactly
    // as saved. Until then the original opened its newest virtual sample; the assertions about that one are unchanged.
    auto original = EditorDocument::open (*lib.db, *info, *pcm);
    REQUIRE (original);
    CHECK_FALSE ((*original)->virtualSample().has_value());
    CHECK ((*original)->titleDetail() == "(new virtual sample, not saved)");
    auto reopened = EditorDocument::open (*lib.db, *info, *pcm, d.virtualSample()->id);
    REQUIRE (reopened);
    CHECK ((*reopened)->controller().session().recipeHash() == hash2);
    CHECK ((*reopened)->titleDetail() == "(virtual sample, version 2)");
    CHECK ((*reopened)->controller().view().history[0].first == "Opened version 2");
    CHECK_FALSE ((*reopened)->modified());

    // save as new variation: a new virtual sample made from this one
    const auto firstId = d.virtualSample()->id;
    auto var = d.saveAsVariation ("Amen_170_Alt");
    REQUIRE (var);
    CHECK (var->variationOf == firstId);
    CHECK (d.virtualSample()->name == "Amen_170_Alt");
    CHECK (d.versions().size() == 1);
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM virtual_samples") == 2);
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM recipes") == 2);   // same recipe: no new row
    CHECK_FALSE (d.saveAsVariation (""));

    // a specific virtual sample opens by id
    auto byId = EditorDocument::open (*lib.db, *info, *pcm, firstId);
    REQUIRE (byId);
    CHECK ((*byId)->virtualSample()->id == firstId);
    CHECK (lib.db->checkIntegrity (false).ok);
    CHECK (svtest::editor::fileSha256 (lib.wav) == before);   // the source was only read (rule 1)
}

TEST_CASE ("editor document: the decode worker makes the PCM hash and the waveform levels; opening makes neither", "[editor][document]")
{
    // review 03, stream A finding 1: opening hashed the whole source twice on the message thread
    Library lib;
    auto info = EditorDocument::sourceInfo (*lib.db, 7, lib.wav);
    REQUIRE (info);
    auto src = EditorDocument::decode (*info);
    REQUIRE (src);
    REQUIRE (src->pcm);
    CHECK (src->pcmHash == rd::pcmHash (*src->pcm));
    REQUIRE (src->levels);
    CHECK (src->levels->frames == src->pcm->frames());
    CHECK (src->levels->channels == 2);
    // the levels hold the source's envelope: every sample inside its column, within one quantisation step
    std::vector<sv::waveform::Levels::Column> cols;
    src->levels->envelope (0, src->pcm->frames(), 64, 0, cols);
    const float step = src->levels->fullScale / 32767.0f;
    bool inside = true;
    for (int c = 0; c < 64; ++c)
    {
        const auto a = src->pcm->frames() * c / 64, b = src->pcm->frames() * (c + 1) / 64;
        float lo = 1e9f, hi = -1e9f;
        for (auto i = a; i < b; ++i) { lo = std::min (lo, src->pcm->channels[0][(std::size_t) i]); hi = std::max (hi, src->pcm->channels[0][(std::size_t) i]); }
        inside = inside && ! cols[(std::size_t) c].empty && cols[(std::size_t) c].min <= lo && cols[(std::size_t) c].max >= hi
                 && lo - cols[(std::size_t) c].min <= step && cols[(std::size_t) c].max - hi <= step;
    }
    CHECK (inside);

    // open() takes the hash it is given and computes none: given a marker, the new recipe's source and
    // the controller's C4 info carry the marker (a pass over the audio would have given the real hash)
    auto marked = *src;
    marked.pcmHash = "xxh3-128:0123456789abcdef0123456789abcdef";
    auto doc = EditorDocument::open (*lib.db, *info, marked);
    REQUIRE (doc);
    CHECK ((*doc)->controller().recipe().source.audioHash == "xxh3-128:0123456789abcdef0123456789abcdef");
    CHECK ((*doc)->controller().pcmInfo().pcmHash == "xxh3-128:0123456789abcdef0123456789abcdef");
    CHECK ((*doc)->controller().view().refusals.empty());
    CHECK ((*doc)->levels() == src->levels);
    // a decoded source without its hash is refused rather than hashed here
    auto bare = *src;
    bare.pcmHash.clear();
    CHECK (EditorDocument::open (*lib.db, *info, bare).error().code == "invalid_argument");
}

TEST_CASE ("editor document: a changed source is refused; the store refuses invalid recipes and keeps recipes immutable", "[editor][document]")
{
    Library lib;
    auto info = EditorDocument::sourceInfo (*lib.db, 7, lib.wav);
    REQUIRE (info);
    auto pcm = EditorDocument::decode (*info);
    REQUIRE (pcm);
    auto doc = EditorDocument::open (*lib.db, *info, *pcm);
    REQUIRE (doc);
    REQUIRE ((*doc)->save());
    // the file is now shorter than the audio the virtual sample was made from
    auto shorter = std::make_shared<rd::SourcePcm> (*pcm->pcm);
    for (auto& c : shorter->channels) c.resize (30000);
    auto refused = EditorDocument::open (*lib.db, *info, EditorDocument::prepare (shorter), (*doc)->virtualSample()->id);   // by its id: the original opens as a new edit (D-61)
    REQUIRE_FALSE (refused);
    CHECK (refused.error().code == "source_changed");
    CHECK (EditorDocument::sourceInfo (*lib.db, 99, lib.wav).error().code == "not_found");

    RecipeStore store (*lib.db);
    rc::Recipe r = (*doc)->controller().recipe();
    auto a = store.put (r);
    auto b = store.put (r);
    REQUIRE (a);
    REQUIRE (b);
    CHECK (*a == *b);   // content-addressed: the same recipe is one row
    rc::Recipe bad = r;
    bad.region.endFrame = 999999;
    CHECK (store.put (bad).error().code == "invalid_recipe");
    CHECK_THROWS (lib.db->exec ("UPDATE recipes SET json = json"));   // the schema's immutability trigger
    auto stored = store.recipe (*a);
    REQUIRE (stored);
    CHECK (rc::recipeHash (*stored) == rc::recipeHash (r));
}

TEST_CASE ("editor document: audition clips are made on a worker and played without real-time violations", "[editor][document][audition]")
{
    Library lib;
    auto info = EditorDocument::sourceInfo (*lib.db, 7, lib.wav);
    REQUIRE (info);
    auto pcm = EditorDocument::decode (*info);
    REQUIRE (pcm);
    auto doc = EditorDocument::open (*lib.db, *info, *pcm);
    REQUIRE (doc);
    REQUIRE ((*doc)->controller().apply (cmd ("region", 1000, 21000)).kind == Applied::Kind::recipe);
    REQUIRE ((*doc)->controller().apply (cmd ("stage", 1, 0, "4")).kind == Applied::Kind::recipe);   // reverse
    // the worker gets copies: the shared, immutable PCM and the recipe by value
    sv::Result<sv::engine::ClipPtr> clip = sv::Error { "pending", "" };
    sv::engine::ClipPtr original;
    std::thread worker ([&, p = (*doc)->pcm(), r = (*doc)->controller().recipe()]
    {
        clip = EditorDocument::processedClip (p, r, 48000, -7);
        original = EditorDocument::originalClip (*p, 48000, -8);
    });
    worker.join();
    REQUIRE (clip);
    CHECK (std::abs ((double) (*clip)->frames() - 20000.0 * 48000 / 44100) <= 2);
    CHECK (std::abs ((double) original->frames() - 44100.0 * 48000 / 44100) <= 2);
    // as in the app: the audio thread runs the engine block after block while the message thread (here,
    // this thread) hands it the clips; the audio thread only reads them (rule 3), and ThreadSanitizer runs
    // this test in the tsan configuration
    sv::engine::AuditionEngine engine;
    engine.prepare (48000, 512);
    std::atomic<bool> stopAudio { false };
    std::atomic<int> blocks { 0 };
    std::atomic<std::int64_t> allocations { 0 }, frees { 0 }, locks { 0 }, io { 0 };
    std::thread audio ([&]
    {
        std::vector<float> l (512), rr (512);
        float* out[] = { l.data(), rr.data() };
        sv::rt::resetViolations();
        while (! stopAudio.load())
        {
            {
                sv::rt::RealtimeScope scope;
                engine.process (out, 2, 512);
            }
            blocks.fetch_add (1);
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
        allocations = sv::rt::violations().allocations;
        frees = sv::rt::violations().frees;
        locks = sv::rt::violations().locks;
        io = sv::rt::violations().io;
    });
    auto waitBlocks = [&] (int n)
    {
        const int until = blocks.load() + n;
        for (int i = 0; i < 20000 && blocks.load() < until; ++i) std::this_thread::sleep_for (std::chrono::milliseconds (1));
    };
    waitBlocks (5);
    engine.play (*clip, true);
    waitBlocks (60);
    CHECK (engine.isPlaying());
    engine.play (original, false);   // switching to B · Original cross-fades on the audio thread
    waitBlocks (20);
    stopAudio = true;
    audio.join();
    CHECK (allocations.load() == 0);
    CHECK (frees.load() == 0);
    if (sv::rt::blockingInstrumented()) { CHECK (locks.load() == 0); CHECK (io.load() == 0); }
    engine.stop();
    engine.collectGarbage();
}

TEST_CASE ("editor document: an editor left open refuses to save once its sample is gone and another file has its id (SV-ENG-005)", "[editor][document][removed]")
{
    Library lib;
    auto info = EditorDocument::sourceInfo (*lib.db, 7, lib.wav);
    REQUIRE (info);
    auto pcm = EditorDocument::decode (*info);
    REQUIRE (pcm);
    auto doc = EditorDocument::open (*lib.db, *info, *pcm);
    REQUIRE (doc);
    lib.db->exec ("UPDATE sample_files SET uuid = '00000000-0000-4000-8000-000000000001' WHERE id = 7");
    const auto saved = (*doc)->save ("first");
    REQUIRE_FALSE (saved);
    CHECK (saved.error().message.find ("no longer in the library") != std::string::npos);
    CHECK_FALSE ((*doc)->saveAs ("Another"));
    CHECK (lib.db->scalarInt ("SELECT count(*) FROM virtual_samples") == 0);
}

TEST_CASE ("editor document: the source is called unchanged only where it was compared (D-62)", "[editor][document][d62]")
{
    using Check = EditorDocument::SourceCheck;
    Library lib;
    auto open = [&] (std::optional<std::int64_t> id = std::nullopt)
    {
        auto info = EditorDocument::sourceInfo (*lib.db, 7, lib.wav);
        REQUIRE (info);
        auto pcm = EditorDocument::decode (*info);
        REQUIRE (pcm);
        auto doc = EditorDocument::open (*lib.db, *info, *pcm, id);
        REQUIRE (doc);
        return std::move (*doc);
    };
    auto first = open();
    CHECK (first->sourceCheck() == Check::notKnown);            // the library has not measured it: nothing to compare with
    CHECK (first->controller().view().stagesBefore[0].value == "read-only");
    const auto hash = first->controller().recipe().source.audioHash;
    REQUIRE (hash.size() == 9 + 32);
    lib.db->exec ("UPDATE sample_files SET audio_hash = x'" + hash.substr (9) + "' WHERE id = 7");
    CHECK (open()->sourceCheck() == Check::same);
    CHECK (open()->controller().view().stagesBefore[0].value == "verified, unchanged");
    REQUIRE (first->controller().apply (cmd ("region", 2000, 40000)).kind == Applied::Kind::recipe);
    REQUIRE (first->save());
    const auto edit = first->virtualSample()->id;
    CHECK (open (edit)->sourceCheck() == Check::same);
    // other audio of the same length in the file: neither a new edit nor the saved one calls it unchanged
    svtest::editor::writeWav16 (lib.wav, svtest::editor::integerSignal ("lcg", 44100, 2, 18), 44100, 2);
    CHECK (open()->sourceCheck() == Check::differs);
    CHECK (open()->controller().view().stagesBefore[0].value == "changed since it was measured");
    CHECK (open (edit)->controller().view().stagesBefore[0].value == "changed: not the recipe's audio");
    CHECK (open (edit)->sourceCheck() == Check::differs);
    // the library measures it again: the file is as it knows it, and still not what the edit was made from
    const auto now = open()->controller().recipe().source.audioHash;
    lib.db->exec ("UPDATE sample_files SET audio_hash = x'" + now.substr (9) + "' WHERE id = 7");
    CHECK (open()->sourceCheck() == Check::same);
    CHECK (open (edit)->sourceCheck() == Check::differs);
}
