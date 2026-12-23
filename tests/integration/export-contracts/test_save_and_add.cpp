// Save & Add (D-59; owner's instructions of 23 December 2026, section 5; GROUPS-SAVE-ADD-CONTRACT.md section 4), below the window: on a
// real library (files written, scanned by Phase 1), with the real Organiser, RecipeStore, EditorDocument, renderer and ExportService.
// "Restart" means that every object is destroyed and the database is opened again from its file. The library's files are hashed before and
// after every case (IntegrationLibrary, rule 1). Exported audio is read and measured here by code of this file, which shares nothing
// with the renderer, its resampler or its WAV writer.
#include "IntegrationLibrary.h"
#include "RunProgram.h"
#include "ExportTestSupport.h"
#include "Synthetic.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/SaveAndAdd.h"
#include "sv/export/ExportService.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/render/Renderer.h"
#include "sv/virtual/RecipeStoreAdapters.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <thread>

using namespace svtest;
using namespace svtest::integration;
namespace ed = sv::editor;
namespace ex = sv::exp;
namespace rc = sv::recipe;
namespace vt = sv::virt;

#define OK(...) do { const auto& r_ = (__VA_ARGS__); INFO (#__VA_ARGS__ << ": " << (r_.ok() ? std::string ("ok") : r_.error().code + ": " + r_.error().message)); REQUIRE (r_.ok()); } while (false)

namespace {

constexpr int rate = 44100;
constexpr std::int64_t beat = 15000, bar = 4 * beat;      // 176.4 BPM: whole frames, so every expected length is exact
constexpr double barTone[4] = { 500, 610, 720, 830 };     // each bar sounds its own tone: what was cropped can be heard and measured
constexpr double toneLevel = 0.15;

/** Four bars: a kick on every beat and the bar's tone under it. Stereo: the right side's tone is a fifth higher and its kick quieter. */
std::vector<float> fourBars (int channels)
{
    std::vector<float> v ((std::size_t) (4 * bar * channels));
    for (std::int64_t i = 0; i < 4 * bar; ++i)
    {
        const double t = (double) (i % beat) / rate;
        const double kick = 0.5 * std::sin (2 * pi * 55 * t) * std::exp (-t / 0.05);
        const double hz = barTone[i / bar], at = (double) i / rate;
        v[(std::size_t) (i * channels)] = (float) (kick + toneLevel * std::sin (2 * pi * hz * at));
        if (channels == 2) v[(std::size_t) (i * 2 + 1)] = (float) (0.4 * kick + toneLevel * std::sin (2 * pi * 1.5 * hz * at));
    }
    return v;
}

const char* const breakFile = "Breaks/Four Bar Break.wav";
const char* const hatFile = "Hats/Hat.wav";

std::vector<SourceSpec> sources (int channels)
{
    return { { breakFile, fourBars (channels), rate, channels, WavOptions {} }, { hatFile, noise (0.3, 0.1, rate, 5), rate, 1, WavOptions {} } };
}

/** The app below its window: opened, closed and opened again on the same files. */
struct Program
{
    IntegrationLibrary lib;
    std::unique_ptr<vt::Organiser> org;
    vt::RecipeStoreCopier copier;
    std::unique_ptr<ex::ExportService> service;
    fs::path out;

