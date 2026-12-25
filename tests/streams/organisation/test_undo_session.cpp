#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/UndoSession.h"
#include "sv/library/Library.h"

using namespace sv::virt;
using orgtest::OrgDb;

// The tests behind design/organisation/proposals/toggle-collapsed.md: the sidebar's collapse goes
// through the Organiser (one writer, journalled, undoable), and one Edit > Undo takes the newest step of
// either kind (Phase 1 metadata edits or organisation steps) without ever reaching earlier sessions.
namespace {
// Stands in for AppModel's Phase 1 metadata stack: each step is a label; undo moves it to redo.
struct MetadataStack
{
    std::vector<std::string> undo, redo;
    std::vector<std::string> applied;          // what is currently in effect, in order
    bool failNext = false;
    void edit (const std::string& label) { undo.push_back (label); redo.clear(); applied.push_back (label); }
    UndoSession::OtherStack hooks()
    {
        UndoSession::OtherStack h;
        h.canUndo = [this] { return ! undo.empty(); };
        h.canRedo = [this] { return ! redo.empty(); };
        h.undo = [this] { if (failNext) { failNext = false; return false; } redo.push_back (undo.back()); undo.pop_back(); applied.pop_back(); return true; };
        h.redo = [this] { undo.push_back (redo.back()); applied.push_back (redo.back()); redo.pop_back(); return true; };
        h.undoLabel = [this] { return undo.empty() ? std::string() : undo.back(); };
        h.redoLabel = [this] { return redo.empty() ? std::string() : redo.back(); };
        h.clearRedo = [this] { redo.clear(); };
        return h;
    }
};

NewNode folderNamed (const std::string& name) { NewNode n; n.name = name; return n; }

NodeId make (Organiser& o, NodeKind k, const std::string& name, std::optional<NodeId> parent = {})
{
    NewNode n; n.kind = k; n.name = name; n.parent = parent;
    auto r = o.create (n);
    if (! r) FAIL ("create " << name << ": " << r.error().message);
    return *r;
}
} // namespace

TEST_CASE ("Collapse proposal: toggling any sidebar row goes through the Organiser and the journal, and undo restores it", "[organisation][collapse][proposal]")
{
    svtest::TempDir dir;
    const auto root = dir.path / "Samples";
    svtest::writeWav (root / "Bass" / "Reese.wav", svtest::saw (46.25, 0.5, 0.3, 44100), 44100, 1);
    const auto file = dir.path / "data" / "library.sqlite";
    std::int64_t lib = 0;
    { auto db = sv::db::openLibraryDatabase (file); lib = sv::library::registerLibrary (*db, root); }
    { sv::library::Scanner s (file); s.start(); s.wait(); }
    auto db = sv::db::openLibraryDatabase (file);
    Organiser o (*db);
    o.setCollapseUndoable (true);                     // this case checks collapse as an undo step (D4 policy)
    const auto g = make (o, NodeKind::group, "My projects");
    const auto folder = db->scalarInt ("SELECT id FROM folders WHERE rel_path = 'Bass'");
    using T = Organiser::CollapseTarget;
    const std::string start = orgtest::dumpTables (*db) + db->scalarText ("SELECT group_concat(id || ':' || collapsed) FROM folders");
    const auto steps = o.undoCount();
    for (auto target : { T { T::Kind::node, g.value }, T { T::Kind::folder, folder }, T { T::Kind::library, lib } })
    {
        auto r = o.toggleCollapsed (target);
        ORG_REQUIRE_OK (r);
        CHECK (o.undoLabel().rfind (*r ? "Collapse" : "Expand", 0) == 0);
    }
    CHECK (o.undoCount() == steps + 3);       // each toggle is one journalled step
    CHECK (o.node (g)->collapsed);
    for (int i = 0; i < 3; ++i) REQUIRE (o.undo().ok());
    CHECK (orgtest::dumpTables (*db) + db->scalarText ("SELECT group_concat(id || ':' || collapsed) FROM folders") == start);
    CHECK (o.toggleCollapsed ({ T::Kind::folder, 999999 }).error().code == errc::notFound);
}

