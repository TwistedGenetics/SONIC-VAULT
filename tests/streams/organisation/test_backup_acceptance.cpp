#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Destinations.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/virtual/Slices.h"
#include "sv/virtual/VirtualSamples.h"
#include "sv/library/Edits.h"
#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/search/SmartQuery.h"
#include "sv/core/Json.h"
#include <chrono>
#include <cstdio>
#include <set>
#include <thread>

using namespace sv::virt;
namespace fs = std::filesystem;

// D-51 section 2, backup and restore: acceptance on a real library (audio files on disk, registered and
// scanned by the real scanner, the database opened as the application opens it at the newest schema, 14 or
// later) whose organisation has everything the application can make: groups, a song project, nested
// folders, a collection, a pack project, smart folders (All and Any), saved searches, colours, a built-in
// and a custom icon, virtual samples (one linked from two places, one sliced, one in Recently deleted),
// slice markers and undo records of version 2. Every comparison reads the tables with plain SQL,
// independent of sv_virtual's readers, and every test hashes every file of the library before and after
// (INV-01, rule 1).
namespace {

const WriteGuard noGuard {};

fs::path pngFixture (const std::string& name) { return svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / name; }

/** Eight short audio files with different content. */
void writeAudio (const fs::path& root)
{
    svtest::writeWav (root / "Bass" / "Reese_Bass_F#_174.wav", svtest::saw (46.25, 0.5, 1.0, 44100), 44100, 1);
    svtest::writeWav (root / "Bass" / "Sub_Bass_E_170.wav", svtest::saw (41.2, 0.5, 1.0, 44100), 44100, 1);
    svtest::writeWav (root / "Bass" / "Hoover_G_172.wav", svtest::saw (98.0, 0.4, 1.0, 44100), 44100, 1);
    svtest::writeWav (root / "Breaks" / "Amen_170.wav", svtest::noise (0.5, 1.0, 44100, 3), 44100, 1);
    svtest::writeWav (root / "Breaks" / "Think_168.wav", svtest::noise (0.5, 1.0, 44100, 4), 44100, 1);
    svtest::writeWav (root / "Breaks" / "Apache_172.wav", svtest::noise (0.4, 1.0, 44100, 5), 44100, 1);
    svtest::writeWav (root / "Pads" / "Dark_Pad_Am.wav", svtest::saw (220.0, 0.2, 1.0, 44100), 44100, 1);
    svtest::writeWav (root / "Pads" / "Choir_Pad_C.wav", svtest::saw (261.6, 0.2, 1.0, 44100), 44100, 1);
}

/** A library database in `folder`, with the audio at `root` registered and scanned by the real scanner. */
std::unique_ptr<sv::db::Database> openScanned (const fs::path& folder, const fs::path& root)
{
    const auto dbFile = folder / "data" / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); sv::library::registerLibrary (*db, root); }
    { sv::library::Scanner s (dbFile); s.start(); s.wait(); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    REQUIRE (sv::db::schemaVersion (*db) >= 14);
    REQUIRE (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
    REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files") == 8);
    return db;
}

NodeId make (Organiser& o, NodeKind k, const std::string& name, std::optional<NodeId> parent = {})
{
    NewNode n; n.kind = k; n.name = name; n.parent = parent;
    auto r = o.create (n);
    if (! r) FAIL ("create " << name << ": " << r.error().message);
    return *r;
}

constexpr int nodesMade = 14;

/** A backup's time and a later deletion's time are compared to the millisecond: the deletion comes later. */
void later() { std::this_thread::sleep_for (std::chrono::milliseconds (5)); }

struct Built
{
    int originalItems = 0, virtualItems = 0, virtualSamples = 0, deleted = 0, markers = 0;
};

/** The whole organisation, made through the commands the application uses. */
Built build (sv::db::Database& db, const fs::path& iconFolder)
{
    Built b;
    Organiser o (db);
    RecipeStoreCopier copier;
    o.setVirtualSampleCopier (&copier);
    auto sample = [&] (const char* name) { return db.scalarInt (std::string ("SELECT id FROM sample_files WHERE filename = '") + name + "'"); };
    auto original = [&] (const char* name) { return ItemRef { ItemRef::Kind::sample, sample (name) }; };
    auto virtualOf = [&] (const char* file, const std::string& name, std::int64_t start, std::int64_t end)
    {
        const auto source = sample (file);
        const auto uuid = db.scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source));
        auto r = sv::recipe::makeNeutral ({ uuid, "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
        r.region.startFrame = start; r.region.endFrame = end;
        auto v = sv::editor::RecipeStore (db).create (source, name, r);
        if (! v) FAIL (v.error().message);
        return v->id;
    };

    const auto projects = make (o, NodeKind::group, "My projects");
    NewNode song; song.kind = NodeKind::songProject; song.name = "Dark Jungle Track 001"; song.parent = projects; song.tempoBpm = 174; song.keyText = "F# minor"; song.colour = "#33B9A9";
    const auto track = *o.create (song);
    const auto drums = make (o, NodeKind::folder, "Drums", track);
    ORG_REQUIRE_OK (o.setIcon (drums, *o.builtinIcon ("category.drums")));
    ORG_REQUIRE_OK (o.setColour (drums, "#6BBBF3"));
    const auto breaks = make (o, NodeKind::folder, "Breaks", drums);
    ORG_REQUIRE_OK (o.addItems (breaks, { original ("Amen_170.wav"), original ("Think_168.wav"), original ("Apache_172.wav") }));
    ORG_REQUIRE_OK (o.setItemDisplayName ((*o.items (breaks))[1].itemId, std::string ("Intro break")));
    ORG_REQUIRE_OK (o.setDescription (breaks, std::string ("Chopped and full breaks")));
    const auto bass = make (o, NodeKind::folder, "Bass", track);
    const auto reese = virtualOf ("Reese_Bass_F#_174.wav", "Reese_F", 0, 44100);
    const auto sub = virtualOf ("Sub_Bass_E_170.wav", "Sub_E", 1000, 30000);
    ORG_REQUIRE_OK (o.addItems (bass, { original ("Reese_Bass_F#_174.wav"), { ItemRef::Kind::virtualSample, reese }, original ("Sub_Bass_E_170.wav"), { ItemRef::Kind::virtualSample, sub } }));
    ORG_REQUIRE_OK (o.setCollapsed (bass, true));
    const auto atmos = make (o, NodeKind::folder, "Atmospheres", track);
    auto icon = importIcon (o, pngFixture ("rgba8-dynamic-allfilters.png"), iconFolder);
    ORG_REQUIRE_OK (icon);
    ORG_REQUIRE_OK (o.setIcon (atmos, icon->iconId));
    ORG_REQUIRE_OK (o.addItems (atmos, { original ("Dark_Pad_Am.wav"), original ("Choir_Pad_C.wav") }));
    const auto live = make (o, NodeKind::group, "Live sets", projects);
    const auto crate = make (o, NodeKind::collection, "Rollers set", live);
    // The same virtual sample from a second place: a linked reference (D-09).
    ORG_REQUIRE_OK (o.addItems (crate, { original ("Hoover_G_172.wav"), { ItemRef::Kind::virtualSample, reese }, original ("Amen_170.wav") }));
    const auto packs = make (o, NodeKind::group, "Sample pack projects");
    const auto pack = make (o, NodeKind::packProject, "TG Jungle Vol. 1", packs);
    ORG_REQUIRE_OK (o.addItems (make (o, NodeKind::folder, "Reese Bass", pack), { original ("Reese_Bass_F#_174.wav"), original ("Hoover_G_172.wav") }));
    const auto smart = make (o, NodeKind::group, "Smart folders");
    sv::search::SmartQuery all; all.text = "breaks"; all.bpmMin = 165; all.bpmMax = 180;
    ORG_REQUIRE_OK (o.createSmartFolder ("Breaks 165-180 BPM", smart, all));
    sv::search::SmartQuery any; any.categories = { "bass.reese" }; any.pitchClass = 6; any.match = sv::search::SmartQuery::Match::any;
    ORG_REQUIRE_OK (o.createSmartFolder ("Reese or F#", smart, any));
    ORG_REQUIRE_OK (o.saveSearch ("Dark subs", orgtest::textQuery ("sub bass dark")));
    ORG_REQUIRE_OK (o.saveSearch ("Breaks for the 174 version", orgtest::textQuery ("breaks 170-176")));
    ORG_REQUIRE_OK (o.move (breaks, drums, 0));
    ORG_REQUIRE_OK (o.move (smart, std::nullopt, 0));

    // A virtual sample's own metadata (AV-7), slice markers and slices (D-40): undo records of version 2.
    { VirtualSampleEdit e; e.name = "Reese F"; e.rating = std::optional<int> (5); e.favourite = true; e.colour = std::optional<std::string> ("#33B9A9");
      e.notes = std::optional<std::string> ("rolls under the amen"); ORG_REQUIRE_OK (editVirtualSample (o, noGuard, reese, e)); }
    const auto amen = virtualOf ("Amen_170.wav", "Amen chopped", 0, 44100);
    ORG_REQUIRE_OK (o.addItems (breaks, { { ItemRef::Kind::virtualSample, amen } }));
    std::vector<SliceMarker> markers (3);
    markers[0].startFrame = 0; markers[1].startFrame = 11025; markers[1].detector = "beat_grid"; markers[2].startFrame = 22050;
    ORG_REQUIRE_OK (saveSliceMarkers (o, noGuard, amen, markers));
    RecipeStoreSlices slices;
    std::vector<sv::recipe::Recipe> sliceRecipes;
    {
        const auto uuid = db.scalarText ("SELECT uuid FROM sample_files WHERE filename = 'Amen_170.wav'");
        const std::int64_t starts[] = { 0, 11025, 22050 };
        for (int i = 0; i < 3; ++i)
        {
            auto r = sv::recipe::makeNeutral ({ uuid, "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
            r.region.startFrame = starts[i]; r.region.endFrame = i < 2 ? starts[i + 1] : 44100;
            sliceRecipes.push_back (r);
        }
    }
    auto made = makeSlices (o, noGuard, slices, amen, sliceRecipes);
    ORG_REQUIRE_OK (made);
    REQUIRE (made->count() == 3);
    std::vector<ItemRef> sliceRefs;
    for (auto id : made->created) sliceRefs.push_back ({ ItemRef::Kind::virtualSample, id });
    ORG_REQUIRE_OK (o.addItems (crate, sliceRefs));

    // Recently deleted: one virtual sample used by a folder (its reference stays, hidden), one used by nothing.
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { sub }));
    const auto loose = virtualOf ("Think_168.wav", "Think idea", 0, 20000);
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { loose }));

    b.originalItems = (int) db.scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'original'");
    b.virtualItems = (int) db.scalarInt ("SELECT count(*) FROM collection_items WHERE item_kind = 'virtual'");
    b.virtualSamples = (int) db.scalarInt ("SELECT count(*) FROM virtual_samples");
    b.deleted = (int) db.scalarInt ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NOT NULL");
    b.markers = (int) db.scalarInt ("SELECT count(*) FROM virtual_slices");
    return b;
}