    explicit Program (int channels = 1) : lib (LibraryOrigin::fresh, sources (channels))
    {
        out = lib.tmp.path / "Exports";
        fs::create_directories (out);
        start();
    }
    void start()
    {
        if (! lib.db) lib.db = sv::db::openLibraryDatabase (lib.dbFile);
        org = std::make_unique<vt::Organiser> (*lib.db);
        org->setVirtualSampleCopier (&copier);
        ex::ExportServiceConfig cfg;
        cfg.database = lib.dbFile;
        cfg.cacheRoot = lib.tmp.path / "Caches";
        cfg.keptRoot = lib.tmp.path / "Rendered";
        cfg.indexDir = lib.tmp.path / "AppData";
        cfg.appVersion = "integration-test";
        auto s = ex::ExportService::open (cfg);
        OK (s);
        service = std::move (*s);
    }
    void restart()
    {
        service.reset();
        org.reset();
        lib.db.reset();
        start();
    }
    sv::db::Database& db() { return *lib.db; }
    std::int64_t breakId() { return lib.sampleId (breakFile); }
    std::unique_ptr<ed::EditorDocument> open (std::int64_t sampleId, std::optional<std::int64_t> virtualId = std::nullopt, ed::OpenRule rule = ed::openRuleInForce)
    {
        auto st = db().prepare ("SELECT rel_path FROM sample_files WHERE id = ?1");
        st.bind (1, sampleId);
        REQUIRE (st.step());
        auto info = ed::EditorDocument::sourceInfo (db(), sampleId, lib.root / sv::utf8ToPath (st.text (0)));
        OK (info);
        auto decoded = ed::EditorDocument::decode (*info);
        OK (decoded);
        auto doc = ed::EditorDocument::open (db(), *info, *decoded, virtualId, rule);
        OK (doc);
        return std::move (*doc);
    }
    vt::NodeId make (vt::NodeKind kind, const std::string& name, std::optional<vt::NodeId> parent = std::nullopt)
    {
        vt::NewNode n;
        n.kind = kind;
        n.name = name;
        n.parent = parent;
        auto r = org->create (n);
        OK (r);
        return *r;
    }
    rc::Recipe neutral (std::int64_t sampleId)
    {
        auto st = db().prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1");
        st.bind (1, sampleId);
        REQUIRE (st.step());
        return rc::makeNeutral ({ st.text (0), sv::contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
    }
    std::vector<ed::FolderRow> rows (vt::NodeId node)
    {
        auto r = ed::folderRows (db(), node);
        OK (r);
        return *r;
    }
    std::int64_t count (const char* sql) { return db().scalarInt (sql); }
    /** Every row Save & Add may touch, as text: what must be the same after a refusal. */
    std::string state()
    {
        std::string s;
        for (const char* q : { "SELECT group_concat(id || uuid || name || recipe_id || COALESCE(trashed_at,'-'), ';') FROM virtual_samples",
                               "SELECT group_concat(id, ';') FROM recipes", "SELECT group_concat(virtual_id || ':' || seq, ';') FROM virtual_recipe_history",
                               "SELECT group_concat(id || uuid || name || COALESCE(parent_id,0) || sort_key, ';') FROM collection_nodes",
                               "SELECT group_concat(id || ':' || node_id || sort_key, ';') FROM collection_items",
                               "SELECT group_concat(id || ':' || undone, ';') FROM command_journal" })
            s += db().scalarText (q) + "\n";
        return s;
    }
};

ed::Command cmd (std::string name, std::int64_t a = 0, std::int64_t b = 0, std::string text = {})
{
    ed::Command c;
    c.name = std::move (name);
    c.a = a;
    c.b = b;
    c.text = std::move (text);
    return c;
}

ed::SaveAndAddRequest request (const rc::Recipe& r, std::int64_t source, std::string name, vt::Destination d) { return { r, source, std::move (name), std::move (d) }; }
vt::Destination into (vt::NodeId n) { vt::Destination d; d.node = n; return d; }
vt::Destination intoNew (std::optional<vt::NodeId> parent, std::vector<std::string> names) { vt::Destination d; d.create = vt::NewFolder { parent, std::move (names) }; return d; }

std::string bytesOf (const fs::path& p)
{
    std::ifstream f (p, std::ios::binary);
    return std::string ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char>());
}

// ---- this file's own WAV reader and measurement --------------------------------------------------------------------------
struct Wav { int rate = 0, channels = 0, bits = 0; std::vector<std::vector<double>> x; std::optional<int> unityNote; std::optional<std::pair<std::int64_t, std::int64_t>> loop; };
std::uint32_t le (const std::string& b, std::size_t at, int n) { std::uint32_t v = 0; for (int i = 0; i < n; ++i) v |= (std::uint32_t) (unsigned char) b[at + (std::size_t) i] << (8 * i); return v; }
Wav readWav (const fs::path& p)
{
    const auto b = bytesOf (p);
    REQUIRE (b.size() > 44);
    REQUIRE ((b.substr (0, 4) == "RIFF" && b.substr (8, 4) == "WAVE"));
    Wav w;
    int tag = 0;
    for (std::size_t at = 12; at + 8 <= b.size();)
    {
        const auto id = b.substr (at, 4);
        const std::size_t size = le (b, at + 4, 4), data = at + 8;
        REQUIRE (data + size <= b.size());
        if (id == "fmt ")
        {
            tag = (int) le (b, data, 2);
            w.channels = (int) le (b, data + 2, 2);
            w.rate = (int) le (b, data + 4, 4);
            w.bits = (int) le (b, data + 14, 2);
            if (tag == 0xFFFE) tag = (int) le (b, data + 24, 2);
        }
        if (id == "data")
        {
            REQUIRE (((tag == 1 && (w.bits == 16 || w.bits == 24)) || (tag == 3 && w.bits == 32)));
            const std::size_t step = (std::size_t) w.bits / 8;
            w.x.assign ((std::size_t) w.channels, {});
            for (std::size_t i = 0; (i + 1) * step <= size; ++i)
            {
                double v;
                const auto raw = le (b, data + i * step, (int) step);
                if (tag == 3) { float f; std::memcpy (&f, &raw, 4); v = f; }
                else
                {
                    const std::int64_t full = std::int64_t (1) << w.bits;
                    const auto s = (std::int64_t) raw >= full / 2 ? (std::int64_t) raw - full : (std::int64_t) raw;
                    v = (double) s / (double) (full / 2);
                }
                w.x[i % (std::size_t) w.channels].push_back (v);
            }
        }
        if (id == "smpl" && size >= 36)
        {
            w.unityNote = (int) le (b, data + 12, 4);
            if (le (b, data + 28, 4) > 0) w.loop = std::pair { (std::int64_t) le (b, data + 36 + 8, 4), (std::int64_t) le (b, data + 36 + 12, 4) };
        }
        at = data + size + (size & 1);
    }
    return w;
}
/** Level of the sine at `hz` in x[from, to), Hann window, direct transform. */
double levelAt (const std::vector<double>& x, std::int64_t from, std::int64_t to, double hz, double fs)
{
    double re = 0, im = 0, sum = 0;
    const double n = (double) (to - from);
    for (std::int64_t i = from; i < to; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2 * pi * (double) (i - from) / n), a = 2 * pi * hz * (double) (i - from) / fs;
        re += w * x[(std::size_t) i] * std::cos (a);
        im += w * x[(std::size_t) i] * std::sin (a);
        sum += w;
    }
    return 2 * std::sqrt (re * re + im * im) / sum;
}
/** The strongest sine between lo and hi: a scan, then a finer one round its peak. */
std::pair<double, double> strongest (const std::vector<double>& x, std::int64_t from, std::int64_t to, double lo, double hi, double fs)
{
    double best = lo, level = 0;
    for (double step : { 1.0, 0.02 })
    {
        const double a = step == 1.0 ? lo : best - 1.0, b = step == 1.0 ? hi : best + 1.0;
        level = 0;
        for (double f = a; f <= b; f += step) if (const double l = levelAt (x, from, to, f, fs); l > level) { level = l; best = f; }
    }
    return { best, level };
}

int validate (const fs::path& exportPath)
{
    const std::string python = svtest::exp::configuredPython();
    if (python.empty()) return -1;
    return svtest::exp::runProgram ({ python, "-I", sv::pathToUtf8 (sourceDir() / "prototypes" / "export" / "validate_export.py"), sv::pathToUtf8 (exportPath) });
}

} // namespace

