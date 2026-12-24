// Export planner: a mock C3 collection tree becomes a folder hierarchy, file names and methods
// (architecture §3, §5.5). Pure: no files are touched.
#include "ExportTestSupport.h"

#include <catch2/catch_test_macros.hpp>

using namespace svtest::exp;

namespace {

ItemInfo original (std::int64_t id, std::string name, std::string category = {})
{
    ItemInfo i;
    i.ref = { ItemRef::Kind::sample, id };
    i.name = name;
    i.originalFileName = name + ".wav";
    i.sourcePath = "/library/" + name + ".wav";
    i.sourceContentHash = sv::contracts::hashText (std::string (32, 'a'));
    if (! category.empty()) i.category = category;
    i.sampleRate = 44100; i.bitDepth = 24; i.channels = 2; i.frames = 44100; i.bytes = 44100 * 6 + 44;
    return i;
}

ItemInfo virtualSample (std::int64_t id, std::string name, int root)
{
    ItemInfo i = original (1000 + id, "source");
    i.ref = { ItemRef::Kind::virtualSample, id };
    i.name = std::move (name);
    i.recipeHash = std::string (64, 'b');
    i.rootMidi = root;
    return i;
}

struct Fixture
{
    MockTree tree;
    MockCatalogue cat;
    NodeId root, drums, kicks, snares, bass, empty;
    Fixture()
    {
        root = tree.add ("TG Jungle Vol. 1", {}, NodeKind::packProject);
        drums = tree.add ("Drums", root);
        kicks = tree.add ("Kicks", drums);
        snares = tree.add ("Snares", drums);
        bass = tree.add ("Bass", root);
        empty = tree.add ("Empty", root);
        tree.addItem (kicks, cat.add (original (1, "Kick A", "Kick")));
        tree.addItem (kicks, cat.add (original (2, "Kick B", "Kick")));
        tree.addItem (snares, cat.add (original (3, "Snare", "Snare")));
        tree.addItem (bass, cat.add (virtualSample (1, "Reese", 30)));
        tree.addItem (bass, cat.add (virtualSample (2, "Reese", 31)));
        tree.addItem (bass, cat.add (original (4, "Sub", "Bass")));
    }
};

std::vector<std::string> paths (const ExportPlan& p)
{
    std::vector<std::string> out;
    for (const auto& i : p.items) out.push_back (i.skipped ? "(skipped)" : i.relativePath);
    return out;
}

bool hasIssue (const ExportPlan& p, const std::string& code)
{
    for (const auto& i : p.issues) if (i.code == code) return true;
    return false;
}

} // namespace

TEST_CASE ("planner: tree hierarchy, methods and suffix collisions", "[export][planner]")
{
    Fixture f;
    ExportSettings s;
    s.pack.name = "TG Jungle Vol. 1";
    auto plan = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (plan.ok());
    CHECK (plan->rootName == "TG Jungle Vol. 1");
    CHECK (plan->folders == std::vector<std::string> { "Drums", "Drums/Kicks", "Drums/Snares", "Bass" });
    CHECK (paths (*plan) == std::vector<std::string> { "Drums/Kicks/Kick A.wav", "Drums/Kicks/Kick B.wav", "Drums/Snares/Snare.wav",
                                                       "Bass/Reese.wav", "Bass/Reese_2.wav", "Bass/Sub.wav" });
    CHECK (plan->items[0].method == PlannedItem::Method::copy);
    CHECK (plan->items[3].method == PlannedItem::Method::render);
    CHECK (hasIssue (*plan, "collision-renamed"));
    CHECK_FALSE (plan->hasErrors());
    CHECK (plan->estimatedBytes > 0);

    s.keepEmptyFolders = true;
    auto withEmpty = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (withEmpty.ok());
    CHECK (withEmpty->folders.back() == "Empty");
}

