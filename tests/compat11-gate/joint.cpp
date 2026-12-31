// The gate's third driver (Review 13, D-74 A): a library written by the joint candidate (renderer identity 0.3.1, manual tags and labels, dividers with
// folders, versions, slices, kept and cached renders) in the hands of an older build, above all 480edb50, the one the owner has. The older build's own
// code does what its app does. run_joint.py runs it and compares.
//   make ROOT DATA CACHE            the library (this branch only)
//   drive STEP DB DATA CACHE OUT    one step on a copy
//   render DB OUT                   what each edit sounds like (this branch only)
#include "common.h"
#include "sv/library/Edits.h"

namespace {

std::int64_t fileOf (db::Database& db, const std::string& n)
{
    auto st = db.prepare ("SELECT id FROM sample_files WHERE filename = ?1"); st.bind (1, n);
    if (! st.step()) throw std::runtime_error ("no file " + n);
    return st.int64 (0);
}

void apply (editor::EditorDocument& d, const std::vector<editor::Command>& cs)
{
    for (const auto& c : cs)
        if (const auto a = d.controller().apply (c); a.kind == editor::Applied::Kind::refused || a.kind == editor::Applied::Kind::unknown)
            throw std::runtime_error (c.name + ": " + (a.errors.empty() ? "unknown" : a.errors[0]));
}

std::unique_ptr<exp::ExportService> service (const fs::path& file, const fs::path& data, const fs::path& cache)
{
    exp::ExportServiceConfig c;
    c.database = file; c.cacheRoot = cache; c.indexDir = data / "Render cache"; c.keptRoot = data / "Rendered"; c.appVersion = "compatibility gate";
    return must (exp::ExportService::open (c), "open");
}

/** Every edit as a pack of its own, as it is and at 48 kHz. */
void exportEach (exp::ExportService& s, db::Database& db, const fs::path& out)
{
    for (const double rate : { 0.0, 48000.0 })
        for (auto& [id, name] : list (db, edits))
        {
            exp::ExportScope scope; scope.items = { { exp::ItemRef::Kind::virtualSample, id } }; scope.label = name + (rate > 0 ? " 48k" : "");
            exp::ExportOptions op; op.destination = out;
            if (rate > 0) { op.settings.audio.mode = exp::AudioTarget::Mode::convert; op.settings.audio.sampleRate = rate; op.settings.audio.bitDepth = 16; }
            const auto p = must (s.prepare (scope, op), "prepare");
            if (! p.canExport()) { say ("export " + scope.label, false, p.blockers[0]); continue; }
            contracts::CancelToken cancel; exp::ExportProgress progress;
            auto r = s.run (p, cancel, progress);
            say ("export " + scope.label, r.ok() && r->report.state == exp::JobState::completed, r ? "renders " + std::to_string (r->renders) : r.error().message);
        }
}

void scan (const fs::path& file, const fs::path& cache, bool full)
{
    library::ScanOptions o; o.peaksDatabase = cache / "peaks.sqlite"; o.suggestions = true; o.full = full; o.reason = "compatibility gate";
    library::Scanner s (file, o); s.start(); s.wait();
    if (! s.lastError().empty()) throw std::runtime_error (s.lastError());
    std::printf ("scan: %lld analysed, %lld failed\n", (long long) s.progress().analysed.load(), (long long) s.progress().failed.load());
}

#ifdef SV_GATE_NEW
int make (const fs::path& root, const fs::path& data, const fs::path& cache)
{
    fs::create_directories (root); fs::create_directories (data); fs::create_directories (cache);
    int seed = 40;
    for (const auto* n : { "Amen_170.wav", "Think_136.wav", "Funky_165.wav", "Kick_01.wav", "Reese_F.wav" }) writeBreak (root / n, ++seed);
    const auto file = data / "library.sqlite";
    { auto db = db::openLibraryDatabase (file); library::registerLibrary (*db, root, "Gate samples"); }
    scan (file, cache, false);
    auto db = db::openLibraryDatabase (file);
    // What a person set by hand, on originals.
    library::addTag (*db, fileOf (*db, "Amen_170.wav"), "ragga set"); library::addTag (*db, fileOf (*db, "Amen_170.wav"), "Tür & Öl");
    library::addTag (*db, fileOf (*db, "Reese_F.wav"), "ragga set");
    library::setRating (*db, fileOf (*db, "Think_136.wav"), 4); library::setFavourite (*db, fileOf (*db, "Reese_F.wav"), true);
    library::setNotes (*db, fileOf (*db, "Kick_01.wav"), "from the old sampler");
    library::setUserAttribute (*db, fileOf (*db, "Reese_F.wav"), "root_note", 29.0, std::nullopt, true);
    library::setUserAttribute (*db, fileOf (*db, "Think_136.wav"), "bpm", 137.0, std::nullopt, false);
    library::setUserPrimaryCategory (*db, fileOf (*db, "Kick_01.wav"), db->scalarInt ("SELECT id FROM taxonomy WHERE kind = 'category' AND slug = 'bass'"));
    library::rejectLabel (*db, fileOf (*db, "Funky_165.wav"), db->scalarInt ("SELECT id FROM taxonomy WHERE kind = 'category' AND slug = 'loop.break'"));

    auto edited = [&] (const std::string& f, const std::string& name, const std::vector<editor::Command>& cs)
    { auto d = open (*db, fileOf (*db, f), std::nullopt, true); if (! d.doc) throw std::runtime_error (d.error); apply (*d.doc, cs); return must (d.doc->saveAs (name), name).id; };
    const std::vector<editor::Command> akai { { "time-mode", 3, 0, "", {} }, { "time-set", 0, 0, "mode 1", {} }, { "time-set", 0, 0, "ratio 1.5", {} }, { "time-set", 0, 0, "cycle 500", {} } };
    auto pitchedAkai = akai; pitchedAkai.push_back ({ "pitch", -5, 0, "", {} });
    edited ("Kick_01.wav", "Kick quieter", { { "gain", 0, 0, "-3", {} } });
    edited ("Reese_F.wav", "Reese up 7", { { "pitch", 7, 0, "", {} } });
    edited ("Amen_170.wav", "Amen Revised", akai);
    edited ("Amen_170.wav", "Amen down 5, Revised", pitchedAkai);
    const auto two = edited ("Think_136.wav", "Think, two versions", { { "gain", 0, 0, "-4", {} } });
    { auto d = open (*db, sourceOf (*db, two), two); apply (*d.doc, { { "pitch", 3, 0, "", {} } }); (void) must (d.doc->save ("up 3"), "version"); }
    virt::Organiser o (*db);
    const virt::WriteGuard guard {};
    const auto chopped = edited ("Funky_165.wav", "Funky chopped", { { "pitch", 2, 0, "", {} } });
    std::vector<virt::SliceMarker> marks (3); marks[1].startFrame = 22050; marks[2].startFrame = 55125;
    must (virt::saveSliceMarkers (o, guard, chopped, marks), "markers");
    { auto d = open (*db, sourceOf (*db, chopped), chopped); loadSlices (*db, *d.doc, chopped); virt::RecipeStoreSlices slices; (void) must (virt::makeSlices (o, guard, slices, chopped, d.doc->controller().session().sliceRecipes()), "slices"); }

    auto node = [&] (virt::NodeKind k, const std::string& n, std::optional<virt::NodeId> parent = {}) { virt::NewNode x; x.kind = k; x.name = n; x.parent = parent; return must (o.create (x), n); };
    auto edit = [&] (const std::string& n) { return virt::ItemRef { virt::ItemRef::Kind::virtualSample, idOf (*db, n) }; };
    const auto next = node (virt::NodeKind::group, "Next Track"), old = node (virt::NodeKind::group, "Finished");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Breaks", next), { { virt::ItemRef::Kind::sample, fileOf (*db, "Amen_170.wav") }, edit ("Amen Revised"), edit ("Amen down 5, Revised"), edit ("Think, two versions") }), "items");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Basses", next), { edit ("Reese up 7"), { virt::ItemRef::Kind::sample, fileOf (*db, "Reese_F.wav") } }), "items");
    (void) must (o.addItems (node (virt::NodeKind::folder, "Chops", old), { edit ("Funky chopped"), edit ("Funky chopped S01"), edit ("Funky chopped S02") }), "items");

    // Its renders: disposable ones by exports, one kept as a drag leaves it.
    auto s = service (file, data, cache);
    exportEach (*s, *db, root.parent_path() / "exported by the candidate");
    int keyed = 0;
    const auto all = s->renderStore().indexed();
    for (const auto& e : all)
        if (e.entry.key.rendererVersion == "0.3.1" && e.entry.area == contracts::CacheArea::cache)
        {
            ++keyed;
            if (keyed == 1) (void) must (s->renderStore().acquire (e.entry.key, contracts::CacheArea::kept, { contracts::PinOwner::Kind::exportJob, "a drag" }, {}), "keep");
        }
    std::printf ("made: %lld edits, %lld recipes, not 1.0: %lld; renders %zu, of them 0.3.1: %d\n", (long long) db->scalarInt ("SELECT count(*) FROM virtual_samples"), (long long) db->scalarInt ("SELECT count(*) FROM recipes"),
                 (long long) db->scalarInt ("SELECT count(*) FROM recipes WHERE schema_version <> '1.0.0'"), all.size(), keyed);
    return keyed == 0 ? 1 : 0;
}
#endif