TEST_CASE ("Collapse proposal: one Edit > Undo takes the newest step of either kind, and redo replays them in order", "[organisation][undo][proposal]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    o.setCollapseUndoable (true);                     // collapse as an undo step first; the default (off) at the end
    MetadataStack meta;
    UndoSession session (o, meta.hooks());
    using T = Organiser::CollapseTarget;
    NodeId folder;
    ORG_REQUIRE_OK (session.organisation ([&] { auto r = o.create (folderNamed ("Bass")); if (r) folder = *r; return r ? Result<void>() : Result<void> (r.error()); }));
    meta.edit ("Rating");
    session.otherStepRecorded();
    ORG_REQUIRE_OK (session.organisation ([&] { auto r = o.toggleCollapsed ({ T::Kind::node, folder.value }); return r ? Result<void>() : Result<void> (r.error()); }));
    meta.edit ("Key");
    session.otherStepRecorded();
    // An organisation call that changes nothing records no step.
    ORG_REQUIRE_OK (session.organisation ([&] { return o.rename (folder, "Bass"); }));

    CHECK (session.undoLabel() == "Key");
    ORG_REQUIRE_OK (session.undo());
    CHECK (meta.applied == std::vector<std::string> { "Rating" });
    CHECK (session.nextUndoIsOrganisation());
    CHECK (session.undoLabel() == "Collapse “" "Bass" "”");
    ORG_REQUIRE_OK (session.undo());
    CHECK_FALSE (o.node (folder)->collapsed);
    ORG_REQUIRE_OK (session.undo());
    CHECK (meta.applied.empty());
    ORG_REQUIRE_OK (session.undo());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0);
    CHECK_FALSE (session.canUndo());

    ORG_REQUIRE_OK (session.redo());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 1);
    ORG_REQUIRE_OK (session.redo());
    CHECK (meta.applied == std::vector<std::string> { "Rating" });
    ORG_REQUIRE_OK (session.redo());
    CHECK (o.node (folder)->collapsed);
    // A new metadata edit ends the redo history of both kinds.
    meta.edit ("Notes");
    session.otherStepRecorded();
    CHECK_FALSE (session.canRedo());
    CHECK_FALSE (o.canRedo());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM command_journal WHERE undone = 1") == 0);
    // And a new organisation step ends the metadata redo history.
    ORG_REQUIRE_OK (session.undo());               // Notes
    CHECK (meta.redo.size() == 1);
    ORG_REQUIRE_OK (session.organisation ([&] { return o.setColour (folder, "#33B9A9"); }));
    CHECK (meta.redo.empty());
    CHECK_FALSE (session.canRedo());
}

TEST_CASE ("Collapse proposal: undoing everything in a session never reaches earlier sessions, which stay reachable on purpose", "[organisation][undo][proposal]")
{
    svtest::TempDir dir;
    const auto file = dir.path / "library.sqlite";
    {
        auto db = sv::db::openLibraryDatabase (file);
        Organiser earlier (*db);
        make (earlier, NodeKind::folder, "From yesterday");
        make (earlier, NodeKind::folder, "Also from yesterday");
    }
    auto db = sv::db::openLibraryDatabase (file);
    Organiser o (*db);
    MetadataStack meta;
    UndoSession session (o, meta.hooks());
    ORG_REQUIRE_OK (session.organisation ([&] { auto r = o.create (folderNamed ("Today")); return r ? Result<void>() : Result<void> (r.error()); }));
    meta.edit ("Rating");
    session.otherStepRecorded();
    CHECK_FALSE (session.canUndoEarlier());       // this session's organisation step comes first
    // What the Phase 1 self-test scripts do: undo everything that can be undone.
    int guard = 0;
    while (session.canUndo() && guard++ < 100) REQUIRE (session.undo().ok());
    CHECK (guard == 2);
    CHECK (db->scalarText ("SELECT group_concat(name, ',') FROM (SELECT name FROM collection_nodes ORDER BY id)") == "From yesterday,Also from yesterday");
    // Earlier steps are offered separately, and work with redo.
    REQUIRE (session.canUndoEarlier());
    CHECK (session.undoEarlierLabel() == "New folder “" "Also from yesterday" "”");
    ORG_REQUIRE_OK (session.undoEarlier());
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_nodes") == 1);
    CHECK (session.redoLabel() == "New folder “" "Also from yesterday" "”");
    ORG_REQUIRE_OK (session.redo());
    CHECK (db->scalarInt ("SELECT count(*) FROM collection_nodes") == 2);
}