TEST_CASE ("Save & Add, the owner's mandatory scenario: a four-bar break repitched, cropped to two bars, named, added to Next Track / Breaks, "
           "heard, the program restarted, reopened, and exported in a pack beside an original", "[integration][save-add][d59]")
{
    const int channels = GENERATE (1, 2);
    INFO (channels << " channel(s)");
    Program app (channels);
    const auto source = app.breakId();
    const auto before = bytesOf (app.lib.root / breakFile);
    const double speed = std::pow (2.0, 3.0 / 12.0);                                     // +3 semitones by speed
    const auto expectedFrames = (std::int64_t) std::llround ((double) (2 * bar) / speed);

    CHECK (app.count ("SELECT count(*) FROM collection_nodes") == 0);                    // the app makes no divider or folder of its own

    std::string recipeHash;
    std::int64_t variation = 0;
    vt::NodeId breaks;
    std::vector<std::vector<float>> heard;
    {
        auto doc = app.open (source);
        CHECK_FALSE (doc->virtualSample().has_value());
        auto& c = doc->controller();
        REQUIRE (c.apply (cmd ("pitch", 3)).kind == ed::Applied::Kind::recipe);          // repitch
        REQUIRE (c.apply (cmd ("region", 2 * bar, 4 * bar)).kind == ed::Applied::Kind::recipe);   // bars 3 and 4
        REQUIRE (c.apply (cmd ("gain", 0, 0, "-3")).kind == ed::Applied::Kind::recipe);
        REQUIRE (c.apply (cmd ("stage", 1, 0, "7")).kind == ed::Applied::Kind::recipe);   // loop the region
        REQUIRE (c.session().setRootNote (48).ok());                                     // the window has no control for it (reported)
        const auto rq = request (c.recipe(), source, "Next Track Break 2 Bars", intoNew (std::nullopt, { "Next Track", "Breaks" }));
        auto plan = ed::planSaveAndAdd (*app.org, rq);
        OK (plan);
        CHECK (plan->destinationText == "Next Track \u203a Breaks");
        CHECK (plan->name == "Next Track Break 2 Bars");
        CHECK_FALSE (plan->addsOriginal);
        auto made = ed::saveAndAdd (*app.org, {}, rq);
        OK (made);
        REQUIRE (made->variation.has_value());
        CHECK (made->createdFolder);
        CHECK_FALSE (made->variation->variationOf.has_value());
        variation = made->variation->id;
        breaks = made->node;
        recipeHash = rc::recipeHash (c.recipe());
        // audition: what the engine is given
        auto clip = ed::EditorDocument::processedClip (doc->pcm(), c.recipe(), rate, 1);
        OK (clip);
        REQUIRE ((*clip)->channels == channels);
        CHECK ((*clip)->frames() == expectedFrames);
        heard.resize ((std::size_t) channels);
        for (std::size_t i = 0; i < (*clip)->samples.size(); ++i) heard[i % (std::size_t) channels].push_back ((*clip)->samples[i]);
    }

    app.restart();

    {
        const auto top = app.org->children (std::nullopt);
        OK (top);
        REQUIRE (top->size() == 1);
        CHECK ((app.org->node (top->front())->kind == vt::NodeKind::group && app.org->node (top->front())->name == "Next Track"));
        const auto kids = app.org->children (top->front());
        OK (kids);
        REQUIRE (kids->size() == 1);
        CHECK (kids->front() == breaks);
        CHECK (app.org->node (breaks)->name == "Breaks");
        const auto rows = app.rows (breaks);
        REQUIRE (rows.size() == 1);
        const auto& r = rows[0];
        CHECK (r.name == "Next Track Break 2 Bars");
        CHECK (r.edited);
        CHECK (r.sourceName == "Four Bar Break.wav");
        CHECK (r.availability == ed::FolderRow::Availability::available);
        CHECK (r.problem.empty());
        CHECK (r.seconds.value_or (0) == Catch::Approx ((double) expectedFrames / rate).margin (0.001));
        CHECK (r.rootMidi == 51);
        CHECK (r.recipeText == "Cropped to 2.72 s of the source, repitched +3 st, loop, gain \u22123.0 dB");
        // reopened from its row: the same recipe
        auto doc = app.open (source, r.ref.id);
        REQUIRE (doc->virtualSample().has_value());
        CHECK (doc->virtualSample()->id == variation);
        CHECK (doc->name() == "Next Track Break 2 Bars");
        CHECK (rc::recipeHash (doc->controller().recipe()) == recipeHash);
        CHECK_FALSE (doc->modified());
    }

    // ---- a pack with the original beside it
    const auto pack = app.make (vt::NodeKind::packProject, "Next Track Pack");
    OK (app.org->addItems (pack, { { vt::ItemRef::Kind::sample, source }, { vt::ItemRef::Kind::virtualSample, variation } }));
    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::node;
    scope.node = pack;
    scope.label = "Next Track Pack";
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    OK (prepared);
    for (const auto& b : prepared->blockers) UNSCOPED_INFO (b);
    REQUIRE (prepared->canExport());
    CHECK (prepared->copies == 1);
    CHECK (prepared->renders == 1);
    sv::contracts::CancelToken cancel;
    ex::ExportProgress progress;
    auto done = app.service->run (*prepared, cancel, progress);
    OK (done);
    REQUIRE (done->report.state == ex::JobState::completed);
    CHECK (done->verify.passed());
    CHECK (bytesOf (done->report.target / "Four Bar Break.wav") == before);              // the original, as it is
    const auto file = done->report.target / "Next Track Break 2 Bars.wav";
    REQUIRE (fs::exists (file));

    // ---- measured here, not by the renderer
    const auto w = readWav (file);
    CHECK (w.rate == rate);
    REQUIRE (w.channels == channels);
    REQUIRE ((std::int64_t) w.x[0].size() == expectedFrames);
    const std::int64_t barOut = expectedFrames / 2, margin = 2000;
    const double gain = std::pow (10.0, -3.0 / 20);
    for (int ch = 0; ch < channels; ++ch)
        for (int half = 0; half < 2; ++half)                                             // bar 3, then bar 4: the crop and its order
        {
            const double old = barTone[2 + half] * (ch == 1 ? 1.5 : 1.0), expected = old * speed;
            const auto from = half * barOut + margin, to = (half + 1) * barOut - margin;
            const auto [hz, level] = strongest (w.x[(std::size_t) ch], from, to, 400, 1800, rate);
            std::printf ("save & add, %d channel(s), channel %d, bar %d: %.2f Hz (expected %.2f), %+.3f dB re the source's tone (expected -3.000)\n", channels, ch + 1, half + 1, hz,
                         expected, 20 * std::log10 (level / toneLevel));
            CHECK (std::abs (hz - expected) <= 0.0005 * expected);                        // under 1 cent
            CHECK (std::abs (20 * std::log10 (level / (toneLevel * gain))) <= 0.1);
            CHECK (levelAt (w.x[(std::size_t) ch], from, to, old, rate) < 0.01);          // not at its old pitch
        }
    REQUIRE (w.unityNote.has_value());
    CHECK (*w.unityNote == 51);                                                          // 48 + 3
    REQUIRE (w.loop.has_value());
    CHECK (*w.loop == std::pair<std::int64_t, std::int64_t> { 0, expectedFrames - 1 });  // first and last frame played
    // what was heard is what was written, within dither and one step of the file's word
    double worst = 0;
    for (int ch = 0; ch < channels; ++ch)
        for (std::size_t i = 0; i < w.x[0].size(); ++i) worst = std::max (worst, std::abs (w.x[(std::size_t) ch][i] - (double) heard[(std::size_t) ch][i]));
    CHECK (worst <= 2.01 / std::pow (2.0, w.bits - 1));

    const int v = validate (done->report.target);
    if (v == -1) WARN ("no Python: the export stream's independent validator did not run");
    else CHECK (v == 0);
    if (const char* dump = std::getenv ("SV_SAVE_ADD_DUMP"))                             // for a measurement outside this program
        fs::copy (done->report.target, fs::path (dump) / ("pack-" + std::to_string (channels) + "ch"), fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    CHECK (bytesOf (app.lib.root / breakFile) == before);
}

TEST_CASE ("Save & Add: one undo step, all or nothing; undo and redo, also after a restart", "[integration][save-add][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto top = app.make (vt::NodeKind::group, "Project");
    auto r = app.neutral (source);
    r.region.endFrame = bar;
    const auto steps = app.org->undoCount();
    auto made = ed::saveAndAdd (*app.org, {}, request (r, source, "One bar", intoNew (top, { "Drums" })));
    OK (made);
    CHECK (app.org->undoCount() == steps + 1);
    CHECK (app.org->undoLabel() == "Save & Add \u201cOne bar\u201d to \u201cProject \u203a Drums\u201d");
    auto inBin = [&] { auto d = vt::recentlyDeletedVirtualSamples (app.db()); OK (d); return d->size(); };
    auto lineage = [&] { return app.db().scalarText ("SELECT group_concat(uuid || ':' || id || ':' || recipe_id) FROM virtual_samples"); };
    const auto identity = lineage();

    for (const bool restarted : { false, true })
    {
        INFO ((restarted ? "after a restart" : "in the same session"));
        if (restarted) app.restart();
        OK (app.org->undo());
        CHECK (app.count ("SELECT count(*) FROM collection_items") == 0);
        CHECK (app.org->children (top)->empty());                                        // the folder it made is gone
        CHECK (inBin() == 1);                                                            // the variation is in Recently deleted, not lost
        CHECK (lineage() == identity);
        if (restarted) app.restart();
        OK (app.org->redo());
        CHECK (inBin() == 0);
        CHECK (lineage() == identity);
        CHECK (app.org->children (top)->size() == 1);
        const auto rows = app.rows (made->node);
        REQUIRE (rows.size() == 1);
        CHECK (rows[0].itemId == made->itemId);
        CHECK (rows[0].ref.id == made->variation->id);
        CHECK (rows[0].name == "One bar");
    }
    // after Undo it can be put back by hand too
    OK (app.org->undo());
    OK (vt::putBackVirtualSamples (*app.org, {}, { made->variation->id }));
    CHECK (inBin() == 0);

    // an error at any point changes nothing: at the last write, then in the middle
    const auto was = app.state();
    for (const char* table : { "collection_items", "virtual_recipe_history" })
    {
        INFO ("the write to " << table << " fails");
        app.db().exec (std::string ("CREATE TEMP TRIGGER fail_write BEFORE INSERT ON ") + table + " BEGIN SELECT RAISE (ABORT, 'injected'); END");
        CHECK_FALSE (ed::saveAndAdd (*app.org, {}, request (r, source, "Again", intoNew (top, { "More" }))).ok());
        CHECK (app.state() == was);
        app.db().exec ("DROP TRIGGER fail_write");
    }
    OK (ed::saveAndAdd (*app.org, {}, request (r, source, "Again", intoNew (top, { "More" }))));
}

TEST_CASE ("Save & Add: undone after the variation was saved again in the editor: the later version is kept", "[integration][save-add][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Breaks");
    auto r = app.neutral (source);
    r.region.endFrame = bar;
    auto made = ed::saveAndAdd (*app.org, {}, request (r, source, "One bar", into (folder)));
    OK (made);
    {
        auto doc = app.open (source, made->variation->id);
        REQUIRE (doc->controller().apply (cmd ("gain", 0, 0, "-6")).kind == ed::Applied::Kind::recipe);
        OK (doc->save());
    }
    const auto now = [&] { return app.db().scalarText ("SELECT v.recipe_id || ':' || (SELECT count(*) FROM virtual_recipe_history) || ':' || v.name FROM virtual_samples v"); };
    const auto later = now();
    // Undo takes back only what the step did (its place in Recently deleted, the reference): the later version is kept.
    OK (app.org->undo());
    CHECK (app.rows (folder).empty());
    CHECK (vt::recentlyDeletedVirtualSamples (app.db())->size() == 1);
    CHECK (now() == later);
    app.restart();
    OK (app.org->redo());
    CHECK (now() == later);
    const auto rows = app.rows (folder);
    REQUIRE (rows.size() == 1);
    CHECK (rows[0].recipeText == "Cropped to 1.36 s of the source, gain \u22126.0 dB");
}

