#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Destinations.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/RecipeStoreAdapters.h"
#include "sv/recipe/Recipe.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <set>
#if ! defined (_WIN32)
 #include <pthread.h>
#endif

using namespace sv::virt;
using orgtest::OrgDb;
namespace fs = std::filesystem;

// D-59 section 4: the Groups workspace below the interface. Dividers are groups; the areas follow from the tree.
namespace {
NodeId make (Organiser& o, NodeKind k, const std::string& name, std::optional<NodeId> parent = {})
{
    NewNode n; n.kind = k; n.name = name; n.parent = parent;
    auto r = o.create (n);
    if (! r) FAIL ("create " << name << ": " << r.error().message);
    return *r;
}
std::vector<AreaRow> tree (Organiser& o, Area a) { auto r = areaTree (o, a); INFO (orgtest::why (r)); REQUIRE (r.ok()); return *r; }
/** Names indented by depth, with where a top row is, and "*" when a row's area is another one. */
std::string text (const std::vector<AreaRow>& rows)
{
    std::string s;
    for (auto& r : rows) s += std::string ((std::size_t) (r.depth - 1) * 2, ' ') + r.name + (r.pathText.empty() ? "" : " [" + r.pathText + "]") + (r.elsewhere ? " *" : "") + "\n";
    return s;
}
std::string found (Organiser& o, std::string_view search, std::size_t limit = 100)
{
    auto r = destinations (o, search, limit);
    INFO (orgtest::why (r));
    REQUIRE (r.ok());
    std::string s;
    for (auto& d : *r) s += (s.empty() ? "" : "; ") + (d.pathText.empty() ? "" : d.pathText + " > ") + d.name + (d.holdsItems ? "" : " (divider)");
    return s;
}
/** Everything the organisation stores, and the recipes: equal texts mean equal rows. */
std::string stored (sv::db::Database& db)
{
    std::string out = orgtest::dumpTables (db);
    for (const char* sql : { "SELECT quote(id) || quote(hash) || quote(json) FROM recipes ORDER BY id", "SELECT quote(virtual_id) || '|' || quote(recipe_id) FROM virtual_recipe_history ORDER BY 1" })
    { auto st = db.prepare (sql); while (st.step()) out += st.text (0) + "\n"; }
    return out;
}
fs::path pngFixture (const std::string& name) { return svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / name; }

struct Workspace { NodeId jungle, breaks, amen, next, drums, set, pack, packFolder, loose, looseCollection, smart; };
/** The owner's example, with every kind of node the earlier builds could put in a group. */
Workspace example (Organiser& o)
{
    Workspace w;
    w.jungle = make (o, NodeKind::group, "Jungle Samples");
    w.breaks = make (o, NodeKind::folder, "Breaks", w.jungle);
    w.amen = make (o, NodeKind::folder, "Amen", w.breaks);
    w.set = make (o, NodeKind::collection, "Rollers set", w.breaks);
    w.next = make (o, NodeKind::group, "Next Track");
    w.drums = make (o, NodeKind::folder, "Breaks", w.next);
    make (o, NodeKind::songProject, "Dub", make (o, NodeKind::group, "Ideas", w.next));
    w.pack = make (o, NodeKind::packProject, "Vol 1", w.next);
    w.packFolder = make (o, NodeKind::folder, "Kicks", w.pack);
    make (o, NodeKind::collection, "Best kicks", w.pack);
    w.loose = make (o, NodeKind::folder, "Loose");
    make (o, NodeKind::packProject, "Hidden pack", make (o, NodeKind::folder, "Inside", w.loose));
    w.looseCollection = make (o, NodeKind::collection, "Favourites");
    auto s = o.createSmartFolder ("Fast ones", std::nullopt, orgtest::textQuery ("breaks 170"));
    ORG_REQUIRE_OK (s);
    w.smart = *s;
    make (o, NodeKind::songProject, "Track 1");
    make (o, NodeKind::packProject, "Vol 2");
    return w;
}
/** Runs f on a thread with the stack macOS gives a secondary thread (512 KB), where the organisation's worker runs. */
void onSmallStack (const std::function<void()>& f)
{
#if defined (_WIN32)
    f();
#else
    pthread_attr_t attr;
    REQUIRE (pthread_attr_init (&attr) == 0);
    REQUIRE (pthread_attr_setstacksize (&attr, 512 * 1024) == 0);
    pthread_t thread;
    auto run = [] (void* p) -> void* { (*static_cast<std::function<void()>*> (p))(); return nullptr; };
    auto copy = f;
    REQUIRE (pthread_create (&thread, &attr, run, &copy) == 0);
    pthread_join (thread, nullptr);
    pthread_attr_destroy (&attr);
#endif
}
} // namespace