TEST_CASE ("planner: templates use tree, catalogue and pack tokens", "[export][planner]")
{
    Fixture f;
    ExportSettings s;
    s.pack.name = "TG Jungle Vol. 1";
    s.pack.shortName = "TGJ1";
    s.fileTemplate = "{pack_short}_{section}_{category=Misc}_{root}_{n:02}";
    s.templateOptions.noteNaming = sv::NoteNaming::c4IsMiddleC;
    auto plan = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (plan.ok());
    CHECK (paths (*plan) == std::vector<std::string> { "Drums/Kicks/TGJ1_Drums_Kick_01.wav", "Drums/Kicks/TGJ1_Drums_Kick_02.wav",
                                                       "Drums/Snares/TGJ1_Drums_Snare_01.wav", "Bass/TGJ1_Bass_Misc_F#1_01.wav",
                                                       "Bass/TGJ1_Bass_Misc_G1_02.wav", "Bass/TGJ1_Bass_Bass_03.wav" });
    // {root} is missing for originals: warnings, one per item, and the separator is dropped.
    std::size_t missing = 0;
    for (const auto& i : plan->issues) if (i.code == "missing-value") ++missing;
    CHECK (missing == 4);
    CHECK_FALSE (plan->hasErrors());

    s.strictTemplate = true;
    auto strict = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (strict.ok());
    CHECK (strict->hasErrors());

    s.fileTemplate = "{nope}";
    auto bad = planExport (f.tree, f.cat, f.root, s);
    REQUIRE_FALSE (bad.ok());
    CHECK (bad.error().code == errc::invalidTemplate);
}

TEST_CASE ("planner: collision policies and the two-pass rule", "[export][planner]")
{
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Pack");
    tree.addItem (root, cat.add (original (1, "Kick")));
    tree.addItem (root, cat.add (original (2, "KICK")));       // same name on a case-insensitive target
    tree.addItem (root, cat.add (original (3, "Kick_2")));     // keeps its own name (two-pass rule)
    tree.addItem (root, cat.add (original (4, "Kick")));

    ExportSettings s;
    auto plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (paths (*plan) == std::vector<std::string> { "Kick.wav", "KICK_3.wav", "Kick_2.wav", "Kick_4.wav" });

    s.rules = NameRules::forFs (TargetFs::ext4);   // case-sensitive: KICK is distinct
    plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (paths (*plan) == std::vector<std::string> { "Kick.wav", "KICK.wav", "Kick_2.wav", "Kick_3.wav" });

    s.rules = NameRules::forFs (TargetFs::apfs);
    s.collisions = CollisionPolicy::skip;
    plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (paths (*plan) == std::vector<std::string> { "Kick.wav", "(skipped)", "Kick_2.wav", "(skipped)" });
    CHECK_FALSE (plan->hasErrors());

    s.collisions = CollisionPolicy::fail;
    plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (plan->hasErrors());
    CHECK (hasIssue (*plan, "collision"));
}

TEST_CASE ("planner: NFC and NFD spellings of one name collide", "[export][planner]")
{
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Pack");
    tree.addItem (root, cat.add (original (1, "Caf\xC3\xA9")));
    tree.addItem (root, cat.add (original (2, "Cafe\xCC\x81")));
    auto plan = planExport (tree, cat, root, ExportSettings {});
    REQUIRE (plan.ok());
    CHECK (paths (*plan) == std::vector<std::string> { "Caf\xC3\xA9.wav", "Caf\xC3\xA9_2.wav" });
}

TEST_CASE ("planner: flat and sections hierarchies", "[export][planner]")
{
    Fixture f;
    ExportSettings s;
    s.hierarchy = Hierarchy::flat;
    auto flat = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (flat.ok());
    CHECK (flat->folders.empty());
    CHECK (paths (*flat) == std::vector<std::string> { "Kick A.wav", "Kick B.wav", "Snare.wav", "Reese.wav", "Reese_2.wav", "Sub.wav" });

    s.hierarchy = Hierarchy::sections;
    auto sections = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (sections.ok());
    CHECK (sections->folders == std::vector<std::string> { "Drums", "Bass" });
    CHECK (paths (*sections) == std::vector<std::string> { "Drums/Kick A.wav", "Drums/Kick B.wav", "Drums/Snare.wav",
                                                           "Bass/Reese.wav", "Bass/Reese_2.wav", "Bass/Sub.wav" });
}

TEST_CASE ("planner: folders are sanitised and sibling folders collide like files", "[export][planner]")
{
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Pack: Vol/1");
    const auto a = tree.add ("Bass", root);
    const auto b = tree.add ("bass", root);
    const auto c = tree.add ("Hats?", root);
    tree.addItem (a, cat.add (original (1, "One")));
    tree.addItem (b, cat.add (original (2, "Two")));
    tree.addItem (c, cat.add (original (3, "Three")));
    ExportSettings s;
    s.rules = NameRules::forFs (TargetFs::exfat);
    auto plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (plan->rootName == "Pack_ Vol_1");
    CHECK (plan->folders == std::vector<std::string> { "Bass", "bass_2", "Hats_" });
}