TEST_CASE ("Collapse proposal: refused undos end loops, stale metadata entries are skipped, and non-undoable collapse records nothing", "[organisation][undo][proposal]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    MetadataStack meta;
    UndoSession session (o, meta.hooks());
    NodeId f;
    ORG_REQUIRE_OK (session.organisation ([&] { auto r = o.create (folderNamed ("Bass")); if (r) f = *r; return r ? Result<void>() : Result<void> (r.error()); }));
    ORG_REQUIRE_OK (session.organisation ([&] { return o.rename (f, "Basses"); }));
    t.db->exec ("UPDATE collection_nodes SET name = 'Changed elsewhere'");
    auto r = session.undo();
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == errc::conflict);
    // The refused step left the session's list, so `while (canUndo()) undo();` ends; the journal keeps it.
    CHECK (o.undoCount() == 2);
    // The next session step (the create) is not the journal's top any more: refused, list ends.
    CHECK (session.undo().error().code == errc::conflict);
    CHECK_FALSE (session.canUndo());
    CHECK (session.canUndoEarlier());

    // Phase 1's stack keeps 200 steps: an entry it dropped is skipped, not undone twice.
    meta.edit ("A");
    session.otherStepRecorded();
    meta.edit ("B");
    session.otherStepRecorded();
    meta.undo.erase (meta.undo.begin());         // the app dropped its oldest entry
    ORG_REQUIRE_OK (session.undo());               // B
    CHECK_FALSE (session.canUndo());
    // A metadata undo that fails stays where it was (as in Phase 1).
    ORG_REQUIRE_OK (session.redo());
    meta.failNext = true;
    CHECK (session.undo().error().code == errc::conflict);
    CHECK (session.undo().ok());

    // If the owner decides collapse is not an undo step, toggling records nothing in either history.
    o.setCollapseUndoable (false);
    const auto journal = t.db->scalarInt ("SELECT count(*) FROM command_journal");
    ORG_REQUIRE_OK (session.organisation ([&] { auto x = o.toggleCollapsed ({ Organiser::CollapseTarget::Kind::node, f.value }); return x ? Result<void>() : Result<void> (x.error()); }));
    CHECK (t.db->scalarInt ("SELECT count(*) FROM command_journal") == journal);
    CHECK_FALSE (session.canUndo());
    CHECK (o.node (f)->collapsed);
}

// SV-R26 (restore on a worker): a step recorded, undone or redone through another Organiser on the same
// database joins the session's order as if it had been done here; the session never applies it twice.
TEST_CASE ("UndoSession: steps applied through another Organiser are adopted, and moved after undo or redo elsewhere", "[organisation][undo][worker]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    Organiser elsewhere (*t.db);                      // stands in for the worker's own connection
    MetadataStack meta;
    UndoSession session (o, meta.hooks());
    meta.edit ("Rating");
    session.otherStepRecorded();
    ORG_REQUIRE_OK (session.undo());
    REQUIRE (meta.redo.size() == 1);
    NodeId folder;
    { auto r = elsewhere.create (folderNamed ("Restored")); ORG_REQUIRE_OK (r); folder = *r; }
    const auto id = elsewhere.undoTopId();
    REQUIRE (id.has_value());
    session.adoptOrganisationStep (*id);
    CHECK (meta.redo.empty());                        // a newer organisation step ends the other stack's redo history
    CHECK (session.nextUndoStep() == id);
    CHECK (session.undoLabel() == o.undoLabel());

    {
        auto r = session.undoneElsewhere (*id);       // not undone yet: refused, nothing moves
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::conflict);
        CHECK (session.nextUndoStep() == id);
    }
    ORG_REQUIRE_OK (elsewhere.undo());
    ORG_REQUIRE_OK (session.undoneElsewhere (*id));
    CHECK_FALSE (session.nextUndoStep().has_value());
    CHECK (session.nextRedoStep() == id);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0);
    {
        auto r = session.redoneElsewhere (*id);       // not redone yet: refused
        REQUIRE_FALSE (r.ok());
        CHECK (r.error().code == errc::conflict);
    }
    ORG_REQUIRE_OK (elsewhere.redo());
    ORG_REQUIRE_OK (session.redoneElsewhere (*id));
    CHECK (session.nextUndoStep() == id);
    CHECK (o.node (folder)->name == "Restored");
    // And the session itself can take it back as usual.
    ORG_REQUIRE_OK (session.undo());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0);
    CHECK_FALSE (session.canUndo());
}