TEST_CASE ("Groups: the areas follow from the tree; every node is shown in at least one, and reading them changes nothing", "[organisation][groups]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    const auto before = stored (*t.db);
    CHECK (text (tree (o, Area::groups)) == "Jungle Samples\n  Breaks\n    Amen\n    Rollers set\nNext Track\n  Breaks\n  Ideas\n    Dub\n  Vol 1 *\n    Kicks *\n    Best kicks *\n");
    CHECK (text (tree (o, Area::collections)) == "Loose\n  Inside\n    Hidden pack *\nFavourites\nFast ones\nTrack 1\nRollers set [Jungle Samples \u203A Breaks] *\n");
    CHECK (text (tree (o, Area::packBuilder)) == "Vol 1 [Next Track]\n  Kicks\n  Best kicks\nHidden pack [Loose \u203A Inside]\nVol 2\n");
    std::set<std::int64_t> shown;
    for (auto a : { Area::groups, Area::collections, Area::packBuilder })
        for (auto& r : tree (o, a))
        {
            shown.insert (r.id.value);
            auto own = areaOf (o, r.id);
            ORG_REQUIRE_OK (own);
            CHECK (*own == r.area);
            CHECK (r.elsewhere == (r.area != a));
            CHECK (r.uuid == o.node (r.id)->uuid);
        }
    CHECK ((std::int64_t) shown.size() == t.db->scalarInt ("SELECT count(*) FROM collection_nodes"));
    CHECK (unreachableNodes (o)->empty());
    CHECK (*areaOf (o, w.packFolder) == Area::packBuilder);
    CHECK (*areaOf (o, w.set) == Area::groups);
    CHECK (areaOf (o, { 999999 }).error().code == errc::notFound);
    CHECK (stored (*t.db) == before);
    // An empty library has empty areas: nothing is made by itself.
    OrgDb none (true, 0);
    Organiser e (*none.db);
    for (auto a : { Area::groups, Area::collections, Area::packBuilder }) CHECK (tree (e, a).empty());
}

TEST_CASE ("Groups: collapsed state, colours, icons and names of a row are the node's; a move changes the area at once", "[organisation][groups]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    ORG_REQUIRE_OK (o.setCollapsed (w.next, true));
    ORG_REQUIRE_OK (o.setColour (w.jungle, std::string ("#33B9A9")));
    ORG_REQUIRE_OK (o.setIcon (w.breaks, *o.builtinIcon ("genre.jungle")));
    make (o, NodeKind::folder, "breaks", w.next);
    for (auto& r : tree (o, Area::groups))
    {
        CHECK (r.collapsed == (r.id == w.next));
        CHECK (r.colour.has_value() == (r.id == w.jungle));
        CHECK (r.icon.has_value() == (r.id == w.breaks));
        CHECK (r.name == o.label (r.id)->display());
        CHECK (r.hasChildren == ! o.children (r.id)->empty());
    }
    ORG_REQUIRE_OK (o.move (w.loose, w.jungle, 0));
    CHECK (*areaOf (o, w.loose) == Area::groups);
    CHECK (tree (o, Area::groups)[1].name == "Loose");
    ORG_REQUIRE_OK (o.undo());
    CHECK (*areaOf (o, w.loose) == Area::collections);
}

TEST_CASE ("Groups: a loop or a deleted parent in a damaged database is reported, never followed for ever", "[organisation][groups][damaged]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    RecipeStoreCopier copier;
    o.setVirtualSampleCopier (&copier);
    const auto w = example (o);
    const auto a = make (o, NodeKind::folder, "A"), b = make (o, NodeKind::folder, "B", a), c = make (o, NodeKind::folder, "C", b);
    t.db->exec ("UPDATE collection_nodes SET parent_id = " + std::to_string (c.value) + " WHERE id = " + std::to_string (a.value));
    t.db->exec ("UPDATE collection_nodes SET trashed_at = 'x' WHERE id = " + std::to_string (w.breaks.value));
    std::set<std::int64_t> lost;
    for (auto n : *unreachableNodes (o)) lost.insert (n.value);
    CHECK (lost == std::set<std::int64_t> { a.value, b.value, c.value, w.amen.value, w.set.value });
    CHECK (text (tree (o, Area::groups)).find ("Amen") == std::string::npos);
    CHECK (areaOf (o, b).error().code == errc::damaged);
    CHECK (o.depth (b).error().code == errc::damaged);
    CHECK (o.label (b).error().code == errc::damaged);
    const auto before = stored (*t.db);
    CHECK (o.move (w.drums, b, {}).error().code == errc::damaged);
    NewNode n; n.name = "In a loop"; n.parent = b;
    CHECK (o.create (n).error().code == errc::damaged);
    CHECK (o.duplicate (b).error().code == errc::damaged);
    CHECK (exportCollection (o, b, {}).error().code == errc::damaged);
    CHECK (stored (*t.db) == before);
    ORG_REQUIRE_OK (makeBackup (o, {}));                                    // what can be reached is backed up
    // Deleting what is in the loop could not be undone (Undo never makes a loop), so it is refused. What hangs below it can go.
    CHECK (o.remove (b).error().code == errc::damaged);
    CHECK (stored (*t.db) == before);
    t.db->exec ("UPDATE collection_nodes SET parent_id = " + std::to_string (b.value) + " WHERE id = " + std::to_string (w.amen.value));
    const auto hanging = stored (*t.db);
    ORG_REQUIRE_OK (o.remove (w.amen));
    ORG_REQUIRE_OK (o.undo());
    CHECK (stored (*t.db) == hanging);
}

