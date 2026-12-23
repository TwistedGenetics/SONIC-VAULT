#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Showcase.h"
#include "sv/virtual/Png.h"
#include <set>
#include "sv/virtual/Organiser.h"
#include "sv/virtual/CollectionStore.h"
#include "sv/library/Library.h"
#include "sv/search/SmartQuery.h"
#include <future>
#include <chrono>
#include "sv/search/SmartEvaluator.h"
#include <algorithm>
#include <random>
#include <sstream>

using namespace sv::virt;
namespace fs = std::filesystem;
using orgtest::OrgDb;

namespace {
// Undo and redo of the last step reproduce the tables exactly.
void checkUndoRedo (Organiser& o, sv::db::Database& db, const std::string& before)
{
    const std::string after = orgtest::dumpTables (db);
    REQUIRE (after != before);
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (db) == before);
    ORG_REQUIRE_OK (o.redo());
    CHECK (orgtest::dumpTables (db) == after);
}

std::vector<std::string> names (Organiser& o, std::optional<NodeId> parent)
{
    std::vector<std::string> out;
    for (auto id : *o.children (parent)) out.push_back (o.node (id)->name);
    return out;
}

NodeId make (Organiser& o, NodeKind k, const std::string& name, std::optional<NodeId> parent = {}, std::optional<std::size_t> pos = {})
{
    NewNode n;
    n.kind = k; n.name = name; n.parent = parent; n.position = pos;
    auto r = o.create (n);
    if (! r) FAIL ("create " << name << ": " << r.error().message);
    return *r;
}
} // namespace

TEST_CASE ("Organiser: create, rename, colour, icon, describe and collapse; each is one undo step", "[organisation]")
{
    const bool proposed = GENERATE (false, true);
    CAPTURE (proposed);
    OrgDb t (proposed);
    Organiser o (*t.db);
    CHECK (o.capabilities().collectionKind == proposed);
    CHECK (o.capabilities().savedSearchOrder == proposed);
    CHECK (o.capabilities().pendingItems == proposed);

    std::string before = orgtest::dumpTables (*t.db);
    const auto projects = make (o, NodeKind::group, "My projects");
    checkUndoRedo (o, *t.db, before);
    before = orgtest::dumpTables (*t.db);
    const auto song = make (o, NodeKind::songProject, "Dark Jungle Track 001", projects);
    checkUndoRedo (o, *t.db, before);
    const auto drums = make (o, NodeKind::folder, "Drums", song);
    const auto bass = make (o, NodeKind::folder, "Bass", song);
    CHECK (names (o, song) == std::vector<std::string> { "Drums", "Bass" });
    CHECK (o.node (bass)->position == 1);
    CHECK (*o.depth (bass) == 3);

    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.rename (bass, "Basses"));
    CHECK (o.undoLabel() == "Rename folder “" "Bass" "”");
    checkUndoRedo (o, *t.db, before);

    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.setColour (drums, "#6bbbf3"));
    CHECK (o.node (drums)->colour == std::optional<std::string> ("#6BBBF3"));
    checkUndoRedo (o, *t.db, before);
    CHECK (o.setColour (drums, "blue").error().code == errc::invalidArgument);
    CHECK (o.setColour (drums, "#12345G").error().code == errc::invalidArgument);

    const auto icon = o.builtinIcon ("category.drums");
    ORG_REQUIRE_OK (icon);
    CHECK (*o.builtinIcon ("category.drums") == *icon);              // one row per key
    CHECK (o.builtinIcon ("../etc").error().code == errc::invalidArgument);
    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.setIcon (drums, *icon));
    CHECK (o.node (drums)->icon->key == "category.drums");
    checkUndoRedo (o, *t.db, before);
    CHECK (o.setIcon (drums, 99999).error().code == errc::notFound);

    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.setDescription (drums, std::string ("Kicks, snares, breaks")));
    checkUndoRedo (o, *t.db, before);
    // Collapse as an undo step (the policy kept for owner decision D4; the default is no undo step).
    o.setCollapseUndoable (true);
    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.setCollapsed (song, true));
    CHECK (o.node (song)->collapsed);
    checkUndoRedo (o, *t.db, before);

    // Unchanged values are not undo steps.
    const auto steps = o.undoCount();
    ORG_REQUIRE_OK (o.rename (drums, "Drums"));
    ORG_REQUIRE_OK (o.setCollapsed (song, true));
    CHECK (o.undoCount() == steps);

    // Names: not empty, not too long, no control characters, valid UTF-8.
    CHECK (o.rename (drums, "  ").error().code == errc::invalidArgument);
    CHECK (o.rename (drums, std::string (201, 'x')).error().code == errc::invalidArgument);
    CHECK (o.rename (drums, "a\tb").error().code == errc::invalidArgument);
    CHECK (o.rename (drums, std::string ("bad \xC3\x28")).error().code == errc::invalidArgument);
    CHECK (o.rename (drums, "Br\xC3\xBC" "cke \xF0\x9F\x8E\xB5").ok());

    // Collections need the proposed migration.
    NewNode c; c.kind = NodeKind::collection; c.name = "Rollers set"; c.parent = projects;
    auto coll = o.create (c);
    if (proposed) { REQUIRE (coll.ok()); CHECK (o.node (*coll)->kind == NodeKind::collection); }
    else CHECK (coll.error().code == errc::schemaUnsupported);

    // Undo everything: back to empty organisation tables; redo everything: the same tables again.
    const std::string full = orgtest::dumpTables (*t.db);
    while (o.canUndo()) REQUIRE (o.undo().ok());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0);
    while (o.canRedo()) REQUIRE (o.redo().ok());
    CHECK (orgtest::dumpTables (*t.db) == full);
    CHECK (o.undo().ok());
    CHECK (o.redo().ok());
    CHECK (o.redo().error().code == errc::nothingToUndo);
}

TEST_CASE ("Organiser: kind rules for groups, folders, projects, collections and smart folders", "[organisation]")
{
    OrgDb t (true);
    Organiser o (*t.db);
    const auto group = make (o, NodeKind::group, "Group");
    const auto sub = make (o, NodeKind::group, "Subgroup", group);                   // subgroups are allowed
    const auto folder = make (o, NodeKind::folder, "Folder", sub);
    const auto pack = make (o, NodeKind::packProject, "Pack", group);
    const auto coll = make (o, NodeKind::collection, "Crate", folder);
    auto smart = o.createSmartFolder ("Breaks", group, orgtest::textQuery ("breaks 165-180"));
    ORG_REQUIRE_OK (smart);

    auto refused = [&] (NodeKind k, std::optional<NodeId> parent)
    {
        NewNode n; n.kind = k; n.name = "x"; n.parent = parent;
        auto r = o.create (n);
        return ! r.ok() && r.error().code == errc::notAllowed;
    };
    CHECK (refused (NodeKind::group, folder));            // a group inside a folder
    CHECK (refused (NodeKind::folder, coll));             // collections have no child nodes
    CHECK (refused (NodeKind::folder, *smart));           // nor do smart folders
    CHECK (refused (NodeKind::songProject, pack));
    CHECK (refused (NodeKind::smartFolder, std::nullopt)); // smart folders need their rules
    const auto loose = make (o, NodeKind::folder, "Loose");
    CHECK (o.move (sub, loose, {}).error().code == errc::notAllowed);       // a group into a folder
    CHECK (o.move (loose, coll, {}).error().code == errc::notAllowed);      // a folder into a collection
    CHECK (o.move (sub, folder, {}).error().code == errc::cycle);           // folder is inside sub

    const auto ids = t.samples (3);
    CHECK (o.addItems (group, { { ItemRef::Kind::sample, ids[0] } }).error().code == errc::notAllowed);
    CHECK (o.addItems (*smart, { { ItemRef::Kind::sample, ids[0] } }).error().code == errc::notAllowed);
    CHECK (o.addItems (coll, { { ItemRef::Kind::sample, 999999 } }).error().code == errc::notFound);
    CHECK (o.addItems (coll, { { ItemRef::Kind::virtualSample, 1 } }).error().code == errc::notFound);
    ORG_REQUIRE_OK (o.addItems (coll, { { ItemRef::Kind::sample, ids[0] } }));
    ORG_REQUIRE_OK (o.addItems (pack, { { ItemRef::Kind::sample, ids[1] } }));

    // The proposed migration's triggers refuse the same things if the code were bypassed.
    CHECK_THROWS (t.db->exec ("INSERT INTO collection_nodes (uuid, parent_id, kind, name, sort_key, created_at, updated_at) VALUES ('t1', "
                              + std::to_string (coll.value) + ", 'folder', 'x', 'a', 'now', 'now')"));
    CHECK_THROWS (t.db->exec ("INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) VALUES ("
                              + std::to_string (group.value) + ", 'original', " + std::to_string (ids[2]) + ", 'a', 'now')"));
    CHECK_THROWS (t.db->exec ("UPDATE collection_nodes SET parent_id = id WHERE id = " + std::to_string (folder.value)));
}

