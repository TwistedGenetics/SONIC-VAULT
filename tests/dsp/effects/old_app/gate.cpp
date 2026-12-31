// What the fallback builds 3e40c8d6 and 44b401ff do with a library whose edits hold tg.svf/1 or tg.transient/1 (Review 10, decision 7): list, editor, Save, save as new,
// copies, slices, export. The helpers are those of tests/compat11-gate/common.h (branch integration-work/d69-slices, 79085d77). Built by gate.sh against each commit's own modules.
//   make ROOT DATA CACHE            (this tree only) the library. The stages are written by the recipe store: no command of the editor makes one
//   render DB OUT                   (this tree only) what each edit sounds like: "id|name|hash or refusal|frames"
//   drive STEP DB DATA CACHE OUT    one step on a copy, by the build's own code. run_gate.py runs it and compares
#include "sv/contracts/Render.h"
#include "sv/db/Database.h"
#include "sv/editor/EditorDocument.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/ExportService.h"
#include "sv/library/Library.h"
#include "sv/library/SamplePaths.h"
#include "sv/recipe/RecipeIO.h"
#include "sv/render/Render.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/Slices.h"
#include "sv/virtual/VirtualSamples.h"
#if __has_include("sv/editor/SaveAndAdd.h")
#include "sv/editor/SaveAndAdd.h"
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace sv;

namespace {

template <typename T> T must (Result<T> r, const std::string& what) { if (! r) throw std::runtime_error (what + ": " + r.error().code + " " + r.error().message); return std::move (*r); }
void must (Result<void> r, const std::string& what) { if (! r) throw std::runtime_error (what + ": " + r.error().code + " " + r.error().message); }
void say (const std::string& what, bool ok, const std::string& detail = {}) { std::printf ("%-42s %-8s %s\n", what.c_str(), ok ? "done" : "REFUSED", detail.c_str()); }

std::vector<std::pair<std::int64_t, std::string>> list (db::Database& db, const std::string& sql)
{
    std::vector<std::pair<std::int64_t, std::string>> out;
    auto st = db.prepare (sql);
    while (st.step()) out.emplace_back (st.int64 (0), st.text (1));
    return out;
}
const char* const edits = "SELECT id, name FROM virtual_samples WHERE trashed_at IS NULL ORDER BY id";
std::int64_t idOf (db::Database& db, const std::string& name)
{
    for (auto& [id, n] : list (db, edits)) if (n == name) return id;
    throw std::runtime_error ("no edit " + name);
}
virt::NodeId nodeOf (db::Database& db, const std::string& name)
{
    auto st = db.prepare ("SELECT id FROM collection_nodes WHERE name = ?1"); st.bind (1, name);
    if (! st.step()) throw std::runtime_error ("no folder " + name);
    return { st.int64 (0) };
}

[[maybe_unused]] void writeBreak (const fs::path& file, int seed)      // 2 s, 16 bit, two channels, 8 decaying hits
{
    const int rate = 44100, frames = 88200;
    std::string data;
    auto put = [&] (std::string& s, std::uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) s += (char) (v >> (8 * i)); };
    std::uint32_t x = (std::uint32_t) seed * 7919u + 1;
    for (int i = 0; i < frames; ++i)
        for (int c = 0; c < 2; ++c)
        {
            x = x * 1664525u + 1013904223u;
            const double t = (double) (i % 11025) / rate, noise = (double) (x >> 16) / 32768.0 - 1.0;
            const double v = (0.6 * std::sin (6.2831853 * (60 + 40 * ((i / 11025 + seed) % 5)) * t) + 0.3 * noise) * std::exp (-t / 0.05);
            put (data, (std::uint32_t) (std::int32_t) std::lround (v * 30000), 2);
        }
    std::string h = "RIFF"; put (h, 36 + (std::uint32_t) data.size(), 4); h += "WAVEfmt "; put (h, 16, 4); put (h, 1, 2); put (h, 2, 2); put (h, rate, 4); put (h, rate * 4, 4); put (h, 4, 2); put (h, 16, 2);
    h += "data"; put (h, (std::uint32_t) data.size(), 4);
    std::ofstream (file, std::ios::binary) << h << data;
}