TEST_CASE ("Destinations: words in any order from the name or where it is; case and accents aside; smart folders left out", "[organisation][groups][destinations]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    make (o, NodeKind::folder, "Bässe", w.next);
    make (o, NodeKind::folder, "Ночь", w.next);
    CHECK (found (o, "next breaks") == "Next Track > Breaks");
    CHECK (found (o, "BREAKS  next") == "Next Track > Breaks");
    CHECK (found (o, "Next Track \u203A Breaks") == "Next Track > Breaks");
    CHECK (found (o, "breaks") == "Jungle Samples > Breaks; Next Track > Breaks; Jungle Samples \u203A Breaks > Amen; Jungle Samples \u203A Breaks > Rollers set");
    CHECK (found (o, "amen jun") == "Jungle Samples \u203A Breaks > Amen");
    CHECK (found (o, "basse") == "Next Track > Bässe");
    CHECK (found (o, "BA\u0308SSE") == "Next Track > Bässe");              // the accent written as a mark of its own
    CHECK (found (o, "НОЧЬ") == "Next Track > Ночь");
    CHECK (found (o, "fast") == "");                                       // a smart folder fills itself
    CHECK (found (o, "nothing like this") == "");
    CHECK (found (o, "100%_") == "");                                      // no pattern characters
    CHECK (found (o, "jungle", 1) == "Jungle Samples (divider)");
    CHECK (found (o, "", 0) == "");
    const auto all = destinations (o, "", 1000);
    ORG_REQUIRE_OK (all);
    CHECK ((std::int64_t) all->size() == t.db->scalarInt ("SELECT count(*) FROM collection_nodes WHERE kind <> 'smart_folder'"));
    for (std::size_t i = 1; i < all->size(); ++i) CHECK ((int) (*all)[i - 1].area <= (int) (*all)[i].area);
    for (auto& d : *all) CHECK (checkDestination (o, { d.id, {} }).ok() == d.holdsItems);
    std::string many;
    for (int i = 0; i < 65; ++i) many += "w" + std::to_string (i) + " ";
    CHECK (destinations (o, many, 10).error().code == errc::invalidArgument);
}

TEST_CASE ("Find in Groups: words of the row's own name and of what it is inside, in any order; case and accents aside", "[organisation][groups][find]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    make (o, NodeKind::folder, "Bässe", w.next);
    ORG_REQUIRE_OK (o.createSmartFolder ("Fast breaks", w.next, orgtest::textQuery ("breaks 170")));
    const auto rows = tree (o, Area::groups);
    auto names = [&] (std::string_view search) { std::string s; for (auto i : findRows (rows, search)) s += rows[i].name + ","; return s; };
    CHECK (names ("breaks") == "Breaks,Breaks,Fast breaks,");              // in the order of the tree; smart folders too
    CHECK (names ("NEXT breaks") == "Breaks,Fast breaks,");
    CHECK (names ("breaks next track") == "Breaks,Fast breaks,");        
    CHECK (names ("jungle") == "Jungle Samples,");                         // not everything that is inside it
    CHECK (names ("amen jungle breaks") == "Amen,");
    CHECK (names ("basse") == "Bässe,");
    CHECK (names ("").empty());
    CHECK (names ("nothing like this").empty());
}

TEST_CASE ("The chooser of a place: the tree without smart folders; a search shows what has the words, what is inside it, and the way to it", "[organisation][groups][destinations]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    make (o, NodeKind::folder, "Bässe", w.next);
    ORG_REQUIRE_OK (o.createSmartFolder ("Fast breaks", w.next, orgtest::textQuery ("breaks 170")));
    const auto rows = tree (o, Area::groups);
    auto names = [&] (std::string_view search) { std::string s; for (const auto& p : placeRows (rows, search)) s += rows[p.index].name + ":" + std::to_string (p.match) + ","; return s; };
    std::string all;
    for (const auto& r : rows) if (r.kind != NodeKind::smartFolder) all += r.name + ":0,";
    CHECK (names ("") == all);
    CHECK (names ("  ") == all);
    CHECK (names ("basse") == "Next Track:0,Bässe:3,");
    CHECK (names ("next breaks") == "Next Track:0,Breaks:2,");
    CHECK (names ("nothing like this").empty());
    // a divider cannot be chosen: finding it shows the folders in it. Every row destinations() finds in Groups is here, with the same rank.
    for (const char* search : { "breaks", "NEXT", "amen jun", "jungle", "Next Track \u203A Breaks" })
    {
        INFO (search);
        auto same = destinations (o, search, 1000);
        ORG_REQUIRE_OK (same);
        std::set<std::int64_t> wanted, got;
        for (const auto& d : *same) if (d.area == Area::groups) wanted.insert (d.id.value);
        for (const auto& p : placeRows (rows, search)) if (p.match > 0 && ! rows[p.index].elsewhere) got.insert (rows[p.index].id.value);
        CHECK (got == wanted);
        CHECK (! got.empty());
    }
}

