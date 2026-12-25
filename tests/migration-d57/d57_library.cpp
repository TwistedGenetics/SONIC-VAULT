// D-57 section 9: one source, compiled against the owner's build (36039673) and against the corrective build. It calls only the functions
// that the application's own commands call; the application itself (its normal start) is run beside it by run.py.
//   make ROOT DATA CACHE      registers, scans and edits a library as a person would (old build only)
//   lists DB                  what every smart folder and saved search lists, in order
//   export DB DATA CACHE OUT  exports every edited sample and three originals through ExportService, as the app does
//   note DB                   what becomes of the note of a file after: root note set by the person, names updated, root note reset
//   newer DB                  saves one search with an exact text (query version 3; new build only)
#include "sv/contracts/Render.h"
#include "sv/db/Database.h"
#include "sv/editor/RecipeStore.h"
#include "sv/export/ExportService.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/NameParser.h"
#include "sv/library/Stages.h"
#include "sv/recipe/Recipe.h"
#include "sv/search/SmartQuery.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/Slices.h"
#include "sv/virtual/VirtualSamples.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string>

namespace fs = std::filesystem;
using namespace sv;
namespace {
template <typename T> T must (Result<T> r, const std::string& what) { if (! r) throw std::runtime_error (what + ": " + r.error().code + " " + r.error().message); return std::move (*r); }
void must (Result<void> r, const std::string& what) { if (! r) throw std::runtime_error (what + ": " + r.error().code + " " + r.error().message); }

struct Made
{
    db::Database& db;
    std::int64_t id (const std::string& name)
    {
        auto st = db.prepare ("SELECT id FROM sample_files WHERE filename = ?1 ORDER BY id"); st.bind (1, name);
        if (! st.step()) throw std::runtime_error ("no file " + name);
        return st.int64 (0);
    }
    std::int64_t taxon (const std::string& slug)
    {
        auto st = db.prepare ("SELECT id FROM taxonomy WHERE slug = ?1"); st.bind (1, slug);
        if (! st.step()) throw std::runtime_error ("no category " + slug);
        return st.int64 (0);
    }
    recipe::Recipe neutral (std::int64_t sample)
    {
        auto st = db.prepare ("SELECT uuid, lower(hex(audio_hash)), sample_rate, channels, frames FROM sample_files WHERE id = ?1"); st.bind (1, sample); st.step();
        return recipe::makeNeutral ({ st.text (0), contracts::hashText (st.text (1)), st.int64 (2), st.int64 (3), st.int64 (4) });
    }
    std::int64_t edit (const std::string& file, const std::string& name, const std::function<void (recipe::Recipe&)>& f)
    {
        const auto s = id (file);
        auto r = neutral (s);
        f (r);
        return must (editor::RecipeStore (db).create (s, name, r), name).id;
    }
};

int make (const fs::path& root, const fs::path& data, const fs::path& cache)
{
    fs::create_directories (data); fs::create_directories (cache);
    const auto file = data / "library.sqlite";
    {
        auto db = db::openLibraryDatabase (file);
        library::registerLibrary (*db, root / "Samples", "My samples");
        library::registerLibrary (*db, root / "Drive" / "Old Drive", "Old drive");
        library::registerLibrary (*db, root / "Disabled Set", "Asleep");
    }
    {
        library::ScanOptions o; o.peaksDatabase = cache / "peaks.sqlite"; o.suggestions = true; o.reason = "D-57 evidence: first scan";
        library::Scanner s (file, o); s.start(); s.wait();
        if (! s.lastError().empty()) throw std::runtime_error (s.lastError());
    }
    auto db = db::openLibraryDatabase (file);
    Made m { *db };
    // ---- the person's own values
    const char* rated[] = { "Amun Re FX_01.wav", "Amen_170.wav", "808_Bass_01_F.wav", "Vocal chop FX_01.wav", "Kick 01.wav", "Offline FX_03.wav", "Asleep FX_1.wav" };
    for (int i = 0; i < 7; ++i) library::setRating (*db, m.id (rated[i]), 1 + i % 5);
    for (auto* n : { "Amun Re FX_01.wav", "Amen_170.wav", "Offline 808_Bass_03_D.wav" }) library::setFavourite (*db, m.id (n), true);
    library::setNotes (*db, m.id ("Amun Re FX_02.wav"), "intro sweep, not a voice");
    library::setNotes (*db, m.id ("Offline Vox FX.wav"), "on the old drive");
    for (auto* n : { "Amen_170.wav", "Think 168 BPM.wav", "Riser FX 03.wav", "Offline FX_03.wav" }) library::addTag (*db, m.id (n), "jungle set");
    library::addTag (*db, m.id ("Amen_170.wav"), "classic"); library::addTag (*db, m.id ("Kick 01.wav"), "taken away"); library::removeTag (*db, m.id ("Kick 01.wav"), "taken away");
    library::setUserPrimaryCategory (*db, m.id ("Mine is a voice FX_04.wav"), m.taxon ("vocals.fx"));      // the person says: a vocal effect
    library::setUserPrimaryCategory (*db, m.id ("Offline FX_05.wav"), m.taxon ("vocals.fx"));
    library::setUserPrimaryCategory (*db, m.id ("Sub E.wav"), m.taxon ("bass.reese"));
    library::rejectLabel (*db, m.id ("Rejected FX_05.wav"), m.taxon ("vocals.fx"));
    library::rejectLabel (*db, m.id ("Rejected FX_05.wav"), m.taxon ("fx"));
    library::rejectLabel (*db, m.id ("Offline FX_06.wav"), m.taxon ("fx"));
    library::clearUserCategory (*db, m.id ("Cleared FX_06.wav"));
    library::setUserAttribute (*db, m.id ("808_Bass_01_F.wav"), "root_note", 29.0, std::nullopt, true);    // F1, locked
    library::setUserAttribute (*db, m.id ("Amen_170.wav"), "bpm", 172.0, std::nullopt, false);
    library::setUserAttribute (*db, m.id ("Dark_Pad_Am.wav"), "key", std::nullopt, std::string ("C minor"), true);
    library::setUserAttribute (*db, m.id ("Offline 808_Bass_03_D.wav"), "root_note", 38.0, std::nullopt, false);
    library::clearUserAttribute (*db, m.id ("808_Bass_02_G.wav"), "root_note");
    library::clearUserAttribute (*db, m.id ("Think 168 BPM.wav"), "bpm");
    library::setUserAttribute (*db, m.id ("Reese_Bass_F#_174.wav"), "bpm", 160.0, std::nullopt, false); library::resetUserAttribute (*db, m.id ("Reese_Bass_F#_174.wav"), "bpm", false);
    library::setUserContentType (*db, m.id ("Female Vocal Phrase Am.wav"), std::string ("loop"));
    library::acknowledgeWarning (*db, m.id ("Clipped Snare.wav"), "clipping", "intentional", "features/1.1.0");
    {   // every ninth generated file has something of the person's, so the name update meets it throughout
        std::vector<std::int64_t> ids; auto st = db->prepare ("SELECT id FROM sample_files WHERE rel_path LIKE '%/Bulk/%' ORDER BY id"); while (st.step()) ids.push_back (st.int64 (0));
        db::Transaction t (*db);
        for (std::size_t i = 0; i < ids.size(); i += 9)
            switch ((i / 9) % 5)
            {
                case 0: library::setRating (*db, ids[i], 1 + (int) (i % 5)); break;
                case 1: library::setUserPrimaryCategory (*db, ids[i], m.taxon ("vocals.fx")); break;
                case 2: library::rejectLabel (*db, ids[i], m.taxon ("vocals.fx")); break;
                case 3: library::clearUserAttribute (*db, ids[i], "root_note"); break;
                default: library::clearUserCategory (*db, ids[i]); break;
            }
        t.commit();
    }
    // ---- derived notes frozen by the owner's build (SV-ENG-010), made with the calls of its commands: a root note is set, then another field of
    // the file is reset, which reads its names again. After that: one root note reset, one changed, one left. The fourth has no note in its name.
    const char* frozen[] = { "808_Bass_0006_F.wav", "808_Bass_0010_F.wav", "808_Bass_0014_F.wav", "Riser FX 03.wav" };
    for (auto* n : frozen) { library::setUserAttribute (*db, m.id (n), "root_note", 31.0, std::nullopt, false); library::resetUserAttribute (*db, m.id (n), "key", false); }
    library::resetUserAttribute (*db, m.id (frozen[0]), "root_note", false);
    library::setUserAttribute (*db, m.id (frozen[1]), "root_note", 33.0, std::nullopt, false);
    library::resetUserAttribute (*db, m.id (frozen[3]), "root_note", false);
    // ---- edits, versions, markers, slices
    editor::RecipeStore store (*db);
    const auto reversed = m.edit ("Kick 01.wav", "Kick reversed", [] (auto& r) { r.region.reverse = true; r.level.gainDb = -3; });
    { auto r = must (store.recipe (must (store.virtualSample (reversed), "v").recipeId), "recipe"); r.level.gainDb = -6; must (store.save (reversed, r, "quieter"), "save"); }
    const auto looped = m.edit ("Dark_Pad_Am.wav", "Pad looped", [] (auto& r) { r.region.startFrame = 1000; r.region.endFrame = 80000; r.loop.enabled = true; r.loop.startFrame = 20000; r.loop.endFrame = 60000; r.loop.mode = recipe::LoopMode::forward; });
    const auto rooted = m.edit ("Sub E.wav", "Sub up a fifth", [] (auto& r) { r.pitch.transposeSemitones = 7; r.pitch.rootNote = recipe::Nullable<recipe::RootNote>::of ({ 28, recipe::RootSource::user }); });
    const auto wide = m.edit ("Reese_Bass_F#_174.wav", "Reese wide", [] (auto& r)
    {
        recipe::Effect e; e.id = "00000000-0000-4000-8000-0000000000d5"; e.algorithm = "tg.width/1"; e.params = recipe::StereoWidthParams { 1.5, std::nullopt };
        r.effects.push_back (e); r.envelope.fadeOut.frames = 4000;
    });
    const auto chopped = m.edit ("Amen_170.wav", "Amen chopped", [] (auto&) {});
    const auto binned = m.edit ("Think 168 BPM.wav", "Think idea", [] (auto& r) { r.region.endFrame = 20000; });
    const auto offline = m.edit ("Offline FX_03.wav", "Offline edit", [] (auto& r) { r.level.gainDb = 2; });
    virt::Organiser o (*db);
    virt::RecipeStoreCopier copier; o.setVirtualSampleCopier (&copier);
    const virt::WriteGuard guard {};
    { virt::VirtualSampleEdit e; e.rating = std::optional<int> (4); e.favourite = true; e.notes = std::optional<std::string> ("the loop is right"); must (virt::editVirtualSample (o, guard, looped, e), "edit"); }
    std::vector<virt::SliceMarker> marks (3); marks[1].startFrame = 11025; marks[1].detector = "beat_grid"; marks[2].startFrame = 40000;
    must (virt::saveSliceMarkers (o, guard, chopped, marks), "markers");
    {
        std::vector<recipe::Recipe> rs; const auto src = m.id ("Amen_170.wav"); const auto whole = m.neutral (src);
        const std::int64_t at[] = { 0, 11025, 40000, whole.source.frames };
        for (int i = 0; i < 3; ++i) { auto r = whole; r.region.startFrame = at[i]; r.region.endFrame = at[i + 1]; rs.push_back (r); }
        virt::RecipeStoreSlices slices; (void) must (virt::makeSlices (o, guard, slices, chopped, rs), "slices");
    }
    // ---- collections, smart folders, saved searches
    auto node = [&] (virt::NodeKind k, const std::string& n, std::optional<virt::NodeId> parent = {}) { virt::NewNode x; x.kind = k; x.name = n; x.parent = parent; return must (o.create (x), n); };
    auto orig = [&] (const std::string& n) { return virt::ItemRef { virt::ItemRef::Kind::sample, m.id (n) }; };
    auto made = [&] (std::int64_t v) { return virt::ItemRef { virt::ItemRef::Kind::virtualSample, v }; };
    const auto group = node (virt::NodeKind::group, "My projects");
    const auto set = node (virt::NodeKind::collection, "Dark set", group);
    (void) must (o.addItems (set, { orig ("Think 168 BPM.wav"), orig ("Amun Re FX_01.wav"), made (looped), orig ("Offline FX_03.wav"), made (binned), made (offline) }), "items");
    must (o.setColour (set, "#33B9A9"), "colour"); { auto icon = o.builtinIcon ("category.drums"); if (! icon) throw std::runtime_error ("icon"); must (o.setIcon (set, *icon), "icon"); } must (o.setDescription (set, std::string ("for the rollers mix")), "description");
    const auto pack = node (virt::NodeKind::packProject, "TG Pack 1", group);
    const auto folder = node (virt::NodeKind::folder, "Bass", pack);
    (void) must (o.addItems (folder, { orig ("808_Bass_01_F.wav"), made (rooted), made (wide), made (reversed) }), "items");
    auto text = [] (const std::string& t) { search::SmartQuery q; q.text = t; return q; };
    auto smart = [&] (const std::string& n, const search::SmartQuery& q) { (void) must (o.createSmartFolder (n, group, q), n); };
    { search::SmartQuery q; q.categories = { "vocals.fx" }; smart ("Vocal effects", q); }
    { search::SmartQuery q; q.categories = { "fx" }; smart ("Sound effects", q); }
    { search::SmartQuery q; q.text = "breaks"; q.bpmMin = 165; q.bpmMax = 180; smart ("Breaks 165-180", q); }
    { search::SmartQuery q; q.categories = { "bass.reese" }; q.pitchClass = 5; q.match = search::SmartQuery::Match::any; smart ("Reese or F", q); }
    { search::SmartQuery q; q.minRating = 3; q.sort = search::Query::Sort::rating; q.descending = true; smart ("Three stars and up", q); }
    { search::SmartQuery q; q.favouritesOnly = true; smart ("Favourites", q); }
    { search::SmartQuery q; q.duplicatesOnly = true; smart ("Duplicates", q); }
    smart ("Name with a note in it", text ("808_Bass_01_F")); smart ("Name with a number in it", text ("Test123"));
    for (auto* t : { "bass F", "amen 170", "vocal fx", "808_Bass_01_F", "Test123" }) (void) must (o.saveSearch (std::string ("Saved: ") + t, text (t)), t);
    must (virt::moveVirtualSamplesToRecentlyDeleted (o, guard, { binned }), "bin");
    {   // the answer "not a duplicate", with the statement LibrarySimilarity.cpp uses
        db->exec ("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at)"
                  " SELECT min(a.audio_hash, b.audio_hash), max(a.audio_hash, b.audio_hash), 'not_duplicate', 'near-duplicate/1.0', 0.9, '2026-12-20T10:00:00.000Z'"
                  " FROM sample_files a, sample_files b WHERE a.filename = '808_Bass_01_F.wav' AND b.filename = '808_Bass_02_G.wav'");
    }
    library::setLibraryEnabled (*db, db->scalarInt ("SELECT id FROM libraries WHERE name = 'Asleep'"), false);
    std::printf ("made: %lld files\n", (long long) db->scalarInt ("SELECT count(*) FROM sample_files"));
    return 0;
}

int lists (const fs::path& file)
{
    auto db = db::openLibraryDatabase (file);
    const auto vocab = library::Vocabulary::load (*db);
    search::Engine engine (*db, vocab);
    auto st = db->prepare ("SELECT CASE WHEN node_id IS NULL THEN 'search: ' ELSE 'folder: ' END || name, query_json FROM saved_queries ORDER BY 1");
    std::vector<std::pair<std::string, std::string>> all;
    while (st.step()) all.emplace_back (st.text (0), st.text (1));
    for (auto& [name, json] : all)
    {
        const auto p = search::parseSmartQuery (json);
        if (! p.query) { std::printf ("%s\tREFUSED\t%s\n", name.c_str(), p.error.c_str()); continue; }
        const auto c = search::compile (*p.query, *db, vocab);
        if (! c.ok()) { std::printf ("%s\tPROBLEM\t%s\n", name.c_str(), c.problems[0].c_str()); continue; }
        const auto ids = search::resultIds (engine, c);
        std::printf ("%s\tCOUNT\t%zu\n", name.c_str(), ids.size());
        for (auto id : ids)
            std::printf ("%s\tROW\t%s\n", name.c_str(), db->scalarText ("SELECT l.name || '/' || s.rel_path FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE s.id = " + std::to_string (id)).c_str());
    }
    return 0;
}

int exportAll (const fs::path& file, const fs::path& data, const fs::path& cache, const fs::path& out)
{
    fs::create_directories (out);
    exp::ExportServiceConfig c;
    c.database = file; c.cacheRoot = cache; c.indexDir = data / "Render cache"; c.keptRoot = data / "Rendered"; c.appVersion = "D-57 evidence";   // as ExportHost::configFor
    auto service = must (exp::ExportService::open (c), "open");
    auto db = db::openLibraryDatabase (file);
    Made m { *db };
    std::vector<exp::ItemRef> items;
    // the edit of an offline source is left out: it cannot be rendered by either build
    auto st = db->prepare ("SELECT v.id, v.name FROM virtual_samples v JOIN sample_files s ON s.id = v.source_sample_id JOIN libraries l ON l.id = s.library_id WHERE v.trashed_at IS NULL AND l.name = 'My samples' ORDER BY v.id");
    while (st.step()) items.push_back ({ exp::ItemRef::Kind::virtualSample, st.int64 (0) });
    for (auto* n : { "Looped Drone C3.wav", "Kick 01.wav", "808_Bass_01_F.wav" }) items.push_back ({ exp::ItemRef::Kind::sample, m.id (n) });
    // one item a job, so that the count of renders says which sounds came from the cache
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        exp::ExportScope scope; scope.items = { items[i] }; scope.label = "item " + std::to_string (100 + i);
        exp::ExportOptions o; o.destination = out;
        const auto p = must (service->prepare (scope, o), "prepare");
        if (! p.canExport()) { std::printf ("%s\tBLOCKED\t%s\n", scope.label.c_str(), p.blockers[0].c_str()); continue; }
        contracts::CancelToken cancel; exp::ExportProgress progress;
        const auto r = must (service->run (p, cancel, progress), "run");
        std::printf ("%s\t%s\trenders %d of %zu\tverified %d\t%s\n", scope.label.c_str(), p.plan.items[0].fileName.c_str(), r.renders, p.renders, (int) r.verify.passed(),
                     (r.recordError + r.mirrorError).c_str());
    }
    return 0;
}