TEST_CASE ("Organiser: nesting refuses cycles and the depth limit, and changes nothing when it refuses", "[organisation]")
{
    const bool proposed = GENERATE (false, true);
    OrgDb t (proposed, 0);
    Organiser o (*t.db);
    std::vector<NodeId> chain;
    std::optional<NodeId> parent;
    for (int d = 1; d <= maxDepth; ++d) { chain.push_back (make (o, NodeKind::folder, "Level " + std::to_string (d), parent)); parent = chain.back(); }
    CHECK (*o.depth (chain.back()) == maxDepth);
    NewNode deeper; deeper.name = "Too deep"; deeper.parent = chain.back();
    CHECK (o.create (deeper).error().code == errc::depthLimit);

    const auto tables = orgtest::dumpTables (*t.db);
    CHECK (o.move (chain[3], chain[3], {}).error().code == errc::cycle);
    CHECK (o.move (chain[3], chain[7], {}).error().code == errc::cycle);
    CHECK (o.move (chain[0], chain.back(), {}).error().code == errc::cycle);
    // A two-level subtree moved under the last level but one would reach one level more than there may be.
    const auto side = make (o, NodeKind::folder, "Side");
    const auto sideChild = make (o, NodeKind::folder, "Side child", side);
    (void) sideChild;
    const auto tables2 = orgtest::dumpTables (*t.db);
    CHECK (o.move (side, chain[(std::size_t) maxDepth - 2], {}).error().code == errc::depthLimit);
    CHECK (orgtest::dumpTables (*t.db) == tables2);
    ORG_REQUIRE_OK (o.move (side, chain[(std::size_t) maxDepth - 3], {}));   // one level less: allowed
    CHECK (*o.depth (sideChild) == maxDepth);
    ORG_REQUIRE_OK (o.undo());
    ORG_REQUIRE_OK (o.undo());
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (*t.db) == tables);
}

TEST_CASE ("Organiser: reordering and nesting keep a stable user order (random moves against a model)", "[organisation][order]")
{
    const bool proposed = GENERATE (false, true);
    OrgDb t (proposed, 0);
    Organiser o (*t.db);
    // Model: parent -> ordered children (by name; names are unique here).
    std::map<std::string, std::vector<std::string>> model;
    std::map<std::string, NodeId> ids;
    const std::vector<std::string> parents = { "", "A", "B", "C" };
    for (auto& p : { "A", "B", "C" }) { ids[p] = make (o, NodeKind::folder, p); model[""].push_back (p); }
    std::mt19937 g (99);
    int counter = 0;
    for (int i = 0; i < 40; ++i)
    {
        const std::string parent = parents[1 + (std::size_t) (i % 3)];
        auto& list = model[parent];
        std::uniform_int_distribution<std::size_t> at (0, list.size());
        const std::size_t pos = at (g);
        const std::string name = "n" + std::to_string (counter++);
        ids[name] = make (o, NodeKind::folder, name, ids[parent], pos);
        list.insert (list.begin() + (std::ptrdiff_t) pos, name);
    }
    const std::string initial = orgtest::dumpTables (*t.db);
    std::vector<std::string> snapshots { initial };
    for (int i = 0; i < 200; ++i)
    {
        // Pick a leaf folder (n*) and move it to a random parent among A, B, C at a random index.
        std::vector<std::string> leaves;
        for (auto& [p, kids] : model) if (! p.empty()) for (auto& k : kids) leaves.push_back (k);
        const std::string leaf = leaves[std::uniform_int_distribution<std::size_t> (0, leaves.size() - 1) (g)];
        std::string from;
        for (auto& [p, kids] : model) if (std::find (kids.begin(), kids.end(), leaf) != kids.end()) from = p;
        const std::string to = parents[1 + std::uniform_int_distribution<std::size_t> (0, 2) (g)];
        auto& src = model[from];
        src.erase (std::find (src.begin(), src.end(), leaf));
        auto& dst = model[to];
        const std::size_t pos = std::uniform_int_distribution<std::size_t> (0, dst.size() + 2) (g);   // past the end = last
        const auto steps = o.undoCount();
        const auto r = o.move (ids[leaf], ids[to], pos);
        ORG_REQUIRE_OK (r);
        dst.insert (dst.begin() + (std::ptrdiff_t) std::min (pos, dst.size()), leaf);
        for (auto& p : { "A", "B", "C" }) REQUIRE (names (o, ids[p]) == model[p]);
        if (o.undoCount() != steps || steps == undoLimit) snapshots.push_back (orgtest::dumpTables (*t.db));   // a move to the same place is not a step
        else CHECK (orgtest::dumpTables (*t.db) == snapshots.back());
    }
    // Siblings never share a key, and keys stay short (long keys are rebalanced).
    CHECK (t.db->scalarInt ("SELECT max(length(sort_key)) FROM collection_nodes") <= 24);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM (SELECT parent_id, sort_key FROM collection_nodes GROUP BY parent_id, sort_key HAVING count(*) > 1)") == 0);
    // Walking the undo history back reproduces every earlier state exactly.
    const std::size_t steps = std::min<std::size_t> (o.undoCount(), snapshots.size() - 1);
    for (std::size_t k = 0; k < steps; ++k)
    {
        ORG_REQUIRE_OK (o.undo());
        REQUIRE (orgtest::dumpTables (*t.db) == snapshots[snapshots.size() - 2 - k]);
    }
}

TEST_CASE ("Organiser: older data with equal sort keys is rebalanced, not misordered", "[organisation][order]")
{
    OrgDb t (false, 20);
    Organiser o (*t.db);
    const auto f = make (o, NodeKind::folder, "Breaks");
    // Phase 1's showcase seeding gives every item the key 'a'.
    for (auto id : t.samples (5))
        t.db->prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) VALUES (?1, 'original', ?2, 'a', 'now')")
            .bind (1, f.value).bind (2, id).exec();
    auto before = *o.items (f);
    const auto sixth = t.samples (6).back();
    ORG_REQUIRE_OK (o.addItems (f, { { ItemRef::Kind::sample, sixth } }, 2));
    auto after = *o.items (f);
    REQUIRE (after.size() == 6);
    CHECK (after[2].ref.id == sixth);
    std::vector<std::int64_t> rest;
    for (std::size_t i = 0; i < after.size(); ++i) if (i != 2) rest.push_back (after[i].ref.id);
    std::vector<std::int64_t> was;
    for (auto& i : before) was.push_back (i.ref.id);
    CHECK (rest == was);                                                // the old order is kept
    CHECK (t.db->scalarInt ("SELECT count(DISTINCT sort_key) FROM collection_items WHERE node_id = " + std::to_string (f.value)) == 6);
    ORG_REQUIRE_OK (o.undo());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_items WHERE sort_key = 'a'") == 5);   // undo restores the old keys
}