struct Opened { std::unique_ptr<editor::EditorDocument> doc; std::string error; };
Opened open (db::Database& db, std::int64_t source, std::optional<std::int64_t> edit, bool original = false)
{
    const auto file = library::SamplePaths (db).sample (source).path;
    auto info = must (editor::EditorDocument::sourceInfo (db, source, file), "source");
    auto decoded = must (editor::EditorDocument::decode (info), "decode");
#if __has_include("sv/editor/Opening.h")
    auto d = editor::EditorDocument::open (db, info, decoded, edit, original ? editor::OpenRule::originalIsNew : editor::openRuleInForce);
#else
    (void) original;
    auto d = editor::EditorDocument::open (db, info, decoded, edit);
#endif
    if (! d) return { nullptr, d.error().code + ": " + d.error().message };
    return { std::move (*d), {} };
}
std::int64_t sourceOf (db::Database& db, std::int64_t edit) { return db.scalarInt ("SELECT source_sample_id FROM virtual_samples WHERE id = " + std::to_string (edit)); }

/** The markers as EditorHost::loadSlices() puts them in the session. */
[[maybe_unused]] void loadSlices (db::Database& db, editor::EditorDocument& d, std::int64_t id)
{
    const auto stored = must (virt::sliceMarkers (db, id), "markers");
    auto& s = d.controller().session();
    std::vector<editor::SliceMarker> inner;
    std::vector<std::optional<std::int64_t>> ids { std::nullopt };
    for (const auto& m : stored)
    {
        if (m.startFrame == s.recipe().region.startFrame) ids[0] = m.sliceVirtualId;
        else { inner.push_back ({ m.startFrame, m.detector, m.sensitivity, m.strength, m.sliceVirtualId }); ids.push_back (m.sliceVirtualId); }
    }
    if (! s.loadSliceMarkers (inner).ok()) throw std::runtime_error ("markers refused");
    s.setSliceIds (ids);
}

using Cmds = std::vector<editor::Command>;
std::string applyAll (editor::EditorDocument& d, const Cmds& cs)
{
    for (const auto& c : cs)
        if (const auto a = d.controller().apply (c); a.kind == editor::Applied::Kind::refused || a.kind == editor::Applied::Kind::unknown)
            return c.name + " " + c.text + ": " + (a.errors.empty() ? "unknown" : a.errors[0]);
    return {};
}
void exportEach (const fs::path& file, const fs::path& data, const fs::path& cache, const fs::path& out, db::Database& db)
{
    exp::ExportServiceConfig c;
    c.database = file; c.cacheRoot = cache; c.indexDir = data / "Render cache"; c.keptRoot = data / "Rendered"; c.appVersion = "compatibility gate";
    auto service = must (exp::ExportService::open (c), "open");
    std::vector<std::pair<std::string, std::vector<exp::ItemRef>>> scopes;
    std::vector<exp::ItemRef> all;
    for (auto& [id, name] : list (db, edits)) { scopes.push_back ({ name, { { exp::ItemRef::Kind::virtualSample, id } } }); all.push_back ({ exp::ItemRef::Kind::virtualSample, id }); }
    scopes.push_back ({ "all edits as one pack", all });
    for (const auto& [name, items] : scopes)
    {
        exp::ExportScope scope; scope.items = items; scope.label = name;
        exp::ExportOptions op; op.destination = out;
        const auto p = must (service->prepare (scope, op), "prepare");
        if (! p.canExport()) { say ("export " + name, false, std::to_string (p.blockers.size()) + " reasons, first: " + p.blockers[0]); continue; }
        contracts::CancelToken cancel; exp::ExportProgress progress;
        auto r = service->run (p, cancel, progress);
        std::size_t failed = 0; std::string why;
        if (r) for (const auto& i : r->report.items) if (! i.code.empty()) { ++failed; why = i.code + " " + i.detail; }
        say ("export " + name, r.ok() && failed == 0, ! r ? r.error().message : failed ? std::to_string (failed) + " failed, last: " + why : "renders " + std::to_string (r->renders));
    }
}