TEST_CASE ("Destinations: exactly one place; never a divider or a smart folder; new folders and a new divider are made in one step or not at all", "[organisation][groups][destinations]")
{
    OrgDb t (true, 3);
    Organiser o (*t.db);
    const auto w = example (o);
    const auto before = stored (*t.db);
    auto fresh = [] (std::optional<NodeId> parent, std::vector<std::string> names) { Destination d; d.create = NewFolder { parent, std::move (names) }; return d; };
    auto both = fresh (w.next, { "X" });
    both.node = w.drums;
    CHECK (openDestination (o, {}).error().code == errc::invalidArgument);
    CHECK (openDestination (o, both).error().code == errc::invalidArgument);
    CHECK (openDestination (o, { w.next, {} }).error().code == errc::notAllowed);
    CHECK (openDestination (o, { w.smart, {} }).error().code == errc::notAllowed);
    CHECK (openDestination (o, { NodeId { 999999 }, {} }).error().code == errc::notFound);
    CHECK (openDestination (o, fresh (w.next, {})).error().code == errc::invalidArgument);
    CHECK (openDestination (o, fresh (w.next, { "Good", "  " })).error().code == errc::invalidArgument);
    CHECK (openDestination (o, fresh (std::nullopt, { "Only a divider" })).error().code == errc::notAllowed);
    CHECK (openDestination (o, fresh (w.looseCollection, { "In a collection" })).error().code == errc::notAllowed);
    CHECK (openDestination (o, fresh (NodeId { 999999 }, { "Nowhere" })).error().code == errc::notFound);
    CHECK (openDestination (o, fresh (w.next, std::vector<std::string> ((std::size_t) maxDepth, "Deep"))).error().code == errc::depthLimit);
    CHECK (stored (*t.db) == before);
    CHECK (*openDestination (o, { w.drums, {} }) == w.drums);
    CHECK (stored (*t.db) == before);
    // On its own: a divider, a folder and one inside it are one step.
    const auto steps = o.undoCount();
    auto last = openDestination (o, fresh (std::nullopt, { "New Track", "Drums", "Tops" }));
    ORG_REQUIRE_OK (last);
    CHECK (o.undoCount() == steps + 1);
    CHECK (o.label (*last)->pathText() == "New Track \u203A Drums");
    CHECK (*areaOf (o, *last) == Area::groups);
    CHECK (o.node (*o.node (*o.node (*last)->parent)->parent)->kind == NodeKind::group);
    ORG_REQUIRE_OK (o.undo());
    CHECK (stored (*t.db) == before);
    // As Save & Add uses it: the folders and what goes in them are one step.
    ORG_REQUIRE_OK (o.batch ("Save and add", [&]() -> Result<void>
    {
        auto node = openDestination (o, fresh (w.next, { "Edited" }));
        if (! node) return node.error();
        auto r = o.addItems (*node, { { ItemRef::Kind::sample, t.samples (1)[0] } });
        if (! r) return r.error();
        return {};
    }));
    CHECK (o.undoCount() == steps + 1);
    CHECK (found (o, "edited") == "Next Track > Edited");
    ORG_REQUIRE_OK (o.undo());
    CHECK (stored (*t.db) == before);
}

TEST_CASE ("Destinations: the eight used last, newest first; a removed one is left out and back after Undo; a damaged list is an empty one", "[organisation][groups][destinations]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    CHECK (recentDestinations (o)->empty());
    auto names = [&] { std::string s; auto r = recentDestinations (o); REQUIRE (r.ok()); for (auto& d : *r) s += d.name + ","; return s; };
    std::vector<NodeId> f;
    for (int i = 0; i < 10; ++i) f.push_back (make (o, NodeKind::folder, "F" + std::to_string (i), w.next));
    const auto steps = o.undoCount();
    const auto before = stored (*t.db);
    for (auto id : f) ORG_REQUIRE_OK (rememberDestination (o, id));
    CHECK (names() == "F9,F8,F7,F6,F5,F4,F3,F2,");
    ORG_REQUIRE_OK (rememberDestination (o, f[5]));
    CHECK (names() == "F5,F9,F8,F7,F6,F4,F3,F2,");
    CHECK (recentDestinations (o)->front().pathText == "Next Track");
    CHECK (o.undoCount() == steps);                                        // not an undo step, and nothing was added anywhere
    CHECK (stored (*t.db) == before);
    CHECK (rememberDestination (o, w.next).error().code == errc::notAllowed);
    ORG_REQUIRE_OK (o.remove (f[5]));
    CHECK (names() == "F9,F8,F7,F6,F4,F3,F2,");
    ORG_REQUIRE_OK (o.undo());
    CHECK (names() == "F5,F9,F8,F7,F6,F4,F3,F2,");
    Organiser later (*t.db);
    CHECK (recentDestinations (later)->size() == 8);
    for (const char* bad : { "not json", "{}", "[1, null, \"no such uuid\"]", "" })
    {
        t.db->prepare ("UPDATE app_meta SET value = ?1 WHERE key = 'recent_destinations'").bind (1, bad).exec();
        CHECK (names().empty());
    }
    ORG_REQUIRE_OK (rememberDestination (o, f[1]));
    CHECK (names() == "F1,");
}

TEST_CASE ("Destinations: measured on 5,000 nodes", "[organisation][groups][destinations][print-on-pass]")
{
    OrgDb t (true, 0);
    {
        sv::db::Transaction tx (*t.db);
        const char* words[] = { "Breaks", "Bass", "Pads", "FX", "Reese", "Amen", "Hats", "Vocals" };
        for (int i = 1; i <= 5000; ++i)
        {
            const int group = (i - 1) / 100 * 100 + 1;                     // 50 dividers; below each, chains of up to 10
            auto st = t.db->prepare ("INSERT INTO collection_nodes (id, uuid, parent_id, kind, name, sort_key, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, ?5, ?6, 'x', 'x')");
            st.bind (1, i).bind (2, "u" + std::to_string (i));
            if (i == group) st.bindNull (3); else st.bind (3, i % 10 == 2 ? group : i - 1);
            char key[16]; std::snprintf (key, sizeof key, "a%05d", i);
            st.bind (4, i == group ? "group" : "folder").bind (5, std::string (words[i % 8]) + " " + std::to_string (i)).bind (6, key).exec();
        }
        tx.commit();
    }
    Organiser o (*t.db);
    auto timed = [] (const std::function<void()>& f)
    {
        double best = 1e9;
        for (int k = 0; k < 5; ++k) { const auto a = std::chrono::steady_clock::now(); f(); best = std::min (best, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - a).count()); }
        return best;
    };
    std::size_t rows = 0, few = 0, groups = 0;
    const auto all = timed ([&] { rows = destinations (o, "", 5000)->size(); });
    const auto typed = timed ([&] { few = destinations (o, "reese 12 bre", 50)->size(); });
    const auto area = timed ([&] { groups = areaTree (o, Area::groups)->size(); });
    CHECK (rows == 5000);
    CHECK (few > 0);
    CHECK (groups == 5000);
    WARN ("5,000 nodes, best of 5 (development workspace, not a benchmark): the whole list " << all << " ms; a search of three words " << typed << " ms; the Groups tree " << area << " ms");
    CHECK (typed < 500);
}