TEST_CASE ("Organiser: items are added, reordered, moved, copied, renamed and removed; undo restores each exactly", "[organisation][items]")
{
    const bool proposed = GENERATE (false, true);
    OrgDb t (proposed);
    Organiser o (*t.db);
    const auto a = make (o, NodeKind::folder, "A");
    const auto b = make (o, NodeKind::folder, "B");
    const auto s = t.samples (8);
    auto ref = [&] (int i) { return ItemRef { ItemRef::Kind::sample, s[(std::size_t) i] }; };
    auto order = [&] (NodeId n) { std::vector<std::int64_t> v; for (auto& i : *o.items (n)) v.push_back (i.ref.id); return v; };

    std::string before = orgtest::dumpTables (*t.db);
    auto added = o.addItems (a, { ref (0), ref (1), ref (2), ref (1) });
    ORG_REQUIRE_OK (added);
    CHECK (added->added.size() == 3);                       // the repeated sample is added once
    checkUndoRedo (o, *t.db, before);
    CHECK (order (a) == std::vector<std::int64_t> { s[0], s[1], s[2] });

    auto again = o.addItems (a, { ref (1), ref (3) }, 0);
    ORG_REQUIRE_OK (again);
    CHECK (again->alreadyPresent == std::vector<ItemRef> { ref (1) });
    CHECK (order (a) == std::vector<std::int64_t> { s[3], s[0], s[1], s[2] });
    const auto only = o.addItems (a, { ref (1) });
    ORG_REQUIRE_OK (only);
    CHECK (only->added.empty());

    auto items = *o.items (a);
    // Reorder within the folder: s[2] to the front.
    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.moveItems ({ items[3].itemId }, a, 0));
    CHECK (order (a) == std::vector<std::int64_t> { s[2], s[3], s[0], s[1] });
    checkUndoRedo (o, *t.db, before);

    // Move two items to B (in the order given), copy one to B, and a move of an item B already has.
    items = *o.items (a);
    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.moveItems ({ items[3].itemId, items[1].itemId }, b, {}));
    CHECK (order (a) == std::vector<std::int64_t> { s[2], s[0] });
    CHECK (order (b) == std::vector<std::int64_t> { s[1], s[3] });
    checkUndoRedo (o, *t.db, before);
    items = *o.items (a);
    ORG_REQUIRE_OK (o.moveItems ({ items[0].itemId }, b, 1, true));
    CHECK (order (a) == std::vector<std::int64_t> { s[2], s[0] });
    CHECK (order (b) == std::vector<std::int64_t> { s[1], s[2], s[3] });
    ORG_REQUIRE_OK (o.moveItems ({ items[0].itemId }, b, {}));          // B has it: the move only takes it out of A
    CHECK (order (a) == std::vector<std::int64_t> { s[0] });
    CHECK (order (b) == std::vector<std::int64_t> { s[1], s[2], s[3] });

    const auto first = (*o.items (b))[0].itemId;
    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.setItemDisplayName (first, std::string ("Intro reese")));
    CHECK ((*o.items (b))[0].displayName == std::optional<std::string> ("Intro reese"));
    checkUndoRedo (o, *t.db, before);

    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.removeItems ({ first }));
    CHECK (order (b) == std::vector<std::int64_t> { s[2], s[3] });
    checkUndoRedo (o, *t.db, before);
    CHECK (o.removeItems ({ 424242 }).error().code == errc::notFound);
    CHECK (o.moveItems ({ 424242 }, a, {}).error().code == errc::notFound);

    // Removing references never removes samples.
    CHECK (t.db->scalarInt ("SELECT count(*) FROM sample_files") == 120);
}

TEST_CASE ("Organiser: deleting a node removes its descendants and references only; undo brings back the same rows", "[organisation]")
{
    const bool proposed = GENERATE (false, true);
    OrgDb t (proposed);
    Organiser o (*t.db);
    const auto g = make (o, NodeKind::group, "My projects");
    const auto song = make (o, NodeKind::songProject, "Track", g);
    const auto drums = make (o, NodeKind::folder, "Drums", song);
    const auto kicks = make (o, NodeKind::folder, "Kicks", drums);
    auto smart = o.createSmartFolder ("Fast breaks", song, orgtest::textQuery ("breaks 170-180"));
    ORG_REQUIRE_OK (smart);
    const auto s = t.samples (4);
    ORG_REQUIRE_OK (o.addItems (kicks, { { ItemRef::Kind::sample, s[0] }, { ItemRef::Kind::sample, s[1] } }));
    ORG_REQUIRE_OK (o.addItems (drums, { { ItemRef::Kind::sample, s[2] } }));
    // A pack-project row (Stream F's table) and an export job that came from this node.
    const auto pack = make (o, NodeKind::packProject, "Pack", g);
    t.db->prepare ("INSERT INTO pack_projects (node_id, pack_name, naming_template, export_settings_json, updated_at) VALUES (?1, 'Pack', '{n}', '{}', 'now')").bind (1, pack.value).exec();
    t.db->prepare ("INSERT INTO export_jobs (uuid, source_node_id, destination_path, settings_json, state) VALUES ('job-1', ?1, '/tmp/x', '{}', 'completed')").bind (1, song.value).exec();
    const auto samplesBefore = t.db->scalarInt ("SELECT count(*) FROM sample_files");

    const std::string before = orgtest::dumpTables (*t.db) + "|" + t.db->scalarText ("SELECT quote(source_node_id) FROM export_jobs");
    ORG_REQUIRE_OK (o.remove (song));
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 2);         // the group and the pack remain
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_items") == 0);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM saved_queries") == 0);
    CHECK (t.db->scalarText ("SELECT quote(source_node_id) FROM export_jobs") == "NULL");
    CHECK (t.db->scalarInt ("SELECT count(*) FROM sample_files") == samplesBefore);
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (*t.db) + "|" + t.db->scalarText ("SELECT quote(source_node_id) FROM export_jobs") == before);
    ORG_REQUIRE_OK (o.redo());
    ORG_REQUIRE_OK (o.undo());

    ORG_REQUIRE_OK (o.remove (pack));
    CHECK (t.db->scalarInt ("SELECT count(*) FROM pack_projects") == 0);
    ORG_REQUIRE_OK (o.undo());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM pack_projects") == 1);
    CHECK (orgtest::dumpTables (*t.db) + "|" + t.db->scalarText ("SELECT quote(source_node_id) FROM export_jobs") == before);
}

TEST_CASE ("Organiser: duplicating a folder copies its tree, items and rules with new identities", "[organisation]")
{
    OrgDb t (true);
    Organiser o (*t.db);
    const auto song = make (o, NodeKind::songProject, "Track");
    const auto drums = make (o, NodeKind::folder, "Drums", song);
    make (o, NodeKind::folder, "After", std::nullopt);
    ORG_REQUIRE_OK (o.addItems (drums, { { ItemRef::Kind::sample, t.samples (1)[0] } }));
    ORG_REQUIRE_OK (o.createSmartFolder ("Rules", song, orgtest::textQuery ("kick")));
    const std::string before = orgtest::dumpTables (*t.db);
    auto copy = o.duplicate (song);
    ORG_REQUIRE_OK (copy);
    CHECK (names (o, std::nullopt) == std::vector<std::string> { "Track", "Track copy", "After" });
    CHECK (names (o, *copy) == names (o, song));
    CHECK (o.node (*copy)->uuid != o.node (song)->uuid);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_items") == 2);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM saved_queries") == 2);
    CHECK (t.db->scalarInt ("SELECT count(DISTINCT uuid) FROM collection_nodes") == t.db->scalarInt ("SELECT count(*) FROM collection_nodes"));
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (*t.db) == before);
}

TEST_CASE ("Organiser: smart folders and saved searches store versioned rules; saved searches keep the user's order", "[organisation][smart]")
{
    const bool proposed = GENERATE (false, true);
    OrgDb t (proposed);
    Organiser o (*t.db);
    sv::search::SmartQuery q;
    q.text = "reese";
    q.categories = { "bass.reese" };
    q.bpmMin = 170; q.bpmMax = 176; q.pitchClass = 6; q.minRating = 3;
    auto smart = o.createSmartFolder ("Rolling Reese in F#", std::nullopt, q);
    ORG_REQUIRE_OK (smart);
    CHECK (*o.smartQuery (*smart) == q);
    CHECK (t.db->scalarText ("SELECT query_json FROM saved_queries") ==
           "{\"version\":1,\"text\":\"reese\",\"categories\":[\"bass.reese\"],\"bpmMin\":170,\"bpmMax\":176,\"pitchClass\":6,\"minRating\":3}");
    ORG_REQUIRE_OK (o.rename (*smart, "Reese F#"));
    CHECK (t.db->scalarText ("SELECT name FROM saved_queries WHERE node_id = " + std::to_string (smart->value)) == "Reese F#");
    auto q2 = q; q2.bpmMax = 180;
    std::string before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.setSmartQuery (*smart, q2));
    checkUndoRedo (o, *t.db, before);
    CHECK (o.smartQuery (*smart)->bpmMax == 180);

    // A stored definition from a newer version, or one with an unknown rule, is refused with a reason.
    t.db->exec ("UPDATE saved_queries SET query_json = '{\"version\":" + std::to_string (sv::search::smartQueryVersion + 1) + ",\"text\":\"x\"}' WHERE node_id = " + std::to_string (smart->value));
    CHECK (o.smartQuery (*smart).error().code == errc::newerVersion);
    t.db->exec ("UPDATE saved_queries SET query_json = '{\"text\":\"x\",\"mood\":\"dark\"}' WHERE node_id = " + std::to_string (smart->value));
    CHECK (o.smartQuery (*smart).error().code == errc::damaged);
    t.db->exec ("UPDATE saved_queries SET query_json = '{\"text\":\"breaks 165-180\"}' WHERE node_id = " + std::to_string (smart->value));  // Phase 1 form
    CHECK (o.smartQuery (*smart)->text == "breaks 165-180");

    std::vector<std::int64_t> saved;
    for (auto n : { "Dark subs", "Breaks for the 174 version", "Vocal shouts" })
    { auto r = o.saveSearch (n, orgtest::textQuery (n)); REQUIRE (r.ok()); saved.push_back (*r); }
    auto list = [&] { std::vector<std::string> v; for (auto& s : *o.savedSearches()) v.push_back (s.name); return v; };
    if (proposed)
    {
        CHECK (list() == std::vector<std::string> { "Dark subs", "Breaks for the 174 version", "Vocal shouts" });
        before = orgtest::dumpTables (*t.db);
        ORG_REQUIRE_OK (o.moveSavedSearch (saved[2], 0));
        CHECK (list() == std::vector<std::string> { "Vocal shouts", "Dark subs", "Breaks for the 174 version" });
        checkUndoRedo (o, *t.db, before);
        ORG_REQUIRE_OK (o.moveSavedSearch (saved[2], 2));
        CHECK (list() == std::vector<std::string> { "Dark subs", "Breaks for the 174 version", "Vocal shouts" });
        auto at1 = o.saveSearch ("Unrated one-shots", sv::search::SmartQuery(), 1);
        ORG_REQUIRE_OK (at1);
        CHECK (list()[1] == "Unrated one-shots");
    }
    else
    {
        CHECK (list() == std::vector<std::string> { "Breaks for the 174 version", "Dark subs", "Vocal shouts" });   // by name
        CHECK (o.moveSavedSearch (saved[2], 0).error().code == errc::schemaUnsupported);
    }
    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.renameSavedSearch (saved[0], "Dark sub bass"));
    checkUndoRedo (o, *t.db, before);
    before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.deleteSavedSearch (saved[1]));
    checkUndoRedo (o, *t.db, before);
    CHECK (o.deleteSavedSearch (saved[1]).error().code == errc::notFound);
}

