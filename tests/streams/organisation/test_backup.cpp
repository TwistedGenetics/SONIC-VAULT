#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Icons.h"
#include "sv/library/Library.h"
#include "sv/core/Json.h"

using namespace sv::virt;
using orgtest::OrgDb;
namespace fs = std::filesystem;

namespace {
fs::path pngFixture (const std::string& name) { return svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / name; }

NodeId make (Organiser& o, NodeKind k, const std::string& name, std::optional<NodeId> parent = {})
{
    NewNode n; n.kind = k; n.name = name; n.parent = parent;
    auto r = o.create (n);
    if (! r) FAIL ("create " << name << ": " << r.error().message);
    return *r;
}

// A rich organisation: groups, a subgroup, nested folders, a collection (with the migration), smart
// folders, saved searches, colours, built-in and custom icons, collapsed nodes, display names, a song
// project's tempo, a description and items.
void build (Organiser& o, const OrgDb& t, const fs::path& iconFolder)
{
    const auto s = t.samples (40);
    auto ref = [&] (int i) { return ItemRef { ItemRef::Kind::sample, s[(std::size_t) i] }; };
    const auto projects = make (o, NodeKind::group, "My projects");
    NewNode song; song.kind = NodeKind::songProject; song.name = "Dark Jungle Track 001"; song.parent = projects; song.tempoBpm = 174; song.keyText = "F# minor";
    song.colour = "#33B9A9";
    const auto track = *o.create (song);
    const auto drums = make (o, NodeKind::folder, "Drums", track);
    REQUIRE (o.setIcon (drums, *o.builtinIcon ("category.drums")).ok());
    REQUIRE (o.setColour (drums, "#6BBBF3").ok());
    const auto kicks = make (o, NodeKind::folder, "Kicks", drums);
    REQUIRE (o.addItems (kicks, { ref (0), ref (1), ref (2) }).ok());
    const auto breaks = make (o, NodeKind::folder, "Breaks", drums);
    REQUIRE (o.addItems (breaks, { ref (3), ref (4) }).ok());
    REQUIRE (o.setItemDisplayName ((*o.items (breaks))[1].itemId, std::string ("Intro break")).ok());
    REQUIRE (o.setDescription (breaks, std::string ("Chopped and full breaks")).ok());
    const auto bass = make (o, NodeKind::folder, "Bass", track);
    REQUIRE (o.addItems (bass, { ref (5), ref (6), ref (7), ref (8) }).ok());
    REQUIRE (o.setCollapsed (bass, true).ok());
    const auto atmos = make (o, NodeKind::folder, "Atmospheres", track);
    auto icon = importIcon (o, pngFixture ("rgba8-dynamic-allfilters.png"), iconFolder);
    REQUIRE (icon.ok());
    REQUIRE (o.setIcon (atmos, icon->iconId).ok());
    REQUIRE (o.addItems (atmos, { ref (9) }).ok());
    const auto live = make (o, NodeKind::group, "Live sets", projects);
    if (o.capabilities().collectionKind)
    {
        const auto crate = make (o, NodeKind::collection, "Rollers set", live);
        REQUIRE (o.addItems (crate, { ref (10), ref (5), ref (11) }).ok());
    }
    else
    {
        const auto crate = make (o, NodeKind::folder, "Rollers set", live);
        REQUIRE (o.addItems (crate, { ref (10), ref (5), ref (11) }).ok());
    }
    const auto packs = make (o, NodeKind::group, "Sample pack projects");
    const auto pack = make (o, NodeKind::packProject, "TG Jungle Vol. 1", packs);
    REQUIRE (o.addItems (make (o, NodeKind::folder, "Reese Bass", pack), { ref (5), ref (12) }).ok());
    const auto smart = make (o, NodeKind::group, "Smart folders");
    sv::search::SmartQuery q; q.text = "breaks"; q.bpmMin = 165; q.bpmMax = 180;
    REQUIRE (o.createSmartFolder ("Breaks 165–180 BPM", smart, q).ok());
    sv::search::SmartQuery r; r.categories = { "bass.reese" }; r.pitchClass = 6;
    REQUIRE (o.createSmartFolder ("Bass in F#", smart, r).ok());
    REQUIRE (o.saveSearch ("Dark subs", orgtest::textQuery ("sub bass dark")).ok());
    REQUIRE (o.saveSearch ("Breaks for the 174 version", orgtest::textQuery ("breaks 170-176")).ok());
    // Reorder a little so the order is not creation order.
    REQUIRE (o.move (breaks, drums, 0).ok());
    REQUIRE (o.move (smart, std::nullopt, 0).ok());
}

// Recomputes the integrity value, so a test can build structurally wrong documents that pass the checksum.
std::string sealed (sv::json::Value doc)
{
    auto body = sv::json::Value::object();
    for (auto& [k, v] : doc.members()) if (k != "integrity") body.set (k, v);
    auto integrity = sv::json::Value::object();
    integrity.set ("algorithm", "sha256");
    integrity.set ("value", sv::sha256Hex (sv::json::write (body, true)));
    body.set ("integrity", integrity);
    return sv::json::write (body);
}

sv::json::Value replaceMember (const sv::json::Value& v, const std::string& key, sv::json::Value with)
{
    auto out = sv::json::Value::object();
    for (auto& [k, x] : v.members()) out.set (k, k == key ? with : x);
    return out;
}
} // namespace

