// Compatibility gate for recipe 1.1 (Review 08 section 4, ADR-0041, docs/research/editor/D67-B.md). One source, compiled against this branch
// (SV_GATE_NEW) and against the libraries of the fallback builds 3e40c8d6 and 44b401ff, whose own code then does what the app's commands do.
//   make ROOT DATA CACHE        (this branch only) a library with 1.0 and 1.1 edits, slices, folders and an undo history
//   drive STEP DB DATA CACHE OUT  one step on a copy, see run_gate.py
//   render DB OUT               (this branch only) what every edit sounds like
// run_gate.py runs it, and compares the database and every audio file before and after.
#include "common.h"

namespace {

#ifdef SV_GATE_NEW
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
    // Review 12: every 1.1 edit is a real tg.slicefit/2 recipe with a gap, the only one that could ever be written. (D-67 and D-69 ran the gate with /1.)
    auto fitted = [&] (const std::string& f, double from, double to)
    {
        auto r = neutral (sample (f));
        recipe::setSlices (r, { 0, 11025, 22050, 33075, 44100, 55125, 66150, 77175 }, from, to, recipe::SliceTail::gap, recipe::slicesMethod2);
        if (! render::checkSliceStage (r).empty()) throw std::runtime_error ("not a recipe that renders: " + render::checkSliceStage (r).front().message);
        return r;
    };
    editor::RecipeStore store (*db, true);
    auto add = [&] (const std::string& f, const std::string& name, const recipe::Recipe& r) { return must (store.create (sample (f), name, r), name).id; };
    add ("Kick_01.wav", "Kick quieter", plain ("Kick_01.wav", -3));
    add ("Think_136.wav", "Think plain", plain ("Think_136.wav", -2));
    const auto versions = add ("Think_136.wav", "Think 10 then 11", plain ("Think_136.wav", -4));
    must (store.save (versions, fitted ("Think_136.wav", 136, 170), "to 170"), "version");
    const auto back = add ("Think_136.wav", "Think 11 then 10", fitted ("Think_136.wav", 136, 160));
    must (store.save (back, plain ("Think_136.wav", -5), "back"), "version");
    const auto only = add ("Amen_170.wav", "Amen at 140", fitted ("Amen_170.wav", 170, 140));      // the only edit of its source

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

    {   // first, as nothing before a deletion for good can be undone
        SlicesV11 own;
        std::vector<virt::SliceMarker> ms (3); ms[1].startFrame = 22050; ms[2].startFrame = 55125;
        const std::int64_t cut[] = { 0, 22050, 55125, 88200 };
        // a slice whose break was deleted for good has no marker any more, and may be 1.1
        const auto third = add ("Kick_01.wav", "Kick chopped", plain ("Kick_01.wav", 0));
        must (virt::saveSliceMarkers (o, guard, third, ms), "markers");
        std::vector<recipe::Recipe> ks;
        for (int i = 0; i < 3; ++i) { auto k = plain ("Kick_01.wav", 0); k.region.startFrame = cut[i]; k.region.endFrame = cut[i + 1]; ks.push_back (k); }
        (void) must (virt::makeSlices (o, guard, own, third, ks), "slices");
        must (virt::moveVirtualSamplesToRecentlyDeleted (o, guard, { third }), "trash");
        (void) must (virt::deleteVirtualSamplesNow (o, guard, { third }), "delete");
        auto k = ks[1]; recipe::setSlices (k, { 22050, 33075 }, 165, 150, recipe::SliceTail::gap, recipe::slicesMethod2);
        (void) must (store.save (idOf (*db, "Kick chopped S02"), k), "free slice to 1.1");
    }