TEST_CASE ("Save & Add: names, destinations and refusals, each with its reason and nothing written", "[integration][save-add][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto divider = app.make (vt::NodeKind::group, "Next Track");
    const auto folder = app.make (vt::NodeKind::folder, "Breaks", divider);
    const auto nested = app.make (vt::NodeKind::folder, "Chopped", folder);
    const auto collection = app.make (vt::NodeKind::collection, "Favourite Breaks");
    const auto pack = app.make (vt::NodeKind::packProject, "Pack");
    auto smart = app.org->createSmartFolder ("Loud", std::nullopt, {});
    OK (smart);
    auto r = app.neutral (source);
    r.level.gainDb = -1;

    // nested folder, collection and pack project
    for (const auto node : { folder, nested, collection, pack })
    {
        OK (ed::saveAndAdd (*app.org, {}, request (r, source, "Quieter", into (node))));
        const auto rows = app.rows (node);
        REQUIRE (rows.size() == 1);
        CHECK (rows[0].places == 1);                                                     // each is a variation of its own
    }
    CHECK (app.count ("SELECT count(*) FROM virtual_samples") == 4);
    CHECK (app.count ("SELECT count(*) FROM recipes") == 1);                             // the same recipe is stored once

    // the same name: a number is proposed, never put on silently; ASCII case and spaces do not make another name
    auto plan = ed::planSaveAndAdd (*app.org, request (r, source, " quieter ", into (folder)));
    OK (plan);
    CHECK (plan->numberAdded);
    CHECK (plan->name == "quieter 2");
    const auto was = app.state();
    auto taken = ed::saveAndAdd (*app.org, {}, request (r, source, " quieter ", into (folder)));
    REQUIRE_FALSE (taken.ok());
    CHECK (taken.error().code == ed::nameTaken);
    CHECK (app.state() == was);
    OK (ed::saveAndAdd (*app.org, {}, request (r, source, plan->name, into (folder))));

    const auto then = app.state();
    auto refused = [&] (const ed::SaveAndAddRequest& rq, const std::string& code, const std::string& says)
    {
        const auto planned = ed::planSaveAndAdd (*app.org, rq);
        const auto done = ed::saveAndAdd (*app.org, {}, rq);
        REQUIRE_FALSE (planned.ok());
        REQUIRE_FALSE (done.ok());
        INFO (done.error().code << ": " << done.error().message);
        CHECK (planned.error().message == done.error().message);
        CHECK (done.error().code == code);
        CHECK (done.error().message.find (says) != std::string::npos);
        CHECK (app.state() == then);
    };
    refused (request (r, source, "X", into (divider)), vt::errc::notAllowed, "holds folders, not samples");
    refused (request (r, source, "X", into (*smart)), vt::errc::notAllowed, "fills itself");
    refused (request (r, source, "X", {}), vt::errc::invalidArgument, "Choose one place");
    { auto both = into (folder); both.create = vt::NewFolder { folder, { "Y" } }; refused (request (r, source, "X", both), vt::errc::invalidArgument, "Choose one place"); }
    refused (request (r, source, "X", intoNew (std::nullopt, { "Only a divider" })), vt::errc::notAllowed, "divider");
    refused (request (r, source, "X", intoNew (collection, { "Y" })), vt::errc::notAllowed, "cannot be made inside");
    refused (request (r, source, "X", into ({ 987654 })), vt::errc::notFound, "");
    refused (request (r, source, "  ", into (folder)), vt::errc::invalidArgument, "");
    refused (request (r, source, std::string (201, 'a'), into (folder)), vt::errc::invalidArgument, "");
    refused (request (r, app.lib.sampleId (hatFile), "X", into (folder)), vt::errc::notFound, "no longer in the library");
    {
        auto stretched = r;                                                              // a stage this renderer does not have
        stretched.time.mode = rc::TimeMode::ratio;
        stretched.time.ratio = 1.1;
        stretched.time.algorithm = rc::TimeAlgorithm::transparent;
        REQUIRE (rc::validate (stretched).empty());
        const auto why = sv::render::checkRenderable (stretched);
        REQUIRE_FALSE (why.empty());
        refused (request (stretched, source, "X", into (folder)), why[0].code, why[0].message);
    }
    {
        const auto e = ed::saveAndAdd (*app.org, [] { return std::optional<std::string> ("A restore is running."); }, request (r, source, "X", into (folder)));
        REQUIRE_FALSE (e.ok());
        CHECK (e.error().message == "A restore is running.");
        CHECK (app.state() == then);
    }
    // a folder of that name is there already: said, not decided
    plan = ed::planSaveAndAdd (*app.org, request (r, source, "X", intoNew (std::nullopt, { "next track", "breaks", "New one" })));
    OK (plan);
    CHECK (plan->existingNames == 2);
    CHECK (plan->existing == folder);
    // the destinations used last are offered first; planning remembers nothing
    const auto recent = vt::recentDestinations (*app.org);
    OK (recent);
    REQUIRE (recent->size() == 4);
    CHECK (recent->front().id == folder);
    CHECK (app.state() == then);
}

