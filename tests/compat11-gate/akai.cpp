// The gate's second driver (Review 09 section 3): the Classic Akai stage of a 1.0 recipe, exactly as the joint candidate writes it (its own editor
// commands), in the fallback builds 3e40c8d6 and 44b401ff, which can read such a recipe but not render it. Record: D69-B-AKAI-OLD-APPS.md.
//   make ROOT DATA CACHE            (this branch only) the library; the candidate also exports every edit, so its render cache is warm
//   render DB OUT                   (this branch only) what each edit sounds like for the candidate: "name|hash or refusal|stored ms|true ms"
//   drive STEP DB DATA CACHE OUT    one step on a copy, by the build's own code. run_akai.py runs it and compares
#include "common.h"

namespace {

using Cmds = std::vector<editor::Command>;
std::string first (const std::vector<std::string>& v) { return v.empty() ? std::string() : v[0]; }

std::string applyAll (editor::EditorDocument& d, const Cmds& cs)
{
    for (const auto& c : cs)
        if (const auto a = d.controller().apply (c); a.kind == editor::Applied::Kind::refused || a.kind == editor::Applied::Kind::unknown)
            return c.name + " " + c.text + ": " + (a.errors.empty() ? "unknown" : a.errors[0]);
    return {};
}

std::string exportEach (const fs::path& file, const fs::path& data, const fs::path& cache, const fs::path& out, db::Database& db)
{
    exp::ExportServiceConfig c;
    c.database = file; c.cacheRoot = cache; c.indexDir = data / "Render cache"; c.keptRoot = data / "Rendered"; c.appVersion = "compatibility gate";
    auto service = must (exp::ExportService::open (c), "open");
    std::vector<std::pair<std::string, std::vector<exp::ItemRef>>> scopes;
    std::vector<exp::ItemRef> all;
    for (auto& [id, name] : list (db, edits)) { scopes.push_back ({ name, { { exp::ItemRef::Kind::virtualSample, id } } }); all.push_back ({ exp::ItemRef::Kind::virtualSample, id }); }
    scopes.push_back ({ "all edits together", all });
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
    return {};
}

/** The markers as EditorHost::loadSlices() puts them in the session. */
void loadSlices (db::Database& db, editor::EditorDocument& d, std::int64_t id)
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

/** EditorHost::movedSlices() of both fallback builds, word for word where it decides. */
std::vector<virt::SliceVersion> movedSlices (db::Database& db, editor::EditorDocument& d, std::int64_t id)
{
    const auto stored = must (virt::sliceMarkers (db, id), "markers");
    const auto ids = d.controller().session().sliceIds();
    const auto recipes = d.controller().session().sliceRecipes();
    editor::RecipeStore store (db);
    std::vector<virt::SliceVersion> out;
    for (std::size_t i = 0; i < ids.size() && i < recipes.size(); ++i)
    {
        if (! ids[i]) continue;
        std::optional<std::int64_t> at;
        for (const auto& m : stored) if (m.sliceVirtualId == ids[i]) at = m.startFrame;
        if (! at) continue;
        auto q = db.prepare ("SELECT recipe_id, name FROM virtual_samples WHERE id = ?"); q.bind (1, *ids[i]);
        if (! q.step()) continue;
        const auto current = store.recipe (q.int64 (0));
        if (current && current->region.startFrame == recipes[i].region.startFrame && current->region.endFrame == recipes[i].region.endFrame) continue;
        std::printf ("taken for moved: \"%s\" (%s)\n", q.text (1).c_str(), current ? "another region" : current.error().message.c_str());
        out.push_back ({ *at, recipes[i] });
    }
    return out;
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
    auto sample = [&] (const std::string& n) { auto st = db->prepare ("SELECT id FROM sample_files WHERE filename = ?1"); st.bind (1, n); if (! st.step()) throw std::runtime_error ("no file " + n); return st.int64 (0); };
    auto edited = [&] (const std::string& f, const std::string& name, const Cmds& cs)
    {
        auto d = open (*db, sample (f), std::nullopt, true);
        if (! d.doc) throw std::runtime_error (d.error);
        if (auto why = applyAll (*d.doc, cs); ! why.empty()) throw std::runtime_error (name + ": " + why);
        return must (d.doc->saveAs (name), name).id;
    };
    auto version = [&] (std::int64_t id, const Cmds& cs)
    {
        auto d = open (*db, sourceOf (*db, id), id);
        if (! d.doc) throw std::runtime_error (d.error);
        if (auto why = applyAll (*d.doc, cs); ! why.empty()) throw std::runtime_error (why);
        (void) must (d.doc->save ("next"), "version");
    };
    const auto akai = [] (const std::vector<std::string>& sets) { Cmds c { { "time-mode", 3, 0, "", {} } }; for (auto& s : sets) c.push_back ({ "time-set", 0, 0, s, {} }); return c; };
    const Cmds classic = akai ({ "mode 0", "from 170", "to 140", "cycle 1000" }), revised = akai ({ "mode 1", "ratio 1.5", "cycle 500" }), hard = akai ({ "mode 2", "ratio 0.5", "cycle 250" });
    const Cmds off { { "time-mode", 5, 0, "", {} } };
    edited ("Kick_01.wav", "Kick plain", { { "gain", 0, 0, "-3", {} } });
    edited ("Amen_170.wav", "Amen Classic 140", classic);
    auto longFade = revised; longFade.push_back ({ "fade-out", 120000, 0, "linear", {} });       // longer than the sound was before the stretch (88,200)
    edited ("Think_136.wav", "Think Revised longer", longFade);
    auto pitched = hard; pitched.push_back ({ "pitch", 3, 0, "", {} });
    edited ("Reese_F.wav", "Reese Hard shorter", pitched);
    version (edited ("Think_136.wav", "Akai then plain", classic), off);
    version (edited ("Think_136.wav", "Plain then Akai", { { "gain", 0, 0, "-4", {} } }), classic);

    virt::Organiser o (*db);
    const virt::WriteGuard guard {};
    virt::RecipeStoreSlices slices;
    auto chop = [&] (const std::string& f, const std::string& name, const Cmds& cs, bool makeThem)
    {
        const auto id = edited (f, name, cs);
        std::vector<virt::SliceMarker> marks (3); marks[1].startFrame = 22050; marks[2].startFrame = 55125;
        must (virt::saveSliceMarkers (o, guard, id, marks), "markers");
        auto d = open (*db, sourceOf (*db, id), id);
        loadSlices (*db, *d.doc, id);
        if (makeThem) (void) must (virt::makeSlices (o, guard, slices, id, d.doc->controller().session().sliceRecipes()), "slices");
    };
    chop ("Funky_165.wav", "Funky chopped", { { "gain", 0, 0, "-1", {} } }, true);
    version (idOf (*db, "Funky chopped S02"), classic);                     // one slice of a plain break is stretched afterwards
    chop ("Amen_170.wav", "Amen chopped", classic, true);                   // the break itself is stretched: every slice is
    chop ("Reese_F.wav", "Reese to chop", classic, false);                  // markers only: the old app makes the slices

    auto node = [&] (virt::NodeKind k, const std::string& n, std::optional<virt::NodeId> parent = {}) { virt::NewNode x; x.kind = k; x.name = n; x.parent = parent; return must (o.create (x), n); };
    auto edit = [&] (const std::string& n) { return virt::ItemRef { virt::ItemRef::Kind::virtualSample, idOf (*db, n) }; };
    const auto group = node (virt::NodeKind::group, "Next Track");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Breaks", group), { { virt::ItemRef::Kind::sample, sample ("Think_136.wav") }, edit ("Kick plain"), edit ("Amen Classic 140"), edit ("Think Revised longer"),
                             edit ("Reese Hard shorter"), edit ("Akai then plain"), edit ("Plain then Akai") }), "items");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Drums", node (virt::NodeKind::packProject, "Gate Pack", group)), { edit ("Kick plain"), edit ("Amen Classic 140") }), "items");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Chops", group), { edit ("Funky chopped"), edit ("Funky chopped S01"), edit ("Funky chopped S02"), edit ("Amen chopped S02") }), "items");
    exportEach (file, data, cache, root.parent_path() / "exported by the candidate", *db);
    return 0;
}