TEST_CASE ("Organiser: undo and redo refuse, changing nothing, when the rows were changed by something else", "[organisation][undo]")
{
    OrgDb t (true);
    Organiser o (*t.db);
    const auto f = make (o, NodeKind::folder, "Bass");
    ORG_REQUIRE_OK (o.rename (f, "Basses"));
    t.db->exec ("UPDATE collection_nodes SET name = 'Changed elsewhere' WHERE id = " + std::to_string (f.value));
    std::string tables = orgtest::dumpTables (*t.db);
    auto u = o.undo();
    REQUIRE_FALSE (u.ok());
    CHECK (u.error().code == errc::conflict);
    CHECK (orgtest::dumpTables (*t.db) == tables);
    CHECK (o.canUndo());                                        // still there, nothing lost

    // A row outside the change set now depends on a node the undo would delete.
    Organiser o2 (*t.db);
    const auto g = make (o2, NodeKind::folder, "New");
    t.db->prepare ("INSERT INTO collection_items (node_id, item_kind, sample_id, sort_key, added_at) VALUES (?1, 'original', ?2, 'V', 'now')")
        .bind (1, g.value).bind (2, t.samples (1)[0]).exec();
    tables = orgtest::dumpTables (*t.db);
    CHECK (o2.undo().error().code == errc::conflict);
    CHECK (orgtest::dumpTables (*t.db) == tables);

    // Collapsing in the interface between a change and its undo does not block the undo.
    Organiser o3 (*t.db);
    const auto h = make (o3, NodeKind::folder, "Collapsible");
    t.db->exec ("UPDATE collection_nodes SET collapsed = 1 WHERE id = " + std::to_string (h.value));
    CHECK (o3.undo().ok());
}

TEST_CASE ("Organiser: a change set survives JSON and applies the same after the round trip", "[organisation][undo]")
{
    OrgDb t (true);
    Organiser o (*t.db);
    const auto g = make (o, NodeKind::group, "Group \"quoted\"");
    const auto f = make (o, NodeKind::songProject, "Track", g);
    ORG_REQUIRE_OK (o.setColour (f, "#33B9A9"));
    NewNode withTempo; withTempo.kind = NodeKind::songProject; withTempo.name = "Tempo"; withTempo.tempoBpm = 174.5; withTempo.parent = g;
    ORG_REQUIRE_OK (o.create (withTempo));
    ORG_REQUIRE_OK (o.addItems (f, { { ItemRef::Kind::sample, t.samples (1)[0] } }));
    const std::string before = orgtest::dumpTables (*t.db);
    ORG_REQUIRE_OK (o.remove (g));
    const auto last = o.lastChange();
    ORG_REQUIRE_OK (last);
    const auto& cs = *last;
    const std::string text = sv::json::write (cs.toJson());
    auto parsed = ChangeSet::fromJson (*sv::json::parse (text));
    ORG_REQUIRE_OK (parsed);
    CHECK (sv::json::write (parsed->toJson()) == text);
    ORG_REQUIRE_OK (apply (*t.db, *parsed, Direction::revert));
    CHECK (orgtest::dumpTables (*t.db) == before);

    // Change sets only ever touch organisation tables.
    auto evil = *sv::json::parse (text);
    auto bad = sv::json::parse ("{\"format\":\"sonic-vault/organisation-change\",\"version\":1,\"label\":\"x\",\"rows\":[{\"table\":\"sample_files\",\"rowid\":1,\"before\":null,\"after\":{}}]}");
    CHECK (ChangeSet::fromJson (*bad).error().code == errc::damaged);
    // A row id beyond what a 64-bit integer holds exactly is refused, never cast (libFuzzer, 14 December 2026).
    for (auto id : { "1e300", "9007199254740993e10", "-1" })
    {
        INFO (id);
        auto huge = sv::json::parse (std::string ("{\"format\":\"sonic-vault/organisation-change\",\"version\":1,\"label\":\"x\",\"rows\":[{\"table\":\"collection_nodes\",\"rowid\":") + id + ",\"before\":null,\"after\":null}]}");
        REQUIRE (huge);
        CHECK_FALSE (ChangeSet::fromJson (*huge).ok());
    }
    (void) evil;
}

TEST_CASE ("C3 CollectionStore: children in user order, node info, items, and smart folders equal to their search", "[organisation][c3][smart]")
{
    OrgDb t (true, 3000, 11);
    const auto vocab = sv::library::Vocabulary::load (*t.db);
    Organiser o (*t.db);
    auto store = makeDatabaseStore (*t.db, vocab);
    const auto g = make (o, NodeKind::group, "Smart folders");
    const auto f = make (o, NodeKind::folder, "Picked", std::nullopt, 0);
    ORG_REQUIRE_OK (o.addItems (f, { { ItemRef::Kind::sample, 5 }, { ItemRef::Kind::sample, 2 } }));
    auto top = store->children (std::nullopt);
    ORG_REQUIRE_OK (top);
    REQUIRE (top->size() == 2);
    CHECK ((*top)[0] == f);
    CHECK (store->info (g)->position == 1);
    CHECK (store->info (g)->kind == NodeKind::group);
    CHECK (*store->items (f) == std::vector<ItemRef> { { ItemRef::Kind::sample, 5 }, { ItemRef::Kind::sample, 2 } });
    CHECK (store->items (g)->empty());
    CHECK (store->info ({ 777 }).error().code == errc::notFound);

    sv::search::Engine engine (*t.db, vocab);
    auto check = [&] (const std::string& name, const sv::search::SmartQuery& sq, const sv::search::Query& equivalent)
    {
        auto node = o.createSmartFolder (name, g, sq);
        ORG_REQUIRE_OK (node);
        auto got = store->items (*node);
        ORG_REQUIRE_OK (got);
        const auto want = sv::search::allResultIds (engine, equivalent);
        std::vector<std::int64_t> ids;
        for (auto& r : *got) ids.push_back (r.id);
        INFO (name << ": " << ids.size() << " results");
        CHECK (ids == want);
        return ids.size();
    };
    // Text rules: the smart folder is the search bar's parse of the same words.
    std::size_t nonEmpty = 0;
    for (auto& c : sv::search::standardBenchmarkCases())
    {
        sv::search::SmartQuery sq;
        sq.text = c.text;
        sq.durationMaxMs = c.durationMaxMs;
        sq.favouritesOnly = c.favouritesOnly;
        auto q = sv::search::parseQueryText (vocab, c.text).query;
        q.durationMaxMs = c.durationMaxMs;
        q.favouritesOnly = c.favouritesOnly;
        if (check ("text: " + c.name, sq, q) > 0) ++nonEmpty;
    }
    CHECK (nonEmpty >= 5);                                // the equivalences are not all trivially empty
    // Structured rules, against a Query built by hand from the taxonomy (not through compile()).
    sv::search::SmartQuery sq;
    sq.categories = { "bass.reese" };
    sq.genres = { "jungle" };
    sq.bpmMin = 165; sq.bpmMax = 180;
    sq.sort = sv::search::Query::Sort::bpm; sq.descending = true;
    sv::search::Query q;
    q.categories = { vocab.bySlug ("category", "bass.reese")->taxonId };
    q.genres = { vocab.bySlug ("genre", "jungle")->taxonId };
    q.bpmMin = 165; q.bpmMax = 180;
    q.sort = sv::search::Query::Sort::bpm; q.descending = true;
    check ("structured", sq, q);
    sv::search::SmartQuery notes;
    notes.text = "bass";
    notes.pitchClass = 6;
    notes.minRating = 2;
    auto q2 = sv::search::parseQueryText (vocab, "bass").query;
    q2.pitchClass = 6; q2.minRating = 2;
    check ("notes and rating", notes, q2);

    // A rule naming a category this database does not have is an error, never "everything".
    sv::search::SmartQuery missing;
    missing.categories = { "bass.does-not-exist" };
    auto node = o.createSmartFolder ("Missing", g, missing);
    ORG_REQUIRE_OK (node);
    CHECK (store->items (*node).error().code == errc::notFound);
}