TEST_CASE ("Depth: at the limit every operation works, on a 512 KB stack; one level more is refused and changes nothing", "[organisation][groups][depth]")
{
    std::string failure;                                                   // Catch's checks belong to the test's own thread
    OrgDb t (true, 3), other (true, 3);
    onSmallStack ([&]
    {
        auto need = [&] (bool ok, const std::string& what) { if (! ok && failure.empty()) failure = what; return ok; };
        svtest::TempDir dir;
        Organiser o (*t.db), o2 (*other.db);
        std::vector<NodeId> chain;
        NewNode n; n.kind = NodeKind::group; n.name = "Divider";
        chain.push_back (*o.create (n));
        while ((int) chain.size() < maxDepth)
        {
            n.kind = NodeKind::folder; n.name = "Level " + std::to_string (chain.size() + 1); n.parent = chain.back();
            auto r = o.create (n);
            if (! need (r.ok(), "create: " + orgtest::why (r))) return;
            chain.push_back (*r);
        }
        need (o.addItems (chain.back(), { { ItemRef::Kind::sample, t.samples (1)[0] } }).ok(), "add at the bottom");
        need (*o.depth (chain.back()) == maxDepth, "depth");
        need ((int) o.label (chain.back())->path.size() == maxDepth - 1, "label");
        need (*areaOf (o, chain.back()) == Area::groups, "area");
        need ((int) areaTree (o, Area::groups)->size() == maxDepth, "tree");
        need (destinations (o, "divider " + std::to_string (maxDepth), 5)->size() == 1, "search");
        const auto before = stored (*t.db);
        n.parent = chain.back(); n.name = "Too deep";
        need (o.create (n).error().code == errc::depthLimit, "one too deep");
        NewNode aside; aside.name = "Side";
        auto side = o.create (aside);
        need (o.move (*side, chain.back(), {}).error().code == errc::depthLimit, "move too deep");
        need (o.move (chain[1], chain.back(), {}).error().code == errc::cycle, "move into itself");
        need (o.undo().ok() && stored (*t.db) == before, "refusals change nothing");
        need (o.setCollapsedRecursive (chain[0], true).ok() && o.setCollapsedRecursive (chain[0], false).ok(), "collapse and expand all");

        auto copy = o.duplicate (chain[0]);
        if (! need (copy.ok(), "duplicate: " + orgtest::why (copy))) return;
        need ((int) areaTree (o, Area::groups)->size() == 2 * maxDepth, "duplicated whole");
        need (o.undo().ok() && stored (*t.db) == before, "undo of duplicate");
        need (o.move (chain[maxDepth / 2], std::nullopt, {}).ok() && o.move (chain[maxDepth / 2], chain[maxDepth / 2 - 1], {}).ok(), "the lower half to the top and back");
        need (o.undo().ok() && o.undo().ok() && stored (*t.db) == before, "undo of both moves");
        auto removed = o.remove (chain[0]);
        if (! need (removed.ok(), "remove: " + orgtest::why (removed))) return;
        need (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0, "all removed");
        need (o.undo().ok() && stored (*t.db) == before, "undo of remove");
        need (o.redo().ok() && o.undo().ok() && stored (*t.db) == before, "redo and undo of remove");

        const auto file = dir.path / "deep.json";
        auto written = writeBackupFile (o, file, {});
        if (! need (written.ok(), "backup: " + orgtest::why (written))) return;
        auto read = readBackupFile (file);
        if (! need (read.ok(), "read: " + orgtest::why (read))) return;
        need (read->summary.deepest == maxDepth, "deepest");
        auto plan = planRestore (o2, *read);
        if (! need (plan.ok(), "plan: " + orgtest::why (plan))) return;
        RestoreOptions beside; beside.acceptUnresolved = true;
        need (restore (o2, *plan, beside).error().code == errc::depthLimit, "beside: one level more is refused");
        RestoreOptions replace; replace.mode = RestoreMode::replace; replace.confirmReplace = true; replace.acceptUnresolved = true; replace.safetyBackup = dir.path / "safety.json";
        auto restored = restore (o2, *plan, replace);
        need (restored.ok(), "restore: " + orgtest::why (restored));
        auto packed = exportCollection (o, chain[0], {});
        need (packed.ok(), "portable collection: " + orgtest::why (packed));
    });
    INFO (failure);
    REQUIRE (failure.empty());
    CHECK (orgtest::dumpTree (*other.db) == orgtest::dumpTree (*t.db));    // restored the same; here, because this helper calls itself per level
}

TEST_CASE ("Depth: why there is a limit: SQLite cannot delete a chain of more than 1,000; it is refused, and nothing is damaged", "[organisation][groups][depth][damaged]")
{
    OrgDb t (true, 0);
    {
        sv::db::Transaction tx (*t.db);
        for (int i = 1; i <= 1200; ++i)
        {
            auto st = t.db->prepare ("INSERT INTO collection_nodes (id, uuid, parent_id, kind, name, sort_key, created_at, updated_at) VALUES (?1, ?2, ?3, 'folder', 'N', 'a0', 'x', 'x')");
            st.bind (1, i).bind (2, "u" + std::to_string (i));
            if (i > 1) st.bind (3, i - 1); else st.bindNull (3);
            st.exec();
        }
        tx.commit();
    }
    Organiser o (*t.db);
    const auto before = stored (*t.db);
    auto r = o.remove ({ 1 });
    INFO (orgtest::why (r));
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == errc::database);
    CHECK (stored (*t.db) == before);
    CHECK (tree (o, Area::collections).size() == 1200);                    // it is shown, and can be taken apart
    ORG_REQUIRE_OK (o.remove ({ 1200 - maxDepth }));
    ORG_REQUIRE_OK (o.undo());
    CHECK (stored (*t.db) == before);
}