// The integration self-test (stream C, 14 December) read an empty Edit > Undo label after an organisation
// step. The label comes from the step itself, as soon as organisation() returns (AppModel::organise and
// AppModel::undoLabel are these two calls).
TEST_CASE ("UndoSession: Edit > Undo names an organisation step as soon as it is recorded", "[organisation][undo]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    MetadataStack meta;
    UndoSession session (o, meta.hooks());
    NewNode c; c.kind = NodeKind::collection; c.name = "Integration set";
    NodeId set;
    ORG_REQUIRE_OK (session.organisation ([&] { auto r = o.create (c); if (r) set = *r; return r ? Result<void>() : Result<void> (r.error()); }));
    CHECK_FALSE (session.undoLabel().empty());
    ORG_REQUIRE_OK (session.organisation ([&] { return o.rename (set, "Integration set (renamed)"); }));
    CHECK (session.undoLabel() == "Rename collection \xE2\x80\x9CIntegration set\xE2\x80\x9D");
    ORG_REQUIRE_OK (session.undo());
    CHECK (session.redoLabel() == "Rename collection \xE2\x80\x9CIntegration set\xE2\x80\x9D");
    CHECK_FALSE (session.undoLabel().empty());
}

TEST_CASE ("SV-ENG-005: steps dropped by the application leave the session's order right, organisation steps in between", "[organisation][undo][removed]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    MetadataStack meta;
    UndoSession session (o, meta.hooks());
    auto folder = [&] (const char* name) { ORG_REQUIRE_OK (session.organisation ([&] { auto r = o.create (folderNamed (name)); return r ? Result<void>() : Result<void> (r.error()); })); };
    auto edit = [&] (const char* label) { meta.edit (label); session.otherStepRecorded(); };
    edit ("A"); folder ("One"); edit ("B"); edit ("C"); folder ("Two"); edit ("D");
    ORG_REQUIRE_OK (session.undo());                          // D waits for Redo
    // B and D go: B is the second newest of the undo steps, D the newest of the redo steps.
    meta.undo.erase (meta.undo.begin() + 1);
    meta.redo.clear();
    session.otherStepsDropped ({ 1 }, { 0 });
    CHECK_FALSE (session.canRedo());
    std::vector<std::string> order;
    while (session.canUndo()) { order.push_back (session.undoLabel()); ORG_REQUIRE_OK (session.undo()); }
    REQUIRE (order.size() == 4);
    CHECK (order[1] == "C");
    CHECK (order[3] == "A");
    CHECK (order[0].find ("Two") != std::string::npos);
    CHECK (order[2].find ("One") != std::string::npos);
    CHECK (t.db->scalarInt ("SELECT count(*) FROM collection_nodes") == 0);
    std::vector<std::string> again;
    while (session.canRedo()) { again.push_back (session.redoLabel()); ORG_REQUIRE_OK (session.redo()); }
    CHECK (again == std::vector<std::string> (order.rbegin(), order.rend()));
}