TEST_CASE ("Undo journal: steps are persisted in command_journal and undone in a later session with the same conflict rules", "[organisation][undo][journal]")
{
    svtest::TempDir dir;
    const auto file = dir.path / "library.sqlite";
    std::string afterCreate, afterRename;
    {
        auto db = sv::db::openLibraryDatabase (file);
        orgtest::applyProposed (*db);
        Organiser o (*db);
        const auto f = make (o, NodeKind::folder, "Bass");
        afterCreate = orgtest::dumpTables (*db);
        ORG_REQUIRE_OK (o.rename (f, "Basses"));
        afterRename = orgtest::dumpTables (*db);
        // The journal row: command, session, both JSON columns valid, label readable.
        CHECK (db->scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'organisation.change' AND undone = 0") == 2);
        CHECK (db->scalarText ("SELECT session_uuid FROM command_journal ORDER BY id DESC LIMIT 1") == o.session());
        CHECK (db->scalarText ("SELECT json_extract(payload_json, '$.label') FROM command_journal ORDER BY id DESC LIMIT 1") == "Rename folder “" "Bass" "”");
        CHECK (db->scalarInt ("SELECT count(*) FROM command_journal WHERE json_valid(payload_json) AND json_valid(inverse_json)") == 2);
    }
    {
        // A new session (new connection, new Organiser) undoes and redoes the earlier session's steps.
        auto db = sv::db::openLibraryDatabase (file);
        Organiser o (*db);
        REQUIRE (o.canUndo());
        CHECK (o.undoLabel() == "Rename folder “" "Bass" "”");
        CHECK (o.undoCount() == 2);
        ORG_REQUIRE_OK (o.undo());
        CHECK (orgtest::dumpTables (*db) == afterCreate);
        CHECK (o.redoLabel() == "Rename folder “" "Bass" "”");
        ORG_REQUIRE_OK (o.redo());
        CHECK (orgtest::dumpTables (*db) == afterRename);
        ORG_REQUIRE_OK (o.undo());
        // A new step ends the redo history.
        make (o, NodeKind::folder, "Drums");
        CHECK_FALSE (o.canRedo());
        CHECK (db->scalarInt ("SELECT count(*) FROM command_journal WHERE undone = 1") == 0);
    }
    {
        // Conflict across sessions: the row changed elsewhere, so undo refuses and nothing changes.
        auto db = sv::db::openLibraryDatabase (file);
        db->exec ("UPDATE collection_nodes SET name = 'Renamed by someone else' WHERE name = 'Drums'");
        const auto tables = orgtest::dumpTables (*db);
        Organiser o (*db);
        auto u = o.undo();
        REQUIRE_FALSE (u.ok());
        CHECK (u.error().code == errc::conflict);
        CHECK (orgtest::dumpTables (*db) == tables);
        CHECK (o.undoCount() == 2);
        // The person can drop the step that can no longer be undone; the one below it still works.
        ORG_REQUIRE_OK (o.discardLastUndo());
        CHECK (o.undoCount() == 1);
        ORG_REQUIRE_OK (o.undo());
        CHECK (db->scalarInt ("SELECT count(*) FROM collection_nodes WHERE name = 'Bass'") == 0);
    }
}

TEST_CASE ("Undo journal: a damaged entry is refused with a reason, the history is bounded, and other commands are left alone", "[organisation][undo][journal]")
{
    OrgDb t (false, 0);
    Organiser o (*t.db);
    t.db->exec ("INSERT INTO command_journal (session_uuid, command, payload_json, inverse_json, at, undone) VALUES ('other', 'metadata.edit', '{}', '{}', 'now', 0)");
    const auto f = make (o, NodeKind::folder, "A");
    t.db->exec ("UPDATE command_journal SET payload_json = '{\"format\":\"sonic-vault/organisation-change\",\"version\":1,\"label\":\"x\",\"rows\":[{\"table\":\"sample_files\",\"rowid\":1,\"before\":null,\"after\":{}}]}'"
                " WHERE command = 'organisation.change'");
    const auto tables = orgtest::dumpTables (*t.db);
    auto u = o.undo();
    REQUIRE_FALSE (u.ok());
    CHECK (u.error().code == errc::damaged);
    CHECK (orgtest::dumpTables (*t.db) == tables);
    ORG_REQUIRE_OK (o.discardLastUndo());
    CHECK_FALSE (o.canUndo());
    o.setCollapseUndoable (true);                     // collapse steps are the cheapest steps to count
    for (std::size_t i = 0; i < undoLimit + 25; ++i) REQUIRE (o.setCollapsed (f, i % 2 == 0).ok());
    CHECK (o.undoCount() == undoLimit);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM command_journal WHERE command = 'metadata.edit'") == 1);   // never touched
}

TEST_CASE ("Collapse state: one entry point for groups, folders, library folders and libraries; undoable or not by policy", "[organisation][collapse]")
{
    svtest::TempDir dir;
    const auto root = dir.path / "Samples";
    svtest::writeWav (root / "Bass" / "Reese" / "Reese_F#.wav", svtest::saw (46.25, 0.5, 0.3, 44100), 44100, 1);
    svtest::writeWav (root / "Drums" / "Kick.wav", svtest::sine (55, 0.5, 0.2, 44100), 44100, 1);
    const auto file = dir.path / "data" / "library.sqlite";
    std::int64_t lib = 0;
    { auto db = sv::db::openLibraryDatabase (file); lib = sv::library::registerLibrary (*db, root); }
    { sv::library::Scanner s (file); s.start(); s.wait(); }
    auto db = sv::db::openLibraryDatabase (file);
    Organiser o (*db);
    CHECK_FALSE (o.collapseIsUndoable());             // D4 default (Review 02)
    o.setCollapseUndoable (true);
    const auto bassFolder = db->scalarInt ("SELECT id FROM folders WHERE rel_path = 'Bass'");
    REQUIRE (bassFolder > 0);
    const bool initially = *o.folderCollapsed (bassFolder);
    const std::string before = orgtest::dumpTables (*db) + db->scalarText ("SELECT group_concat(collapsed) FROM folders");
    ORG_REQUIRE_OK (o.setFolderCollapsed (bassFolder, ! initially));
    CHECK (*o.folderCollapsed (bassFolder) == ! initially);
    ORG_REQUIRE_OK (o.setLibraryCollapsed (lib, ! *o.libraryCollapsed (lib)));
    ORG_REQUIRE_OK (o.undo());
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (*db) + db->scalarText ("SELECT group_concat(collapsed) FROM folders") == before);
    CHECK (o.setFolderCollapsed (999999, true).error().code == errc::notFound);
    CHECK (o.setLibraryCollapsed (999999, true).error().code == errc::notFound);

    // A change set can only ever change a library folder's collapsed state.
    auto evil = sv::json::parse ("{\"format\":\"sonic-vault/organisation-change\",\"version\":1,\"label\":\"x\",\"rows\":[{\"table\":\"folders\",\"rowid\":"
                                 + std::to_string (bassFolder) + ",\"before\":null,\"after\":{\"id\":1}}]}");
    CHECK (ChangeSet::fromJson (*evil).error().code == errc::damaged);

    // Recursive collapse, as one step.
    const auto g = make (o, NodeKind::group, "G");
    const auto a = make (o, NodeKind::folder, "A", g);
    make (o, NodeKind::folder, "A1", a);
    const auto steps = o.undoCount();
    ORG_REQUIRE_OK (o.setCollapsedRecursive (g, true));
    CHECK (o.undoCount() == steps + 1);
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_nodes WHERE collapsed = 1") == 3);

    // With collapse kept out of the undo history (an owner decision), the writes are plain.
    o.setCollapseUndoable (false);
    ORG_REQUIRE_OK (o.setCollapsedRecursive (g, false));
    ORG_REQUIRE_OK (o.setFolderCollapsed (bassFolder, true));
    CHECK (o.undoCount() == steps + 1);
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_nodes WHERE collapsed = 1") == 0);
}

