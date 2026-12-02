#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Icons.h"
#include "sv/library/Library.h"

using namespace sv::virt;
namespace fs = std::filesystem;

// INV-01 for Stream B: a real library of generated WAV files is scanned, then every organisation
// operation runs against it (create, nest, reorder, colour, icon, collapse, items, smart folders,
// saved searches, duplicate, delete, undo, redo, backup, restore, pending matching, icon import).
// The SHA-256 of every file in the library is the same before and after, and no file appears in it.
TEST_CASE ("INV-01: no organisation operation changes, moves, adds or deletes a file in a library", "[organisation][inv01]")
{
    const bool proposed = GENERATE (false, true);
    CAPTURE (proposed);
    svtest::TempDir dir;
    const auto root = dir.path / "Samples SSD";
    svtest::WavOptions acid;
    acid.acidTempo = 170.0f;
    svtest::writeWav (root / "Breaks" / "Amen_Break_Chopped_170.wav", svtest::noise (0.5, 1.0, 44100, 3), 44100, 1, acid);
    svtest::writeWav (root / "Breaks" / "Think_Break_Dusty_136.wav", svtest::noise (0.4, 1.2, 44100, 4), 44100, 1);
    svtest::writeWav (root / "Bass" / "Reese_Bass_F#_174.wav", svtest::saw (46.25, 0.5, 1.0, 44100), 44100, 1);
    svtest::writeWav (root / "Bass" / "Sub_Bass_808_A.wav", svtest::sine (55, 0.6, 1.5, 44100), 44100, 1);
    svtest::writeWav (root / "Drums" / "Kick_Punchy_01.wav", svtest::sine (60, 0.7, 0.3, 44100), 44100, 1);
    svtest::writeWav (root / "Drums" / "Snare_Crisp_07.wav", svtest::noise (0.6, 0.2, 44100, 5), 44100, 1);
    const auto before = orgtest::hashTree (root);
    REQUIRE (before.size() == 6);

    const auto dbFile = dir.path / "data" / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); sv::library::registerLibrary (*db, root); }
    { sv::library::Scanner s (dbFile); s.start(); s.wait(); }
    auto db = sv::db::openLibraryDatabase (dbFile);
    if (proposed) orgtest::applyProposed (*db);
    REQUIRE (db->scalarInt ("SELECT count(*) FROM sample_files") == 6);
    const auto vocab = sv::library::Vocabulary::load (*db);
    Organiser o (*db);
    std::vector<ItemRef> all;
    { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY filename"); while (st.step()) all.push_back ({ ItemRef::Kind::sample, st.int64 (0) }); }

    NewNode g; g.kind = NodeKind::group; g.name = "My projects";
    const auto group = *o.create (g);
    NewNode p; p.kind = NodeKind::songProject; p.name = "Track"; p.parent = group;
    const auto song = *o.create (p);
    NewNode f; f.name = "Breaks"; f.parent = song;
    const auto breaks = *o.create (f);
    f.name = "Bass";
    const auto bass = *o.create (f);
    REQUIRE (o.addItems (breaks, { all[0], all[5] }).ok());
    REQUIRE (o.addItems (bass, { all[3], all[4] }).ok());
    REQUIRE (o.move (bass, song, 0).ok());
    REQUIRE (o.setColour (bass, "#F2AE45").ok());
    REQUIRE (o.setIcon (bass, *o.builtinIcon ("category.bass")).ok());
    REQUIRE (o.setCollapsed (song, true).ok());
    REQUIRE (o.moveItems ({ (*o.items (bass))[0].itemId }, breaks, 0, true).ok());
    REQUIRE (o.removeItems ({ (*o.items (breaks)).back().itemId }).ok());
    auto smart = o.createSmartFolder ("Breaks", group, orgtest::textQuery ("break"));
    REQUIRE (smart.ok());
    auto store = makeDatabaseStore (*db, vocab);
    REQUIRE (store->items (*smart).ok());
    REQUIRE (o.saveSearch ("Bass", orgtest::textQuery ("bass")).ok());
    auto copy = o.duplicate (song);
    REQUIRE (copy.ok());
    REQUIRE (o.remove (*copy).ok());
    REQUIRE (o.undo().ok());
    REQUIRE (o.redo().ok());
    auto icon = importIcon (o, svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / "rgba8-fixed-paeth.png", dir.path / "data" / "icons");
    REQUIRE (icon.ok());
    CHECK (importIcon (o, svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / "rgba8-fixed-paeth.png", root / "icons").error().code == ErrorCode::notAllowed);
    REQUIRE (o.setIcon (breaks, icon->iconId).ok());

    BackupOptions bo; bo.iconFolder = dir.path / "data" / "icons";
    CHECK (writeBackupFile (o, root / "organisation.json", bo).error().code == ErrorCode::notAllowed);
    REQUIRE (writeBackupFile (o, dir.path / "organisation.json", bo).ok());
    auto backup = readBackupFile (dir.path / "organisation.json");
    REQUIRE (backup.ok());
    REQUIRE (o.remove (group).ok());
    auto plan = planRestore (o, *backup);
    REQUIRE (plan.ok());
    CHECK (plan->unresolved == 0);
    RestoreOptions ro; ro.iconFolder = dir.path / "data" / "icons";
    REQUIRE (restore (o, *plan, ro).ok());
    REQUIRE (resolvePending (o).ok());
    // Portable collection: export (refused inside the library), read, import a copy.
    CollectionExportOptions ce; ce.iconFolder = dir.path / "data" / "icons";
    const auto top = *o.findByUuid (backup->document["nodes"].items()[0]["uuid"].asString());
    CHECK (writeCollectionFile (o, top, root / "x.svcollection", ce).error().code == ErrorCode::notAllowed);
    REQUIRE (writeCollectionFile (o, top, dir.path / "x.svcollection", ce).ok());
    auto vc = readCollectionFile (dir.path / "x.svcollection");
    REQUIRE (vc.ok());
    auto cplan = planCollectionImport (o, *vc);
    REQUIRE (cplan.ok());
    CollectionImportOptions ci; ci.iconFolder = dir.path / "data" / "icons";
    REQUIRE (importCollection (o, *cplan, ci).ok());
    while (o.canUndo()) REQUIRE (o.undo().ok());
    while (o.canRedo()) REQUIRE (o.redo().ok());

    CHECK (orgtest::hashTree (root) == before);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == 6);
}