TEST_CASE ("Save & Add: an edit that changes nothing adds the original itself, and says so", "[integration][save-add][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Breaks");
    auto doc = app.open (source);
    const auto rq = request (doc->controller().recipe(), source, "Whatever", into (folder));
    auto plan = ed::planSaveAndAdd (*app.org, rq);
    OK (plan);
    CHECK (plan->addsOriginal);
    CHECK (plan->name == "Four Bar Break");
    auto made = ed::saveAndAdd (*app.org, {}, rq);
    OK (made);
    CHECK_FALSE (made->variation.has_value());
    CHECK (app.count ("SELECT count(*) FROM virtual_samples") == 0);
    const auto rows = app.rows (folder);
    REQUIRE (rows.size() == 1);
    CHECK_FALSE (rows[0].edited);
    CHECK (rows[0].recipeText.empty());
    CHECK (rows[0].seconds.value_or (0) == Catch::Approx (4.0 * bar / rate).margin (0.001));
    // a second time: there already, no empty undo step
    const auto steps = app.org->undoCount();
    CHECK (ed::planSaveAndAdd (*app.org, rq)->alreadyThere);
    auto again = ed::saveAndAdd (*app.org, {}, rq);
    OK (again);
    CHECK (again->itemId == 0);
    CHECK (app.org->undoCount() == steps);
}