TEST_CASE ("D4 default: collapsing and expanding stay out of the undo history and keep the redo steps", "[organisation][collapse][undo]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    REQUIRE_FALSE (o.collapseIsUndoable());
    const auto a = make (o, NodeKind::folder, "A");
    const auto b = make (o, NodeKind::folder, "B");
    ORG_REQUIRE_OK (o.rename (a, "Kicks"));
    const auto steps = o.undoCount();
    const auto journal = t.db->scalarInt ("SELECT count(*) FROM command_journal");
    using T = Organiser::CollapseTarget;
    ORG_REQUIRE_OK (o.setCollapsed (a, true));
    ORG_REQUIRE_OK (o.setCollapsedRecursive (b, true));
    auto toggled = o.toggleCollapsed ({ T::Kind::node, b.value });
    ORG_REQUIRE_OK (toggled);
    CHECK_FALSE (*toggled);
    CHECK (o.undoCount() == steps);
    CHECK (o.undoLabel().rfind ("Rename", 0) == 0);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM command_journal") == journal);
    // Undo the rename of a collapsed folder: allowed (only the name is compared), and it stays collapsed.
    ORG_REQUIRE_OK (o.undo());
    CHECK (o.node (a)->name == "A");
    CHECK (o.node (a)->collapsed);
    // A collapse between undo and redo keeps the redo step.
    ORG_REQUIRE_OK (o.setCollapsed (a, false));
    REQUIRE (o.canRedo());
    ORG_REQUIRE_OK (o.redo());
    CHECK (o.node (a)->name == "Kicks");
    CHECK_FALSE (o.node (a)->collapsed);
}

TEST_CASE ("D-38: smart folders match All or Any of their rules; Any is the union of each rule's search, in the search's order", "[organisation][smart][any]")
{
    OrgDb t (true, 3000, 11);
    const auto vocab = sv::library::Vocabulary::load (*t.db);
    Organiser o (*t.db);
    auto store = makeDatabaseStore (*t.db, vocab);
    sv::search::Engine engine (*t.db, vocab);

    sv::search::SmartQuery sq;
    sq.categories = { "bass.reese" };
    sq.bpmMin = 170; sq.bpmMax = 176;
    sq.favouritesOnly = true;
    sq.sort = sv::search::Query::Sort::bpm;
    // JSON: all is written exactly as before (version 1); any is version 2 with "match".
    CHECK (sv::json::write (sv::search::toJson (sq)) == "{\"version\":1,\"categories\":[\"bass.reese\"],\"bpmMin\":170,\"bpmMax\":176,\"favouritesOnly\":true,\"sort\":\"bpm\"}");
    auto any = sq;
    any.match = sv::search::SmartQuery::Match::any;
    const auto anyJson = sv::json::write (sv::search::toJson (any));
    CHECK (anyJson == "{\"version\":2,\"categories\":[\"bass.reese\"],\"bpmMin\":170,\"bpmMax\":176,\"favouritesOnly\":true,\"sort\":\"bpm\",\"match\":\"any\"}");
    CHECK (*sv::search::parseSmartQuery (anyJson).query == any);
    CHECK_FALSE (sv::search::parseSmartQuery ("{\"version\":2,\"match\":\"some\"}").query);
    CHECK (sv::search::parseSmartQuery ("{\"version\":" + std::to_string (sv::search::smartQueryVersion + 1) + ",\"match\":\"any\"}").newerVersion);
    // A huge version number is reported as written, never cast to an integer (libFuzzer found the cast,
    // a float-cast-overflow under clang's UBSan, on 14 December 2026).
    {
        const auto huge = sv::search::parseSmartQuery ("{\"version\":1e300}");
        CHECK_FALSE (huge.query);
        CHECK (huge.newerVersion);
        CHECK_THAT (huge.error, Catch::Matchers::ContainsSubstring ("newer version"));
    }

    // Each rule alone, as the search bar would run it, built by hand from the taxonomy (not through compile()).
    sv::search::Query scope;
    scope.sort = sv::search::Query::Sort::bpm;
    auto reese = scope; reese.categories = { vocab.bySlug ("category", "bass.reese")->taxonId };
    auto tempo = scope; tempo.bpmMin = 170; tempo.bpmMax = 176;
    auto favourites = scope; favourites.favouritesOnly = true;
    std::set<std::int64_t> a, b, c;
    for (auto id : sv::search::allResultIds (engine, reese)) a.insert (id);
    for (auto id : sv::search::allResultIds (engine, tempo)) b.insert (id);
    for (auto id : sv::search::allResultIds (engine, favourites)) c.insert (id);
    REQUIRE_FALSE (a.empty());
    REQUIRE_FALSE (b.empty());
    REQUIRE_FALSE (c.empty());
    std::set<std::int64_t> unionSet (a.begin(), a.end());
    unionSet.insert (b.begin(), b.end());
    unionSet.insert (c.begin(), c.end());
    std::vector<std::int64_t> expected;
    for (auto id : sv::search::allResultIds (engine, scope)) if (unionSet.count (id) != 0) expected.push_back (id);

    auto allNode = o.createSmartFolder ("All", std::nullopt, sq);
    auto anyNode = o.createSmartFolder ("Any", std::nullopt, any);
    ORG_REQUIRE_OK (allNode);
    ORG_REQUIRE_OK (anyNode);
    CHECK (*o.smartQuery (*anyNode) == any);
    auto ids = [&] (NodeId n) { std::vector<std::int64_t> v; for (auto& r : *store->items (n)) v.push_back (r.id); return v; };
    const auto anyIds = ids (*anyNode), allIds = ids (*allNode);
    CHECK (anyIds == expected);
    CHECK (anyIds.size() == unionSet.size());
    // All is the intersection, which is inside Any; Any holds samples that match only one rule.
    for (auto id : allIds) CHECK (unionSet.count (id) != 0);
    CHECK (allIds.size() < anyIds.size());
    std::size_t onlyOne = 0;
    for (auto id : anyIds) if ((a.count (id) + b.count (id) + c.count (id)) == 1) ++onlyOne;
    CHECK (onlyOne > 0);
    // C3 count and paging agree with the full list.
    CHECK (*store->count (*anyNode) == (std::int64_t) anyIds.size());
    std::vector<std::int64_t> paged;
    for (std::int64_t off = 0; off < (std::int64_t) anyIds.size(); off += 7)
        for (auto& r : *store->items (*anyNode, off, 7)) paged.push_back (r.id);
    CHECK (paged == anyIds);
    // The browser lists the same samples in the same order (resultRows), for Any and for All.
    {
        const auto vocabulary = sv::library::Vocabulary::load (*t.db);
        for (auto* q : { &sq, &any })
        {
            const auto compiled = sv::search::compile (*q, *t.db, vocabulary);
            REQUIRE (compiled.ok());
            std::vector<std::int64_t> listed;
            for (auto& r : sv::search::resultRows (engine, compiled)) listed.push_back (r.id);
            CHECK (listed == sv::search::resultIds (engine, compiled));
            CHECK ((std::int64_t) listed.size() == sv::search::resultCount (engine, compiled));
        }
    }
    // The scope applies to every alternative: Any inside one library folder holds only that folder's samples.
    any.libraryUuid = t.db->scalarText ("SELECT uuid FROM libraries LIMIT 1");
    any.folderRelPath = t.db->scalarText ("SELECT f.rel_path FROM folders f WHERE f.rel_path <> '' ORDER BY f.id LIMIT 1");
    auto scoped = o.createSmartFolder ("Any in one folder", std::nullopt, any);
    ORG_REQUIRE_OK (scoped);
    const auto scopedIds = ids (*scoped);
    CHECK_FALSE (scopedIds.empty());
    CHECK (scopedIds.size() < anyIds.size());
    for (auto id : scopedIds)
    {
        INFO (id);
        CHECK (unionSet.count (id) != 0);
        CHECK (t.db->scalarText ("SELECT f.rel_path FROM sample_files s JOIN folders f ON f.id = s.folder_id WHERE s.id = " + std::to_string (id)).rfind (*any.folderRelPath, 0) == 0);
    }
}