TEST_CASE ("Backup C7: back up, check and restore in place reproduces the tree exactly; undo brings back what was there", "[organisation][backup]")
{
    const bool proposed = GENERATE (false, true);
    CAPTURE (proposed);
    OrgDb t (proposed);
    svtest::TempDir dir;
    Organiser o (*t.db);
    build (o, t, dir.path / "icons");
    const std::string tree = orgtest::dumpTree (*t.db);

    BackupOptions options;
    options.iconFolder = dir.path / "icons";
    options.createdBy = "Sonic Vault test";
    const auto file = dir.path / "Organisation.svorg.json";
    REQUIRE (writeBackupFile (o, file, options).ok());
    auto backup = readBackupFile (file);
    REQUIRE (backup.ok());
    CHECK (backup->summary.version == "1.0");
    CHECK (backup->summary.groups == 4);
    CHECK (backup->summary.smartFolders == 2);
    CHECK (backup->summary.savedSearches == 2);
    CHECK (backup->summary.items == 15);
    CHECK (backup->summary.customIcons == 1);
    CHECK (backup->summary.embeddedIcons == 1);
    CHECK (backup->summary.collections == (proposed ? 1 : 0));

    // Change the organisation, then restore the backup over it.
    REQUIRE (o.remove (*o.findByUuid (backup->document["nodes"].items()[0]["uuid"].asString())).ok());
    make (o, NodeKind::folder, "Made after the backup");
    REQUIRE (o.saveSearch ("Also after", orgtest::textQuery ("kick")).ok());
    const std::string changedTables = orgtest::dumpTables (*t.db);

    auto plan = planRestore (o, *backup);
    REQUIRE (plan.ok());
    CHECK (plan->byContent == 15);
    CHECK (plan->unresolved == 0);
    CHECK (plan->warnings.empty());
    // The safety backup of the current organisation must be written first, or nothing happens.
    RestoreOptions ro;
    ro.safetyBackup = dir.path / "no such folder" / "before-restore.json";
    CHECK (restore (o, *plan, ro).error().code == ErrorCode::io);
    CHECK (orgtest::dumpTables (*t.db) == changedTables);
    ro.safetyBackup = dir.path / "before-restore.json";
    auto report = restore (o, *plan, ro);
    REQUIRE (report.ok());
    auto safety = readBackupFile (dir.path / "before-restore.json");
    REQUIRE (safety.ok());
    CHECK (safety->summary.groups == 3);                      // the backup's first group was deleted after it was made
    CHECK (safety->summary.smartFolders == 0);
    CHECK (safety->summary.savedSearches == 3);
    CHECK (report->items == 15);
    CHECK (report->savedSearches == 2);
    CHECK (orgtest::dumpTree (*t.db) == tree);

    // One undo step returns the organisation as it was just before the restore.
    REQUIRE (o.undoLabel() == "Restore organisation");
    {
        auto u = o.undo();
        INFO ((u.ok() ? std::string() : u.error().message));
        REQUIRE (u.ok());
    }
    CHECK (orgtest::dumpTables (*t.db) == changedTables);
    REQUIRE (o.redo().ok());
    CHECK (orgtest::dumpTree (*t.db) == tree);

    // A second backup of the restored tree describes the same organisation.
    auto again = makeBackup (o, options);
    REQUIRE (again.ok());
    CHECK (sv::json::write ((*again)["nodes"]) == sv::json::write (backup->document["nodes"]));
    CHECK (sv::json::write ((*again)["savedSearches"]) == sv::json::write (backup->document["savedSearches"]));
}