TEST_CASE ("Icons: an own PNG on a divider, a folder and a nested one; replaced, removed and undone; the person's files are only read", "[organisation][groups][icons]")
{
    svtest::TempDir dir;
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    const auto downloads = dir.path / "Downloads", icons = dir.path / "AppData" / "icons";
    fs::create_directories (downloads);
    std::vector<std::uint8_t> pixels (40 * 24 * 4);                        // not square, partly transparent
    for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = (std::uint8_t) (i % 4 == 3 ? (i / 4 % 40) * 6 : i * 7);
    { std::ofstream f (downloads / "lion.png", std::ios::binary); const auto png = png::encodeRgba8 (40, 24, pixels); f.write (png.data(), (std::streamsize) png.size()); }
    for (const char* f : { "rgba8-fixed-paeth.png", "palette4-dynamic.png" }) fs::copy_file (pngFixture (f), downloads / f);
    const auto files = orgtest::hashTree (downloads);
    const auto before = stored (*t.db);
    const auto steps = o.undoCount();

    auto lion = assignIcon (o, w.jungle, downloads / "lion.png", icons);
    ORG_REQUIRE_OK (lion);
    CHECK (o.undoCount() == steps + 1);                                    // imported and assigned: one step
    const auto kept = png::decode (orgtest::readText (lion->storedAt));
    ORG_REQUIRE_OK (kept);
    CHECK (kept->width == 40);
    CHECK (kept->height == 24);
    CHECK (png::toRgba8 (*kept) == pixels);                                // shape, colours and transparency as they were
    ORG_REQUIRE_OK (assignIcon (o, w.breaks, downloads / "rgba8-fixed-paeth.png", icons));
    ORG_REQUIRE_OK (assignIcon (o, w.amen, downloads / "palette4-dynamic.png", icons));
    std::set<std::string> own;
    for (auto id : { w.jungle, w.breaks, w.amen }) { REQUIRE (o.node (id)->icon); CHECK (o.node (id)->icon->kind == IconRef::Kind::custom); own.insert (o.node (id)->icon->key); }
    CHECK (own.size() == 3);
    const auto assigned = stored (*t.db);

    // Replaced, then taken away (the default for its kind again), each one step.
    ORG_REQUIRE_OK (assignIcon (o, w.jungle, downloads / "palette4-dynamic.png", icons));
    CHECK (o.node (w.jungle)->icon->key == o.node (w.amen)->icon->key);    // the same picture is stored once
    ORG_REQUIRE_OK (o.setIcon (w.jungle, std::nullopt));
    CHECK_FALSE (o.node (w.jungle)->icon);
    ORG_REQUIRE_OK (o.undo());
    ORG_REQUIRE_OK (o.undo());
    CHECK (stored (*t.db) == assigned);
    // A refused file leaves the icon there was.
    { std::ofstream (dir.path / "bad.png", std::ios::binary) << "\xFF\xD8\xFF\xE0 not a png"; }
    CHECK (assignIcon (o, w.jungle, dir.path / "bad.png", icons).error().code == errc::notPng);
    CHECK (assignIcon (o, w.jungle, downloads / "no such file.png", icons).error().code == errc::io);
    CHECK (assignIcon (o, { 999999 }, downloads / "lion.png", icons).error().code == errc::notFound);
    CHECK (stored (*t.db) == assigned);

    CHECK (orgtest::hashTree (downloads) == files);
    fs::remove_all (downloads);                                            // the person tidies up: the icons stay
    CHECK (orgtest::readText (icons / (o.node (w.jungle)->icon->key + ".png")).size() > 100);

    // Backed up with their pictures, and restored in another library with another icon folder.
    BackupOptions bo; bo.iconFolder = icons;
    auto backup = makeBackup (o, bo);
    ORG_REQUIRE_OK (backup);
    auto read = readBackup (backupText (*backup));
    ORG_REQUIRE_OK (read);
    CHECK (read->summary.customIcons == 3);
    CHECK (read->summary.embeddedIcons == 3);
    OrgDb elsewhere (true, 0);
    Organiser o2 (*elsewhere.db);
    auto plan = planRestore (o2, *read);
    ORG_REQUIRE_OK (plan);
    RestoreOptions ro; ro.iconFolder = dir.path / "Other" / "icons"; ro.mode = RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = dir.path / "safety.json";
    ORG_REQUIRE_OK (restore (o2, *plan, ro));
    CHECK (orgtest::dumpTree (*elsewhere.db) == orgtest::dumpTree (*t.db));
    CHECK (orgtest::hashTree (ro.iconFolder) == orgtest::hashTree (icons));

    for (int k = 0; k < 3; ++k) ORG_REQUIRE_OK (o.undo());
    CHECK (stored (*t.db) == before);
    for (int k = 0; k < 3; ++k) ORG_REQUIRE_OK (o.redo());
    CHECK (stored (*t.db) == assigned);
}