int note (const fs::path& file)
{
    auto db = db::openLibraryDatabase (file);
    Made m { *db };
    const auto id = m.id ("808_Bass_0002_F.wav");      // its name says F (5); no root note is established
    const auto vocab = library::Vocabulary::load (*db);
    auto show = [&] (const char* when)
    {
        auto st = db->prepare ("SELECT attr_key, value_num, source FROM sample_attributes WHERE sample_id = ?1 AND attr_key IN ('pitch_class', 'root_note') ORDER BY 1"); st.bind (1, id);
        std::printf ("%s:", when);
        while (st.step()) std::printf (" %s=%g (%s)", st.text (0).c_str(), st.real (1), st.text (2).c_str());
        search::Engine engine (*db, vocab);
        for (int pc : { 5, 7 })
        {
            search::SmartQuery q; q.pitchClass = pc;
            const auto ids = search::resultIds (engine, search::compile (q, *db, vocab));
            std::printf ("; found under note %s: %s", pc == 5 ? "F" : "G", std::find (ids.begin(), ids.end(), id) != ids.end() ? "yes" : "no");
        }
        std::printf ("\n");
    };
    library::MetadataFilter one; one.sampleId = id; one.force = true;
    show ("as found");
    library::setUserAttribute (*db, id, "root_note", 31.0, std::nullopt, false); show ("root note set to G1");
    (void) library::updateMetadata (*db, one, false); show ("names updated");
    library::resetUserAttribute (*db, id, "root_note", false); show ("root note reset to automatic");
    (void) library::updateMetadata (*db, one, false); show ("names updated again");
    return 0;
}

int newer ([[maybe_unused]] const fs::path& file)
{
#ifdef D57_NEW
    auto db = db::openLibraryDatabase (file);
    virt::Organiser o (*db);
    search::SmartQuery q; q.text = "Test123"; q.textExact = true;
    (void) must (o.saveSearch ("Exact Test123", q), "save");
    std::printf ("%s\n", db->scalarText ("SELECT query_json FROM saved_queries WHERE name = 'Exact Test123'").c_str());
    return 0;
#else
    return 2;
#endif
}
} // namespace

int main (int argc, char** argv)
{
    const std::string c = argc > 1 ? argv[1] : "";
    try
    {
        if (c == "make" && argc == 5) return make (argv[2], argv[3], argv[4]);
        if (c == "lists" && argc == 3) return lists (argv[2]);
        if (c == "export" && argc == 6) return exportAll (argv[2], argv[3], argv[4], argv[5]);
        if (c == "note" && argc == 3) return note (argv[2]);
        if (c == "newer" && argc == 3) return newer (argv[2]);
    }
    catch (const std::exception& e) { std::fprintf (stderr, "%s: %s\n", c.c_str(), e.what()); return 1; }
    std::fprintf (stderr, "usage: see the head of d57_library.cpp\n");
    return 2;
}