std::int64_t journalSteps (sv::db::Database& db) { return db.scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'organisation.change'"); }
std::int64_t journalStepsV2 (sv::db::Database& db)
{
    return db.scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'organisation.change' AND json_extract(payload_json, '$.version') = 2");
}

const char* const organisationTables[] = { "collection_nodes", "collection_items", "collection_pending_items", "saved_queries", "icons", "pack_projects",
                                           "virtual_samples", "virtual_slices", "virtual_recipe_history", "recipes" };

/** Every row of one table, every column as stored (ids included), in key order. */
std::vector<std::string> rowsAsStored (sv::db::Database& db, const std::string& table)
{
    std::vector<std::string> cols;
    { auto st = db.prepare ("SELECT name FROM pragma_table_info('" + table + "') ORDER BY cid"); while (st.step()) cols.push_back (st.text (0)); }
    REQUIRE_FALSE (cols.empty());
    std::string sql = "SELECT ";
    for (std::size_t i = 0; i < cols.size(); ++i) sql += (i ? " || '|' || " : "") + std::string ("quote(\"") + cols[i] + "\")";
    sql += " FROM \"" + table + "\" ORDER BY 1";
    std::vector<std::string> out;
    auto st = db.prepare (sql);
    while (st.step()) out.push_back (table + ": " + st.text (0));
    return out;
}

/** Every organisation table as stored: equal lists mean the tables are equal row for row, column for column. */
std::vector<std::string> allAsStored (sv::db::Database& db)
{
    std::vector<std::string> out;
    for (auto* t : organisationTables) { auto r = rowsAsStored (db, t); out.insert (out.end(), r.begin(), r.end()); }
    return out;
}

/** Every row of one table with every column, where a row id that differs between two databases is replaced by
    what it identifies: a node by its UUID, an icon by its key or SHA-256, a sample by its content hash and
    library-relative path, a virtual sample by its UUID. The table's own id column is left out. Sorted. */
std::vector<std::string> rowsByIdentity (sv::db::Database& db, const std::string& table, const std::string& without = {})
{
    const std::map<std::string, std::string> identity {
        { "parent_id", "(SELECT quote(uuid) FROM collection_nodes WHERE id = t.parent_id)" },
        { "node_id", "(SELECT quote(uuid) FROM collection_nodes WHERE id = t.node_id)" },
        { "icon_id", "(SELECT quote(COALESCE(builtin_key, sha256)) FROM icons WHERE id = t.icon_id)" },
        { "sample_id", "(SELECT hex(content_hash) || ':' || rel_path FROM sample_files WHERE id = t.sample_id)" },
        { "virtual_id", "(SELECT quote(uuid) FROM virtual_samples WHERE id = t.virtual_id)" },
    };
    std::vector<std::string> cols;
    { auto st = db.prepare ("SELECT name FROM pragma_table_info('" + table + "') ORDER BY cid"); while (st.step()) cols.push_back (st.text (0)); }
    REQUIRE_FALSE (cols.empty());
    std::string sql;
    for (auto& c : cols)
    {
        if (c == "id" || c == without) continue;
        const auto it = identity.find (c);
        sql += (sql.empty() ? "" : " || '|' || ") + std::string ("'") + c + "=' || COALESCE(" + (it != identity.end() ? it->second : "quote(t.\"" + c + "\")") + ", 'NULL')";
    }
    std::vector<std::string> out;
    auto st = db.prepare ("SELECT " + sql + " FROM \"" + table + "\" t");
    while (st.step()) out.push_back (table + ": " + st.text (0));
    std::sort (out.begin(), out.end());
    return out;
}

/** The rows only in `a` ("- ...") and only in `b` ("+ ..."): empty when the two are equal row for row. */
std::string difference (std::vector<std::string> a, std::vector<std::string> b)
{
    std::sort (a.begin(), a.end()); std::sort (b.begin(), b.end());
    std::vector<std::string> onlyA, onlyB;
    std::set_difference (a.begin(), a.end(), b.begin(), b.end(), std::back_inserter (onlyA));
    std::set_difference (b.begin(), b.end(), a.begin(), a.end(), std::back_inserter (onlyB));
    std::string out;
    for (auto& r : onlyA) out += "- " + r + "\n";
    for (auto& r : onlyB) out += "+ " + r + "\n";
    return out;
}

/** The library as the file system has it: every file's SHA-256, size and modification time. */
struct LibraryFiles
{
    std::map<std::string, std::string> hashes;
    std::map<std::string, std::pair<std::uintmax_t, fs::file_time_type>> stat;
    explicit LibraryFiles (const fs::path& root) : hashes (orgtest::hashTree (root))
    {
        for (auto& e : fs::recursive_directory_iterator (root))
            if (e.is_regular_file()) stat[sv::relativeUtf8 (e.path(), root)] = { e.file_size(), e.last_write_time() };
    }
    bool operator== (const LibraryFiles& o) const { return hashes == o.hashes && stat == o.stat; }
};

struct Source
{
    svtest::TempDir dir;
    fs::path root, icons, backupFile;
    std::unique_ptr<sv::db::Database> db;
    Built built;
    std::unique_ptr<LibraryFiles> audioBefore;
    Source()
    {
        root = dir.path / "Samples SSD";
        writeAudio (root);
        audioBefore = std::make_unique<LibraryFiles> (root);
        REQUIRE (audioBefore->hashes.size() == 8);
        db = openScanned (dir.path / "source", root);
        icons = dir.path / "source" / "data" / "icons";
        built = build (*db, icons);
        backupFile = dir.path / "backups" / "Organisation.svorg.json";
        fs::create_directories (backupFile.parent_path());
    }
    BackupOptions options() const { BackupOptions o; o.iconFolder = icons; o.createdBy = "Sonic Vault acceptance test"; return o; }
};

} // namespace