TEST_CASE ("Icons: unused means that no folder, no undo step and no reference kept from a backup needs it; listing them removes nothing", "[organisation][groups][icons]")
{
    svtest::TempDir dir;
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto w = example (o);
    const auto icons = dir.path / "icons";
    ORG_REQUIRE_OK (assignIcon (o, w.jungle, pngFixture ("rgba8-fixed-paeth.png"), icons));
    ORG_REQUIRE_OK (assignIcon (o, w.next, pngFixture ("palette4-dynamic.png"), icons));
    const auto key = o.node (w.jungle)->icon->key;
    t.db->exec ("DELETE FROM command_journal");                            // as when the import is too old for the history
    CHECK (unusedIcons (o)->empty());
    ORG_REQUIRE_OK (o.setIcon (w.jungle, std::nullopt));
    CHECK (unusedIcons (o)->empty());                                      // Undo gives it back
    ORG_REQUIRE_OK (o.undo());
    CHECK (unusedIcons (o)->empty());
    ORG_REQUIRE_OK (o.redo());
    t.db->exec ("DELETE FROM command_journal");
    const auto before = stored (*t.db);
    const auto files = orgtest::hashTree (icons);
    auto unused = unusedIcons (o);
    ORG_REQUIRE_OK (unused);
    REQUIRE (unused->size() == 1);
    CHECK (unused->front().sha256 == key);
    CHECK (unused->front().originalName == "rgba8-fixed-paeth.png");
    CHECK (stored (*t.db) == before);
    CHECK (orgtest::hashTree (icons) == files);
    // A reference kept as not found that names it; and a history that cannot be read: then nothing is called unused.
    t.db->prepare ("INSERT INTO collection_pending_items (node_id, sort_key, reference_json, reason, created_at, last_checked_at) VALUES (?1, 'a0', ?2, 'r', 'x', 'x')")
        .bind (1, w.drums.value).bind (2, "{\"kind\":\"original\",\"icon\":\"" + key + "\"}").exec();
    CHECK (unusedIcons (o)->empty());
    t.db->exec ("DELETE FROM collection_pending_items");
    CHECK (unusedIcons (o)->size() == 1);
    t.db->exec ("INSERT INTO command_journal (session_uuid, command, payload_json, inverse_json, at, undone) VALUES ('s', 'organisation.change', '{\"format\":\"x\"}', '{}', 'x', 0)");
    CHECK_FALSE (unusedIcons (o).ok());
}