TEST_CASE ("SV-ENG-005: a step the application finds it can no longer apply to anything goes, and the one before it can be undone", "[organisation][undo][removed]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    MetadataStack meta;
    auto hooks = meta.hooks();
    bool gone = false;
    const auto undo = hooks.undo;
    hooks.undo = [&]() -> UndoSession::StepResult
    {
        if (! gone) return undo();
        gone = false;
        meta.undo.pop_back();
        return UndoSession::StepResult::Kind::gone;
    };
    UndoSession session (o, hooks);
    meta.edit ("A"); session.otherStepRecorded();
    meta.edit ("B"); session.otherStepRecorded();
    gone = true;
    ORG_REQUIRE_OK (session.undo());
    CHECK_FALSE (session.canRedo());                          // nothing was changed, so there is nothing to redo
    CHECK (session.undoLabel() == "A");
    ORG_REQUIRE_OK (session.undo());
    CHECK_FALSE (session.canUndo());
    CHECK (session.redoLabel() == "A");
}

TEST_CASE ("D-62: the name typed for a node just made belongs to making it: one Undo takes both back, Redo brings both", "[organisation][undo][d62]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    MetadataStack metadata;
    UndoSession session (o, metadata.hooks());
    const auto divider = make (o, NodeKind::group, "Jungle Samples");
    const auto start = orgtest::dumpTables (*t.db);
    const auto steps = o.undoCount();
    NodeId made;
    REQUIRE (session.organisation ([&]() -> Result<void> { auto r = o.create (folderNamed ("New folder")); if (! r) return r.error(); made = *r; return {}; }).ok());
    ORG_REQUIRE_OK (session.organisation ([&] { return o.nameNew (made, "Breaks"); }));
    CHECK (o.node (made)->name == "Breaks");
    CHECK (o.undoCount() == steps + 1);
    CHECK (session.undoLabel().find ("Breaks") != std::string::npos);
    REQUIRE (session.undo().ok());
    CHECK (orgtest::dumpTables (*t.db) == start);
    REQUIRE (session.redo().ok());
    CHECK (o.node (made)->name == "Breaks");

    // Anything after it: an ordinary rename, a step of its own.
    ORG_REQUIRE_OK (o.setColour (divider, "#FF0000"));
    ORG_REQUIRE_OK (o.nameNew (made, "Tops"));
    CHECK (o.undoCount() == steps + 3);
    REQUIRE (o.undo().ok());
    CHECK (o.node (made)->name == "Breaks");
    // With something to redo, too: it joins no older step.
    REQUIRE (o.undo().ok());
    ORG_REQUIRE_OK (o.nameNew (made, "Kicks"));
    CHECK (o.undoCount() == steps + 2);
    REQUIRE (o.undo().ok());
    CHECK (o.node (made)->name == "Breaks");
    // The same name, no name, a node that is not there.
    CHECK (o.nameNew (made, "Breaks").ok());
    CHECK (o.undoCount() == steps + 1);
    CHECK_FALSE (o.nameNew (made, "  ").ok());
    CHECK_FALSE (o.nameNew (NodeId { 999999 }, "x").ok());
}

namespace {
/** As the Groups panel does it, inside AppModel::organise. */
Result<void> nameIt (UndoSession& s, Organiser&, NodeId id, const std::string& name) { return s.organisation ([&] { return s.nameNew (id, name); }); }
} // namespace

