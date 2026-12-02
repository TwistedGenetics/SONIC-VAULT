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
    ORG_REQUIRE_OK (o.addItems (breaks, { all[0], all[5] }));
    ORG_REQUIRE_OK (o.addItems (bass, { all[3], all[4] }));
    ORG_REQUIRE_OK (o.move (bass, song, 0));
    ORG_REQUIRE_OK (o.setColour (bass, "#F2AE45"));
    ORG_REQUIRE_OK (o.setIcon (bass, *o.builtinIcon ("category.bass")));
    ORG_REQUIRE_OK (o.setCollapsed (song, true));
    ORG_REQUIRE_OK (o.moveItems ({ (*o.items (bass))[0].itemId }, breaks, 0, true));
    ORG_REQUIRE_OK (o.removeItems ({ (*o.items (breaks)).back().itemId }));
    auto smart = o.createSmartFolder ("Breaks", group, orgtest::textQuery ("break"));
    ORG_REQUIRE_OK (smart);
    auto store = makeDatabaseStore (*db, vocab);
    ORG_REQUIRE_OK (store->items (*smart));
    ORG_REQUIRE_OK (o.saveSearch ("Bass", orgtest::textQuery ("bass")));
    auto copy = o.duplicate (song);
    ORG_REQUIRE_OK (copy);
    ORG_REQUIRE_OK (o.remove (*copy));
    ORG_REQUIRE_OK (o.undo());
    ORG_REQUIRE_OK (o.redo());
    auto icon = importIcon (o, svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / "rgba8-fixed-paeth.png", dir.path / "data" / "icons");
    ORG_REQUIRE_OK (icon);
    CHECK (importIcon (o, svtest::sourceDir() / "tests" / "streams" / "organisation" / "fixtures" / "png" / "rgba8-fixed-paeth.png", root / "icons").error().code == errc::notAllowed);
    ORG_REQUIRE_OK (o.setIcon (breaks, icon->iconId));

    BackupOptions bo; bo.iconFolder = dir.path / "data" / "icons";
    CHECK (writeBackupFile (o, root / "organisation.json", bo).error().code == errc::notAllowed);
    ORG_REQUIRE_OK (writeBackupFile (o, dir.path / "organisation.json", bo));
    auto backup = readBackupFile (dir.path / "organisation.json");
    ORG_REQUIRE_OK (backup);
    ORG_REQUIRE_OK (o.remove (group));
    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->unresolved == 0);
    RestoreOptions ro; ro.iconFolder = dir.path / "data" / "icons";
    ro.mode = RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = dir.path / "data" / "before-restore.json";
    ORG_REQUIRE_OK (restore (o, *plan, ro));
    ORG_REQUIRE_OK (resolvePending (o));
    // Portable collection: export (refused inside the library), read, import a copy.
    CollectionExportOptions ce; ce.iconFolder = dir.path / "data" / "icons";
    const auto top = *o.findByUuid (backup->document["nodes"].items()[0]["uuid"].asString());
    CHECK (writeCollectionFile (o, top, root / "x.svcollection", ce).error().code == errc::notAllowed);
    ORG_REQUIRE_OK (writeCollectionFile (o, top, dir.path / "x.svcollection", ce));
    auto vc = readCollectionFile (dir.path / "x.svcollection");
    ORG_REQUIRE_OK (vc);
    auto cplan = planCollectionImport (o, *vc);
    ORG_REQUIRE_OK (cplan);
    CollectionImportOptions ci; ci.iconFolder = dir.path / "data" / "icons";
    ORG_REQUIRE_OK (importCollection (o, *cplan, ci));
    while (o.canUndo()) REQUIRE (o.undo().ok());
    while (o.canRedo()) REQUIRE (o.redo().ok());

    CHECK (orgtest::hashTree (root) == before);
    CHECK (db->scalarInt ("SELECT count(*) FROM sample_files") == 6);
}