    // a chopped break with three slices; the later version tries to fit one of them to a tempo
    const auto chopped = add ("Funky_165.wav", "Funky chopped", plain ("Funky_165.wav", 0));
    std::vector<virt::SliceMarker> marks (3); marks[1].startFrame = 22050; marks[2].startFrame = 55125;
    must (virt::saveSliceMarkers (o, guard, chopped, marks), "markers");
    {
        std::vector<recipe::Recipe> rs;
        const std::int64_t at[] = { 0, 22050, 55125, 88200 };
        for (int i = 0; i < 3; ++i) { auto r = plain ("Funky_165.wav", 0); r.region.startFrame = at[i]; r.region.endFrame = at[i + 1]; rs.push_back (r); }
        SlicesV11 slices;
        (void) must (virt::makeSlices (o, guard, slices, chopped, rs), "slices");
        // Review 09 section 3: every way to put 1.1 on the slice is refused and changes nothing; Save as New Sample makes a sample that no marker points to
        auto r = rs[1];
        recipe::setSlices (r, { 22050, 33075, 44100 }, 165, 174, recipe::SliceTail::gap, recipe::slicesMethod2);
        const auto slice = idOf (*db, "Funky chopped S02");
        const auto rows = [&] { std::string t; for (const auto* q : { "SELECT recipe_id, name FROM virtual_samples ORDER BY id", "SELECT virtual_id, start_frame || ' ' || coalesce(slice_virtual_id, 0) FROM virtual_slices ORDER BY 1, 2",
                                                             "SELECT seq, virtual_id || ' ' || recipe_id FROM virtual_recipe_history ORDER BY 2, 1", "SELECT count(*), '' FROM command_journal" }) for (auto& [x, y] : list (*db, q)) t += std::to_string (x) + y + "\n"; return t; };
        auto refused = [&] (const std::string& what, const std::function<Result<void>()>& f)
        {
            const auto was = rows();
            const auto x = f();
            if (x.ok() || rows() != was) throw std::runtime_error ("THE RULE IS BROKEN: " + what);
            say (what, false, x.error().message);
        };
        refused ("new slice version of 1.1", [&] { return virt::saveSliceVersions (o, guard, slices, chopped, { { 22050, r } }, "to 174"); });
        refused ("save 1.1 on the slice", [&]() -> Result<void> { auto v = store.save (slice, r); if (! v) return v.error(); return {}; });
        refused ("plain SQL", [&]() -> Result<void> { const auto id = must (store.put (r), "put"); try { db->exec ("UPDATE virtual_samples SET recipe_id = " + std::to_string (id) + " WHERE id = " + std::to_string (slice)); } catch (const std::exception& x) { return Error { "database", x.what() }; } return {}; });
        (void) must (store.create (sample ("Funky_165.wav"), "Funky S02 at 174", r), "Save as New Sample");
        auto louder = rs[1]; louder.level.gainDb = 2;
        must (virt::saveSliceVersions (o, guard, slices, chopped, { { 22050, louder } }, "louder"), "slice version");     // a 1.0 version of the linked slice, a step of the history
        // a second break, markers only: the old app makes its slices
        const auto second = add ("Think_136.wav", "Think to chop", plain ("Think_136.wav", -1));
        must (virt::saveSliceMarkers (o, guard, second, marks), "markers");
    }
    (void) must (o.addItems (node (virt::NodeKind::folder, "Chops", group), { edit ("Funky chopped"), edit ("Funky chopped S01"), edit ("Funky chopped S02"), edit ("Funky S02 at 174"), edit ("Kick chopped S02") }), "items");
    // the last step: an edit saved into a folder, as Save & Add records it
    must (o.record ({}, [&] (virt::ChangeRecorder& rec) -> Result<void>
    {
        auto v = store.create (sample ("Reese_F.wav"), "Reese fitted", fitted ("Reese_F.wav", 174, 170));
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
    else if (step == "slices" || step == "slices-edited" || step == "marker")       // what EditorHost::saveNow() does when the chopped break is saved: nothing edited, edited, a marker moved
    {
        const auto id = idOf (*db, "Funky chopped");
        auto d = open (*db, sourceOf (*db, id), id);
        if (! d.doc) throw std::runtime_error (d.error);
        loadSlices (*db, *d.doc, id);
        if (step == "slices-edited") (void) d.doc->controller().apply ({ "gain", 0, 0, "-9", {} });
        if (step == "marker") (void) d.doc->controller().apply ({ "slice-move", 22050, 24000, "", {} });
        const auto moved = movedSlices (*db, *d.doc, id);
        if (step == "slices-edited") { auto v = d.doc->save(); say ("save the break", v.ok(), v ? "" : v.error().message); }
        if (moved.empty()) { say ("no slice is taken for moved", true); return 0; }
        virt::RecipeStoreSlices slices;
        auto r = virt::saveSliceVersions (o, guard, slices, id, moved, "slice marker moved in the editor");
        say ("save new versions of " + std::to_string (moved.size()) + " slices", r.ok(), r ? "" : r.error().message);
    }
    else if (step == "make-slices")
        for (const auto* n : { "Think to chop", "Funky chopped" })
        {
            const auto id = idOf (*db, n);
            auto d = open (*db, sourceOf (*db, id), id);
            loadSlices (*db, *d.doc, id);
            virt::RecipeStoreSlices slices;
            auto r = virt::makeSlices (o, guard, slices, id, d.doc->controller().session().sliceRecipes());
            say (std::string ("make slices of ") + n, r.ok(), r ? std::to_string (r->count()) + " made, " + std::to_string (r->skipped) + " there already" : r.error().message);
        }
    else if (step == "slice-save")   // the linked slice itself, opened, its earlier version made current, and saved after an edit
    {
        const auto id = idOf (*db, "Funky chopped S02");
        auto d = open (*db, sourceOf (*db, id), id);
        for (std::size_t i = 0; i < d.doc->versions().size(); ++i) { auto r = d.doc->openVersion (i); say ("open version " + std::to_string (d.doc->versions()[i].seq), r.ok(), r ? "" : r.error().message); }
        auto v = d.doc->save ("the earlier one"); say ("save it", v.ok(), v ? "" : v.error().message);
        (void) d.doc->controller().apply ({ "gain", 0, 0, "-6", {} });
        auto w = d.doc->save(); say ("edit and save", w.ok(), w ? "" : w.error().message);
    }
    else if (step == "break-trash")  // the break away and back, then away for good
    {
        const auto id = idOf (*db, "Funky chopped");
        must (virt::moveVirtualSamplesToRecentlyDeleted (o, guard, { id }), "trash"); must (virt::putBackVirtualSamples (o, guard, { id }), "put back");
        say ("break to Recently deleted and back", true, std::to_string (db->scalarInt ("SELECT count(*) FROM virtual_slices WHERE slice_virtual_id IS NOT NULL")) + " links");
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
        if (c == "render" && argc == 4) return renderAll (argv[2], argv[3]);
#endif
        if (c == "drive" && argc == 7) return drive (argv[2], argv[3], argv[4], argv[5], argv[6]);
    }
    catch (const std::exception& e) { std::fprintf (stderr, "%s: %s\n", argc > 2 ? argv[2] : c.c_str(), e.what()); return 1; }
    std::fprintf (stderr, "usage: see the head of gate.cpp\n");
    return 2;
}