TEST_CASE ("Groups: every operation on dividers, folders and samples is undone and redone exactly, also by the next launch", "[organisation][groups][undo]")
{
    svtest::TempDir dir;
    const auto file = dir.path / "library.sqlite", icons = dir.path / "icons";
    std::unique_ptr<sv::db::Database> db;
    std::unique_ptr<Organiser> o;
    RecipeStoreCopier copier;
    auto relaunch = [&] { o.reset(); db.reset(); db = sv::db::openLibraryDatabase (file); o = std::make_unique<Organiser> (*db); o->setVirtualSampleCopier (&copier); };
    relaunch();
    svault::generateRows (*db, 40, 7);
    const auto w = example (*o);
    auto variationOf = [&] (std::int64_t source, const std::string& name)
    {
        auto r = sv::recipe::makeNeutral ({ db->scalarText ("SELECT uuid FROM sample_files WHERE id = " + std::to_string (source)), "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
        r.region.endFrame = 22050;
        auto v = sv::editor::RecipeStore (*db).create (source, name, r);
        if (! v) FAIL (v.error().message);
        return ItemRef { ItemRef::Kind::virtualSample, v->id };
    };
    // The original and two variations of one source beside each other, and more originals.
    std::vector<ItemRef> mixed { { ItemRef::Kind::sample, 1 }, variationOf (1, "Cut"), variationOf (1, "Pitched") };
    for (int i = 2; i <= 30; ++i) mixed.push_back ({ ItemRef::Kind::sample, i });
    ORG_REQUIRE_OK (o->addItems (w.amen, mixed));
    ORG_REQUIRE_OK (assignIcon (*o, w.jungle, pngFixture ("rgba8-fixed-paeth.png"), icons));
    ORG_REQUIRE_OK (assignIcon (*o, w.amen, pngFixture ("palette4-dynamic.png"), icons));
    ORG_REQUIRE_OK (o->setColour (w.breaks, std::string ("#F2C14E")));
    auto ids = [&] (NodeId n, std::size_t from, std::size_t count) { std::vector<std::int64_t> v; const auto all = *o->items (n); for (std::size_t i = from; i < from + count; ++i) v.push_back (all[i].itemId); return v; };

    struct Op { const char* name; std::function<Result<void>()> run; };
    auto done = [] (auto r) -> Result<void> { if (! r) return r.error(); return {}; };
    const std::vector<Op> ops
    {
        { "add a divider", [&] { NewNode n; n.kind = NodeKind::group; n.name = "Drum Library"; n.position = 1; return done (o->create (n)); } },
        { "add a folder in a folder", [&] { NewNode n; n.name = "Think"; n.parent = w.breaks; return done (o->create (n)); } },
        { "rename a divider", [&] { return o->rename (w.next, "Next Tune"); } },
        { "colour a divider", [&] { return o->setColour (w.next, std::string ("#33B9A9")); } },
        { "an icon on a divider", [&] { return done (assignIcon (*o, w.next, pngFixture ("greyalpha16-dynamic.png"), icons)); } },
        { "take an icon away", [&] { return o->setIcon (w.jungle, std::nullopt); } },
        { "reorder dividers", [&] { return o->move (w.next, std::nullopt, 0); } },
        { "a folder to another divider", [&] { return o->move (w.breaks, w.next, 0); } },
        { "a divider into a divider", [&] { return o->move (w.jungle, w.next, {}); } },
        { "one original moved", [&] { return o->moveItems (ids (w.amen, 0, 1), w.drums, {}); } },
        { "one variation moved", [&] { return o->moveItems (ids (w.amen, 1, 1), w.drums, 0); } },
        { "many moved, both kinds", [&] { return o->moveItems (ids (w.amen, 0, 20), w.drums, {}); } },
        { "one variation copied, independent", [&] { return o->moveItems (ids (w.amen, 1, 1), w.drums, {}, true); } },
        { "one variation copied, linked", [&] { return o->moveItems (ids (w.amen, 2, 1), w.drums, {}, true, VirtualCopy::linked); } },
        { "many copied, both kinds", [&] { return o->moveItems (ids (w.amen, 0, 32), w.drums, {}, true); } },
        { "samples reordered", [&] { return o->moveItems (ids (w.amen, 10, 5), w.amen, 0); } },
        { "samples taken out", [&] { return o->removeItems (ids (w.amen, 0, 3)); } },
        { "a whole divider duplicated, independent", [&] { return done (o->duplicate (w.jungle)); } },
        { "a whole divider duplicated, linked", [&] { return done (o->duplicate (w.jungle, VirtualCopy::linked)); } },
        { "a whole divider deleted", [&] { return o->remove (w.jungle); } },
    };
    for (const auto& op : ops)
    {
        INFO (op.name);
        const auto before = stored (*db);
        const auto steps = o->undoCount();
        const auto r = op.run();
        INFO (orgtest::why (r));
        REQUIRE (r.ok());
        CHECK (o->undoCount() == steps + 1);
        const auto after = stored (*db);
        CHECK (after != before);
        relaunch();
        CHECK (stored (*db) == after);
        ORG_REQUIRE_OK (o->undo());
        CHECK (stored (*db) == before);
        relaunch();
        ORG_REQUIRE_OK (o->redo());
        CHECK (stored (*db) == after);
        ORG_REQUIRE_OK (o->undo());                                        // each starts from the same library
        CHECK (stored (*db) == before);
    }
}

TEST_CASE ("Groups: a duplicated divider is the same tree with its own variations; copies are independent unless asked to be linked", "[organisation][groups][d09]")
{
    svtest::TempDir dir;
    OrgDb t (true, 10);
    Organiser o (*t.db);
    RecipeStoreCopier copier;
    o.setVirtualSampleCopier (&copier);
    const auto w = example (o);
    auto r = sv::recipe::makeNeutral ({ t.db->scalarText ("SELECT uuid FROM sample_files WHERE id = 1"), "xxh3-128:0123456789abcdef0123456789abcdef", 44100, 1, 44100 });
    r.region.endFrame = 22050;
    sv::editor::RecipeStore store (*t.db);
    auto v = store.create (1, "Two bars", r);
    REQUIRE (v.ok());
    ORG_REQUIRE_OK (o.addItems (w.amen, { { ItemRef::Kind::sample, 1 }, { ItemRef::Kind::virtualSample, v->id } }));
    ORG_REQUIRE_OK (assignIcon (o, w.amen, pngFixture ("palette4-dynamic.png"), dir.path / "icons"));
    ORG_REQUIRE_OK (o.setColour (w.breaks, std::string ("#F2C14E")));
    ORG_REQUIRE_OK (o.setCollapsed (w.breaks, true));
    auto row = [&] { return t.db->scalarText ("SELECT quote(name) || quote(recipe_id) || quote(updated_at) FROM virtual_samples WHERE id = " + std::to_string (v->id)); };
    const auto original = row();
    auto copy = o.duplicate (w.jungle);
    ORG_REQUIRE_OK (copy);
    auto below = [&] (NodeId top)
    {
        std::vector<AreaRow> out;
        bool in = false;
        for (auto& x : tree (o, Area::groups)) { if (x.depth == 1) in = x.id == top; if (in) out.push_back (x); }
        return out;
    };
    const auto a = below (w.jungle), b = below (*copy);
    REQUIRE (a.size() == 4);
    REQUIRE (a.size() == b.size());
    std::set<std::string> uuids;
    for (std::size_t i = 0; i < a.size(); ++i)
    {
        CHECK (b[i].name == (i == 0 ? "Jungle Samples copy" : a[i].name));
        CHECK (b[i].depth == a[i].depth);
        CHECK (b[i].kind == a[i].kind);
        CHECK (b[i].colour == a[i].colour);
        CHECK (b[i].collapsed == a[i].collapsed);
        CHECK (b[i].icon == a[i].icon);
        uuids.insert (a[i].uuid); uuids.insert (b[i].uuid);
    }
    CHECK (uuids.size() == 2 * a.size());
    const auto items = *o.items (b[2].id);
    REQUIRE (items.size() == 2);
    CHECK (items[0].ref == ItemRef { ItemRef::Kind::sample, 1 });
    CHECK (items[1].ref.id != v->id);
    CHECK (items[1].links == 1);
    r.region.endFrame = 11025;                                             // an edit of the copy leaves the first one as it was
    REQUIRE (store.save (items[1].ref.id, r, "shorter").ok());
    CHECK (row() == original);
    ORG_REQUIRE_OK (o.duplicate (w.jungle, VirtualCopy::linked));
    CHECK (*o.virtualReferences (v->id) == 2);
}