int drive (const std::string& step, const fs::path& file, const fs::path& data, const fs::path& cache, const fs::path& out)
{
    fs::create_directories (out);
    auto db = db::openLibraryDatabase (file);
    virt::Organiser o (*db);
    const virt::WriteGuard guard {};
    if (step == "open")
        for (auto& [id, name] : list (*db, edits))
        {
            auto d = open (*db, sourceOf (*db, id), id);
            say ("open " + name, d.doc != nullptr, d.doc ? d.doc->titleDetail() : d.error);
            if (! d.doc) continue;
            auto c = editor::EditorDocument::processedClip (d.doc->pcm(), d.doc->controller().recipe(), 48000, 1);
            say ("play " + name, c.ok(), c ? "" : c.error().message);
        }
    else if (step == "versions")
    {
        const auto id = idOf (*db, "Think, two versions");
        auto d = open (*db, sourceOf (*db, id), id);
        for (std::size_t i = 0; i < d.doc->versions().size(); ++i) { auto r = d.doc->openVersion (i); say ("open version " + std::to_string (d.doc->versions()[i].seq), r.ok(), r ? "" : r.error().message); }
    }
    else if (step == "export") { auto s = service (file, data, cache); exportEach (*s, *db, out); }
    else if (step == "save")            // a gain on every edit that is no slice
        for (auto& [id, name] : list (*db, edits))
        {
            if (name.rfind ("Funky chopped S", 0) == 0) continue;
            auto d = open (*db, sourceOf (*db, id), id);
            if (! d.doc) { say ("save " + name, false, d.error); continue; }
            apply (*d.doc, { { "gain", 0, 0, "-7", {} } });
            auto s = d.doc->save ("by the older build"); say ("save " + name, s.ok(), s ? "version " + std::to_string (s->seq) : s.error().message);
        }
    else if (step == "slices")          // Save of the chopped break, unedited
    {
        const auto id = idOf (*db, "Funky chopped");
        auto d = open (*db, sourceOf (*db, id), id);
        loadSlices (*db, *d.doc, id);
        say ("no slice is taken for moved", movedSlices (*db, *d.doc, id).empty());
    }
    else if (step == "tags")
    {
        library::addTag (*db, fileOf (*db, "Kick_01.wav"), "added by the older build");
        library::setRating (*db, fileOf (*db, "Kick_01.wav"), 2);
        say ("a tag and a rating", true);
    }
    else if (step == "groups")
    {
        virt::NewNode x; x.kind = virt::NodeKind::folder; x.name = "By the older build"; x.parent = nodeOf (*db, "Next Track");
        const auto n = must (o.create (x), "folder");
        (void) must (o.addItems (n, { { virt::ItemRef::Kind::virtualSample, idOf (*db, "Reese up 7") } }), "items");
        say ("a folder in the divider, with an item", true);
        int undone = 0; while (undone < 2 && o.canUndo()) { must (o.undo(), "undo"); ++undone; }
        say ("undo both", undone == 2);
    }
    else if (step == "scan") scan (file, cache, false);
    else if (step == "scan-full") scan (file, cache, true);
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
    std::fprintf (stderr, "usage: see the head of joint.cpp\n");
    return 2;
}