TEST_CASE ("Duplicate sibling names: the UUID is the identity; pickers, menus and search show a qualifier and the path", "[organisation][names]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto projects = make (o, NodeKind::group, "My projects");
    const auto live = make (o, NodeKind::group, "Live sets");
    NewNode s; s.kind = NodeKind::songProject; s.name = "Track"; s.parent = projects;
    const auto track = *o.create (s);
    s.parent = live;
    const auto track2 = *o.create (s);                   // the same name in another group: no qualifier
    const auto kicks1 = make (o, NodeKind::folder, "Kicks", track);
    const auto snares = make (o, NodeKind::folder, "Snares", track);
    const auto kicks2 = make (o, NodeKind::folder, " kicks ", track);   // the same name, other case and spaces
    const auto deep = make (o, NodeKind::folder, "Deep", kicks2);

    auto l1 = o.label (kicks1), l2 = o.label (kicks2), ls = o.label (snares);
    ORG_REQUIRE_OK (l1);
    ORG_REQUIRE_OK (l2);
    CHECK (l1->qualifier == "(1)");
    CHECK (l2->qualifier == "(2)");
    CHECK (l1->display() == "Kicks (1)");
    CHECK (l2->display() == " kicks  (2)");
    CHECK (ls->qualifier.empty());
    CHECK (l1->uuid != l2->uuid);
    CHECK (l1->uuid == t.db->scalarText ("SELECT uuid FROM collection_nodes WHERE id = " + std::to_string (kicks1.value)));
    CHECK (l1->pathText() == "My projects \u203A Track");
    CHECK (o.label (track)->qualifier.empty());
    CHECK (o.label (track2)->pathText() == "Live sets");
    // The path names ancestors with their qualifiers, so it is unambiguous too.
    CHECK (o.label (deep)->pathText() == "My projects \u203A Track \u203A  kicks  (2)");
    // Qualifiers follow the sidebar order.
    ORG_REQUIRE_OK (o.move (kicks2, track, 0));
    CHECK (o.label (kicks2)->qualifier == "(1)");
    CHECK (o.label (kicks1)->qualifier == "(2)");
    // A rename that makes the name unique removes the qualifier.
    ORG_REQUIRE_OK (o.rename (kicks2, "Kicks 909"));
    CHECK (o.label (kicks1)->qualifier.empty());
    CHECK (o.label ({ 999999 }).error().code == errc::notFound);
}

TEST_CASE ("Showcase organisation: the mockups' tree, names, icons, colours, collapsed state and counts", "[organisation][showcase]")
{
    OrgDb t (true, 400, 3);
    svtest::TempDir dir;
    Organiser o (*t.db);
    const auto ids = t.samples (400);
    const std::vector<std::int64_t> breaks (ids.begin(), ids.begin() + 6);
    const std::vector<std::int64_t> pool (ids.begin() + 6, ids.end());
    auto s = seedShowcaseOrganisation (o, breaks, pool, svtest::sourceDir() / "design" / "organisation" / "src" / "assets", dir.path / "icons");
    ORG_REQUIRE_OK (s);
    auto store = makeDatabaseStore (*t.db, sv::library::Vocabulary::load (*t.db));
    auto count = [&] (NodeId n) { return *store->count (n); };
    auto subtree = [&] (NodeId n) { return t.db->scalarInt ("SELECT count(*) FROM collection_items WHERE node_id IN (WITH RECURSIVE sub(id) AS (SELECT "
                                                            + std::to_string (n.value) + " UNION ALL SELECT c.id FROM collection_nodes c JOIN sub ON c.parent_id = sub.id) SELECT id FROM sub)"); };
    CHECK (count (s->kicks) == 7);
    CHECK (count (s->snares) == 9);
    CHECK (count (s->breaks) == 6);
    CHECK (count (s->reese) == 5);
    CHECK (count (s->subs) == 3);
    CHECK (count (s->atmospheres) == 1);
    CHECK (count (s->rollers) == 18);
    CHECK (count (s->warmUp) == 12);
    CHECK (subtree (s->drums) == 22);
    CHECK (subtree (s->bass) == 8);
    CHECK (subtree (s->darkJungle) == 31);
    CHECK (subtree (s->speedGarage) == 14);
    CHECK (subtree (s->tgJungle) == 148);
    CHECK (o.node (s->speedGarage)->collapsed);
    CHECK (o.node (s->tgJungle)->collapsed);
    CHECK_FALSE (o.node (s->darkJungle)->collapsed);
    CHECK (o.node (s->rollers)->kind == NodeKind::collection);
    CHECK (o.node (s->liveSets)->kind == NodeKind::group);
    CHECK (o.node (s->breaks)->colour == std::optional<std::string> ("#33B9A9"));
    CHECK (o.node (s->kicks)->icon->key == "category.drums.kick");
    CHECK (o.node (s->atmospheres)->icon->kind == IconRef::Kind::custom);
    CHECK (o.node (s->warmUp)->icon->kind == IconRef::Kind::custom);
    CHECK (o.label (s->breaks)->pathText() == "My projects \u203A Dark Jungle Track 001 \u203A Drums");
    CHECK (o.node (s->smartBreaks)->name == "Breaks 165\u2013" "180 BPM");
    // The order of the top level and of Dark Jungle Track 001, as drawn.
    std::vector<std::string> top, inside;
    for (auto n : *o.children (std::nullopt)) top.push_back (o.node (n)->name);
    for (auto n : *o.children (s->darkJungle)) inside.push_back (o.node (n)->name);
    CHECK (top == std::vector<std::string> { "My projects", "Sample pack projects", "Smart folders" });
    CHECK (inside == std::vector<std::string> { "Drums", "Bass", "Atmospheres" });
    // The custom icons were stored as canonical re-encodings.
    for (auto& e : fs::directory_iterator (dir.path / "icons"))
    {
        const auto bytes = orgtest::readText (e.path());
        CHECK (e.path().stem().string() == sv::sha256Hex (bytes));
        CHECK (sv::virt::png::canonicalise (bytes)->png == bytes);
    }
}

TEST_CASE ("C3 1.1: count and paged items equal the full lists, for folders and smart folders", "[organisation][c3][paging]")
{
    OrgDb t (true, 3000, 11);
    const auto vocab = sv::library::Vocabulary::load (*t.db);
    Organiser o (*t.db);
    auto store = makeDatabaseStore (*t.db, vocab);
    CHECK (std::string (collectionsContractVersion) == "collections/1.1");
    const auto f = make (o, NodeKind::folder, "Picked");
    std::vector<ItemRef> refs;
    for (auto id : t.samples (37)) refs.push_back ({ ItemRef::Kind::sample, id });
    ORG_REQUIRE_OK (o.addItems (f, refs));
    std::vector<NodeId> nodes { f };
    for (const char* text : { "", "drum loops 165-180", "kick", "jungle bass & breaks around 170" })
        nodes.push_back (*o.createSmartFolder (std::string ("Smart: ") + text, std::nullopt, orgtest::textQuery (text)));
    nodes.push_back (make (o, NodeKind::group, "Empty group"));
    for (auto n : nodes)
    {
        const auto all = *store->items (n);
        CAPTURE (o.node (n)->name, all.size());
        CHECK (*store->count (n) == (std::int64_t) all.size());
        for (std::int64_t pageSize : { 1, 7, 200 })
        {
            // One-by-one paging is checked over the first 300 entries (the longest list has 3,000).
            const std::size_t upTo = pageSize == 1 ? std::min<std::size_t> (all.size(), 300) : all.size();
            std::vector<ItemRef> joined;
            for (std::int64_t off = 0; (std::size_t) off < upTo || off == 0; off += pageSize)
            {
                auto page = store->items (n, off, pageSize);
                ORG_REQUIRE_OK (page);
                REQUIRE ((std::int64_t) page->size() <= pageSize);
                joined.insert (joined.end(), page->begin(), page->end());
                if ((std::int64_t) page->size() < pageSize) break;
            }
            joined.resize (std::min (joined.size(), upTo));
            CHECK (joined == std::vector<ItemRef> (all.begin(), all.begin() + (std::ptrdiff_t) upTo));
        }
        CHECK (store->items (n, (std::int64_t) all.size() + 5, 10)->empty());
        CHECK (store->items (n, 0, 0)->empty());
    }
    CHECK (store->items (f, -1, 5).error().code == errc::invalidArgument);
    CHECK (store->count ({ 999999 }).error().code == errc::notFound);
}