#ifdef SV_GATE_NEW
int make (const fs::path& root, const fs::path& data, const fs::path& cache)
{
    fs::create_directories (root); fs::create_directories (data); fs::create_directories (cache);
    int seed = 0;
    for (const auto* n : { "Amen_170.wav", "Think_136.wav", "Funky_165.wav", "Kick_01.wav", "Reese_F.wav" }) writeBreak (root / n, ++seed);
    const auto file = data / "library.sqlite";
    { auto db = db::openLibraryDatabase (file); library::registerLibrary (*db, root, "Gate samples"); }
    { library::ScanOptions o; o.peaksDatabase = cache / "peaks.sqlite"; o.suggestions = true; o.reason = "compatibility gate"; library::Scanner s (file, o); s.start(); s.wait(); if (! s.lastError().empty()) throw std::runtime_error (s.lastError()); }
    auto db = db::openLibraryDatabase (file);
    editor::RecipeStore store (*db);
    auto sample = [&] (const std::string& n) { auto st = db->prepare ("SELECT id FROM sample_files WHERE filename = ?1"); st.bind (1, n); if (! st.step()) throw std::runtime_error ("no file " + n); return st.int64 (0); };
    auto recipeOf = [&] (const std::string& f, const std::vector<recipe::Effect>& fx, double gain = 0)
    {
        auto d = open (*db, sample (f), std::nullopt, true);
        if (! d.doc) throw std::runtime_error (d.error);
        auto r = d.doc->controller().recipe(); r.effects = fx; r.level.gainDb = gain; return r;
    };
    auto edited = [&] (const std::string& f, const std::string& name, const std::vector<recipe::Effect>& fx, double gain = 0) { return must (store.create (sample (f), name, recipeOf (f, fx, gain)), name).id; };
    const auto filter = [] (recipe::FilterShape s, double fc, double q, int slope, bool off = false) { return recipe::Effect { "11111111-2222-4333-8444-555555555555", off, "tg.svf/1", std::nullopt, recipe::FilterParams { s, fc, q, slope } }; };
    const auto shaper = [] (double a, double s, bool off = false) { return recipe::Effect { "11111111-2222-4333-8444-555555555556", off, "tg.transient/1", std::nullopt, recipe::TransientParams { a, s, 0.5 } }; };
    using S = recipe::FilterShape;
    edited ("Kick_01.wav", "Kick plain", {}, -3);
    edited ("Amen_170.wav", "Amen filter", { filter (S::lowpass, 900, 0.4, 24) });
    edited ("Think_136.wav", "Think shaper", { shaper (6, -3) });
    edited ("Reese_F.wav", "Reese both", { filter (S::bandpass, 400, 0.2, 12), shaper (-4, 5) }, -4);
    edited ("Kick_01.wav", "Kick both off", { filter (S::highpass, 60, 0, 12, true), shaper (6, 0, true) }, -1);
    const auto then = edited ("Think_136.wav", "Filter then plain", { filter (S::notch, 1000, 0.5, 24) });
    (void) must (store.save (then, recipeOf ("Think_136.wav", {}, -2), "next"), "version");
    const auto later = edited ("Think_136.wav", "Plain then shaper", {}, -2);
    (void) must (store.save (later, recipeOf ("Think_136.wav", { shaper (12, -12) }), "next"), "version");

    virt::Organiser o (*db);
    const virt::WriteGuard guard {};
    virt::RecipeStoreSlices slices;
    const auto chopped = edited ("Funky_165.wav", "Funky chopped", { filter (S::lowpass, 2000, 0.3, 12), shaper (3, 0) });
    std::vector<virt::SliceMarker> marks (3); marks[1].startFrame = 22050; marks[2].startFrame = 55125;
    must (virt::saveSliceMarkers (o, guard, chopped, marks), "markers");
    {
        auto d = open (*db, sourceOf (*db, chopped), chopped);
        loadSlices (*db, *d.doc, chopped);
        (void) must (virt::makeSlices (o, guard, slices, chopped, d.doc->controller().session().sliceRecipes()), "slices");
    }
    const auto toChop = edited ("Reese_F.wav", "Reese to chop", { shaper (6, 6) });
    must (virt::saveSliceMarkers (o, guard, toChop, marks), "markers");

    auto node = [&] (virt::NodeKind k, const std::string& n, std::optional<virt::NodeId> parent = {}) { virt::NewNode x; x.kind = k; x.name = n; x.parent = parent; return must (o.create (x), n); };
    auto edit = [&] (const std::string& n) { return virt::ItemRef { virt::ItemRef::Kind::virtualSample, idOf (*db, n) }; };
    const auto group = node (virt::NodeKind::group, "Next Track");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Breaks", group), { { virt::ItemRef::Kind::sample, sample ("Think_136.wav") }, edit ("Kick plain"), edit ("Amen filter"), edit ("Think shaper"), edit ("Reese both"),
                             edit ("Kick both off"), edit ("Filter then plain"), edit ("Plain then shaper") }), "items");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Drums", node (virt::NodeKind::packProject, "Gate Pack", group)), { edit ("Kick plain"), edit ("Amen filter"), edit ("Kick both off") }), "items");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Chops", group), { edit ("Funky chopped"), edit ("Funky chopped S01"), edit ("Funky chopped S02") }), "items");
    fs::create_directories (root.parent_path() / "exported by this tree");
    exportEach (file, data, cache, root.parent_path() / "exported by this tree", *db);       // its renders are in the cache an older app finds
    return 0;
}

