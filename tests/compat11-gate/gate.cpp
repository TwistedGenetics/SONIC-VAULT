// Compatibility gate for recipe 1.1 (Review 08 section 4, ADR-0041, docs/research/editor/D67-B.md). One source, compiled against this branch
// (SV_GATE_NEW) and against the libraries of the fallback builds 3e40c8d6 and 44b401ff, whose own code then does what the app's commands do.
//   make ROOT DATA CACHE        (this branch only) a library with 1.0 and 1.1 edits, slices, folders and an undo history
//   drive STEP DB DATA CACHE OUT  one step on a copy: open original versions copy export collection backup undo slices rows trash
// run_gate.py runs it, and compares the database and every audio file before and after.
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
#include <functional>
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

#ifdef SV_GATE_NEW
void writeBreak (const fs::path& file, int seed)      // 2 s, 16 bit, two channels, 8 decaying hits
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

struct SlicesV11 final : virt::SliceRecipeStore       // RecipeStoreSlices, with 1.1 allowed: what a later version would be
{
    Result<std::int64_t> createSlice (db::Database& db, std::int64_t s, const std::string& n, const recipe::Recipe& r, std::int64_t of) override
    { auto v = editor::RecipeStore (db, true).create (s, n, r, of); if (! v) return v.error(); return v->id; }
    Result<void> saveVersion (db::Database& db, std::int64_t id, const recipe::Recipe& r, const std::string& note) override
    { auto v = editor::RecipeStore (db, true).save (id, r, note); if (! v) return v.error(); return {}; }
};