// SV-R26: the interface never waits for a large scope. A smart folder that matches Any reads every row of
// its scope; the evaluator does that on a worker with its own connection, so the call made on the
// interface thread returns at once. The bound is the agreed long-interval criterion of the interface
// (StallMonitor: intervals over 83 ms count as long), unchanged; nothing here sets a new limit.
TEST_CASE ("SV-R26: a smart folder matching Any over a large scope is evaluated off the calling thread, with the same results", "[organisation][smart][any][ui]")
{
    svtest::TempDir dir;
    const auto file = dir.path / "library.sqlite";
    {
        auto db = sv::db::openLibraryDatabase (file);
        sv::db::seedTaxonomy (*db);
        svault::generateRows (*db, 60000, 26);
    }
    auto db = sv::db::Database::open (file);
    const auto vocab = sv::library::Vocabulary::load (*db);
    sv::search::Engine engine (*db, vocab);
    sv::search::SmartQuery any;
    any.categories = { "bass.reese" };
    any.bpmMin = 170; any.bpmMax = 176;
    any.match = sv::search::SmartQuery::Match::any;
    const auto compiled = sv::search::compile (any, *db, vocab);
    REQUIRE (compiled.ok());
    const auto t0 = std::chrono::steady_clock::now();
    const auto expected = sv::search::resultIds (engine, compiled);
    const double syncMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
    REQUIRE (expected.size() > 1000);

    std::promise<sv::search::SmartEvaluator::Result> delivered;
    auto future = delivered.get_future();
    double startMs = 0;
    {
        sv::search::SmartEvaluator evaluator (file);
        const auto t1 = std::chrono::steady_clock::now();
        const auto generation = evaluator.start (any, [&] (sv::search::SmartEvaluator::Result r) { delivered.set_value (std::move (r)); });
        startMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t1).count();
        CHECK (generation == evaluator.current());
        REQUIRE (future.wait_for (std::chrono::seconds (300)) == std::future_status::ready);
    }
    const auto result = future.get();
    WARN ("Any over 60,000 rows (" << expected.size() << " results): evaluated on the calling thread " << syncMs
          << " ms; start() on the calling thread " << startMs << " ms; on the worker " << result.ms << " ms (sandbox, not a benchmark)");
    CHECK (startMs < 83.0);
    CHECK (result.problem.empty());
    std::vector<std::int64_t> ids;
    for (auto& r : result.rows) ids.push_back (r.id);
    CHECK (ids == expected);

    // A rule that cannot be applied here is reported, and nothing is listed (never wider than the rules).
    std::promise<sv::search::SmartEvaluator::Result> refused;
    auto refusedFuture = refused.get_future();
    {
        sv::search::SmartEvaluator evaluator (file);
        auto bad = any;
        bad.categories = { "no.such.category" };
        evaluator.start (bad, [&] (sv::search::SmartEvaluator::Result r) { refused.set_value (std::move (r)); });
        REQUIRE (refusedFuture.wait_for (std::chrono::seconds (60)) == std::future_status::ready);
    }
    const auto r2 = refusedFuture.get();
    CHECK_FALSE (r2.problem.empty());
    CHECK (r2.rows.empty());
}

// SV-BETA-001 (D-57): the owner's library was made by the first builds and migrated; it has no group, and the only way to
// make one was the "+" of a group. The model has always allowed the top level; this holds it to that on every released
// library, migrated by the real runner: everything the sidebar's New row offers can be made there, samples go in, what was
// there is unchanged, and opening the library again adds nothing.
namespace {
/** Compares two orgtest::dumpTree texts, the second after something was added. "" when every line of `old` is in `now`
    exactly as it was, in the same relative order, no node of it twice, and exactly `added` lines are new; otherwise what
    is wrong. (dumpTree writes a level before its children, so new top-level rows stand between old lines.) */
std::string whatChanged (const std::string& old, const std::string& now, std::size_t added)
{
    auto lines = [] (const std::string& t) { std::vector<std::string> v; std::istringstream in (t); for (std::string l; std::getline (in, l);) v.push_back (l); return v; };
    const auto was = lines (old), is = lines (now);
    std::size_t at = 0;
    for (const auto& l : was)
    {
        while (at < is.size() && is[at] != l) ++at;
        if (at == is.size()) return "missing, altered or out of order: " + l;
        ++at;
        if (l.find (" desc=") != std::string::npos && std::count (is.begin(), is.end(), l) != 1) return "not exactly once: " + l;
    }
    if (is.size() != was.size() + added) return std::to_string (is.size()) + " lines, expected " + std::to_string (was.size()) + " and " + std::to_string (added) + " new";
    return {};
}
} // namespace

TEST_CASE ("SV-BETA-001: a migrated library of every released schema takes groups, collections, folders, projects and smart folders at the top level; reopening adds none", "[organisation][migration]")
{
    int withOldRows = 0;
    for (const char* fixture : { "library-85407a4.sqlite", "library-aa4cf52-schema4.sqlite", "library-c7b7b5f-schema5.sqlite", "library-8a1adc4-schema6.sqlite", "library-532f7f9-schema7.sqlite" })
    {
        INFO ("fixture " << fixture);
        svtest::TempDir dir;
        const auto file = dir.path / "library.sqlite";
        std::filesystem::copy_file (svtest::sourceDir() / "tests" / "fixtures" / "legacy" / fixture, file);
        std::size_t before = 0;
        std::int64_t nodes = 0;
        {
            auto db = sv::db::openLibraryDatabase (file);
            REQUIRE (sv::db::schemaVersion (*db) == sv::db::builtinMigrations().back().version);
            const auto users = db->scalarText ("SELECT group_concat(sample_id || '|' || COALESCE(rating, '') || '|' || COALESCE(notes, '')) FROM (SELECT * FROM sample_user ORDER BY sample_id)");
            const auto old = orgtest::dumpTree (*db);
            Organiser o (*db);
            const auto oldTop = *o.children (std::nullopt);
            before = oldTop.size();
            std::vector<ItemRef> refs;
            { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT 3"); while (st.step()) refs.push_back ({ ItemRef::Kind::sample, st.int64 (0) }); }
            REQUIRE (refs.size() == 3);
            for (auto k : { NodeKind::group, NodeKind::collection, NodeKind::folder, NodeKind::songProject, NodeKind::packProject })
            {
                NewNode n; n.kind = k; n.name = "Top " + std::string (toString (k));
                auto made = o.create (n);
                ORG_REQUIRE_OK (made);
                if (holdsItems (k)) { auto added = o.addItems (*made, refs); ORG_REQUIRE_OK (added); CHECK (added->added.size() == 3); }
            }
            ORG_REQUIRE_OK (o.createSmartFolder ("Top smart", std::nullopt, orgtest::textQuery ("bass")));
            CHECK (o.children (std::nullopt)->size() == before + 6);
            // What was there: every old line as it was (order keys too), and beside them exactly what this test made: six
            // nodes, three items in each of the four that hold samples, one smart folder's rules.
            const auto now = orgtest::dumpTree (*db);
            CHECK (whatChanged (old, now, 6 + 4 * 3 + 1) == "");
            const auto top = *o.children (std::nullopt);
            CHECK (std::equal (oldTop.begin(), oldTop.end(), top.begin()));                    // the old ones stand first, in their order
            if (! oldTop.empty())
            {
                // The comparison is not blind: one old row altered, taken away or doubled in the library itself is reported.
                ++withOldRows;
                const auto id = std::to_string (oldTop.front().value);
                for (const std::string& damage : { "UPDATE collection_nodes SET name = name || '!' WHERE id = " + id, "UPDATE collection_nodes SET colour = '#123456' WHERE id = " + id,
                                                   "UPDATE collection_nodes SET sort_key = 'zz' WHERE id = " + id, "DELETE FROM collection_nodes WHERE id = " + id })
                {
                    INFO ("damage: " << damage);
                    db->exec ("SAVEPOINT damaged");
                    db->exec (damage);
                    CHECK (whatChanged (old, orgtest::dumpTree (*db), 6 + 4 * 3 + 1) != "");
                    db->exec ("ROLLBACK TO damaged");
                    db->exec ("RELEASE damaged");
                }
                CHECK (whatChanged (old, now + now.substr (0, now.find ('\n') + 1), 6 + 4 * 3 + 1) != "");
                CHECK (orgtest::dumpTree (*db) == now);
            }
            CHECK (db->scalarText ("SELECT group_concat(sample_id || '|' || COALESCE(rating, '') || '|' || COALESCE(notes, '')) FROM (SELECT * FROM sample_user ORDER BY sample_id)") == users);
            CHECK (db->checkIntegrity (false).ok);
            nodes = db->scalarInt ("SELECT count(*) FROM collection_nodes");
        }
        for (int launch = 0; launch < 2; ++launch)
        {
            auto db = sv::db::openLibraryDatabase (file);
            CHECK (db->scalarInt ("SELECT count(*) FROM collection_nodes") == nodes);
        }
    }
    CHECK (withOldRows == 4);                   // schemas 4 to 7 hold an organisation; the first build's library has none
}