TEST_CASE ("Backup C7: restoring into another database matches items by content, stores embedded icons, and keeps unmatched items", "[organisation][backup]")
{
    const bool proposed = GENERATE (false, true);
    CAPTURE (proposed);
    OrgDb source (proposed);
    svtest::TempDir dir;
    Organiser so (*source.db);
    build (so, source, dir.path / "icons-a");
    const std::string tree = orgtest::dumpTree (*source.db);
    BackupOptions options; options.iconFolder = dir.path / "icons-a";
    auto doc = makeBackup (so, options);
    REQUIRE (doc.ok());
    auto backup = readBackup (backupText (*doc));
    REQUIRE (backup.ok());

    // The same generated samples in another library database (another library UUID: paths alone would not match).
    OrgDb target (proposed);
    REQUIRE (target.db->scalarText ("SELECT uuid FROM libraries") != source.db->scalarText ("SELECT uuid FROM libraries"));
    // Two samples are not in this catalogue (different content and path).
    const auto missing = std::vector<std::int64_t> { target.samples (40)[3], target.samples (40)[9] };
    for (auto id : missing)
        target.db->exec ("UPDATE sample_files SET content_hash = randomblob(16), rel_path = rel_path || '.moved' WHERE id = " + std::to_string (id));
    Organiser to (*target.db);
    auto plan = planRestore (to, *backup);
    REQUIRE (plan.ok());
    CHECK (plan->byContent == 13);
    CHECK (plan->unresolved == 2);
    const std::string before = orgtest::dumpTables (*target.db);
    RestoreOptions ro; ro.iconFolder = dir.path / "icons-b";
    if (! proposed)
    {
        // Without the migration unmatched items cannot be kept: refused, nothing changed ...
        auto refused = restore (to, *plan, ro);
        REQUIRE_FALSE (refused.ok());
        CHECK (refused.error().code == ErrorCode::unresolved);
        CHECK (orgtest::dumpTables (*target.db) == before);
        // ... unless the person accepts them after seeing the list; they are then in the report.
        ro.acceptUnresolved = true;
    }
    auto report = restore (to, *plan, ro);
    REQUIRE (report.ok());
    CHECK (report->items == 13);
    REQUIRE (report->unresolved.size() == 2);
    CHECK (report->unresolved[0].reason == "no sample with this content or path is in the catalogue");
    CHECK (report->iconsStored == 1);
    CHECK (fs::exists (dir.path / "icons-b" / (target.db->scalarText ("SELECT sha256 FROM icons WHERE kind = 'custom'") + ".png")));
    if (proposed)
    {
        CHECK (report->pending == 2);
        CHECK (target.db->scalarInt ("SELECT count(*) FROM collection_pending_items") == 2);
        // The missing files come back (a drive is connected again): the pending items are matched in place.
        for (auto id : missing)
            target.db->exec ("UPDATE sample_files SET content_hash = (SELECT content_hash FROM sample_files WHERE id = 0), rel_path = substr(rel_path, 1, length(rel_path) - 6) WHERE id = " + std::to_string (id));
        // Restore their content hashes from the source database's identical rows.
        for (auto id : missing)
        {
            auto st = source.db->prepare ("SELECT hex(content_hash) FROM sample_files WHERE id = ?1");
            st.bind (1, id);
            REQUIRE (st.step());
            target.db->exec ("UPDATE sample_files SET content_hash = X'" + st.text (0) + "' WHERE id = " + std::to_string (id));
        }
        auto matched = resolvePending (to);
        REQUIRE (matched.ok());
        CHECK (*matched == 2);
        CHECK (target.db->scalarInt ("SELECT count(*) FROM collection_pending_items") == 0);
        // Now the tree is the source's tree, item for item (by content hash and path).
        CHECK (orgtest::dumpTree (*target.db) == tree);
    }
}

TEST_CASE ("Backup C7: items match by path when the backup had no content hash, and changed files are flagged", "[organisation][backup]")
{
    OrgDb t (true);
    svtest::TempDir dir;
    Organiser o (*t.db);
    const auto f = make (o, NodeKind::folder, "Folder");
    const auto s = t.samples (3);
    REQUIRE (o.addItems (f, { { ItemRef::Kind::sample, s[0] }, { ItemRef::Kind::sample, s[1] }, { ItemRef::Kind::sample, s[2] } }).ok());
    t.db->exec ("UPDATE sample_files SET content_hash = NULL WHERE id = " + std::to_string (s[0]));   // not hashed yet when backed up
    auto doc = makeBackup (o, BackupOptions {});
    REQUIRE (doc.ok());
    auto backup = readBackup (backupText (*doc));
    REQUIRE (backup.ok());
    t.db->exec ("UPDATE sample_files SET content_hash = randomblob(16) WHERE id = " + std::to_string (s[1]));   // edited since
    auto plan = planRestore (o, *backup);
    REQUIRE (plan.ok());
    CHECK (plan->byPath == 1);
    CHECK (plan->changed == 1);
    CHECK (plan->byContent == 1);
    for (auto& m : plan->items)
        if (m.how == ItemMatch::How::pathContentChanged) CHECK (m.reason == "the file at this path has changed since the backup");
}