TEST_CASE ("Save & Add: the original and several independent edits of it in one folder; editing, moving and copying one leaves the others alone", "[integration][save-add][d59]")
{
    Program app (2);
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Breaks"), other = app.make (vt::NodeKind::folder, "Other");
    // established values of the source, as the library holds them: carried through a recipe that changes the speed
    for (const auto& [key, value] : { std::pair { "bpm", 176.4 }, std::pair { "root_note", 60.0 } })
        app.db().prepare ("INSERT OR REPLACE INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, updated_at)"
                          " VALUES (?1, ?2, ?3, 'known', 'user_confirmed', '2026-12-23T00:00:00Z')").bind (1, source).bind (2, key).bind (3, value).exec();
    OK (app.org->addItems (folder, { { vt::ItemRef::Kind::sample, source } }));
    auto up = app.neutral (source), back = app.neutral (source);
    up.pitch.transposeSemitones = 12;
    back.region.reverse = true;
    auto a = ed::saveAndAdd (*app.org, {}, request (up, source, "Octave up", into (folder)));
    auto b = ed::saveAndAdd (*app.org, {}, request (back, source, "Backwards", into (folder)));
    OK (a);
    OK (b);
    auto rows = app.rows (folder);
    REQUIRE (rows.size() == 3);
    CHECK ((! rows[0].edited && rows[0].name == "Four Bar Break" && rows[0].bpm == 176.4 && ! rows[0].bpmDerived && rows[0].rootMidi == 60));
    CHECK ((rows[1].edited && rows[1].name == "Octave up" && rows[1].bpmDerived && rows[1].rootMidi == 72 && rows[1].rootDerived));
    CHECK (rows[1].bpm.value_or (0) == Catch::Approx (352.8).margin (1e-6));
    CHECK (rows[1].seconds.value_or (0) == Catch::Approx (2.0 * bar / rate).margin (0.001));
    CHECK (rows[1].recipeText == "Repitched +12 st");
    CHECK ((rows[2].edited && rows[2].name == "Backwards" && rows[2].bpm == 176.4 && ! rows[2].bpmDerived && rows[2].recipeText == "Reversed"));

    // a new version of one: neither the other, nor the original, nor their recipes change
    const auto recipeOfB = app.count (("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (b->variation->id)).c_str());
    {
        auto doc = app.open (source, a->variation->id);
        REQUIRE (doc->controller().apply (cmd ("gain", 0, 0, "-6")).kind == ed::Applied::Kind::recipe);
        OK (doc->save());
    }
    rows = app.rows (folder);
    CHECK (rows[1].recipeText == "Repitched +12 st, gain \u22126.0 dB");
    CHECK (rows[2].recipeText == "Reversed");
    CHECK (app.count (("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (b->variation->id)).c_str()) == recipeOfB);

    // move: the same variation elsewhere; copy: one of its own; linked reference: said by the number of places
    OK (app.org->moveItems ({ a->itemId }, other, std::nullopt));
    CHECK (app.rows (folder).size() == 2);
    REQUIRE (app.rows (other).size() == 1);
    CHECK (app.rows (other)[0].ref.id == a->variation->id);
    OK (app.org->moveItems ({ app.rows (other)[0].itemId }, folder, std::nullopt, true, vt::VirtualCopy::independent));
    rows = app.rows (folder);
    REQUIRE (rows.size() == 3);
    const auto copied = rows[2];
    CHECK ((copied.ref.id != a->variation->id && copied.places == 1 && copied.recipeText == app.rows (other)[0].recipeText));
    {
        auto doc = app.open (source, copied.ref.id);
        REQUIRE (doc->controller().apply (cmd ("gain", 0, 0, "-9")).kind == ed::Applied::Kind::recipe);
        OK (doc->save());
    }
    CHECK (app.rows (other)[0].recipeText == "Repitched +12 st, gain \u22126.0 dB");
    OK (app.org->moveItems ({ b->itemId }, other, std::nullopt, true, vt::VirtualCopy::linked));
    rows = app.rows (other);
    REQUIRE (rows.size() == 2);
    CHECK (rows[1].places == 2);
    CHECK (rows[1].ref.id == b->variation->id);
}

TEST_CASE ("Save & Add: a missing source is said in the folder and in the check before an export, never passed over", "[integration][save-add][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto pack = app.make (vt::NodeKind::packProject, "Pack");
    auto r = app.neutral (source);
    r.region.endFrame = bar;
    OK (ed::saveAndAdd (*app.org, {}, request (r, source, "One bar", into (pack))));
    OK (app.org->addItems (pack, { { vt::ItemRef::Kind::sample, app.lib.sampleId (hatFile) } }));
    const auto file = app.lib.root / breakFile, aside = app.lib.tmp.path / "aside.wav";
    fs::rename (file, aside);
    app.db().prepare ("UPDATE sample_files SET status = 'missing' WHERE id = ?1").bind (1, source).exec();   // as the next scan records it
    const auto rows = app.rows (pack);
    REQUIRE (rows.size() == 2);
    CHECK (rows[0].availability == ed::FolderRow::Availability::missing);
    CHECK (rows[1].availability == ed::FolderRow::Availability::available);
    ex::ExportScope scope;
    scope.kind = ex::ExportScope::Kind::node;
    scope.node = pack;
    ex::ExportOptions o;
    o.destination = app.out;
    auto prepared = app.service->prepare (scope, o);
    OK (prepared);
    std::string said;
    for (const auto& i : prepared->plan.issues) said += i.code + ": " + i.detail + "\n";
    for (const auto& b : prepared->blockers) said += "blocked: " + b + "\n";
    std::printf ("save & add, the check before an export with a missing source:\n%s", said.c_str());
    CHECK (said.find ("One bar") != std::string::npos);
    if (prepared->canExport())
    {
        sv::contracts::CancelToken cancel;
        ex::ExportProgress progress;
        auto done = app.service->run (*prepared, cancel, progress);
        OK (done);
        CHECK (done->report.state != ex::JobState::completed);                           // never as if all were there
        CHECK_FALSE (fs::exists (done->report.target / "One bar.wav"));
    }
    fs::rename (aside, file);
}

TEST_CASE ("Save & Add: the slice markers go with the new variation, in the same step, without links to other slices", "[integration][save-add][slices][d61]")
{
    Program app;
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Breaks");
    auto r = app.neutral (source);
    r.level.gainDb = -2;
    auto rq = request (r, source, "Sliced", into (folder));
    for (std::int64_t at : { std::int64_t (0), bar, 2 * bar }) { vt::SliceMarker m; m.startFrame = at; m.detector = "user"; m.sliceVirtualId = 999; rq.markers.push_back (m); }
    const auto steps = app.count ("SELECT count(*) FROM command_journal");
    auto made = ed::saveAndAdd (*app.org, {}, rq);
    OK (made);
    CHECK (app.count ("SELECT count(*) FROM command_journal") == steps + 1);
    auto stored = vt::sliceMarkers (app.db(), made->variation->id);
    OK (stored);
    REQUIRE (stored->size() == 3);
    CHECK (((*stored)[1].startFrame == bar && ! (*stored)[1].sliceVirtualId && (*stored)[1].detector == "user"));
    OK (app.org->undo());
    CHECK (app.rows (folder).empty());
    CHECK (app.count ("SELECT count(*) FROM virtual_slices") == 0);
    app.restart();
    OK (app.org->redo());
    CHECK (app.rows (folder).size() == 1);
    CHECK (vt::sliceMarkers (app.db(), made->variation->id)->size() == 3);
}

TEST_CASE ("Opening an original (SV-ENG-007): a new edit, with its variations named (D-61, the owner's choice 4); the rule before opened the newest variation", "[integration][save-add][opening][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Breaks");
    auto r = app.neutral (source);
    r.level.gainDb = -2;
    auto first = ed::saveAndAdd (*app.org, {}, request (r, source, "First", into (folder)));
    r.level.gainDb = -4;
    auto second = ed::saveAndAdd (*app.org, {}, request (r, source, "Second", into (folder)));
    OK (first);
    OK (second);

    CHECK (ed::openRuleInForce == ed::OpenRule::originalIsNew);
    CHECK (app.open (source, std::nullopt, ed::OpenRule::newestVariation)->virtualSample()->id == second->variation->id);   // what the defect was
    {
        auto doc = app.open (source);
        CHECK_FALSE (doc->virtualSample().has_value());
        CHECK (doc->name() == "Four Bar Break");
        CHECK (rc::recipeHash (doc->controller().recipe()) == rc::recipeHash (app.neutral (source)));
        // saving that edit makes a third variation; the two others stay
        REQUIRE (doc->controller().apply (cmd ("gain", 0, 0, "-6")).kind == ed::Applied::Kind::recipe);
        OK (doc->save());
        CHECK (app.count ("SELECT count(*) FROM virtual_samples") == 3);
    }
    auto o = ed::chooseOpening (app.db(), source, std::nullopt);
    OK (o);
    CHECK_FALSE (o->virtualId.has_value());
    REQUIRE (o->variations.size() == 3);
    CHECK ((o->variations[1].name == "Second" && o->variations[2].name == "First"));
    // one asked for by id opens as itself under both rules; one in Recently deleted is not offered
    for (const auto rule : { ed::OpenRule::newestVariation, ed::OpenRule::originalIsNew })
        CHECK (app.open (source, first->variation->id, rule)->virtualSample()->id == first->variation->id);
    OK (vt::moveVirtualSamplesToRecentlyDeleted (*app.org, {}, { second->variation->id }));
    CHECK (ed::chooseOpening (app.db(), source, std::nullopt)->variations.size() == 2);
}

namespace {
/** Puts an automatic root note in the library as its scan would have resolved it. */
void automaticRoot (Program& app, std::int64_t sample, int midi, const char* source)
{
    app.db().prepare ("DELETE FROM sample_attributes WHERE sample_id = ?1 AND attr_key = 'root_note'").bind (1, sample).exec();
    app.db().prepare ("INSERT INTO sample_attributes (sample_id, attr_key, value_num, value_state, source, updated_at) VALUES (?1, 'root_note', ?2, 'known', ?3, '2026-12-23T00:00:00Z')")
        .bind (1, sample).bind (2, midi).bind (3, source).exec();
}
/** Exports one variation as a pack of its own and reads the file back. `targetRate` 0: as rendered. */
struct Exported { Wav wav; std::string bytes; std::string manifest; };
Exported exportOne (Program& app, std::int64_t virtualId, const std::string& name, const std::string& pack, double targetRate = 0)
{
    ex::ExportScope scope;
    scope.items = { { ex::ItemRef::Kind::virtualSample, virtualId } };
    scope.label = pack;
    ex::ExportOptions o;
    o.destination = app.out;
    if (targetRate > 0)
    {
        o.settings.audio.mode = ex::AudioTarget::Mode::convert;
        o.settings.audio.sampleRate = targetRate;
    }
    auto prepared = app.service->prepare (scope, o);
    OK (prepared);
    for (const auto& b : prepared->blockers) UNSCOPED_INFO (b);
    REQUIRE (prepared->canExport());
    sv::contracts::CancelToken cancel;
    ex::ExportProgress progress;
    auto done = app.service->run (*prepared, cancel, progress);
    OK (done);
    REQUIRE (done->report.state == ex::JobState::completed);
    CHECK (done->verify.passed());
    const auto file = done->report.target / sv::utf8ToPath (name + ".wav");
    return { readWav (file), bytesOf (file), {} };
}
} // namespace

TEST_CASE ("The root note of an exported variation (ADR-0037): the library's established one, moved by the repitch, as it is when the file is made; "
           "the audio, the recipe and its hash do not change", "[integration][save-add][root][d59]")
{
    const double targetRate = GENERATE (0.0, 48000.0);                                   // one render; a render and a conversion
    INFO ("target rate " << targetRate);
    Program app;
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Breaks");
    auto r = app.neutral (source);
    r.region.endFrame = bar;
    r.pitch.transposeSemitones = 3;
    auto made = ed::saveAndAdd (*app.org, {}, request (r, source, "Up three", into (folder)));
    OK (made);
    const auto id = made->variation->id;
    const auto recipeBefore = app.db().scalarText ("SELECT group_concat(id || ':' || lower(hex(hash)) || json) FROM recipes");
    int n = 0;
    auto exported = [&] { return exportOne (app, id, "Up three", "Pack " + std::to_string (++n), targetRate); };

    app.db().exec ("DELETE FROM sample_attributes WHERE attr_key IN ('root_note', 'pitch_class')");
    const auto none = exported();
    CHECK_FALSE (none.wav.unityNote.has_value());                                        // no root, no loop: no chunk at all, as before
    CHECK_FALSE (app.rows (folder)[0].rootMidi.has_value());

    for (const char* source_ : { "filename", "embedded" })
    {
        INFO (source_);
        automaticRoot (app, source, 48, source_);
        const auto f = exported();
        CHECK (f.wav.unityNote == 51);
        CHECK (app.rows (folder)[0].rootMidi == 51);
        CHECK (app.rows (folder)[0].rootFrom == (std::string (source_) == "filename" ? "in the name" : "in the file"));
        CHECK (f.wav.x == none.wav.x);                                                   // sample for sample, dither included
        CHECK (f.bytes.compare (8, none.bytes.size() - 8, none.bytes, 8, std::string::npos) == 0);   // only a chunk after the audio (and RIFF's size)
    }
    for (const char* source_ : { "dsp", "folder" })                                      // measured, or a folder's name: not established
    {
        INFO (source_);
        automaticRoot (app, source, 48, source_);
        CHECK (exported().bytes == none.bytes);
        CHECK_FALSE (app.rows (folder)[0].rootMidi.has_value());
    }
    // corrected by the person after the variation was saved: it reaches the next file, and a file cached before is not served for it
    sv::library::setUserAttribute (app.db(), source, "root_note", 50.0, std::nullopt, false);
    app.restart();
    const auto corrected = exported();
    CHECK (corrected.wav.unityNote == 53);
    CHECK (corrected.wav.x == none.wav.x);
    CHECK (app.rows (folder)[0].rootMidi == 53);
    CHECK (app.rows (folder)[0].rootFrom == "set by you");
    CHECK (app.rows (folder)[0].rootDerived);
    // "no root" set by the person
    sv::library::setUserAttribute (app.db(), source, "root_note", std::nullopt, std::nullopt, false);
    CHECK (exported().bytes == none.bytes);
    CHECK (app.db().scalarText ("SELECT group_concat(id || ':' || lower(hex(hash)) || json) FROM recipes") == recipeBefore);

    // the recipe's own root wins, and its metadata_out can forbid any
    sv::library::setUserAttribute (app.db(), source, "root_note", 50.0, std::nullopt, false);
    auto own = r;
    own.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ 60, rc::RootSource::user });
    auto withOwn = ed::saveAndAdd (*app.org, {}, request (own, source, "Own root", into (folder)));
    OK (withOwn);
    CHECK (exportOne (app, withOwn->variation->id, "Own root", "Own", targetRate).wav.unityNote == 63);
    auto silent = r;
    silent.metadataOut = rc::MetadataOut { false, std::nullopt, std::nullopt };
    auto withNone = ed::saveAndAdd (*app.org, {}, request (silent, source, "No root wanted", into (folder)));
    OK (withNone);
    CHECK_FALSE (exportOne (app, withNone->variation->id, "No root wanted", "None", targetRate).wav.unityNote.has_value());
}

namespace {
/** A selection exported with its root in every name and all three program formats; what each of them says. */
struct Stated { std::map<std::string, fs::path> files; std::string sfz, dspreset, xpm; };
Stated exportPrograms (Program& app, const std::vector<ex::ItemRef>& items, const std::string& pack, const std::string& nameTemplate)
{
    ex::ExportScope scope;
    scope.items = items;
    scope.label = pack;
    ex::ExportOptions o;
    o.destination = app.out;
    o.settings.fileTemplate = nameTemplate;
    o.programs = ex::allProgramFormats();
    auto prepared = app.service->prepare (scope, o);
    OK (prepared);
    for (const auto& b : prepared->blockers) UNSCOPED_INFO (b);
    REQUIRE (prepared->canExport());
    sv::contracts::CancelToken cancel;
    ex::ExportProgress progress;
    auto done = app.service->run (*prepared, cancel, progress);
    OK (done);
    REQUIRE (done->report.state == ex::JobState::completed);
    CHECK (done->verify.passed());
    Stated s;
    for (const auto& e : fs::recursive_directory_iterator (done->report.target))
    {
        const auto ext = e.path().extension().string();
        if (ext == ".wav") s.files[sv::pathToUtf8 (e.path().filename())] = e.path();
        if (ext == ".sfz") s.sfz = bytesOf (e.path());
        if (ext == ".dspreset") s.dspreset = bytesOf (e.path());
        if (ext == ".xpm") s.xpm = bytesOf (e.path());
    }
    REQUIRE ((! s.sfz.empty() && ! s.dspreset.empty() && ! s.xpm.empty()));
    return s;
}
/** The number after `key`, at the first place it stands after `file`: on the same line, except in the MPC program (one element to a line). */
std::optional<int> numberAfter (const std::string& text, const std::string& file, const std::string& key, bool sameLine = true)
{
    const auto at = text.find (file);
    if (at == std::string::npos) return std::nullopt;
    const auto k = text.find (key, at);
    if (k == std::string::npos || (sameLine && k > text.find ('\n', at))) return std::nullopt;
    return std::atoi (text.c_str() + k + key.size());
}
/** The keycenter in the SFZ region of `file`: its opcodes stand before the sample's name, which ends the region. */
std::optional<int> sfzKeycenter (const std::string& text, const std::string& file)
{
    const auto at = text.find (file), region = at == std::string::npos ? at : text.rfind ("<region>", at);
    if (region == std::string::npos) return std::nullopt;
    const std::string key = "pitch_keycenter=";
    const auto k = text.find (key, region);
    return k < at ? std::optional<int> (std::atoi (text.c_str() + k + key.size())) : std::nullopt;
}
/** The MPC program lays its samples on pads (a drum program) and not over key ranges (a keygroup program). */
bool isDrumKit (const Stated& s) { return s.xpm.find ("<PadNoteMap>") != std::string::npos; }
} // namespace

TEST_CASE ("The root note of a variation: the file, the SFZ, Decent Sampler and MPC programs and the name state the same one", "[integration][save-add][root][programs][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Breaks");
    sv::library::setUserAttribute (app.db(), source, "root_note", 48.0, std::nullopt, false);
    struct Row { const char* name; int transpose; std::optional<int> own; int expected; const char* note; };
    const std::vector<Row> rows = { { "As it is", 0, {}, 48, "C2" }, { "Up three", 3, {}, 51, "D#2" }, { "Own root", 3, 60, 63, "D#3" }, { "Down five", -5, {}, 43, "G1" } };
    std::vector<ex::ItemRef> items;
    auto add = [&] (const std::string& name, int transpose, std::optional<int> own, bool wanted = true)
    {
        auto r = app.neutral (source);
        r.region.endFrame = bar;
        r.level.gainDb = -1;
        r.pitch.transposeSemitones = transpose;
        if (own) r.pitch.rootNote = rc::Nullable<rc::RootNote>::of ({ *own, rc::RootSource::user });
        if (! wanted) r.metadataOut = rc::MetadataOut { false, std::nullopt, std::nullopt };
        auto made = ed::saveAndAdd (*app.org, {}, request (r, source, name, into (folder)));
        OK (made);
        return ex::ItemRef { ex::ItemRef::Kind::virtualSample, made->variation->id };
    };
    for (const auto& row : rows) items.push_back (add (row.name, row.transpose, row.own));
    const auto s = exportPrograms (app, items, "Agree", "{name} {root}");
    CHECK (s.files.size() == rows.size());
    for (const auto& row : rows)
    {
        const std::string file = std::string (row.name) + " " + row.note + ".wav";       // the name
        INFO (file << "\n" << s.sfz);
        REQUIRE (s.files.count (file) == 1);
        CHECK (readWav (s.files.at (file)).unityNote == row.expected);                     // the file
        CHECK (sfzKeycenter (s.sfz, file) == row.expected);             // the programs
        CHECK (numberAfter (s.dspreset, file, "rootNote=\"") == row.expected);
        CHECK (numberAfter (s.xpm, "<SampleFile>" + file, "<RootNote>", false) == row.expected + 1);   // the format counts from 1 (Programs.cpp; not verified on a device)
    }
    // none anywhere: forbidden by the recipe, or moved past the MIDI range
    const auto forbidden = add ("Forbidden", 3, {}, false), past = add ("Past the range", 12, 120);
    const auto none = exportPrograms (app, { forbidden, past }, "None", "{name}");
    for (const char* file : { "Forbidden.wav", "Past the range.wav" })
    {
        INFO (file);
        REQUIRE (none.files.count (file) == 1);
        CHECK_FALSE (readWav (none.files.at (file)).unityNote.has_value());
    }
    CHECK (isDrumKit (none));
}

TEST_CASE ("The automatic program layout with root notes: variations are laid out as originals are, by the roots before their repitch", "[integration][save-add][root][programs][d59]")
{
    Program app;
    const auto a = app.breakId(), b = app.lib.sampleId (hatFile);
    const auto folder = app.make (vt::NodeKind::folder, "Hits");
    int n = 0;
    auto edited = [&] (std::int64_t source, int transpose)
    {
        auto r = app.neutral (source);
        r.level.gainDb = -3;
        r.pitch.transposeSemitones = transpose;
        auto made = ed::saveAndAdd (*app.org, {}, request (r, source, "Hit " + std::to_string (++n), into (folder)));
        OK (made);
        return ex::ItemRef { ex::ItemRef::Kind::virtualSample, made->variation->id };
    };
    auto original = [] (std::int64_t id) { return ex::ItemRef { ex::ItemRef::Kind::sample, id }; };
    auto kit = [&] (const std::vector<ex::ItemRef>& items) { return isDrumKit (exportPrograms (app, items, "Pack " + std::to_string (++n), "{name}")); };

    automaticRoot (app, a, 60, "embedded");                                                // the note many programs write by default
    automaticRoot (app, b, 60, "embedded");
    CHECK (kit ({ original (a), original (b) }));
    CHECK (kit ({ edited (a, 0), edited (b, 0) }));
    CHECK (kit ({ edited (a, 2), edited (b, -3) }));                                       // repitched, each by its own amount
    CHECK (kit ({ edited (a, 0), edited (a, 3), edited (a, 7) }));                         // several repitches of one sample: a kit, as before

    sv::library::setUserAttribute (app.db(), b, "root_note", 48.0, std::nullopt, false);   // one set by the person
    CHECK_FALSE (kit ({ original (a), original (b) }));
    CHECK_FALSE (kit ({ edited (a, 0), edited (b, 0) }));
    CHECK_FALSE (kit ({ edited (a, 2), edited (b, -3) }));
    CHECK (kit ({ edited (a, 0), edited (b, 12) }));                                       // both sound 60: one key for both is no multisample

    app.db().exec ("DELETE FROM sample_attributes WHERE attr_key = 'root_note'");           // one of them without any
    automaticRoot (app, a, 60, "embedded");
    CHECK (kit ({ original (a), original (b) }));
    CHECK (kit ({ edited (a, 0), edited (b, 0) }));
}

TEST_CASE ("Rows of a folder with 5,000 items, every variation with a recipe of its own: one query, timed", "[integration][save-add][rows][d59]")
{
    Program app;
    const auto source = app.breakId();
    const auto folder = app.make (vt::NodeKind::folder, "Many");
    std::vector<vt::ItemRef> refs;
    {
        sv::db::Transaction t (app.db());
        auto r = app.neutral (source);
        for (int i = 0; i < 2500; ++i)
        {
            r.region.endFrame = bar + i;
            r.pitch.transposeSemitones = i % 12 + 1;
            auto v = ed::RecipeStore (app.db()).create (source, "Edit " + std::to_string (i), r);
            REQUIRE (v.ok());
            refs.push_back ({ vt::ItemRef::Kind::virtualSample, v->id });
        }
        t.commit();
    }
    (void) svault::generateRows (app.db(), 2500, 1);                                      // rows of an offline library, no files
    {
        auto s = app.db().prepare ("SELECT id FROM sample_files WHERE library_id <> ?1 ORDER BY id");
        s.bind (1, app.lib.libraryId);
        while (s.step()) refs.push_back ({ vt::ItemRef::Kind::sample, s.int64 (0) });
    }
    REQUIRE (refs.size() == 5000);
    OK (app.org->addItems (folder, refs));
    double best = 1e9;
    std::size_t n = 0;
    for (int i = 0; i < 5; ++i)
    {
        const auto t = std::chrono::steady_clock::now();
        const auto r = ed::folderRows (app.db(), folder);
        best = std::min (best, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t).count());
        OK (r);
        n = r->size();
    }
    CHECK (n == 5000);
    const auto rows = app.rows (folder);
    CHECK (rows[0].name == "Edit 0");
    CHECK (rows[2499].recipeText == "Cropped to 1.42 s of the source, repitched +4 st");
    CHECK_FALSE (rows[4999].edited);
    CHECK (rows[4999].availability == ed::FolderRow::Availability::offline);
    std::printf ("folder rows: 5,000 items (2,500 variations, each with its own recipe): %.1f ms, the best of 5 (this machine, this build)\n", best);
}