int renderAll (const fs::path& file, const fs::path& out)
{
    auto db = db::openLibraryDatabase (file);
    std::ofstream o (out);
    editor::RecipeStore store (*db);
    for (auto& [id, name] : list (*db, edits))
    {
        const auto path = library::SamplePaths (*db).sample (sourceOf (*db, id)).path;
        auto info = must (editor::EditorDocument::sourceInfo (*db, sourceOf (*db, id), path), "source");
        auto decoded = must (editor::EditorDocument::decode (info), "decode");
        auto r = store.recipe (db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (id)));
        o << id << "|" << name << "|";
        if (! r) { o << "unreadable|||\n"; continue; }
        auto a = render::renderAudio (*decoded.pcm, *r);
        if (! a) { o << a.error().message << "||\n"; continue; }
        render::SourcePcm p; p.sampleRate = a->sampleRate;
        for (auto& c : a->channels) p.channels.emplace_back (c.begin(), c.end());
        o << render::pcmHash (p) << "|" << db->scalarInt ("SELECT out_duration_ms FROM virtual_samples WHERE id = " + std::to_string (id)) << "|"
          << std::llround ((double) a->frames() * 1000 / a->sampleRate) << "\n";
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
    auto each = [&] (const std::string& what, const Cmds& cs, bool save)
    {
        for (auto& [id, name] : list (*db, edits))
        {
            auto d = open (*db, sourceOf (*db, id), id);
            if (! d.doc) { say (what + name, false, d.error); continue; }
            Cmds mine = cs;
            for (auto& c : mine) if (c.name == "region") { c.a = d.doc->controller().recipe().region.startFrame; c.b = d.doc->controller().recipe().region.endFrame - 1000; }
            if (auto why = applyAll (*d.doc, mine); ! why.empty()) { say (what + name, false, why); continue; }
            if (save) { auto s = d.doc->save ("by the old build"); say (what + name, s.ok(), s ? "version " + std::to_string (s->seq) : s.error().message); }
        }
    };
    if (step == "open")
        for (auto& [id, name] : list (*db, edits))
        {
            auto d = open (*db, sourceOf (*db, id), id);
            if (! d.doc) { say (name, false, d.error); continue; }
            const auto v = d.doc->controller().view();
            say (name, true, v.timeOn ? "time section: on, mode " + std::to_string (v.timeMode) + ", \"" + v.timeUnavailable + "\"" : "time section: off");
            if (! v.refusals.empty()) std::printf ("    cannot be played: %s\n", first (v.refusals).c_str());
            std::printf ("    length shown %lld frames, stored %lld ms, modified %d\n", (long long) v.outputFrames, (long long) db->scalarInt ("SELECT out_duration_ms FROM virtual_samples WHERE id = " + std::to_string (id)), (int) v.modified);
        }
    else if (step == "play")          // A, and the keys on slices: EditorDocument::processedClip / renderAudio
        for (auto& [id, name] : list (*db, edits))
        {
            auto d = open (*db, sourceOf (*db, id), id);
            auto c = editor::EditorDocument::processedClip (d.doc->pcm(), d.doc->controller().recipe(), 48000, 1);
            say ("A of " + name, c.ok(), c ? "" : c.error().message);
        }
    else if (step == "save-as-is") each ("save ", {}, true);
    else if (step == "gain") each ("gain -7, save ", { { "gain", 0, 0, "-7", {} } }, true);
    else if (step == "crop") each ("crop, save ", { { "region", 0, 0, "", {} } }, true);
    else if (step == "fade") each ("fade out, save ", { { "fade-out", 4000, 0, "linear", {} } }, true);
    else if (step == "pitch") each ("pitch +12, save ", { { "pitch", 12, 0, "", {} } }, true);
    else if (step == "controls")     // the time section of the old app, one try each, nothing saved
    {
        const auto id = idOf (*db, "Amen Classic 140");
        for (const auto& c : Cmds { { "time-mode", 0, 0, "", {} }, { "time-mode", 3, 0, "", {} }, { "time-mode", 4, 0, "", {} }, { "stage", 0, 0, "5b", {} }, { "stage", 1, 0, "5b", {} }, { "time-mode", 5, 0, "", {} } })
        {
            auto d = open (*db, sourceOf (*db, id), id);
            const auto why = applyAll (*d.doc, { c });
            say (c.name + " " + std::to_string (c.a) + " " + c.text, why.empty(), why + (d.doc->controller().view().timeOn ? " (the stretch is still in the recipe)" : " (the stretch is out; Undo and the earlier version have it)"));
        }
    }
    else if (step == "off-undo")     // the one control that takes the stretch out, then Undo, then Save
    {
        const auto id = idOf (*db, "Amen Classic 140");
        auto d = open (*db, sourceOf (*db, id), id);
        say ("Off, Undo, Save", applyAll (*d.doc, { { "time-mode", 5, 0, "", {} }, { "undo", 0, 0, "", {} } }).empty() && d.doc->save().ok());
    }
    else if (step == "versions")
        for (const auto* n : { "Akai then plain", "Plain then Akai" })
            for (std::size_t i = 0; i < 2; ++i)
            {
                const auto id = idOf (*db, n);
                auto d = open (*db, sourceOf (*db, id), id);
                const auto seq = d.doc->versions()[i].seq;
                auto r = d.doc->openVersion (i);
                say (std::string (n) + ": open version " + std::to_string (seq), r.ok(), r ? (d.doc->controller().view().timeOn ? "with the stretch" : "without a stretch") : r.error().message);
                if (i == 0) { auto s = d.doc->save ("the older one again"); say ("save", s.ok(), s ? "version " + std::to_string (s->seq) : s.error().message); }
            }
    else if (step == "variation")
    {
        const auto id = idOf (*db, "Amen Classic 140");
        auto d = open (*db, sourceOf (*db, id), id);
        auto w = d.doc->saveAsVariation ("Variation by the old build"); say ("save as variation", w.ok(), w ? "" : w.error().message);
        auto v = d.doc->saveAs ("Saved by the old build"); say ("save as new", v.ok(), v ? "" : v.error().message);
    }
    else if (step == "slices" || step == "slices-edited" || step == "marker")     // Save of a chopped break: nothing edited; edited; a marker moved
        for (const auto* n : { "Funky chopped", "Amen chopped" })
        {
            const auto id = idOf (*db, n);
            auto d = open (*db, sourceOf (*db, id), id);
            loadSlices (*db, *d.doc, id);
            if (step == "slices-edited") (void) applyAll (*d.doc, { { "gain", 0, 0, "-9", {} } });
            if (step == "marker") if (auto why = applyAll (*d.doc, { { "slice-move", 22050, 24000, "", {} } }); ! why.empty()) throw std::runtime_error (why);
            const auto moved = movedSlices (*db, *d.doc, id);
            if (step == "slices-edited") { auto s = d.doc->save(); say (std::string ("save ") + n, s.ok(), s ? "" : s.error().message); }
            if (moved.empty()) { say (std::string (n) + ": no slice is taken for moved", true); continue; }
            virt::RecipeStoreSlices slices;
            auto r = virt::saveSliceVersions (o, guard, slices, id, moved, "slice marker moved in the editor");
            say ("new versions of " + std::to_string (moved.size()) + " slices of " + n, r.ok(), r ? "" : r.error().message);
        }
    else if (step == "make-slices")
        for (const auto* n : { "Reese to chop", "Funky chopped", "Amen chopped" })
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
        auto c = copier.independentCopy (*db, idOf (*db, "Amen Classic 140")); say ("copy Amen Classic 140", c.ok(), c ? "" : c.error().message);
        auto d = o.duplicate (nodeOf (*db, "Breaks")); say ("duplicate the folder Breaks", d.ok(), d ? "" : d.error().message);
    }
    else if (step == "export") exportEach (file, data, cache, out, *db);
    else if (step == "collection")
    {
        auto bytes = must (virt::exportCollection (o, nodeOf (*db, "Next Track"), {}), "export the collection");
        auto read = must (virt::readCollection (bytes), "read it back");
        auto plan = must (virt::planCollectionImport (o, read), "plan");
        virt::CollectionImportOptions io; io.iconFolder = out;
        auto done = virt::importCollection (o, plan, io); say ("collection out and in", done.ok(), done ? std::to_string (done->items) + " items" : done.error().message);
    }
    else if (step == "backup")
    {
        must (virt::writeBackupFile (o, out / "organisation.json", {}), "backup");
        auto b = must (virt::readBackupFile (out / "organisation.json"), "read");
        must (o.remove (nodeOf (*db, "Breaks")), "remove");
        auto plan = must (virt::planRestore (o, b), "plan");
        virt::RestoreOptions ro; ro.mode = virt::RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = out / "safety.json"; ro.iconFolder = out;
        auto r = virt::restore (o, plan, ro); say ("remove a folder and restore the backup", r.ok(), r ? std::to_string (r->items) + " items, " + std::to_string (r->pending) + " not found" : r.error().message);
    }
    else if (step == "undo")
    {
        int undone = 0, redone = 0;
        while (o.canUndo()) { auto r = o.undo(); if (! r) { say ("undo step " + std::to_string (undone + 1), false, r.error().message); break; } ++undone; }
        while (o.canRedo()) { auto r = o.redo(); if (! r) { say ("redo step " + std::to_string (redone + 1), false, r.error().message); break; } ++redone; }
        say ("undo and redo", undone == redone, std::to_string (undone) + " undone, " + std::to_string (redone) + " redone");
    }
    else if (step == "trash")
    {
        auto r = virt::moveVirtualSamplesToRecentlyDeleted (o, guard, { idOf (*db, "Amen Classic 140"), idOf (*db, "Funky chopped S02") }); say ("to Recently deleted", r.ok(), r ? "" : r.error().message);
        auto u = o.undo(); say ("undo that", u.ok(), u ? "" : u.error().message);
    }
    else if (step == "rows")
    {
#if __has_include("sv/editor/SaveAndAdd.h")
        for (const auto* n : { "Breaks", "Chops" })
            for (const auto& row : must (editor::folderRows (*db, nodeOf (*db, n)), "rows")) say (std::string (n) + ": " + row.name, row.problem.empty(), row.recipeText + (row.problem.empty() ? "" : " | " + row.problem));
#else
        std::puts ("this build has no such list");
#endif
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
    std::fprintf (stderr, "usage: see the head of akai.cpp\n");
    return 2;
}