TEST_CASE ("Backup C7: damaged, edited, newer-version and malformed backups are refused with a reason and change nothing", "[organisation][backup]")
{
    OrgDb t (true);
    svtest::TempDir dir;
    Organiser o (*t.db);
    build (o, t, dir.path / "icons");
    BackupOptions bo; bo.iconFolder = dir.path / "icons";
    auto doc = makeBackup (o, bo);
    REQUIRE (doc.ok());
    const std::string text = backupText (*doc);
    REQUIRE (readBackup (text).ok());

    auto refused = [] (const std::string& s, ErrorCode code)
    {
        auto r = readBackup (s);
        if (r.ok()) return false;
        INFO (r.error().message);
        return r.error().code == code;
    };
    // An edited name: the checksum no longer matches.
    std::string edited = text;
    const auto at = edited.find ("\"Kicks\"");
    REQUIRE (at != std::string::npos);
    edited.replace (at, 7, "\"Kickz\"");
    CHECK (refused (edited, ErrorCode::damaged));
    CHECK (readBackup (edited).error().message.find ("checksum") != std::string::npos);
    // Truncated, empty, not JSON, not a backup.
    CHECK (refused (text.substr (0, text.size() / 2), ErrorCode::damaged));
    CHECK (refused ("", ErrorCode::damaged));
    CHECK (refused ("{\"format\":\"something-else\"}", ErrorCode::damaged));
    // Newer versions are refused before the checksum is looked at.
    for (const char* v : { "2.0", "1.1" })
    {
        auto newer = replaceMember (*doc, "version", sv::json::Value (v));
        auto r = readBackup (sv::json::write (newer));
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == ErrorCode::newerVersion);
        CHECK (r.error().message.find (std::string ("organisation-backup ") + v) != std::string::npos);
    }
    CHECK (refused (sv::json::write (replaceMember (*doc, "version", sv::json::Value ("one"))), ErrorCode::damaged));
    // Whitespace and key order do not matter (the checksum is over canonical JSON).
    CHECK (readBackup (sv::json::write (*doc)).ok());
    CHECK (readBackup (sv::json::write (*doc, true)).ok());

    // Structurally wrong documents with a correct checksum.
    const auto& nodes = (*doc)["nodes"].items();
    auto withNodes = [&] (const sv::json::Value::Array& ns) { auto a = sv::json::Value::array(); for (auto& n : ns) a.push (n); return sealed (replaceMember (*doc, "nodes", a)); };
    {
        // A child before its parent.
        auto ns = nodes;
        std::size_t child = 0;
        for (std::size_t i = 1; i < ns.size(); ++i) if (ns[i]["parent"].asString() == ns[0]["uuid"].asString()) { child = i; break; }
        REQUIRE (child > 0);
        std::swap (ns[0], ns[child]);
        CHECK (refused (withNodes (ns), ErrorCode::damaged));
    }
    { auto ns = nodes; ns.push_back (ns[0]); CHECK (refused (withNodes (ns), ErrorCode::damaged)); }               // a uuid twice
    { auto ns = nodes; ns[0] = replaceMember (ns[0], "kind", sv::json::Value ("playlist")); CHECK (refused (withNodes (ns), ErrorCode::damaged)); }
    { auto ns = nodes; ns[0] = replaceMember (ns[0], "colour", sv::json::Value ("red")); CHECK (refused (withNodes (ns), ErrorCode::damaged)); }
    { auto ns = nodes; ns[0] = replaceMember (ns[0], "name", sv::json::Value ("  ")); CHECK (refused (withNodes (ns), ErrorCode::damaged)); }
    {
        // Samples inside a group.
        auto ns = nodes;
        std::size_t g = 0, f = 0;
        for (std::size_t i = 0; i < ns.size(); ++i) { if (ns[i]["kind"].asString() == "group") g = i; if (! ns[i]["items"].items().empty()) f = i; }
        ns[g] = replaceMember (ns[g], "items", ns[f]["items"]);
        CHECK (refused (withNodes (ns), ErrorCode::damaged));
    }
    {
        // A smart folder whose rules come from a newer version.
        auto ns = nodes;
        for (auto& n : ns)
            if (n["kind"].asString() == "smart_folder") { auto q = sv::json::Value::object(); q.set ("version", 9); q.set ("text", "x"); n = replaceMember (n, "query", q); break; }
        auto r = readBackup (withNodes (ns));
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == ErrorCode::newerVersion);
    }
    {
        // Nesting deeper than the limit.
        auto ns = sv::json::Value::Array();
        std::string parent;
        for (int d = 0; d <= maxDepth; ++d)
        {
            auto n = replaceMember (nodes[0], "uuid", sv::json::Value ("deep-" + std::to_string (d)));
            n = replaceMember (n, "kind", sv::json::Value ("folder"));
            n = replaceMember (n, "items", sv::json::Value::array());
            n = replaceMember (n, "parent", parent.empty() ? sv::json::Value() : sv::json::Value (parent));
            parent = "deep-" + std::to_string (d);
            ns.push_back (n);
        }
        auto r = readBackup (withNodes (ns));
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().message.find ("deeper than 16") != std::string::npos);
    }
    {
        // An unknown member is refused, not ignored.
        auto extra = *doc;
        extra.set ("comment", "hello");
        CHECK (refused (sealed (extra), ErrorCode::damaged));
    }
    {
        // An embedded icon that does not match its hash.
        auto icons = (*doc)["icons"].items();
        for (auto& ic : icons) if (ic["png"].isString()) ic = replaceMember (ic, "png", sv::json::Value ("AAAA"));
        auto a = sv::json::Value::array(); for (auto& ic : icons) a.push (ic);
        CHECK (refused (sealed (replaceMember (*doc, "icons", a)), ErrorCode::damaged));
    }
    // Duplicate keys are refused.
    CHECK (refused ("{\"format\":\"sonic-vault/organisation-backup\",\"version\":\"1.0\",\"version\":\"1.0\",\"integrity\":{\"algorithm\":\"sha256\",\"value\":\""
                    + std::string (64, 'a') + "\"}}", ErrorCode::damaged));
    // Files larger than any backup are not read.
    CHECK (readBackupFile (dir.path / "does-not-exist.json").error().code == ErrorCode::io);
}