TEST_CASE ("Backup acceptance: the fixture is a schema 14 library with every kind of organisation row, version 2 undo records and Recently deleted entries", "[organisation][backup][acceptance]")
{
    Source s;
    auto& db = *s.db;
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_nodes") == nodesMade);
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_nodes WHERE kind = 'collection'") == 1);
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_nodes WHERE kind = 'smart_folder'") == 2);
    CHECK (db.scalarInt ("SELECT count(*) FROM saved_queries") == 4);            // two smart folders' rules and two saved searches
    CHECK (db.scalarInt ("SELECT count(*) FROM icons WHERE kind = 'custom'") == 1);
    CHECK (s.built.originalItems == 11);
    CHECK (s.built.virtualItems == 7);
    CHECK (s.built.virtualSamples == 7);
    CHECK (s.built.deleted == 2);
    CHECK (s.built.markers == 3);
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history") >= 7);
    CHECK (journalSteps (db) >= 30);
    CHECK (journalStepsV2 (db) >= 4);
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance: restored over the same library after its organisation was deleted, every organisation table is equal row for row", "[organisation][backup][acceptance]")
{
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    const auto asMade = allAsStored (db);
    const auto byIdentity = [&] { std::vector<std::string> all; for (auto* t : organisationTables) { auto r = rowsByIdentity (db, t); all.insert (all.end(), r.begin(), r.end()); } return all; };
    const auto identityAsMade = byIdentity();
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    CHECK (difference (asMade, allAsStored (db)) == "");                       // making a backup changes nothing
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    CHECK (backup->summary.items == s.built.originalItems + s.built.virtualItems);

    // The person deletes everything: every top-level group and both saved searches.
    later();
    for (auto id : *o.children (std::nullopt)) ORG_REQUIRE_OK (o.remove (id));
    for (auto& saved : *o.savedSearches()) ORG_REQUIRE_OK (o.deleteSavedSearch (saved.id));
    REQUIRE (db.scalarInt ("SELECT count(*) FROM collection_nodes WHERE trashed_at IS NULL") == 0);
    REQUIRE (db.scalarInt ("SELECT count(*) FROM collection_items") == 0);
    const auto emptied = allAsStored (db);

    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->byContent == s.built.originalItems);
    CHECK (plan->virtualSamples == s.built.virtualItems);
    CHECK (plan->unresolved == 0);
    CHECK (plan->virtualInRecentlyDeleted == 3);                               // one deleted before the backup, two by deleting the folders
    CHECK (plan->virtualPutBack == 2);
    CHECK (difference (emptied, allAsStored (db)) == "");                      // the check changes nothing
    RestoreOptions ro;
    ro.mode = RestoreMode::replace; ro.confirmReplace = true; ro.iconFolder = s.icons;
    ro.safetyBackup = s.dir.path / "backups" / "before-restore.json";
    auto report = restore (o, *plan, ro);
    ORG_REQUIRE_OK (report);
    CHECK (report->items == s.built.originalItems + s.built.virtualItems);
    CHECK (report->pending == 0);
    CHECK (report->virtualPutBack == 2);
    CHECK (report->undoable);

    // Row for row, by what each row identifies (a restore may give rows new ids).
    CHECK (difference (identityAsMade, byIdentity()) == "");
    // And the references are shown again: no restored folder holds a virtual sample that the deletion moved to
    // Recently deleted (the two that were there when the backup was made stay there).
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_samples WHERE trashed_at IS NOT NULL") == s.built.deleted);

    // One undo step returns exactly the emptied organisation; redo restores again.
    ORG_REQUIRE_OK (o.undo());
    CHECK (difference (emptied, allAsStored (db)) == "");
    ORG_REQUIRE_OK (o.redo());
    CHECK (difference (identityAsMade, byIdentity()) == "");
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance: restored into an empty location, the organisation is equal row for row; what a backup does not carry is counted", "[organisation][backup][acceptance]")
{
    Source s;
    Organiser so (*s.db);
    ORG_REQUIRE_OK (writeBackupFile (so, s.backupFile, s.options()));
    const auto sourceRows = allAsStored (*s.db);

    // An empty location: a new data folder and a new database; the same audio registered and scanned there.
    const auto location = s.dir.path / "restored";
    REQUIRE_FALSE (fs::exists (location));
    auto target = openScanned (location, s.root);
    REQUIRE (target->scalarText ("SELECT uuid FROM libraries") != s.db->scalarText ("SELECT uuid FROM libraries"));
    for (auto* t : organisationTables) { CAPTURE (t); REQUIRE (target->scalarInt (std::string ("SELECT count(*) FROM ") + t + (std::string (t) == "icons" ? " WHERE kind = 'custom'" : "")) == 0); }
    const auto emptyRows = allAsStored (*target);
    Organiser to (*target);
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    auto plan = planRestore (to, *backup);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->byContent == s.built.originalItems);
    CHECK (plan->unresolved == s.built.virtualItems);          // a backup names virtual samples; it does not hold them
    CHECK (difference (emptyRows, allAsStored (*target)) == "");
    RestoreOptions ro;
    ro.mode = RestoreMode::replace; ro.confirmReplace = true;
    ro.iconFolder = location / "data" / "icons";
    ro.safetyBackup = location / "before-restore.json";
    auto report = restore (to, *plan, ro);
    ORG_REQUIRE_OK (report);
    CHECK (report->items == s.built.originalItems);
    CHECK (report->pending == s.built.virtualItems);
    CHECK (report->iconsStored == 1);

    // Equal row for row, every column: the tree, the smart folders' rules and the saved searches, the icons, the pack project.
    for (auto* t : { "collection_nodes", "saved_queries", "pack_projects" })
    {
        CAPTURE (t);
        CHECK (difference (rowsByIdentity (*s.db, t), rowsByIdentity (*target, t)) == "");
        CHECK (rowsByIdentity (*target, t).size() == rowsByIdentity (*s.db, t).size());
    }
    CHECK (rowsByIdentity (*target, "collection_nodes").size() == (std::size_t) nodesMade);
    // The icons too, but for one column: an icon row's created_at is when this database first stored the icon
    // (a backup does not carry it; contract C7 1.0 lists an icon's members).
    CHECK (difference (rowsByIdentity (*s.db, "icons", "created_at"), rowsByIdentity (*target, "icons", "created_at")) == "");
    CHECK (rowsByIdentity (*target, "icons").size() == 2);
    // The custom icon's file is there, byte for byte.
    const auto sha = target->scalarText ("SELECT sha256 FROM icons WHERE kind = 'custom'");
    CHECK (orgtest::readText (location / "data" / "icons" / (sha + ".png")) == orgtest::readText (s.icons / (sha + ".png")));
    // Every reference to an original file is there, in its place.
    {
        std::vector<std::string> want, got;
        for (auto& r : rowsByIdentity (*s.db, "collection_items")) if (r.find ("item_kind='original'") != std::string::npos) want.push_back (r);
        got = rowsByIdentity (*target, "collection_items");
        CHECK (want.size() == (std::size_t) s.built.originalItems);
        CHECK (difference (want, got) == "");
    }
    // Every reference to a virtual sample is kept in its place as "not found after restore", naming the virtual sample.
    {
        auto place = [] (sv::db::Database& db, const char* sql) { std::vector<std::string> out; auto st = db.prepare (sql); while (st.step()) out.push_back (st.text (0)); std::sort (out.begin(), out.end()); return out; };
        const auto want = place (*s.db, "SELECT n.uuid || ' ' || c.sort_key || ' ' || v.uuid FROM collection_items c JOIN collection_nodes n ON n.id = c.node_id"
                                        " JOIN virtual_samples v ON v.id = c.virtual_id");
        const auto got = place (*target, "SELECT n.uuid || ' ' || p.sort_key || ' ' || json_extract(p.reference_json, '$.virtualUuid') FROM collection_pending_items p"
                                         " JOIN collection_nodes n ON n.id = p.node_id");
        CHECK (want.size() == (std::size_t) s.built.virtualItems);
        CHECK (difference (want, got) == "");
    }
    // Not carried by an organisation backup (contract C7 1.0): the virtual samples themselves with their recipes,
    // versions, slice markers and Recently deleted state, and the undo history.
    CHECK (target->scalarInt ("SELECT count(*) FROM virtual_samples") == 0);
    CHECK (target->scalarInt ("SELECT count(*) FROM virtual_slices") == 0);
    CHECK (target->scalarInt ("SELECT count(*) FROM virtual_recipe_history") == 0);
    CHECK (target->scalarInt ("SELECT count(*) FROM recipes") == 0);
    CHECK (journalSteps (*target) == 1);                       // the restore itself
    CHECK (to.undoLabel() == "Restore organisation");
    ORG_REQUIRE_OK (to.undo());
    CHECK (difference (emptyRows, allAsStored (*target)) == "");

    CHECK (difference (sourceRows, allAsStored (*s.db)) == ""); // the source is untouched
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance: a restore over an existing organisation replaces nothing unless that is confirmed, and by default adds beside it", "[organisation][backup][acceptance]")
{
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    const auto before = allAsStored (db);
    const auto steps = journalSteps (db);
    const auto safety = s.dir.path / "backups" / "before-restore.json";

    // Replace without the confirmation, or without a safety backup, or with one that cannot be written: refused.
    RestoreOptions ro;
    ro.iconFolder = s.icons;
    ro.mode = RestoreMode::replace; ro.safetyBackup = safety;
    CHECK (restore (o, *plan, ro).error().code == errc::notAllowed);
    ro.confirmReplace = true; ro.safetyBackup.reset();
    CHECK (restore (o, *plan, ro).error().code == errc::invalidArgument);
    ro.safetyBackup = s.dir.path / "no such folder" / "before-restore.json";
    CHECK (restore (o, *plan, ro).error().code == errc::io);
    // A safety backup inside the library is refused too (nothing is ever written there).
    ro.safetyBackup = s.root / "before-restore.json";
    CHECK_FALSE (restore (o, *plan, ro).ok());
    CHECK (difference (before, allAsStored (db)) == "");
    CHECK (journalSteps (db) == steps);
    CHECK_FALSE (fs::exists (safety));
    CHECK_FALSE (fs::exists (s.root / "before-restore.json"));

    // The default adds the backup as a new group: every existing row stays exactly as it was.
    RestoreOptions add;
    add.iconFolder = s.icons;
    REQUIRE (add.mode == RestoreMode::addAsGroup);
    auto report = restore (o, *plan, add);
    ORG_REQUIRE_OK (report);
    REQUIRE (report->group);
    CHECK (journalSteps (db) == steps + 1);
    {
        auto was = before, after = allAsStored (db);
        std::sort (was.begin(), was.end()); std::sort (after.begin(), after.end());
        std::vector<std::string> lost;
        std::set_difference (was.begin(), was.end(), after.begin(), after.end(), std::back_inserter (lost));
        std::string text; for (auto& r : lost) text += r + "\n";
        CHECK (text == "");
        CHECK (db.scalarInt ("SELECT count(*) FROM collection_nodes") == 2 * nodesMade + 1);
        CHECK (db.scalarInt ("SELECT count(*) FROM collection_items") == 2 * (s.built.originalItems + s.built.virtualItems));
        CHECK (db.scalarInt ("SELECT count(DISTINCT uuid) FROM collection_nodes") == 2 * nodesMade + 1);
    }
    ORG_REQUIRE_OK (o.undo());
    CHECK (difference (before, allAsStored (db)) == "");

    // Confirmed, with a safety backup: replaced; the safety backup holds what was there.
    ro.safetyBackup = safety;
    ORG_REQUIRE_OK (restore (o, *plan, ro));
    auto kept = readBackupFile (safety);
    ORG_REQUIRE_OK (kept);
    CHECK (kept->summary.items == s.built.originalItems + s.built.virtualItems);
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance: a truncated or corrupted backup file is refused, and nothing changes", "[organisation][backup][acceptance]")
{
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    const std::string good = orgtest::readText (s.backupFile);
    REQUIRE (good.size() > 4000);
    ORG_REQUIRE_OK (readBackup (good));
    const auto before = allAsStored (db);
    const auto steps = journalSteps (db);
    const auto bad = s.dir.path / "backups" / "damaged.svorg.json";
    auto write = [&] (const std::string& text) { std::ofstream f (bad, std::ios::binary | std::ios::trunc); f.write (text.data(), (std::streamsize) text.size()); };

    // The document ends at its last brace; the file has a line end after it. Without that line end the document is
    // whole, and is accepted; cut anywhere before it (64 evenly spread lengths, nothing, one byte, one byte short of
    // the brace) it is refused.
    const std::size_t whole = good.find_last_not_of (" \t\r\n") + 1;
    REQUIRE (whole == good.size() - 1);
    ORG_REQUIRE_OK (readBackup (good.substr (0, whole)));
    int truncated = 0, truncatedRefused = 0;
    std::vector<std::size_t> lengths { 0, 1, whole - 1 };
    for (std::size_t i = 1; i < 64; ++i) lengths.push_back (whole * i / 64);
    for (auto n : lengths)
    {
        write (good.substr (0, n));
        ++truncated;
        auto r = readBackupFile (bad);
        if (! r.ok()) ++truncatedRefused; else UNSCOPED_INFO ("accepted when cut to " << n << " bytes");
    }
    CHECK (truncated == 66);
    CHECK (truncatedRefused == truncated);

    // One byte changed (its lowest bit flipped), at every 5th position of the file.
    int corrupted = 0, corruptedRefused = 0;
    std::map<std::string, int> reasons;
    for (std::size_t at = 0; at < good.size(); at += 5)
    {
        std::string text = good;
        text[at] = (char) (text[at] ^ 0x01);
        ++corrupted;
        auto r = readBackup (text);
        if (! r.ok()) { ++corruptedRefused; ++reasons[r.error().code]; } else UNSCOPED_INFO ("accepted with byte " << at << " changed from '" << good[at] << "'");
    }
    CHECK (corrupted >= 800);
    CHECK (corruptedRefused == corrupted);
    for (auto& [code, n] : reasons) UNSCOPED_INFO (n << " refused as " << code);
    CHECK_FALSE (reasons.empty());
    // The same through the file, for a sample of positions; a block of zeros; the file doubled; another file's bytes.
    int files = 0, filesRefused = 0;
    auto tryFile = [&] (const std::string& text) { write (text); ++files; if (! readBackupFile (bad).ok()) ++filesRefused; };
    for (std::size_t at = 7; at < good.size(); at += good.size() / 40) { std::string text = good; text[at] = (char) (text[at] ^ 0x01); tryFile (text); }
    { std::string text = good; text.replace (text.size() / 2, 512, std::string (512, '\0')); tryFile (text); }
    tryFile (good + good);
    tryFile (orgtest::readText (pngFixture ("rgba8-dynamic-allfilters.png")));
    CHECK (files >= 40);
    CHECK (filesRefused == files);

    CHECK (difference (before, allAsStored (db)) == "");
    CHECK (journalSteps (db) == steps);
    CHECK (orgtest::readText (s.backupFile) == good);
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance: no backup or restore step writes, changes or adds a file in the library (INV-01)", "[organisation][backup][acceptance][inv01]")
{
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    // A backup is never written inside the library.
    const auto steps = journalSteps (db);
    CHECK_FALSE (writeBackupFile (o, s.root / "Organisation.svorg.json", s.options()).ok());
    CHECK_FALSE (writeBackupFile (o, s.root / "Bass" / "Organisation.svorg.json", s.options()).ok());
    CHECK (journalSteps (db) == steps);
    CHECK (*s.audioBefore == LibraryFiles (s.root));
    // Back up, check, add as a group, undo, redo, replace, undo: the library's files are as they were.
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    RestoreOptions add; add.iconFolder = s.icons;
    ORG_REQUIRE_OK (restore (o, *plan, add));
    ORG_REQUIRE_OK (o.undo());
    ORG_REQUIRE_OK (o.redo());
    RestoreOptions replace; replace.iconFolder = s.icons; replace.mode = RestoreMode::replace; replace.confirmReplace = true;
    replace.safetyBackup = s.dir.path / "backups" / "before-restore.json";
    ORG_REQUIRE_OK (restore (o, *plan, replace));
    ORG_REQUIRE_OK (o.undo());
    ORG_REQUIRE_OK (resolvePending (o));
    const LibraryFiles after (s.root);
    CHECK (after.hashes == s.audioBefore->hashes);
    CHECK (after.stat == s.audioBefore->stat);
    CHECK (after.hashes.size() == 8);
}

TEST_CASE ("Backup acceptance: a reference to a virtual sample in Recently deleted is restored, never reported as not found", "[organisation][backup][acceptance][trash]")
{
    // Found by the acceptance tests above (22 December 2026): the check looked only at virtual samples outside
    // Recently deleted, so every reference to one inside it came back as "Not found after restore" with the
    // reason "the virtual sample is not in this library database", although the sample was there.
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    const auto id = [&] (const char* name) { return db.scalarInt (std::string ("SELECT id FROM virtual_samples WHERE name = '") + name + "'"); };
    const auto deletedAt = [&] (const char* name) { return db.scalarText (std::string ("SELECT COALESCE(trashed_at, '') FROM virtual_samples WHERE name = '") + name + "'"); };
    REQUIRE (deletedAt ("Sub_E") != "");                       // in Recently deleted when the backup is made; a folder still refers to it
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    later();
    ORG_REQUIRE_OK (moveVirtualSamplesToRecentlyDeleted (o, noGuard, { id ("Reese F") }));   // deleted after the backup
    const auto before = allAsStored (db);
    const auto reeseDeletedAt = deletedAt ("Reese F");
    REQUIRE (reeseDeletedAt > backup->summary.createdAt);

    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->virtualSamples == s.built.virtualItems);
    CHECK (plan->unresolved == 0);
    CHECK (plan->virtualInRecentlyDeleted == 2);
    CHECK (plan->virtualPutBack == 1);
    CHECK (std::count (plan->warnings.begin(), plan->warnings.end(),
                       std::string ("1 virtual sample was moved to Recently Deleted after this backup was made; restoring puts it back.")) == 1);
    CHECK (difference (before, allAsStored (db)) == "");

    RestoreOptions add; add.iconFolder = s.icons;
    auto report = restore (o, *plan, add);
    ORG_REQUIRE_OK (report);
    CHECK (report->items == s.built.originalItems + s.built.virtualItems);
    CHECK (report->pending == 0);
    CHECK (report->virtualPutBack == 1);
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_pending_items") == 0);
    CHECK (deletedAt ("Reese F") == "");                       // back, with its references
    CHECK (deletedAt ("Sub_E") != "");                         // as it was when the backup was made
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_items WHERE virtual_id = " + std::to_string (id ("Sub_E"))) == 2);
    const auto restored = allAsStored (db);
    // One undo step: the organisation and Recently deleted exactly as before (the same deletion time); redo exact.
    ORG_REQUIRE_OK (o.undo());
    CHECK (difference (before, allAsStored (db)) == "");
    CHECK (deletedAt ("Reese F") == reeseDeletedAt);
    ORG_REQUIRE_OK (o.redo());
    CHECK (difference (restored, allAsStored (db)) == "");

    // Looking again for references kept as not found does not take one out of Recently deleted behind the person's back.
    ORG_REQUIRE_OK (o.undo());
    const auto folder = db.scalarInt ("SELECT id FROM collection_nodes WHERE name = 'Atmospheres'");
    db.prepare ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at, last_checked_at) VALUES (?1, 'x', ?2, 'test', ?3, ?3)")
        .bind (1, folder).bind (2, "{\"kind\":\"virtual\",\"virtualUuid\":\"" + db.scalarText ("SELECT uuid FROM virtual_samples WHERE name = 'Sub_E'") + "\",\"name\":\"Sub_E\",\"source\":null}")
        .bind (3, sv::nowIso()).exec();
    auto matched = resolvePending (o);
    ORG_REQUIRE_OK (matched);
    CHECK (*matched == 0);
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_pending_items") == 1);
    CHECK (deletedAt ("Sub_E") != "");
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance: a virtual sample deleted in the same millisecond as the backup was made counts as deleted before it", "[organisation][backup][acceptance][trash]")
{
    // The rule compares virtual_samples.trashed_at with the backup's createdAt, both to the millisecond (lead's
    // decision of 22 December 2026 for 0.2.0: exact within one library database; across machines it relies on
    // their clocks). Equal times: the sample stays in Recently deleted. One millisecond later: it is put back.
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    const std::string made = backup->summary.createdAt;
    REQUIRE (made.size() == 24);                               // 2026-12-22T01:17:47.196Z
    REQUIRE (made.substr (19, 1) == ".");
    const int ms = std::stoi (made.substr (20, 3));
    char next[8]; std::snprintf (next, sizeof next, "%03d", ms + 1);
    later();
    // One millisecond later; for a backup made at .999, the clock's own later time instead.
    const std::string oneLater = ms < 999 ? made.substr (0, 20) + next + "Z" : sv::nowIso();
    REQUIRE (oneLater > made);
    const auto reese = db.scalarInt ("SELECT id FROM virtual_samples WHERE name = 'Reese F'");
    const auto amen = db.scalarInt ("SELECT id FROM virtual_samples WHERE name = 'Amen chopped'");
    // Set directly: the two times a clock can give that the rule must tell apart.
    db.prepare ("UPDATE virtual_samples SET trashed_at = ?1 WHERE id = ?2").bind (1, made).bind (2, reese).exec();
    db.prepare ("UPDATE virtual_samples SET trashed_at = ?1 WHERE id = ?2").bind (1, oneLater).bind (2, amen).exec();

    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->unresolved == 0);
    CHECK (plan->virtualInRecentlyDeleted == 3);               // Sub_E (before the backup), Reese F (the same millisecond), Amen chopped (one later)
    CHECK (plan->virtualPutBack == 1);
    RestoreOptions add; add.iconFolder = s.icons;
    auto report = restore (o, *plan, add);
    ORG_REQUIRE_OK (report);
    CHECK (report->virtualPutBack == 1);
    CHECK (report->pending == 0);
    CHECK (db.scalarText ("SELECT COALESCE(trashed_at, '') FROM virtual_samples WHERE id = " + std::to_string (reese)) == made);
    CHECK (db.scalarText ("SELECT COALESCE(trashed_at, '') FROM virtual_samples WHERE id = " + std::to_string (amen)) == "");
    ORG_REQUIRE_OK (o.undo());
    CHECK (db.scalarText ("SELECT COALESCE(trashed_at, '') FROM virtual_samples WHERE id = " + std::to_string (amen)) == oneLater);
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance (today's behaviour, pinned; owner question Q6 open): replacing leaves the replaced folders' own virtual samples in the database, in no folder, not in Recently deleted", "[organisation][backup][acceptance][pinned]")
{
    // Deleting a folder by hand moves the virtual samples only it used to Recently deleted (test_virtual_edits.cpp).
    // "Replace my organisation" does not: it removes the folders and leaves those samples where they are, used by
    // nothing. Not changed here (virtual samples outside folders are paused under Q6); the restore dialogue says so
    // (OrganisationBackupDialog::replaceConsequenceText). This test fails when the behaviour changes, on purpose:
    // change the dialogue's text with it.
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    later();
    // Made after the backup: a folder with a virtual sample only it uses.
    const auto after = make (o, NodeKind::folder, "Made after the backup");
    const auto source = db.scalarInt ("SELECT id FROM sample_files WHERE filename = 'Apache_172.wav'");
    auto recipe = sv::recipe::makeNeutral ({ db.scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source)), "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
    recipe.region.endFrame = 30000;
    auto made = sv::editor::RecipeStore (db).create (source, "Apache idea", recipe);
    REQUIRE (made.ok());
    const auto v = made->id;
    ORG_REQUIRE_OK (o.addItems (after, { { ItemRef::Kind::virtualSample, v } }));
    const auto row = [&] { return rowsAsStored (db, "virtual_samples"); };
    const auto samplesBefore = row();
    const auto deletedBefore = recentlyDeletedVirtualSamples (db)->size();
    const auto stateBefore = allAsStored (db);

    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    RestoreOptions replace; replace.iconFolder = s.icons; replace.mode = RestoreMode::replace; replace.confirmReplace = true;
    replace.safetyBackup = s.dir.path / "backups" / "before-restore.json";
    ORG_REQUIRE_OK (restore (o, *plan, replace));

    // Pinned: the sample is still there, exactly as it was, used by nothing, and not in Recently deleted.
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_nodes WHERE name = 'Made after the backup'") == 0);
    CHECK (difference (samplesBefore, row()) == "");
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_samples WHERE id = " + std::to_string (v) + " AND trashed_at IS NULL") == 1);
    CHECK (db.scalarInt ("SELECT count(*) FROM collection_items WHERE virtual_id = " + std::to_string (v)) == 0);
    CHECK (*o.virtualReferences (v) == 0);
    CHECK (recentlyDeletedVirtualSamples (db)->size() == deletedBefore);
    CHECK (db.scalarInt ("SELECT count(*) FROM virtual_recipe_history WHERE virtual_id = " + std::to_string (v)) == 1);
    // Nothing is lost: the safety backup names it in its folder, and one undo step brings the folder back with it.
    auto safety = readBackupFile (*replace.safetyBackup);
    ORG_REQUIRE_OK (safety);
    CHECK (sv::json::write (safety->document).find ("Apache idea") != std::string::npos);
    ORG_REQUIRE_OK (o.undo());
    CHECK (difference (stateBefore, allAsStored (db)) == "");
    CHECK (*o.virtualReferences (v) == 1);
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("Backup acceptance: a backup that is saved can always be read back; a stored reference with members missing is written whole", "[organisation][backup][acceptance]")
{
    // Found by the organisation screenshot mode (22 December 2026): a reference kept as not found whose stored
    // JSON had no contentHash and no sizeBytes was copied into the backup as it was, and the restore check then
    // refused the backup the same build had just written ("item 20 is missing contentHash").
    Source s;
    auto& db = *s.db;
    Organiser o (db);
    const auto folder = db.scalarInt ("SELECT id FROM collection_nodes WHERE name = 'Atmospheres'");
    auto keep = [&] (const std::string& key, const std::string& json)
    {
        db.prepare ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at, last_checked_at) VALUES (?1, ?2, ?3, 'no sample with this content or path', ?4, ?4)")
            .bind (1, folder).bind (2, key).bind (3, json).bind (4, sv::nowIso()).exec();
    };
    keep ("x1", "{\"kind\":\"original\",\"library\":\"Samples SSD\",\"relPath\":\"Stabs/Hoover_Stab_Rave_F_172.wav\",\"filename\":\"Hoover_Stab_Rave_F_172.wav\"}");
    keep ("x2", "{\"kind\":\"virtual\",\"virtualUuid\":\"01a29b53-7334-7370-b1f7-000000000001\",\"extra\":1}");
    const auto before = allAsStored (db);
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    CHECK (backup->summary.pendingItems == 2);
    const auto text = orgtest::readText (s.backupFile);
    CHECK (text.find ("Hoover_Stab_Rave_F_172.wav") != std::string::npos);
    CHECK (text.find ("\"extra\"") == std::string::npos);
    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->unresolved == 2);
    CHECK (difference (before, allAsStored (db)) == "");       // the stored references themselves are not rewritten

    // One that names no file cannot be written whole: no file is saved, and the reason says which reference.
    keep ("x3", "{\"kind\":\"original\",\"library\":\"Samples SSD\"}");
    const auto other = s.dir.path / "backups" / "second.svorg.json";
    auto refused = writeBackupFile (o, other, s.options());
    REQUIRE_FALSE (refused.ok());
    CHECK (refused.error().message.find ("names no file") != std::string::npos);
    CHECK_FALSE (fs::exists (other));
    int leftovers = 0;
    for (auto& e : fs::directory_iterator (other.parent_path())) if (e.path().filename().string().find (".tmp-") != std::string::npos) ++leftovers;
    CHECK (leftovers == 0);
    CHECK (orgtest::readText (s.backupFile) == text);
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("SV-BETA-009: the update of names on a populated library changes no value you set, cleared, rejected or locked, and nothing else of yours", "[organisation][acceptance][owner]")
{
    Source s;
    auto& db = *s.db;
    auto sample = [&] (const char* name) { return db.scalarInt (std::string ("SELECT id FROM sample_files WHERE filename = '") + name + "'"); };
    const auto set = sample ("Reese_Bass_F#_174.wav"), cleared = sample ("Amen_170.wav"), rejected = sample ("Hoover_G_172.wav"), locked = sample ("Think_168.wav");
    sv::library::setUserAttribute (db, set, "root_note", 31.0, std::nullopt, false);
    sv::library::setUserAttribute (db, set, "bpm", 151.0, std::nullopt, false);
    sv::library::setUserAttribute (db, set, "key", std::nullopt, std::string ("D# major"), false);
    sv::library::setUserPrimaryCategory (db, set, db.scalarInt ("SELECT id FROM taxonomy WHERE slug = 'vocals.fx'"));
    sv::library::setUserContentType (db, set, std::string ("loop"), false);
    for (const char* f : { "root_note", "bpm", "key" }) sv::library::clearUserAttribute (db, cleared, f);
    sv::library::clearUserCategory (db, cleared);
    sv::library::rejectLabel (db, rejected, db.scalarInt ("SELECT taxon_id FROM sample_labels WHERE is_primary = 1 AND sample_id = " + std::to_string (rejected)));
    db.exec ("UPDATE sample_attributes SET locked = 1 WHERE sample_id = " + std::to_string (locked));
    db.exec ("UPDATE sample_labels SET locked = 1 WHERE sample_id = " + std::to_string (locked));
    for (auto id : { set, cleared, locked }) { sv::library::setRating (db, id, 4); sv::library::setFavourite (db, id, true); sv::library::setNotes (db, id, "mine, FX"); sv::library::addTag (db, id, "fx"); }
    auto yours = [&]
    {
        std::vector<std::string> v;
        auto add = [&] (const std::string& sql) { auto st = db.prepare (sql); while (st.step()) v.push_back (st.text (0)); };
        add ("SELECT 'attribute ' || sample_id || attr_key || quote(value_num) || quote(value_text) || value_state || source || locked || updated_at FROM sample_attributes WHERE source LIKE 'user_%' OR locked = 1");
        add ("SELECT 'label ' || sample_id || '|' || taxon_id || state || source || confidence || is_primary || locked || updated_at FROM sample_labels WHERE source LIKE 'user_%' OR locked = 1 OR state = 'rejected'");
        add ("SELECT 'type ' || id || quote(content_type_user) || status || filename || rel_path || size_bytes || '|' || mtime_ns FROM sample_files");
        add ("SELECT 'user ' || sample_id || rating || favourite || quote(notes) || updated_at FROM sample_user");
        add ("SELECT 'tag ' || sample_id || '|' || tag_id || source FROM sample_tags");
        return v;
    };
    const auto mine = yours(), organisation = allAsStored (db);
    REQUIRE (mine.size() >= 25);
    db.exec ("UPDATE analysis_stages SET version = 'filename/1.4' WHERE stage = 'filename'");
    const auto decoded = db.scalarText ("SELECT group_concat(sample_id || version || state, ',') FROM (SELECT * FROM analysis_stages WHERE stage = 'decode' ORDER BY sample_id)");
    CHECK (sv::library::updateMetadata (db, {}, false) == 8);
    CHECK (difference (mine, yours()) == "");
    CHECK (difference (organisation, allAsStored (db)) == "");
    CHECK (db.scalarText ("SELECT group_concat(sample_id || version || state, ',') FROM (SELECT * FROM analysis_stages WHERE stage = 'decode' ORDER BY sample_id)") == decoded);   // nothing decoded
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}

TEST_CASE ("SV-BETA-013: stored rules of every version are written back byte for byte, and a backup restores a plain-words rule", "[organisation][backup][acceptance][owner]")
{
    using namespace sv::search;
    // Versions 1 and 2 with every member, and the forms Phase 1 to 0.2.0 wrote.
    for (const char* json : { "{\"version\":1}", "{\"version\":1,\"text\":\"Test123\"}", "{\"version\":1,\"text\":\"808_Bass_01_F\"}", "{\"version\":2,\"text\":\"amen 170\",\"match\":\"any\"}",
                              "{\"version\":1,\"text\":\"breaks 165-180\",\"categories\":[\"bass.reese\"],\"genres\":[\"jungle\"],\"bpmMin\":170,\"bpmMax\":176,\"pitchClass\":6,\"durationMinMs\":0,\"durationMaxMs\":300,"
                              "\"minRating\":3,\"favouritesOnly\":true,\"duplicatesOnly\":true,\"needsReview\":true,\"music\":\"only\",\"contentTypes\":[\"loop\"],\"sort\":\"bpm\",\"descending\":true}" })
    {
        CAPTURE (json);
        const auto q = parseSmartQuery (json);
        REQUIRE (q.query);
        CHECK (sv::json::write (toJson (*q.query)) == json);
    }
    Source s;
    Organiser o (*s.db);
    SmartQuery exact; exact.text = "Test123"; exact.textExact = true;
    ORG_REQUIRE_OK (o.createSmartFolder ("Plain words", std::nullopt, exact));
    ORG_REQUIRE_OK (writeBackupFile (o, s.backupFile, s.options()));
    auto backup = readBackupFile (s.backupFile);
    ORG_REQUIRE_OK (backup);
    CHECK (orgtest::readText (s.backupFile).find ("\"textMode\"") != std::string::npos);
    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    RestoreOptions add; add.iconFolder = s.icons;
    ORG_REQUIRE_OK (restore (o, *plan, add));
    CHECK (s.db->scalarInt ("SELECT count(*) FROM saved_queries WHERE query_json = '{\"version\":3,\"text\":\"Test123\",\"textMode\":\"exact\"}'") == 2);
}

TEST_CASE ("Groups: every node of a populated library is shown in at least one area; none is lost or changed, and no file is touched", "[organisation][groups][acceptance]")
{
    Source s;
    Organiser o (*s.db);
    const auto before = allAsStored (*s.db);
    std::set<std::int64_t> shown;
    for (auto a : { Area::groups, Area::collections, Area::packBuilder })
    {
        auto rows = areaTree (o, a);
        ORG_REQUIRE_OK (rows);
        std::set<std::int64_t> here;
        for (auto& r : *rows) { CHECK (here.insert (r.id.value).second); shown.insert (r.id.value); }   // once in each
    }
    CHECK ((std::int64_t) shown.size() == s.db->scalarInt ("SELECT count(*) FROM collection_nodes"));
    CHECK (unreachableNodes (o)->empty());
    CHECK (destinations (o, "", 1000)->size() > 5);
    CHECK (difference (before, allAsStored (*s.db)) == "");
    CHECK (*s.audioBefore == LibraryFiles (s.root));
}
