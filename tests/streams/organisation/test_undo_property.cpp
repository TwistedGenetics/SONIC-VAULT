#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/Slices.h"
#include "sv/virtual/VirtualSamples.h"
#include "sv/library/Library.h"
#include <cstdlib>
#include <deque>
#include <map>
#include <random>
#include <set>

using namespace sv::virt;
namespace fs = std::filesystem;

// Undo and redo as a property (Stream 1, D-53 item P1-4; the design is Stream B's, docs/streams/B-checkpoint-2026-12-22.md).
//
// A real library per sequence: audio files on disk, registered and scanned by the real scanner, the database opened as
// the application opens it, at the newest schema. A seeded random sequence of every organisation command the
// application has, valid and invalid arguments alike, with bursts of undo and redo in the middle. The test keeps its
// own record: the ten organisation tables as stored (plain SQL, independent of sv_virtual's readers) after every
// recorded step, and where in that list the organisation now is.
//
//   * a command that records no step leaves every table exactly as it was (a refusal changes nothing);
//   * every undo gives the tables exactly as they were before that step, every redo exactly as after it;
//   * at the end, undoing everything and then redoing everything passes through every recorded state again, table for
//     table;
//   * canUndo, canRedo and undoCount agree with the record, including the bound of undoLimit steps;
//   * every file of the library keeps its size and modification time after every command, and its SHA-256 every 25
//     commands and at both ends; the catalogue rows of the files and the person's own metadata keep theirs too.
//
// Outside the test, as the commands themselves say: collection_nodes.collapsed (D-39: collapsing is not an undo step,
// so that column is left out of the comparison, and collapsing is still one of the commands); deleteVirtualSamplesNow
// (permanent, not an undo step); the editor saving a version between organisation steps (RecipeStore::save: undo of an
// earlier step that made the sample is then refused by design); UndoSession's ordering with the metadata undo.
//
// One sequence again: SV_UNDO_PROPERTY_SEED=<n> [SV_UNDO_PROPERTY_LENGTH=<commands>] with the test named
// "...one sequence chosen from the environment".
namespace {

const WriteGuard noGuard {};
const char* const tables[] = { "collection_nodes", "collection_items", "collection_pending_items", "saved_queries", "icons", "pack_projects",
                               "virtual_samples", "virtual_slices", "virtual_recipe_history", "recipes" };
const char* const fakeAudioHash = "xxh3-128:0123456789abcdef0123456789abcdef";

fs::path pngFixture (const std::string& name) { return svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / name; }

/** Rows of the given tables as stored, every column (ids included), in key order. `without`: a column left out. */
std::string dump (sv::db::Database& db, std::initializer_list<const char*> which, const std::string& withoutTable = {}, const std::string& withoutColumn = {})
{
    std::string out;
    for (const char* table : which)
    {
        std::vector<std::string> cols;
        { auto st = db.prepare (std::string ("SELECT name FROM pragma_table_info('") + table + "') ORDER BY cid");
          while (st.step()) if (! (withoutTable == table && st.text (0) == withoutColumn)) cols.push_back (st.text (0)); }
        if (cols.empty()) throw std::runtime_error (std::string ("no table ") + table);
        std::string sql = "SELECT ";
        for (std::size_t i = 0; i < cols.size(); ++i) sql += (i ? " || '|' || " : "") + std::string ("quote(\"") + cols[i] + "\")";
        sql += std::string (" FROM \"") + table + "\" ORDER BY 1";
        auto st = db.prepare (sql);
        out += std::string ("== ") + table + "\n";
        while (st.step()) out += st.text (0) + "\n";
    }
    return out;
}

std::string organisation (sv::db::Database& db)
{
    return dump (db, { tables[0], tables[1], tables[2], tables[3], tables[4], tables[5], tables[6], tables[7], tables[8], tables[9] }, "collection_nodes", "collapsed");
}

/** The first line where two dumps differ, for the failure message. */
std::string firstDifference (const std::string& a, const std::string& b)
{
    std::istringstream x (a), y (b);
    std::string l, r, table;
    for (;;)
    {
        const bool gx = (bool) std::getline (x, l), gy = (bool) std::getline (y, r);
        if (! gx && ! gy) return "no difference";
        if (gx && l.rfind ("== ", 0) == 0) table = l;
        if (! gx || ! gy || l != r) return table + "\n  expected: " + (gx ? l.substr (0, 400) : "(end)") + "\n  found:    " + (gy ? r.substr (0, 400) : "(end)");
    }
}

struct FileState { std::uintmax_t size = 0; fs::file_time_type modified; bool operator== (const FileState&) const = default; };

std::map<std::string, FileState> fileStates (const fs::path& root)
{
    std::map<std::string, FileState> out;
    for (auto& e : fs::recursive_directory_iterator (root))
        if (e.is_regular_file()) out[sv::relativeUtf8 (e.path(), root)] = { e.file_size(), e.last_write_time() };
    return out;
}

void writeAudio (const fs::path& root, unsigned variant)
{
    const double f = variant == 0 ? 1.0 : 1.5;
    const char* tag = variant == 0 ? "" : "Other_";
    auto name = [&] (const char* folder, const char* file) { return root / folder / (std::string (tag) + file); };
    svtest::writeWav (name ("Bass", "Reese_Bass_F#_174.wav"), svtest::saw (46.25 * f, 0.5, 1.0, 44100), 44100, 1);
    svtest::writeWav (name ("Bass", "Sub_Bass_E_170.wav"), svtest::saw (41.2 * f, 0.5, 1.0, 44100), 44100, 1);
    svtest::writeWav (name ("Bass", "Hoover_G_172.wav"), svtest::saw (98.0 * f, 0.4, 1.0, 44100), 44100, 1);
    svtest::writeWav (name ("Breaks", "Amen_170.wav"), svtest::noise (0.5, 1.0, 44100, 3 + variant * 10), 44100, 1);
    svtest::writeWav (name ("Breaks", "Think_168.wav"), svtest::noise (0.5, 1.0, 44100, 4 + variant * 10), 44100, 1);
    svtest::writeWav (name ("Breaks", "Apache_172.wav"), svtest::noise (0.4, 1.0, 44100, 5 + variant * 10), 44100, 1);
    svtest::writeWav (name ("Pads", "Dark_Pad_Am.wav"), svtest::saw (220.0 * f, 0.2, 1.0, 44100), 44100, 1);
    svtest::writeWav (name ("Pads", "Choir_Pad_C.wav"), svtest::saw (261.6 * f, 0.2, 1.0, 44100), 44100, 1);
}

std::unique_ptr<sv::db::Database> openScanned (const fs::path& folder, const fs::path& root)
{
    const auto dbFile = folder / "data" / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); sv::library::registerLibrary (*db, root); }
    { sv::library::Scanner s (dbFile); s.start(); s.wait(); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    REQUIRE (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
    REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files") == 8);
    return db;
}

sv::recipe::Recipe recipeFor (sv::db::Database& db, std::int64_t sample, std::int64_t start, std::int64_t end)
{
    auto r = sv::recipe::makeNeutral ({ db.scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (sample)), fakeAudioHash, 44100, 1, 44100 });
    r.region.startFrame = start; r.region.endFrame = end;
    return r;
}