TEST_CASE ("Backup C7: restoring as a new group keeps the current organisation and gives the copy new identities", "[organisation][backup]")
{
    OrgDb t (true);
    svtest::TempDir dir;
    Organiser o (*t.db);
    build (o, t, dir.path / "icons");
    const std::string before = orgtest::dumpTree (*t.db);
    auto doc = makeBackup (o, BackupOptions {});
    REQUIRE (doc.ok());
    auto backup = readBackup (backupText (*doc));
    REQUIRE (backup.ok());
    auto plan = planRestore (o, *backup);
    REQUIRE (plan.ok());
    RestoreOptions ro; ro.mode = RestoreMode::addAsGroup; ro.groupName = "Restored 1 Dec 2026";
    const auto nodesBefore = t.db->scalarInt ("SELECT count(*) FROM collection_nodes");
    auto report = restore (o, *plan, ro);
    REQUIRE (report.ok());
    REQUIRE (report->group);
    CHECK (o.node (*report->group)->name == "Restored 1 Dec 2026");
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 2 * nodesBefore + 1);
    CHECK (t.db->scalarInt ("SELECT count(DISTINCT uuid) FROM collection_nodes") == 2 * nodesBefore + 1);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM saved_queries WHERE node_id IS NULL") == 4);
    REQUIRE (o.undo().ok());
    CHECK (orgtest::dumpTree (*t.db) == before);
}

TEST_CASE ("Backup C7: a backup file is never written inside a sample library", "[organisation][backup]")
{
    svtest::TempDir dir;
    const auto libRoot = dir.path / "Samples";
    svtest::writeWav (libRoot / "Kick.wav", svtest::sine (55, 0.5, 0.2, 44100), 44100, 1);
    auto db = sv::db::openLibraryDatabase (dir.path / "db" / "library.sqlite");
    sv::library::registerLibrary (*db, libRoot);
    Organiser o (*db);
    make (o, NodeKind::folder, "Folder");
    auto r = writeBackupFile (o, libRoot / "Organisation.json", BackupOptions {});
    CHECK (r.error().code == ErrorCode::notAllowed);
    CHECK_FALSE (fs::exists (libRoot / "Organisation.json"));
    CHECK (writeBackupFile (o, dir.path / "Organisation.json", BackupOptions {}).ok());
}