TEST_CASE ("planner: the same item in two folders is planned twice", "[export][planner]")
{
    Fixture f;
    f.tree.addItem (f.drums, ItemRef { ItemRef::Kind::sample, 4 });   // "Sub" also under Drums
    auto plan = planExport (f.tree, f.cat, f.root, ExportSettings {});
    REQUIRE (plan.ok());
    std::size_t subs = 0;
    for (const auto& i : plan->items) if (i.info.ref == ItemRef { ItemRef::Kind::sample, 4 }) ++subs;
    CHECK (subs == 2);
    CHECK (plan->items[0].relativePath == "Drums/Sub.wav");
}

TEST_CASE ("planner: conversion decides copy or render for originals", "[export][planner]")
{
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Pack");
    auto a = original (1, "Conforming");
    auto b = original (2, "Rate48k"); b.sampleRate = 48000;
    auto c = original (3, "Aiff"); c.container = "aiff"; c.originalFileName = "Aiff.aif";
    tree.addItem (root, cat.add (a));
    tree.addItem (root, cat.add (b));
    tree.addItem (root, cat.add (c));
    ExportSettings s;
    s.audio.mode = AudioTarget::Mode::convert;
    s.audio.sampleRate = 44100;
    s.audio.bitDepth = 24;
    auto plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (plan->items[0].method == PlannedItem::Method::copy);
    CHECK (plan->items[1].method == PlannedItem::Method::render);
    CHECK (plan->items[2].method == PlannedItem::Method::render);
    CHECK (plan->items[2].fileName == "Aiff.wav");
    CHECK (plan->items[1].estimatedBytes > 0);

    s.audio.mode = AudioTarget::Mode::keepOriginal;
    plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (plan->items[2].method == PlannedItem::Method::copy);
    CHECK (plan->items[2].fileName == "Aiff.aif");
}

TEST_CASE ("planner: unavailable items, offline sources, path limits, the manifest name", "[export][planner]")
{
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Pack");
    const auto deep = tree.add ("A rather long folder name", root);
    tree.addItem (root, ItemRef { ItemRef::Kind::sample, 99 });    // not in the catalogue
    auto offline = original (1, "Offline"); offline.online = false;
    tree.addItem (root, cat.add (offline));
    auto m = original (2, "x"); m.originalFileName = "sonic-vault-manifest.json"; m.name = "sonic-vault-manifest";
    tree.addItem (root, cat.add (m));
    tree.addItem (deep, cat.add (original (3, "Kick")));

    ExportSettings s;
    s.fileTemplate = "{name}";
    s.audio.mode = AudioTarget::Mode::keepOriginal;
    auto plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (plan->items[0].skipped);
    CHECK (hasIssue (*plan, "item-unavailable"));
    CHECK (hasIssue (*plan, "source-offline"));
    CHECK (plan->items[2].fileName == "sonic-vault-manifest_2.json");
    CHECK_FALSE (plan->hasErrors());

    s.rules.maxPathUtf16Units = 30;
    plan = planExport (tree, cat, root, s);
    REQUIRE (plan.ok());
    CHECK (plan->hasErrors());
    CHECK (hasIssue (*plan, "path-too-long"));
}

TEST_CASE ("planner: an unreadable node is a plan error, not a silent omission", "[export][planner]")
{
    Fixture f;
    f.tree.failItemsOf (f.snares);
    auto plan = planExport (f.tree, f.cat, f.root, ExportSettings {});
    REQUIRE (plan.ok());
    CHECK (plan->hasErrors());
    CHECK (hasIssue (*plan, "node-unreadable"));
}

TEST_CASE ("planner: plans are deterministic", "[export][planner]")
{
    Fixture f;
    ExportSettings s;
    s.fileTemplate = "{section}_{name}_{global:03}";
    auto a = planExport (f.tree, f.cat, f.root, s);
    auto b = planExport (f.tree, f.cat, f.root, s);
    REQUIRE (a.ok());
    REQUIRE (b.ok());
    CHECK (paths (*a) == paths (*b));
    CHECK (a->folders == b->folders);
    REQUIRE (a->issues.size() == b->issues.size());
    for (std::size_t i = 0; i < a->issues.size(); ++i) CHECK (a->issues[i].detail == b->issues[i].detail);
}