int make (const fs::path& root, const fs::path& data, const fs::path& cache)
{
    fs::create_directories (root); fs::create_directories (data); fs::create_directories (cache);
    int seed = 0;
    for (const auto* n : { "Amen_170.wav", "Think_136.wav", "Funky_165.wav", "Kick_01.wav", "Reese_F.wav" }) writeBreak (root / n, ++seed);
    const auto file = data / "library.sqlite";
    { auto db = db::openLibraryDatabase (file); library::registerLibrary (*db, root, "Gate samples"); }
    { library::ScanOptions o; o.peaksDatabase = cache / "peaks.sqlite"; o.suggestions = true; o.reason = "compatibility gate"; library::Scanner s (file, o); s.start(); s.wait(); if (! s.lastError().empty()) throw std::runtime_error (s.lastError()); }
    auto db = db::openLibraryDatabase (file);
    auto sample = [&] (const std::string& n) { auto st = db->prepare ("SELECT id FROM sample_files WHERE filename = ?1"); st.bind (1, n); if (! st.step()) throw std::runtime_error ("no file " + n); return st.int64 (0); };
    auto neutral = [&] (std::int64_t s)
    {
        auto st = db->prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1"); st.bind (1, s); st.step();
        return recipe::makeNeutral ({ st.text (0), contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
    };
    auto plain = [&] (const std::string& f, double gain) { auto r = neutral (sample (f)); r.level.gainDb = gain; return r; };
    auto fitted = [&] (const std::string& f, double from, double to, recipe::SliceTail tail)
    {
        auto r = neutral (sample (f));
        recipe::setSlices (r, { 0, 11025, 22050, 33075, 44100, 55125, 66150, 77175 }, from, to, tail);
        return r;
    };
    editor::RecipeStore store (*db, true);
    auto add = [&] (const std::string& f, const std::string& name, const recipe::Recipe& r) { return must (store.create (sample (f), name, r), name).id; };
    add ("Kick_01.wav", "Kick quieter", plain ("Kick_01.wav", -3));
    add ("Think_136.wav", "Think plain", plain ("Think_136.wav", -2));
    const auto versions = add ("Think_136.wav", "Think 10 then 11", plain ("Think_136.wav", -4));
    must (store.save (versions, fitted ("Think_136.wav", 136, 170, recipe::SliceTail::gap), "to 170"), "version");
    const auto back = add ("Think_136.wav", "Think 11 then 10", fitted ("Think_136.wav", 136, 160, recipe::SliceTail::gap));
    must (store.save (back, plain ("Think_136.wav", -5), "back"), "version");
    const auto only = add ("Amen_170.wav", "Amen at 140", fitted ("Amen_170.wav", 170, 140, recipe::SliceTail::repeat));      // the only edit of its source

    virt::Organiser o (*db);
    const virt::WriteGuard guard {};
    auto node = [&] (virt::NodeKind k, const std::string& n, std::optional<virt::NodeId> parent = {}) { virt::NewNode x; x.kind = k; x.name = n; x.parent = parent; return must (o.create (x), n); };
    auto edit = [&] (const std::string& n) { return virt::ItemRef { virt::ItemRef::Kind::virtualSample, idOf (*db, n) }; };
    const auto group = node (virt::NodeKind::group, "Next Track");
    const auto breaks = node (virt::NodeKind::folder, "Breaks", group);
    (void) must (o.addItems (breaks, { { virt::ItemRef::Kind::sample, sample ("Think_136.wav") }, edit ("Think plain"), edit ("Think 10 then 11"), edit ("Think 11 then 10"), edit ("Amen at 140") }), "items");
    const auto pack = node (virt::NodeKind::packProject, "Gate Pack", group);
    const auto drums = node (virt::NodeKind::folder, "Drums", pack);
    (void) must (o.addItems (drums, { edit ("Kick quieter"), edit ("Amen at 140") }), "items");

    // a chopped break with three slices, one of them fitted to a tempo afterwards by the later version
    const auto chopped = add ("Funky_165.wav", "Funky chopped", plain ("Funky_165.wav", 0));
    std::vector<virt::SliceMarker> marks (3); marks[1].startFrame = 22050; marks[2].startFrame = 55125;
    must (virt::saveSliceMarkers (o, guard, chopped, marks), "markers");
    {
        std::vector<recipe::Recipe> rs;
        const std::int64_t at[] = { 0, 22050, 55125, 88200 };
        for (int i = 0; i < 3; ++i) { auto r = plain ("Funky_165.wav", 0); r.region.startFrame = at[i]; r.region.endFrame = at[i + 1]; rs.push_back (r); }
        SlicesV11 slices;
        (void) must (virt::makeSlices (o, guard, slices, chopped, rs), "slices");
        auto r = rs[1];
        recipe::setSlices (r, { 22050, 33075, 44100 }, 165, 174, recipe::SliceTail::gap);
        must (virt::saveSliceVersions (o, guard, slices, chopped, { { 22050, r } }, "to 174"), "slice version");     // a step of the undo history
    }
    (void) must (o.addItems (node (virt::NodeKind::folder, "Chops", group), { edit ("Funky chopped"), edit ("Funky chopped S01"), edit ("Funky chopped S02") }), "items");
    // the last step: an edit saved into a folder, as Save & Add records it
    must (o.record ({}, [&] (virt::ChangeRecorder& rec) -> Result<void>
    {
        auto v = store.create (sample ("Reese_F.wav"), "Reese fitted", fitted ("Reese_F.wav", 174, 170, recipe::SliceTail::gap));
        if (! v) return v.error();
        db->prepare ("UPDATE virtual_samples SET trashed_at = ?2 WHERE id = ?1").bind (1, v->id).bind (2, v->createdAt).exec();
        rec.touch ("virtual_samples", v->id);
        db->prepare ("UPDATE virtual_samples SET trashed_at = NULL WHERE id = ?1").bind (1, v->id).exec();
        return {};
    }), "record");
    (void) must (o.addItems (breaks, { edit ("Reese fitted") }), "items");
    (void) only;
    std::printf ("made: %lld files, %lld edits, %lld recipes of 1.0 and %lld of 1.1\n", (long long) db->scalarInt ("SELECT count(*) FROM sample_files"), (long long) db->scalarInt ("SELECT count(*) FROM virtual_samples"),
                 (long long) db->scalarInt ("SELECT count(*) FROM recipes WHERE schema_version = '1.0.0'"), (long long) db->scalarInt ("SELECT count(*) FROM recipes WHERE schema_version = '1.1.0'"));
    return 0;
}
#endif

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

int drive (const std::string& step, const fs::path& file, const fs::path& data, const fs::path& cache, const fs::path& out)
{
    fs::create_directories (out);
    auto db = db::openLibraryDatabase (file);
    virt::Organiser o (*db);
    virt::RecipeStoreCopier copier; o.setVirtualSampleCopier (&copier);
    const virt::WriteGuard guard {};
    if (step == "open")              // every edit, as a double click does; and every original as the build opens it
    {
        for (auto& [id, name] : list (*db, edits)) { auto d = open (*db, sourceOf (*db, id), id); say ("edit " + name, d.doc != nullptr, d.doc ? d.doc->titleDetail() : d.error); }
        for (auto& [id, name] : list (*db, "SELECT id, filename FROM sample_files ORDER BY id")) { auto d = open (*db, id, std::nullopt); say ("original " + name, d.doc != nullptr, d.doc ? d.doc->titleDetail() : d.error); }
    }
    else if (step == "original")     // another edit of an original that has a 1.1 edit
    {
        const auto source = sourceOf (*db, idOf (*db, "Amen at 140"));
        auto d = open (*db, source, std::nullopt, true);
        if (! d.doc) { say ("open the original of a 1.1 edit", false, d.error); d = open (*db, sourceOf (*db, idOf (*db, "Think plain")), idOf (*db, "Think plain")); }
        const auto a = d.doc->controller().apply ({ "gain", 0, 0, "-7", {} });
        (void) a;
        auto v = d.doc->saveAs ("Saved by the old build");
        say ("save another edit beside it", v.ok(), v ? "" : v.error().message);
        auto w = d.doc->saveAsVariation ("Variation by the old build");
        say ("save as variation", w.ok(), w ? "" : w.error().message);
    }
    else if (step == "versions")     // a list with a 1.1 version in it, and one more version on top
    {
        const auto id = idOf (*db, "Think 11 then 10");
        auto d = open (*db, sourceOf (*db, id), id);
        if (! d.doc) throw std::runtime_error (d.error);
        for (std::size_t i = 0; i < d.doc->versions().size(); ++i) { auto r = d.doc->openVersion (i); say ("open version " + std::to_string (d.doc->versions()[i].seq), r.ok(), r ? "" : r.error().message); }
        auto s = d.doc->save ("by the old build");
        say ("save", s.ok(), s ? "version " + std::to_string (s->seq) : s.error().message);
    }
    else if (step == "copy")
    {
        for (const auto* n : { "Amen at 140", "Think plain" }) { auto c = copier.independentCopy (*db, idOf (*db, n)); say (std::string ("copy ") + n, c.ok(), c ? "" : c.error().message); }
        auto d = o.duplicate (nodeOf (*db, "Breaks"));
        say ("duplicate the folder Breaks", d.ok(), d ? "" : d.error().message);
    }
    else if (step == "export")
    {
        exp::ExportServiceConfig c;
        c.database = file; c.cacheRoot = cache; c.indexDir = data / "Render cache"; c.keptRoot = data / "Rendered"; c.appVersion = "compatibility gate";
        auto service = must (exp::ExportService::open (c), "open");
        std::vector<std::pair<std::string, std::vector<exp::ItemRef>>> scopes;
        std::vector<exp::ItemRef> all;
        for (auto& [id, name] : list (*db, edits)) { scopes.push_back ({ name, { { exp::ItemRef::Kind::virtualSample, id } } }); all.push_back ({ exp::ItemRef::Kind::virtualSample, id }); }
        scopes.push_back ({ "all edits together", all });
        for (const auto& [name, items] : scopes)
        {
            exp::ExportScope scope; scope.items = items; scope.label = name;
            exp::ExportOptions op; op.destination = out;
            const auto p = must (service->prepare (scope, op), "prepare");
            if (! p.canExport()) { say ("export " + name, false, std::to_string (p.blockers.size()) + " reasons, first: " + p.blockers[0]); continue; }
            contracts::CancelToken cancel; exp::ExportProgress progress;
            auto r = service->run (p, cancel, progress);
            say ("export " + name, r.ok(), r ? "renders " + std::to_string (r->renders) : r.error().message);
        }
    }
    else if (step == "collection")
    {
        const auto root = nodeOf (*db, "Next Track");
        auto bytes = virt::exportCollection (o, root, {});
        say ("export the collection", bytes.ok(), bytes ? "" : bytes.error().message);
        if (! bytes) return 0;
        auto read = virt::readCollection (*bytes);
        say ("read it back", read.ok(), read ? std::to_string (read->summary.recipes) + " recipes" : read.error().message);
        if (! read) return 0;
        auto plan = virt::planCollectionImport (o, *read);
        say ("plan its import", plan.ok(), plan ? std::to_string (plan->virtualSamples) + " edits matched, " + std::to_string (plan->unresolved) + " not" : plan.error().message);
        if (! plan) return 0;
        virt::CollectionImportOptions io; io.iconFolder = out;
        auto done = virt::importCollection (o, *plan, io);
        say ("import it", done.ok(), done ? std::to_string (done->items) + " items" : done.error().message);
    }
    else if (step == "backup")
    {
        virt::BackupOptions bo;
        must (virt::writeBackupFile (o, out / "organisation.json", bo), "backup");
        auto b = must (virt::readBackupFile (out / "organisation.json"), "read");
        must (o.remove (nodeOf (*db, "Breaks")), "remove");
        auto plan = must (virt::planRestore (o, b), "plan");
        virt::RestoreOptions ro; ro.mode = virt::RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = out / "safety.json"; ro.iconFolder = out;
        auto r = virt::restore (o, plan, ro);
        say ("remove a folder and restore the backup", r.ok(), r ? std::to_string (r->items) + " items, " + std::to_string (r->pending) + " not found" : r.error().message);
    }
    else if (step == "undo")          // the later version's own steps, newest first, and back
    {
        int undone = 0, redone = 0;
        while (o.canUndo()) { auto r = o.undo(); if (! r) { say ("undo step " + std::to_string (undone + 1), false, r.error().message); break; } ++undone; }
        std::printf ("after undo: %lld edits not in Recently deleted, %lld recipes of 1.1\n", (long long) db->scalarInt ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NULL"), (long long) db->scalarInt ("SELECT count(*) FROM recipes WHERE schema_version = '1.1.0'"));
        while (o.canRedo()) { auto r = o.redo(); if (! r) { say ("redo step " + std::to_string (redone + 1), false, r.error().message); break; } ++redone; }
        say ("undo and redo", undone == redone, std::to_string (undone) + " undone, " + std::to_string (redone) + " redone");
    }
    else if (step == "slices")       // what EditorHost::movedSlices() and saveNow() do when the chopped break is saved, with nothing moved
    {
        const auto id = idOf (*db, "Funky chopped");
        auto d = open (*db, sourceOf (*db, id), id);
        if (! d.doc) throw std::runtime_error (d.error);
        const auto stored = must (virt::sliceMarkers (*db, id), "markers");
        editor::RecipeStore store (*db);
        std::vector<virt::SliceVersion> moved;
        for (std::size_t i = 0; i < stored.size(); ++i)
        {
            if (! stored[i].sliceVirtualId) continue;
            auto wanted = d.doc->controller().recipe();
            wanted.region.startFrame = stored[i].startFrame;
            wanted.region.endFrame = i + 1 < stored.size() ? stored[i + 1].startFrame : wanted.region.endFrame;
            auto q = db->prepare ("SELECT recipe_id, name FROM virtual_samples WHERE id = ?"); q.bind (1, *stored[i].sliceVirtualId);
            if (! q.step()) continue;
            // EditorHost.cpp of 3e40c8d6 line 950 and of 44b401ff line 1179, word for word:
            const auto current = store.recipe (q.int64 (0));
            if (current && current->region.startFrame == wanted.region.startFrame && current->region.endFrame == wanted.region.endFrame) continue;
            std::printf ("taken for moved: slice \"%s\" (%s)\n", q.text (1).c_str(), current ? "another region" : current.error().message.c_str());
            moved.push_back ({ stored[i].startFrame, wanted });
        }
        if (moved.empty()) { say ("no slice is taken for moved", true); return 0; }
        virt::RecipeStoreSlices slices;
        auto r = virt::saveSliceVersions (o, guard, slices, id, moved, "slice marker moved in the editor");
        say ("save new versions of " + std::to_string (moved.size()) + " slices", r.ok(), r ? "the slice is OVERWRITTEN by a 1.0 version" : r.error().message);
    }
    else if (step == "rows")
    {
#if __has_include("sv/editor/SaveAndAdd.h")
        for (const auto* n : { "Breaks", "Drums" })
            for (const auto& row : must (editor::folderRows (*db, nodeOf (*db, n)), "rows")) say (std::string (n) + ": " + row.name, row.problem.empty(), row.recipeText + row.problem);
#else
        std::puts ("this build has no such list");
#endif
    }
    else if (step == "trash")
    {
        const auto id = idOf (*db, "Amen at 140");
        auto r = virt::moveVirtualSamplesToRecentlyDeleted (o, guard, { id });
        say ("move a 1.1 edit to Recently deleted", r.ok(), r ? "" : r.error().message);
        auto u = o.undo();
        say ("undo that", u.ok(), u ? "" : u.error().message);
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
#endif
        if (c == "drive" && argc == 7) return drive (argv[2], argv[3], argv[4], argv[5], argv[6]);
    }
    catch (const std::exception& e) { std::fprintf (stderr, "%s: %s\n", argc > 2 ? argv[2] : c.c_str(), e.what()); return 1; }
    std::fprintf (stderr, "usage: see the head of gate.cpp\n");
    return 2;
}