TEST_CASE ("D-63, finding 3: the name typed for a node just made never overtakes a change of another kind", "[organisation][undo][d63]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    MetadataStack metadata;
    UndoSession session (o, metadata.hooks());
    NodeId made;
    auto create = [&] (const char* name) { ORG_REQUIRE_OK (session.organisation ([&]() -> Result<void> { auto r = o.create (folderNamed (name)); if (! r) return r.error(); made = *r; return {}; })); };
    auto rate = [&] (const char* what) { metadata.edit (what); session.otherStepRecorded(); };

    SECTION ("a rating between making and naming: Undo takes back the name, the rating and the folder, in that order; Redo the other way round")
    {
        create ("New folder");
        rate ("Rate Amen");
        ORG_REQUIRE_OK (nameIt (session, o, made, "Breaks"));
        ORG_REQUIRE_OK (session.undo());
        CHECK (o.node (made)->name == "New folder");
        CHECK (metadata.applied.size() == 1);
        ORG_REQUIRE_OK (session.undo());
        CHECK (metadata.applied.empty());
        ORG_REQUIRE_OK (session.undo());
        CHECK_FALSE (o.node (made).ok());
        CHECK_FALSE (session.canUndo());
        ORG_REQUIRE_OK (session.redo());
        CHECK (o.node (made)->name == "New folder");
        ORG_REQUIRE_OK (session.redo());
        CHECK (metadata.applied == std::vector<std::string> { "Rate Amen" });
        ORG_REQUIRE_OK (session.redo());
        CHECK (o.node (made)->name == "Breaks");
    }
    SECTION ("a rating taken back before the name is typed: the name is a newer change, so there is nothing to redo")
    {
        create ("New folder");
        rate ("Rate Amen");
        ORG_REQUIRE_OK (session.undo());
        REQUIRE (session.canRedo());
        ORG_REQUIRE_OK (nameIt (session, o, made, "Breaks"));
        CHECK_FALSE (session.canRedo());
        ORG_REQUIRE_OK (session.undo());
        CHECK (o.node (made)->name == "New folder");
    }
    SECTION ("a rating before making it, and nothing between: one step, and the rating stays")
    {
        rate ("Rate Amen");
        create ("New folder");
        ORG_REQUIRE_OK (nameIt (session, o, made, "Breaks"));
        ORG_REQUIRE_OK (session.undo());
        CHECK_FALSE (o.node (made).ok());
        CHECK (metadata.applied.size() == 1);
    }
}

TEST_CASE ("D-63, finding 3: only the first name joins; a later one is a step of its own", "[organisation][undo][d63]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto made = make (o, NodeKind::folder, "New folder");
    const auto steps = o.undoCount();
    ORG_REQUIRE_OK (o.nameNew (made, "Breaks"));
    CHECK (o.undoCount() == steps);
    ORG_REQUIRE_OK (o.nameNew (made, "Tops"));
    CHECK (o.undoCount() == steps + 1);
    ORG_REQUIRE_OK (o.undo());
    CHECK (o.node (made)->name == "Breaks");
    // of two made one after the other, only the last
    ORG_REQUIRE_OK (o.redo());
    const auto first = make (o, NodeKind::folder, "New folder"), second = make (o, NodeKind::folder, "New folder");
    const auto two = o.undoCount();
    ORG_REQUIRE_OK (o.nameNew (first, "Kicks"));
    CHECK (o.undoCount() == two + 1);
    ORG_REQUIRE_OK (o.nameNew (second, "Snares"));
    CHECK (o.undoCount() == two + 2);
}

TEST_CASE ("D-63, finding 3: a fault in the middle of naming changes nothing, neither the row nor its step", "[organisation][undo][d63]")
{
    OrgDb t (true, 0);
    Organiser o (*t.db);
    const auto before = make (o, NodeKind::folder, "Older");
    const auto made = make (o, NodeKind::folder, "New folder");
    const auto all = [&] { return orgtest::dumpTables (*t.db) + t.db->scalarText ("SELECT group_concat(id || payload_json || undone, ';') FROM command_journal"); };
    const auto start = all();
    const auto steps = o.undoCount();
    // the row is written first, then the step: the second write fails
    t.db->exec ("CREATE TRIGGER fault BEFORE UPDATE OF payload_json ON command_journal BEGIN SELECT RAISE (ABORT, 'disk full'); END");
    CHECK_FALSE (o.nameNew (made, "Breaks").ok());
    CHECK (all() == start);
    t.db->exec ("DROP TRIGGER fault");
    ORG_REQUIRE_OK (o.nameNew (made, "Breaks"));
    CHECK (o.undoCount() == steps);
    ORG_REQUIRE_OK (o.undo());
    CHECK_FALSE (o.node (made).ok());
    CHECK (o.node (before)->name == "Older");
    ORG_REQUIRE_OK (o.redo());
    CHECK (o.node (made)->name == "Breaks");
}