int renderAll (const fs::path& file, const fs::path& out)
{
    auto db = db::openLibraryDatabase (file);
    std::ofstream o (out);
    editor::RecipeStore store (*db);
    for (auto& [id, name] : list (*db, edits))
    {
        auto decoded = must (editor::EditorDocument::decode (must (editor::EditorDocument::sourceInfo (*db, sourceOf (*db, id), library::SamplePaths (*db).sample (sourceOf (*db, id)).path), "source")), "decode");
        auto r = must (store.recipe (db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (id))), "recipe");
        auto a = render::renderAudio (*decoded.pcm, r);
        if (! a) { o << id << "|" << name << "|" << a.error().message << "|\n"; continue; }
        render::SourcePcm p; p.sampleRate = a->sampleRate;
        for (auto& c : a->channels) p.channels.emplace_back (c.begin(), c.end());
        o << id << "|" << name << "|" << render::pcmHash (p) << "|" << a->frames() << "\n";
    }
    return 0;
}
#endif

int drive (const std::string& step, const fs::path& file, const fs::path& data, const fs::path& cache, const fs::path& out)
{
    fs::create_directories (out);
    auto db = db::openLibraryDatabase (file);
    virt::Organiser o (*db);
    virt::RecipeStoreCopier copier; o.setVirtualSampleCopier (&copier);
    const virt::WriteGuard guard {};
    auto each = [&] (const std::string& what, const Cmds& cs)
    {
        for (auto& [id, name] : list (*db, edits))
        {
            auto d = open (*db, sourceOf (*db, id), id);
            if (! d.doc) { say (what + name, false, d.error); continue; }
            Cmds mine = cs;
            for (auto& c : mine) if (c.name == "region") { c.a = d.doc->controller().recipe().region.startFrame; c.b = d.doc->controller().recipe().region.endFrame - 1000; }
            if (auto why = applyAll (*d.doc, mine); ! why.empty()) { say (what + name, false, why); continue; }
            auto s = d.doc->save ("by this build"); say (what + name, s.ok(), s ? "version " + std::to_string (s->seq) : s.error().message);
        }
    };
    if (step == "open")
        for (auto& [id, name] : list (*db, edits))
        {
            auto d = open (*db, sourceOf (*db, id), id);
            if (! d.doc) { say (name, false, d.error); continue; }
            const auto v = d.doc->controller().view();
            std::string rows;
            for (const auto& e : v.effects) rows += (rows.empty() ? "" : "; ") + e.name + " [" + e.detail + "]" + (e.bypassed ? " off" : " on") + (e.unavailable.empty() ? "" : " UNAVAILABLE");
            say (name, true, rows.empty() ? "no effects" : rows);
            if (! v.refusals.empty()) std::printf ("    cannot be played: %s\n", v.refusals[0].c_str());
        }
    else if (step == "play")
        for (auto& [id, name] : list (*db, edits))
        {
            auto d = open (*db, sourceOf (*db, id), id);
            auto c = editor::EditorDocument::processedClip (d.doc->pcm(), d.doc->controller().recipe(), 48000, 1);
            say ("A of " + name, c.ok(), c ? "" : c.error().message);
        }
    else if (step == "save-as-is") each ("save ", {});
    else if (step == "gain") each ("gain -7, save ", { { "gain", 0, 0, "-7", {} } });
    else if (step == "crop") each ("crop, save ", { { "region", 0, 0, "", {} } });
    else if (step == "pitch") each ("pitch +12, save ", { { "pitch", 12, 0, "", {} } });
    else if (step == "add-eq") each ("add an equaliser, save ", { { "effect-add", 0, 0, "Equaliser", {} } });
    else if (step == "off-undo") each ("first effect off, Undo, save ", { { "effect", 0, 0, "", {} }, { "undo", 0, 0, "", {} }, { "gain", 0, 0, "-7", {} } });
    else if (step == "on") each ("first effect on, save ", { { "effect", 1, 0, "", {} } });
    else if (step == "versions")
        for (const auto* n : { "Filter then plain", "Plain then shaper" })
            for (std::size_t i = 0; i < 2; ++i)
            {
                const auto id = idOf (*db, n);
                auto d = open (*db, sourceOf (*db, id), id);
                const auto seq = d.doc->versions()[i].seq;
                auto r = d.doc->openVersion (i);
                say (std::string (n) + ": open version " + std::to_string (seq), r.ok(), r ? std::to_string (d.doc->controller().recipe().effects.size()) + " effects" : r.error().message);
            }
    else if (step == "variation")
        for (const auto* n : { "Amen filter", "Reese both", "Kick both off" })
        {
            const auto id = idOf (*db, n);
            auto d = open (*db, sourceOf (*db, id), id);
            auto w = d.doc->saveAsVariation (std::string (n) + ", variation"); say (std::string ("save as variation: ") + n, w.ok(), w ? "" : w.error().message);
            auto v = d.doc->saveAs (std::string (n) + ", new"); say (std::string ("save as new: ") + n, v.ok(), v ? "" : v.error().message);
        }
    else if (step == "make-slices")
        for (const auto* n : { "Reese to chop", "Funky chopped" })
        {
            const auto id = idOf (*db, n);
            auto d = open (*db, sourceOf (*db, id), id);
            loadSlices (*db, *d.doc, id);
            virt::RecipeStoreSlices slices;
            auto r = virt::makeSlices (o, guard, slices, id, d.doc->controller().session().sliceRecipes());
            say (std::string ("make slices of ") + n, r.ok(), r ? std::to_string (r->count()) + " made, " + std::to_string (r->skipped) + " there already" : r.error().message);
        }
    else if (step == "copy")
    {
        auto c = copier.independentCopy (*db, idOf (*db, "Amen filter")); say ("copy Amen filter", c.ok(), c ? "" : c.error().message);
        auto d = o.duplicate (nodeOf (*db, "Breaks")); say ("duplicate the folder Breaks", d.ok(), d ? "" : d.error().message);
    }
    else if (step == "export") exportEach (file, data, cache, out, *db);
    else if (step == "collection")
    {
        auto bytes = must (virt::exportCollection (o, nodeOf (*db, "Next Track"), {}), "export the collection");
        auto plan = must (virt::planCollectionImport (o, must (virt::readCollection (bytes), "read it back")), "plan");
        virt::CollectionImportOptions io; io.iconFolder = out;
        auto done = virt::importCollection (o, plan, io); say ("collection out and in", done.ok(), done ? std::to_string (done->items) + " items" : done.error().message);
    }
    else if (step == "undo")
    {
        int undone = 0, redone = 0;
        while (o.canUndo()) { auto r = o.undo(); if (! r) { say ("undo step " + std::to_string (undone + 1), false, r.error().message); break; } ++undone; }
        while (o.canRedo()) { auto r = o.redo(); if (! r) { say ("redo step " + std::to_string (redone + 1), false, r.error().message); break; } ++redone; }
        say ("undo and redo", undone == redone, std::to_string (undone) + " undone, " + std::to_string (redone) + " redone");
    }
    else throw std::runtime_error ("no step " + step);
    return 0;
}

} // namespace

int main (int argc, char** argv)
{
    const std::string c = argc > 1 ? argv[1] : "";
    try
    {
#ifdef SV_GATE_NEW
        if (c == "make" && argc == 5) return make (argv[2], argv[3], argv[4]);
        if (c == "render" && argc == 4) return renderAll (argv[2], argv[3]);
#endif
        if (c == "drive" && argc == 7) return drive (argv[2], argv[3], argv[4], argv[5], argv[6]);
    }
    catch (const std::exception& e) { std::fprintf (stderr, "%s: %s\n", argc > 2 ? argv[2] : c.c_str(), e.what()); return 1; }
    std::fprintf (stderr, "usage: see the head of gate.cpp\n");
    return 2;
}
