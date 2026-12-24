// One program, built twice: with the modules of 3e40c8d6 (OLD) and with this branch's (NEW).
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/recipe/Recipe.h"
#ifdef NEW
 #include "sv/virtual/Destinations.h"
#endif
#include <cstdio>
#include <iostream>
using namespace sv::virt;
namespace fs = std::filesystem;
int bad = 0;
void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); if (! ok) ++bad; }
template <class R> auto must (R r, const std::string& what) { if (! r.ok()) { std::printf ("FAIL %s: %s: %s\n", what.c_str(), r.error().code.c_str(), r.error().message.c_str()); std::exit (2); } return r; }
template <class R> std::string res (const R& r) { return r.ok() ? "works" : "refused (" + r.error().code + ")"; }
std::string stored (sv::db::Database& db)
{
    std::string out = orgtest::dumpTables (db);
    for (const char* sql : { "SELECT quote(id) || quote(hash) || quote(json) FROM recipes ORDER BY id", "SELECT quote(virtual_id) || '|' || quote(recipe_id) FROM virtual_recipe_history ORDER BY 1",
                             "SELECT quote(id) || quote(command) || quote(payload_json) || quote(inverse_json) || quote(undone) FROM command_journal ORDER BY id", "SELECT quote(key) || quote(value) FROM app_meta ORDER BY key",
                             "SELECT quote(version) || quote(checksum) FROM schema_migrations ORDER BY version" })
    { auto st = db.prepare (sql); while (st.step()) out += st.text (0) + "\n"; }
    return out;
}
void put (const fs::path& p, const std::string& s) { std::ofstream (p, std::ios::binary) << s; }
int main (int argc, char** argv)
{
    const std::string stage = argv[1];
    const fs::path dir = argv[2], fixtures = argv[3], icons = dir / "icons";
    auto db = sv::db::openLibraryDatabase (dir / "library.sqlite");
    Organiser o (*db);
    RecipeStoreCopier copier;
    o.setVirtualSampleCopier (&copier);
    auto make = [&] (NodeKind k, const std::string& name, std::optional<NodeId> parent = {}) { NewNode n; n.kind = k; n.name = name; n.parent = parent; return *must (o.create (n), "create " + name); };
    auto named = [&] (const std::string& name) { return NodeId { db->scalarInt ("SELECT id FROM collection_nodes WHERE name = '" + name + "' ORDER BY id LIMIT 1") }; };
    if (stage == "make")
    {
        svault::generateRows (*db, 60, 7);
        const auto g = make (NodeKind::group, "Jungle Samples"), breaks = make (NodeKind::folder, "Breaks", g), amen = make (NodeKind::folder, "Amen", breaks), n = make (NodeKind::group, "Next Track"), d = make (NodeKind::folder, "Drums", n);
        make (NodeKind::collection, "Set", breaks); make (NodeKind::folder, "Kicks", make (NodeKind::packProject, "Vol 1", n)); make (NodeKind::songProject, "Track", n); make (NodeKind::folder, "Loose"); make (NodeKind::collection, "Favourites");
        must (o.createSmartFolder ("Fast", std::nullopt, orgtest::textQuery ("breaks 170")), "smart");
        must (o.saveSearch ("Dark", orgtest::textQuery ("dark")), "saved");
        sv::editor::RecipeStore store (*db);
        std::vector<ItemRef> refs;
        for (int i = 1; i <= 12; ++i)
        {
            auto r = sv::recipe::makeNeutral ({ db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (i)), "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
            r.region.endFrame = 1000 * i + 500;
            auto v = store.create (i, "Var " + std::to_string (i), r);
            if (! v) { std::puts ("FAIL variation"); return 2; }
            refs.push_back ({ ItemRef::Kind::sample, i }); refs.push_back ({ ItemRef::Kind::virtualSample, v->id });
        }
        must (o.addItems (amen, refs), "items");
        must (o.addItems (d, { refs[1], refs[2] }), "linked");
        must (o.setIcon (g, *must (o.builtinIcon ("genre.jungle"), "builtin")), "built-in icon");
        int i = 0;
        for (const char* f : { "rgba8-fixed-paeth.png", "palette4-dynamic.png", "rgba8-large-400.png" }) { auto r = must (importIcon (o, fixtures / f, icons), f); must (o.setIcon (std::vector { breaks, amen, d }[(std::size_t) i++], r->iconId), "own icon"); }
        must (o.setColour (g, std::string ("#33B9A9")), "colour"); must (o.setColour (amen, std::string ("#F2C14E")), "colour");
        must (o.setCollapsed (breaks, true), "collapsed");
        must (o.duplicate (g), "duplicate"); must (o.rename (d, "Drums 2"), "rename"); must (o.undo(), "undo");   // a redo waits for the next launch
        put (dir / "1-made.txt", stored (*db));
    }
    if (stage == "use")
    {
        const auto was = orgtest::readText (dir / "1-made.txt");
        check (stored (*db) == was, "opened by the new code: every stored row, the undo history and the schema as 3e40c8d6 left them");
#ifdef NEW
        std::set<std::int64_t> shown; std::size_t n = 0;
        for (auto a : { Area::groups, Area::collections, Area::packBuilder }) for (auto& r : *must (areaTree (o, a), "tree")) { shown.insert (r.id.value); ++n; }
        check ((std::int64_t) shown.size() == db->scalarInt ("SELECT count(*) FROM collection_nodes"), "all " + std::to_string (shown.size()) + " nodes are in an area (" + std::to_string (n) + " rows)");
        must (destinations (o, "", 100), "destinations");
        check (must (unusedIcons (o), "unused")->empty(), "no icon in use is listed as unused");
        check (stored (*db) == was, "showing the areas and searching stores nothing");
        must (o.redo(), "redo"); check (named ("Drums 2").value > 0, "a step undone in 3e40c8d6 is redone"); must (o.undo(), "undo");
        const auto journal = [&] { return orgtest::dumpTables (*db); };
        const auto rows = journal();
        int undone = 0; while (o.canUndo()) { must (o.undo(), "undo all"); ++undone; }
        check (db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0, "all " + std::to_string (undone) + " steps made by 3e40c8d6 undone");
        for (int k = 0; k < undone; ++k) must (o.redo(), "redo all");
        must (o.setCollapsed (named ("Breaks"), true), "collapse"); check (journal() == rows, "and redone: every row the same once the closed folder is closed again (closing is no undo step, D-39; 3e40c8d6 does the same: redo.log)");
        Destination dest; dest.create = NewFolder { std::nullopt, { "New Track", "Drums and Bass", "Tops" } };
        auto tops = *must (openDestination (o, dest), "new divider with folders");
        must (o.moveItems ({ (*must (o.items (named ("Amen")), "items"))[1].itemId, (*o.items (named ("Amen")))[2].itemId }, tops, {}, true), "copied");
        must (rememberDestination (o, tops), "remember");
        auto big = must (assignIcon (o, named ("New Track"), fixtures / "big-3000x1500.png", icons), "large PNG");
        std::printf ("ok   a 3000 x 1500 PNG is stored as %d x %d\n", big->width, big->height);
        must (assignIcon (o, tops, fixtures / "big-interlaced.png", icons), "interlaced PNG");
        must (o.duplicate (named ("Next Track")), "duplicate");
        NodeId at = make (NodeKind::group, "Deep 1");
        for (int k = 2; k <= 30; ++k) at = make (NodeKind::folder, "Deep " + std::to_string (k), at);
        must (o.addItems (at, { { ItemRef::Kind::sample, 5 } }), "item at level 30");
        put (dir / "2-used.txt", stored (*db)); put (dir / "2-tree.txt", orgtest::dumpTree (*db));
#endif
    }
    if (stage == "back")
    {
        check (stored (*db) == orgtest::readText (dir / "2-used.txt"), "opened by 3e40c8d6 again: every stored row as the new code left it");
        check (orgtest::dumpTree (*db) == orgtest::readText (dir / "2-tree.txt"), "the tree is the same");
        const auto rows = orgtest::dumpTables (*db);
        const int limit = 16;
        for (int k : { limit, limit + 1, limit + 2, 30 })
        {
            const auto node = named ("Deep " + std::to_string (k));
            NewNode child; child.name = "Child"; child.parent = node;
            std::printf ("---- folder on level %d with 3e40c8d6's code\n", k);
            std::printf ("     where it is (label): %s\n", res (o.label (node)).c_str());
            std::printf ("     samples listed: %s\n", res (o.items (node)).c_str());
            auto step = [&] (const char* what, auto r) { std::printf ("     %s: %s%s\n", what, res (r).c_str(), r.ok() ? "" : (" \"" + r.error().message + "\"").c_str()); if (r.ok()) must (o.undo(), "undo"); check (orgtest::dumpTables (*db) == rows, "nothing else changed, and undo gives back every row"); };
            step ("a sample added", o.addItems (node, { { ItemRef::Kind::sample, 7 } }));
            step ("rename", o.rename (node, "Renamed"));
            step ("own icon", o.setIcon (node, db->scalarInt ("SELECT icon_id FROM collection_nodes WHERE id = " + std::to_string (named ("Breaks").value))));
            step ("a folder made in it", o.create (child));
            step ("moved to the top level", o.move (node, std::nullopt, {}));
            step ("a small folder moved into it", o.move (named ("Loose"), node, {}));
            step ("duplicated", o.duplicate (node));
            step ("deleted", o.remove (node));
        }
        std::puts ("---- the whole library with 3e40c8d6's code");
        { auto top = named ("Deep 1"); auto r = o.move (top, std::nullopt, 0); std::printf ("     the divider with 30 levels reordered: %s\n", res (r).c_str()); if (r.ok()) must (o.undo(), "undo");
          auto d = o.duplicate (top); std::printf ("     the divider with 30 levels duplicated: %s\n", res (d).c_str()); if (d.ok()) must (o.undo(), "undo");
          auto x = o.remove (top); std::printf ("     the divider with 30 levels deleted: %s\n", res (x).c_str()); if (x.ok()) must (o.undo(), "undo");
          check (orgtest::dumpTables (*db) == rows, "after undo every row the same"); }
        BackupOptions bo; bo.iconFolder = icons;
        auto b = makeBackup (o, bo);
        std::printf ("     backup made: %s\n", res (b).c_str());
        if (b)
        {
            auto rd = readBackup (backupText (*b));
            std::printf ("     that backup read again: %s%s\n", res (rd).c_str(), rd.ok() ? "" : (" \"" + rd.error().message + "\"").c_str());
        }
        else std::printf ("     \"%s\"\n", b.error().message.c_str());
        auto written = writeBackupFile (o, dir / "old.json", bo);
        std::printf ("     backup file written: %s\n", res (written).c_str());
        // Without the part that is too deep: the rest, with the icons made smaller, is backed up and restored by the old code.
        must (o.remove (named ("Deep 1")), "delete");
        auto b2 = must (makeBackup (o, bo), "backup without it");
        auto rd = must (readBackup (backupText (*b2)), "read");
        check (rd->summary.customIcons == rd->summary.embeddedIcons && rd->summary.customIcons >= 5, "its " + std::to_string (rd->summary.customIcons) + " own icons are in the backup");
        auto plan = must (planRestore (o, *rd), "plan");
        RestoreOptions ro; ro.mode = RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = dir / "safety.json"; ro.iconFolder = dir / "icons2"; ro.acceptUnresolved = true;
        const auto tree = orgtest::dumpTree (*db);
        must (restore (o, *plan, ro), "restore");
        check (orgtest::dumpTree (*db) == tree, "restored the same");
        bool all = true; for (auto& [name, hash] : orgtest::hashTree (dir / "icons2")) all = all && name == hash + ".png" && png::decode (orgtest::readText (dir / "icons2" / name)).ok();
        check (all, "every stored icon is read by 3e40c8d6's decoder with its limits");
        must (o.undo(), "undo restore"); must (o.undo(), "undo delete");
        check (orgtest::dumpTables (*db) == rows, "after undo every row the same");
        int undone = 0; while (o.canUndo()) { auto r = o.undo(); if (! r) { std::printf ("     undo step %d (%s): %s \"%s\"\n", undone + 1, "3e40c8d6", res (r).c_str(), r.error().message.c_str()); ++bad; break; } ++undone; }
        check (db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0, "all " + std::to_string (undone) + " steps, the new code's too, undone by 3e40c8d6");
        for (int k = 0; k < undone; ++k) must (o.redo(), "redo");
        must (o.setCollapsed (named ("Breaks"), true), "collapse");
        check (orgtest::dumpTables (*db) == rows, "and redone: every row the same once the closed folder is closed again");
        put (dir / "3-back.txt", stored (*db));
    }
    if (stage == "again")
    {
        check (orgtest::readText (dir / "3-back.txt") == stored (*db), "opened by the new code once more: every row the same");
#ifdef NEW
        check (recentDestinations (o)->size() == 1, "the destinations used last are kept");
        BackupOptions bo; bo.iconFolder = icons;
        if (fs::exists (dir / "old.json"))
        {
            auto rd = readBackupFile (dir / "old.json");
            std::printf ("     the backup with 30 levels written by 3e40c8d6, read by the new code: %s\n", res (rd).c_str());
            if (rd) { auto plan = must (planRestore (o, *rd), "plan"); RestoreOptions ro; ro.mode = RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = dir / "safety3.json"; ro.iconFolder = dir / "icons3"; ro.acceptUnresolved = true;
                      const auto tree = orgtest::dumpTree (*db); must (restore (o, *plan, ro), "restore"); check (orgtest::dumpTree (*db) == tree, "and restored the same"); }
        }
#endif
    }
    std::printf ("%s: %d failure(s)\n", stage.c_str(), bad);
    return bad ? 1 : 0;
}