/** A backup made in another library (other audio): restored here, its references are not found and stay pending. */
const std::string& foreignBackup()
{
    static const std::string text = []
    {
        svtest::TempDir dir;
        writeAudio (dir.path / "audio", 1);
        auto db = openScanned (dir.path, dir.path / "audio");
        Organiser o (*db);
        NewNode n; n.kind = NodeKind::folder; n.name = "From another library";
        const auto folder = *o.create (n);
        std::vector<ItemRef> refs;
        { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT 4"); while (st.step()) refs.push_back ({ ItemRef::Kind::sample, st.int64 (0) }); }
        const auto v = sv::editor::RecipeStore (*db).create (refs[0].id, "Other virtual", recipeFor (*db, refs[0].id, 0, 20000));
        if (! v) throw std::runtime_error (v.error().message);
        refs.push_back ({ ItemRef::Kind::virtualSample, v->id });
        if (auto r = o.addItems (folder, refs); ! r) throw std::runtime_error (r.error().message);
        const auto file = dir.path / "foreign.json";
        BackupOptions bo; bo.iconFolder = dir.path / "icons";
        if (auto r = writeBackupFile (o, file, bo); ! r) throw std::runtime_error (r.error().message);
        return orgtest::readText (file);
    }();
    return text;
}

/** What one test case's sequences did, added up: every command must have recorded a step somewhere. */
struct Totals
{
    std::map<std::string, int> ran, recorded;
    int commands = 0, steps = 0, undos = 0, redos = 0, refusedUndo = 0, refusedRedo = 0, sequences = 0, longestHistory = 0, limitReached = 0;
};

struct Sequence
{
    svtest::TempDir dir;
    fs::path root = dir.path / "audio", icons = dir.path / "data" / "icons", scratch = dir.path / "scratch";
    std::unique_ptr<sv::db::Database> db;
    std::unique_ptr<Organiser> o;
    RecipeStoreCopier copier;
    RecipeStoreSlices sliceStore;
    std::mt19937_64 rng;
    std::uint64_t seed;
    std::vector<std::int64_t> samples, builtinIcons;
    std::vector<fs::path> backups;
    int fileCounter = 0;

    // The record.
    std::vector<std::string> states;      // the organisation after each recorded step; states[0] is the start
    std::size_t cursor = 0, floor = 0;    // where the organisation is; the oldest state undo can still reach
    std::deque<std::string> log;
    std::map<std::string, FileState> files;
    std::map<std::string, std::string> hashes;
    std::string catalogue;

    explicit Sequence (std::uint64_t s) : rng (s * 0x9E3779B97F4A7C15ull + 1), seed (s)
    {
        writeAudio (root, 0);
        fs::create_directories (scratch);
        db = openScanned (dir.path, root);
        o = std::make_unique<Organiser> (*db);
        o->setVirtualSampleCopier (&copier);
        { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id"); while (st.step()) samples.push_back (st.int64 (0)); }
        // Outside any step, so before the record starts: the built-in icon rows and three virtual samples made as the
        // editor makes them.
        for (const char* key : { "category.drums", "category.bass", "genre.jungle", "ui.star" })
        {
            auto id = o->builtinIcon (key);
            REQUIRE (id.ok());
            builtinIcons.push_back (*id);
        }
        for (int i = 0; i < 3; ++i)
        {
            auto v = sv::editor::RecipeStore (*db).create (samples[(std::size_t) i * 2], "Virtual " + std::to_string (i + 1), recipeFor (*db, samples[(std::size_t) i * 2], i * 1000, 44100 - i * 2000));
            REQUIRE (v.ok());
        }
        states.push_back (organisation (*db));
        files = fileStates (root);
        hashes = orgtest::hashTree (root);
        catalogue = catalogueRows();
        REQUIRE (files.size() == 8);
        REQUIRE_FALSE (o->canUndo());
    }

    std::string catalogueRows() { return dump (*db, { "sample_files", "sample_user", "libraries", "folders" }, "folders", "collapsed"); }

    // ---- choosing ------------------------------------------------------------------------------------------
    std::size_t below (std::size_t n) { return n == 0 ? 0 : (std::size_t) (rng() % n); }
    bool chance (int percent) { return (int) (rng() % 100) < percent; }
    std::vector<std::int64_t> ids (const std::string& sql)
    {
        std::vector<std::int64_t> out;
        auto st = db->prepare (sql);
        while (st.step()) out.push_back (st.int64 (0));
        return out;
    }
    /** One of the ids, or (1 time in 12, and always when there are none) an id that does not exist. */
    std::int64_t oneOf (const std::vector<std::int64_t>& v) { return v.empty() || chance (8) ? 987654321 : v[below (v.size())]; }
    std::int64_t count (const std::string& sql) { return db->scalarInt (sql); }
    NodeId node (const std::string& where = {}) { return NodeId { oneOf (ids ("SELECT id FROM collection_nodes" + (where.empty() ? std::string() : " WHERE " + where) + " ORDER BY id")) }; }
    NodeId holder() { return node ("kind IN ('folder', 'collection', 'song_project', 'pack_project')"); }
    std::optional<NodeId> parentOrTop() { return chance (25) ? std::optional<NodeId>() : std::optional<NodeId> (node (chance (60) ? "kind != 'smart_folder' AND kind != 'collection'" : "")); }
    std::optional<std::size_t> position() { return chance (50) ? std::optional<std::size_t>() : std::optional<std::size_t> (below (5)); }
    std::int64_t liveVirtual() { return oneOf (ids ("SELECT id FROM virtual_samples WHERE trashed_at IS NULL ORDER BY id")); }
    std::string name (const char* what) { return chance (5) ? std::string ("   ") : std::string (what) + " " + std::to_string (rng() % 1000); }
    sv::search::SmartQuery query()
    {
        sv::search::SmartQuery q;
        q.text = chance (50) ? "breaks" : "bass " + std::to_string (rng() % 50);
        if (chance (40)) { q.bpmMin = 160 + (double) below (10); q.bpmMax = 172 + (double) below (10); }
        if (chance (30)) q.pitchClass = (int) below (12);
        if (chance (30)) q.match = sv::search::SmartQuery::Match::any;
        if (chance (20)) q.favouritesOnly = true;
        return q;
    }
    std::vector<ItemRef> refs()
    {
        std::vector<ItemRef> r;
        const auto n = 1 + below (4);
        for (std::size_t i = 0; i < n; ++i)
            if (chance (35)) r.push_back ({ ItemRef::Kind::virtualSample, oneOf (ids ("SELECT id FROM virtual_samples ORDER BY id")) });
            else r.push_back ({ ItemRef::Kind::sample, chance (4) ? 987654321 : samples[below (samples.size())] });
        return r;
    }
    std::vector<std::int64_t> someOf (const std::vector<std::int64_t>& all, std::size_t most)
    {
        std::vector<std::int64_t> out;
        if (all.empty()) return { 987654321 };
        const auto n = 1 + below (std::min (most, all.size()));
        std::set<std::int64_t> seen;
        for (std::size_t i = 0; i < n; ++i) { const auto id = all[below (all.size())]; if (seen.insert (id).second) out.push_back (id); }
        if (chance (4)) out.push_back (987654321);
        return out;
    }
    bool large() { return count ("SELECT count(*) FROM collection_nodes") > 120 || count ("SELECT count(*) FROM collection_items") > 600; }
    fs::path newFile (const char* extension) { return scratch / ("f" + std::to_string (++fileCounter) + extension); }

    // ---- the commands --------------------------------------------------------------------------------------
    struct Command { const char* name; int weight; bool recordsSteps; std::function<std::string()> run; };

    template <typename R> static std::string said (const R& r) { return orgtest::why (r); }

    std::string restoreFrom (const std::string& text, bool replace)
    {
        auto backup = readBackup (text);
        if (! backup) return "read: " + said (backup);
        auto plan = planRestore (*o, *backup);
        if (! plan) return "plan: " + said (plan);
        RestoreOptions ro;
        ro.iconFolder = icons;
        ro.mode = replace ? RestoreMode::replace : RestoreMode::addAsGroup;
        ro.confirmReplace = ! chance (10);
        if (replace || chance (30)) ro.safetyBackup = newFile (".safety.json");
        if (! replace) ro.groupName = name ("Restored");
        return std::string (replace ? "replace " : "add ") + said (restore (*o, *plan, ro));
    }

    std::vector<SliceMarker> markersWith (std::int64_t v, int extra, const char* detector)
    {
        std::vector<SliceMarker> out;
        std::set<std::int64_t> frames;
        if (auto now = sliceMarkers (*db, v))
            for (auto& m : *now) if (m.sliceVirtualId || chance (60)) { out.push_back (m); frames.insert (m.startFrame); }
        for (int i = 0; i < extra; ++i)
        {
            SliceMarker m;
            m.startFrame = (std::int64_t) below (90) * 441;
            if (! frames.insert (m.startFrame).second && ! chance (5)) continue;      // 1 in 20: a repeated frame, refused
            m.detector = detector ? detector : (chance (50) ? "user" : chance (50) ? "beat_grid" : "equal");
            if (m.detector != "user" && chance (50)) { m.sensitivity = 0.5; m.strength = 0.25; }
            out.push_back (m);
        }
        return out;
    }

    std::vector<Command> commands()
    {
        using S = std::string;
        std::vector<Command> c;
        // -- nodes
        c.push_back ({ "create", 10, true, [this]
        {
            NewNode n;
            const NodeKind kinds[] = { NodeKind::group, NodeKind::folder, NodeKind::folder, NodeKind::folder, NodeKind::collection, NodeKind::songProject, NodeKind::packProject };
            n.kind = kinds[below (7)]; n.name = name ("Node"); n.parent = parentOrTop(); n.position = position();
            if (chance (30)) n.colour = chance (90) ? "#33B9A9" : "teal";
            if (chance (30)) n.iconId = builtinIcons[below (builtinIcons.size())];
            if (chance (20)) n.description = "made by the property test";
            if (n.kind == NodeKind::songProject) { n.tempoBpm = 174; n.keyText = "F# minor"; }
            return said (o->create (n));
        } });
        c.push_back ({ "rename", 4, true, [this] { return said (o->rename (node(), name ("Renamed"))); } });
        c.push_back ({ "setDescription", 3, true, [this] { return said (o->setDescription (node(), chance (30) ? std::optional<S>() : std::optional<S> ("text " + std::to_string (rng() % 100)))); } });
        c.push_back ({ "setColour", 3, true, [this] { return said (o->setColour (node(), chance (25) ? std::optional<S>() : std::optional<S> (chance (50) ? "#6BBBF3" : chance (90) ? "#f0a030" : "blue"))); } });
        c.push_back ({ "setIcon", 3, true, [this]
        {
            const auto all = ids ("SELECT id FROM icons ORDER BY id");
            return said (o->setIcon (node(), chance (25) ? std::optional<std::int64_t>() : std::optional<std::int64_t> (oneOf (all))));
        } });
        c.push_back ({ "collapse", 3, false, [this]
        {
            switch (below (3))
            {
                case 0: return said (o->setCollapsed (node(), chance (50)));
                case 1: return said (o->setCollapsedRecursive (node(), chance (50)));
                default: return said (o->toggleCollapsed ({ Organiser::CollapseTarget::Kind::node, node().value }));
            }
        } });
        c.push_back ({ "move", 7, true, [this] { return said (o->move (node(), parentOrTop(), position())); } });
        c.push_back ({ "remove", 3, true, [this] { return said (o->remove (large() ? node ("parent_id IS NULL") : node())); } });
        c.push_back ({ "duplicate", 3, true, [this]
        {
            if (large()) return said (o->remove (node ("parent_id IS NULL")));
            return said (o->duplicate (node(), chance (60) ? VirtualCopy::independent : VirtualCopy::linked));
        } });
        // -- items
        c.push_back ({ "addItems", 12, true, [this] { return said (o->addItems (chance (92) ? holder() : node(), refs(), position())); } });
        c.push_back ({ "removeItems", 4, true, [this] { return said (o->removeItems (someOf (ids ("SELECT id FROM collection_items ORDER BY id"), 3))); } });
        c.push_back ({ "moveItems", 7, true, [this]
        {
            return said (o->moveItems (someOf (ids ("SELECT id FROM collection_items ORDER BY id"), 4), chance (92) ? holder() : node(), position(), chance (45),
                                       chance (60) ? VirtualCopy::independent : VirtualCopy::linked));
        } });
        c.push_back ({ "makeIndependent", 3, true, [this]
        {
            const auto linked = ids ("SELECT id FROM collection_items i WHERE item_kind = 'virtual' AND (SELECT count(*) FROM collection_items j WHERE j.virtual_id = i.virtual_id) > 1 ORDER BY id");
            return said (o->makeIndependent (chance (85) ? oneOf (linked) : oneOf (ids ("SELECT id FROM collection_items ORDER BY id"))));
        } });
        c.push_back ({ "setItemDisplayName", 3, true, [this]
        {
            return said (o->setItemDisplayName (oneOf (ids ("SELECT id FROM collection_items ORDER BY id")), chance (25) ? std::optional<S>() : std::optional<S> (name ("Shown as"))));
        } });
        // -- smart folders and saved searches
        c.push_back ({ "createSmartFolder", 3, true, [this] { return said (o->createSmartFolder (name ("Smart"), parentOrTop(), query(), position())); } });
        c.push_back ({ "setSmartQuery", 2, true, [this] { return said (o->setSmartQuery (chance (85) ? node ("kind = 'smart_folder'") : node(), query())); } });
        c.push_back ({ "saveSearch", 3, true, [this] { return said (o->saveSearch (name ("Search"), query(), position())); } });
        const auto searches = [this] { return ids ("SELECT id FROM saved_queries WHERE node_id IS NULL ORDER BY id"); };
        c.push_back ({ "renameSavedSearch", 2, true, [this, searches] { return said (o->renameSavedSearch (oneOf (searches()), name ("Search renamed"))); } });
        c.push_back ({ "setSavedSearchQuery", 2, true, [this, searches] { return said (o->setSavedSearchQuery (oneOf (searches()), query())); } });
        c.push_back ({ "moveSavedSearch", 2, true, [this, searches] { return said (o->moveSavedSearch (oneOf (searches()), below (4))); } });
        c.push_back ({ "deleteSavedSearch", 1, true, [this, searches] { return said (o->deleteSavedSearch (oneOf (searches()))); } });
        // -- virtual samples
        c.push_back ({ "editVirtualSample", 5, true, [this]
        {
            VirtualSampleEdit e;
            if (chance (40)) e.name = name ("Virtual");
            if (chance (40)) e.rating = chance (20) ? std::optional<int>() : std::optional<int> ((int) below (7));          // 6 is refused
            if (chance (30)) e.favourite = chance (50);
            if (chance (30)) e.colour = chance (20) ? std::optional<S>() : std::optional<S> ("#33b9a9");
            if (chance (30)) e.notes = chance (20) ? std::optional<S>() : std::optional<S> ("note " + std::to_string (rng() % 100));
            return said (editVirtualSample (*o, noGuard, liveVirtual(), e));
        } });
        c.push_back ({ "moveToRecentlyDeleted", 2, true, [this]
        {
            return said (moveVirtualSamplesToRecentlyDeleted (*o, noGuard, someOf (ids ("SELECT id FROM virtual_samples WHERE trashed_at IS NULL ORDER BY id"), 2)));
        } });
        c.push_back ({ "putBack", 3, true, [this]
        {
            return said (putBackVirtualSamples (*o, noGuard, someOf (ids ("SELECT id FROM virtual_samples WHERE trashed_at IS NOT NULL ORDER BY id"), 3)));
        } });
        // -- slices
        c.push_back ({ "saveSliceMarkers", 4, true, [this] { const auto v = liveVirtual(); return said (saveSliceMarkers (*o, noGuard, v, markersWith (v, 1 + (int) below (4), nullptr))); } });
        c.push_back ({ "replaceDetectedMarkers", 2, true, [this]
        {
            const auto v = liveVirtual();
            std::vector<SliceMarker> detected;
            std::set<std::int64_t> frames;
            for (int i = 0, n = 1 + (int) below (5); i < n; ++i)
            {
                SliceMarker m; m.startFrame = (std::int64_t) below (90) * 441; m.detector = chance (95) ? "tg.onset.flux/1" : "user"; m.sensitivity = 0.6; m.strength = 0.4;
                if (frames.insert (m.startFrame).second) detected.push_back (m);
            }
            return said (replaceDetectedMarkers (*o, noGuard, v, detected));
        } });
        c.push_back ({ "makeSlices", 4, true, [this]
        {
            const auto marked = ids ("SELECT DISTINCT s.virtual_id FROM virtual_slices s JOIN virtual_samples v ON v.id = s.virtual_id WHERE v.trashed_at IS NULL ORDER BY 1");
            const auto v = chance (90) ? oneOf (marked) : liveVirtual();
            std::vector<sv::recipe::Recipe> recipes;
            if (auto now = sliceMarkers (*db, v); now && ! now->empty())
            {
                const auto source = db->scalarInt ("SELECT source_sample_id FROM virtual_samples WHERE id = " + std::to_string (v));
                for (std::size_t i = 0; i < now->size(); ++i)
                    if (! (*now)[i].sliceVirtualId && ! chance (4))                                   // 1 in 25: a marker without its recipe, refused
                        recipes.push_back (recipeFor (*db, source, (*now)[i].startFrame, i + 1 < now->size() ? (*now)[i + 1].startFrame : 44100));
            }
            return said (makeSlices (*o, noGuard, sliceStore, v, recipes));
        } });
        c.push_back ({ "saveSliceVersions", 3, true, [this]
        {
            const auto sliced = ids ("SELECT DISTINCT s.virtual_id FROM virtual_slices s JOIN virtual_samples v ON v.id = s.virtual_id"
                                     " WHERE s.slice_virtual_id IS NOT NULL AND v.trashed_at IS NULL ORDER BY 1");
            const auto v = oneOf (sliced);
            std::vector<SliceVersion> versions;
            if (auto now = sliceMarkers (*db, v); now)
            {
                const auto source = db->scalarInt ("SELECT source_sample_id FROM virtual_samples WHERE id = " + std::to_string (v));
                for (auto& m : *now)
                    if (m.sliceVirtualId && (versions.empty() || chance (30)))
                    {
                        const auto start = chance (50) ? m.startFrame : (std::int64_t) below (90) * 441 + 7;    // stays, or moves to a frame no marker made here has
                        versions.push_back ({ m.startFrame, recipeFor (*db, source, start, std::min<std::int64_t> (44100, start + 441 * (std::int64_t) (1 + below (20)))) });
                    }
            }
            return said (saveSliceVersions (*o, noGuard, sliceStore, v, versions, "property test"));
        } });
        // -- icons, backups, collections
        c.push_back ({ "importIcon", 2, true, [this]
        {
            const char* files[] = { "rgba8-dynamic-allfilters.png", "rgb8-stored-sub.png", "grey8-huffman-avg.png", "rgba8-fixed-paeth.png", "interlaced.png" };
            auto r = importIcon (*o, pngFixture (files[below (5)]), icons);
            return said (r) + (r && r->alreadyImported ? " (already imported)" : "");
        } });
        c.push_back ({ "writeBackup", 2, false, [this]
        {
            BackupOptions bo; bo.iconFolder = icons;
            const auto file = newFile (".backup.json");
            auto r = writeBackupFile (*o, file, bo);
            if (r) { backups.push_back (file); if (backups.size() > 3) backups.erase (backups.begin()); }
            return said (r);
        } });
        c.push_back ({ "restoreAddAsGroup", 2, true, [this]
        {
            if (large()) return said (o->remove (node ("parent_id IS NULL")));
            return restoreFrom (backups.empty() || chance (35) ? foreignBackup() : orgtest::readText (backups[below (backups.size())]), false);
        } });
        c.push_back ({ "restoreReplace", 1, true, [this]
        {
            return restoreFrom (backups.empty() || chance (30) ? foreignBackup() : orgtest::readText (backups[below (backups.size())]), true);
        } });
        c.push_back ({ "resolvePending", 1, false, [this] { return said (resolvePending (*o)); } });
        c.push_back ({ "removePendingItems", 2, true, [this] { return said (o->removePendingItems (someOf (ids ("SELECT id FROM collection_pending_items ORDER BY id"), 3))); } });
        c.push_back ({ "collectionRoundTrip", 2, true, [this]
        {
            if (large()) return said (o->remove (node ("parent_id IS NULL")));
            CollectionExportOptions eo; eo.iconFolder = icons;
            auto archive = exportCollection (*o, node(), eo);
            if (! archive) return "export: " + said (archive);
            auto read = readCollection (*archive);
            if (! read) return "read: " + said (read);
            auto plan = planCollectionImport (*o, *read);
            if (! plan) return "plan: " + said (plan);
            CollectionImportOptions io; io.parent = parentOrTop(); io.position = position(); io.iconFolder = icons; io.acceptUnresolved = true;
            return "import: " + said (importCollection (*o, *plan, io));
        } });
        // -- several commands as one step; 1 time in 5 the batch is abandoned and everything in it is rolled back
        c.push_back ({ "batch", 4, true, [this]
        {
            const bool abandon = chance (20);
            std::string inside;
            auto r = o->batch ("Several changes", [&]() -> Result<void>
            {
                for (int i = 0, n = 2 + (int) below (3); i < n; ++i)
                    switch (below (6))
                    {
                        case 0: { NewNode nn; nn.kind = NodeKind::folder; nn.name = name ("Batch folder"); nn.parent = parentOrTop(); inside += said (o->create (nn)) + ","; break; }
                        case 1: inside += said (o->rename (node(), name ("Batch name"))) + ","; break;
                        case 2: inside += said (o->addItems (holder(), refs())) + ","; break;
                        case 3: inside += said (o->setColour (node(), S ("#C7F23A"))) + ","; break;
                        case 4: inside += said (o->move (node(), parentOrTop(), position())) + ","; break;
                        default: { VirtualSampleEdit e; e.favourite = chance (50); e.notes = std::optional<S> ("batch"); inside += said (editVirtualSample (*o, noGuard, liveVirtual(), e)) + ","; break; }
                    }
                if (abandon) return fail (errc::cancelled, "abandoned by the test");
                return {};
            });
            return said (r) + " [" + inside + "]";
        } });
        return c;
    }

    // ---- checking ------------------------------------------------------------------------------------------
    std::string context (int index, const std::string& what) const
    {
        std::string s = "seed " + std::to_string (seed) + ", command " + std::to_string (index) + ": " + what + "\nthe commands before it:\n";
        for (auto& l : log) s += "  " + l + "\n";
        return s;
    }

    void requireState (std::size_t expected, int index, const std::string& what)
    {
        const auto now = organisation (*db);
        if (now != states[expected])
            FAIL (context (index, what) << "the organisation tables are not as recorded for state " << expected << " of " << states.size() - 1 << ":\n" << firstDifference (states[expected], now));
    }

    void requireFilesUntouched (int index, const std::string& what, bool hash)
    {
        if (fileStates (root) != files) FAIL (context (index, what) << "a file of the library changed its size or modification time, or the set of files changed");
        if (hash)
        {
            if (orgtest::hashTree (root) != hashes) FAIL (context (index, what) << "a file of the library changed its content");
            if (const auto rows = catalogueRows(); rows != catalogue) FAIL (context (index, what) << "the catalogue or the person's own metadata changed:\n" << firstDifference (catalogue, rows));
        }
    }

    void requireHistoryAgrees (int index, const std::string& what)
    {
        const bool canUndo = cursor > floor, canRedo = cursor + 1 < states.size();
        if (o->canUndo() != canUndo || o->canRedo() != canRedo || o->undoCount() != cursor - floor)
            FAIL (context (index, what) << "the history disagrees with the record: canUndo " << o->canUndo() << " (record " << canUndo << "), canRedo " << o->canRedo()
                  << " (record " << canRedo << "), undoCount " << o->undoCount() << " (record " << cursor - floor << ")");
    }

    bool undoOnce (int index, Totals& t)
    {
        if (cursor > floor)
        {
            auto r = o->undo();
            if (! r) FAIL (context (index, "undo") << "undo was refused: " << orgtest::why (r));
            --cursor; ++t.undos;
            requireState (cursor, index, "undo");
            return true;
        }
        auto r = o->undo();
        if (r) FAIL (context (index, "undo") << "undo succeeded with nothing to undo");
        ++t.refusedUndo;
        requireState (cursor, index, "undo with nothing to undo");
        return false;
    }

    bool redoOnce (int index, Totals& t)
    {
        if (cursor + 1 < states.size())
        {
            auto r = o->redo();
            if (! r) FAIL (context (index, "redo") << "redo was refused: " << orgtest::why (r));
            ++cursor; ++t.redos;
            requireState (cursor, index, "redo");
            return true;
        }
        auto r = o->redo();
        if (r) FAIL (context (index, "redo") << "redo succeeded with nothing to redo");
        ++t.refusedRedo;
        requireState (cursor, index, "redo with nothing to redo");
        return false;
    }

    void run (int length, Totals& t)
    {
        const auto all = commands();
        int weight = 0;
        for (auto& c : all) weight += c.weight;
        for (int index = 1; index <= length; ++index)
        {
            std::string what;
            if (chance (12))
            {
                const bool undo = chance (60);
                const int n = 1 + (int) below (chance (10) ? 40 : 5);
                what = std::string (undo ? "undo" : "redo") + " x" + std::to_string (n);
                for (int i = 0; i < n; ++i) if (! (undo ? undoOnce (index, t) : redoOnce (index, t))) break;
            }
            else
            {
                int pick = (int) below ((std::size_t) weight);
                const Command* c = &all.front();
                for (auto& x : all) { if (pick < x.weight) { c = &x; break; } pick -= x.weight; }
                const auto topBefore = o->undoTopId();
                const auto result = c->run();
                what = std::string (c->name) + " -> " + result;
                const auto topAfter = o->undoTopId();
                ++t.ran[c->name]; ++t.commands;
                if (topAfter && topAfter != topBefore)
                {
                    // A step was recorded: it ends the redo history and becomes the newest state.
                    states.resize (cursor + 1);
                    states.push_back (organisation (*db));
                    ++cursor; ++t.steps; ++t.recorded[c->name];
                    if (cursor - floor > undoLimit) { floor = cursor - undoLimit; ++t.limitReached; }
                    if (! o->lastStepUndoable()) FAIL (context (index, what) << "a step was recorded and lastStepUndoable() is false");
                }
                else requireState (cursor, index, what + " (no step recorded, so nothing may have changed)");
            }
            requireHistoryAgrees (index, what);
            requireFilesUntouched (index, what, index % 25 == 0);
            log.push_back (std::to_string (index) + " " + what.substr (0, 300));
            if (log.size() > 40) log.pop_front();
        }
        t.longestHistory = std::max (t.longestHistory, (int) (states.size() - 1));

        // Undo everything, then redo everything: every recorded state again, table for table.
        while (cursor > floor) undoOnce (length + 1, t);
        requireHistoryAgrees (length + 1, "undo all");
        if (floor == 0 && organisation (*db) != states.front()) FAIL (context (length + 1, "undo all") << "undoing everything did not give the organisation the sequence started with");
        requireFilesUntouched (length + 1, "undo all", true);
        while (cursor + 1 < states.size()) redoOnce (length + 2, t);
        requireHistoryAgrees (length + 2, "redo all");
        requireFilesUntouched (length + 2, "redo all", true);
        // The same across a restart: a new connection and a new Organiser see the same history.
        o.reset(); db.reset();
        db = sv::db::openLibraryDatabase (dir.path / "data" / "library.sqlite");
        o = std::make_unique<Organiser> (*db);
        o->setVirtualSampleCopier (&copier);
        requireState (cursor, length + 3, "reopened");
        requireHistoryAgrees (length + 3, "reopened");
        for (int i = 0; i < 5 && cursor > floor; ++i) undoOnce (length + 3, t);
        for (int i = 0; i < 5; ++i) if (! redoOnce (length + 3, t)) break;
        requireFilesUntouched (length + 3, "reopened", true);
        ++t.sequences;
    }
};

int fromEnvironment (const char* name, int otherwise)
{
    const char* v = std::getenv (name);
    return v && *v ? std::atoi (v) : otherwise;
}

std::string summary (const Totals& t)
{
    std::string s = std::to_string (t.sequences) + " sequences, " + std::to_string (t.commands) + " commands, " + std::to_string (t.steps) + " recorded steps, " + std::to_string (t.undos)
                  + " undos, " + std::to_string (t.redos) + " redos (refused with nothing to undo or redo: " + std::to_string (t.refusedUndo) + " and " + std::to_string (t.refusedRedo)
                  + "), longest history " + std::to_string (t.longestHistory) + " steps, steps dropped at the bound of " + std::to_string (undoLimit) + ": " + std::to_string (t.limitReached)
                  + "\nrecorded steps of commands run, by command:";
    for (auto& [name, ran] : t.ran) { auto it = t.recorded.find (name); s += " " + name + " " + std::to_string (it == t.recorded.end() ? 0 : it->second) + "/" + std::to_string (ran) + ";"; }
    return s;
}

/** Every command that records steps must have recorded one somewhere, or the sequences did not test it. */
void requireEveryCommandRecorded (Sequence& any, const Totals& t)
{
    for (auto& c : any.commands())
        if (c.recordsSteps)
        {
            INFO ("command " << c.name << ": no sequence recorded a step with it");
            auto it = t.recorded.find (c.name);
            CHECK ((it != t.recorded.end() && it->second > 0));
        }
}

} // namespace

TEST_CASE ("Undo property: 40 seeded sequences of 250 organisation commands; every undo and redo gives the tables exactly as recorded; no library file changes", "[organisation][undo][property]")
{
    Totals t;
    const int length = 250;
    for (std::uint64_t seed = 1; seed <= 40; ++seed)
    {
        Sequence s (seed);
        s.run (length, t);
        if (seed == 40) requireEveryCommandRecorded (s, t);
    }
    WARN (summary (t));
    CHECK (t.sequences == 40);
}

TEST_CASE ("Undo property: 3 seeded sequences of 900 organisation commands pass the bound of 200 undo steps and stay exact", "[organisation][undo][property]")
{
    Totals t;
    for (std::uint64_t seed = 101; seed <= 103; ++seed)
    {
        Sequence s (seed);
        s.run (900, t);
    }
    WARN (summary (t));
    CHECK (t.sequences == 3);
    CHECK (t.limitReached > 0);
}

TEST_CASE ("Undo property: one sequence chosen from the environment (SV_UNDO_PROPERTY_SEED, SV_UNDO_PROPERTY_LENGTH)", "[organisation][undo][property]")
{
    const int seed = fromEnvironment ("SV_UNDO_PROPERTY_SEED", 0);
    if (seed <= 0) { SUCCEED ("no seed given: nothing to reproduce"); return; }
    Totals t;
    Sequence s ((std::uint64_t) seed);
    s.run (fromEnvironment ("SV_UNDO_PROPERTY_LENGTH", 250), t);
    WARN (summary (t));
}
