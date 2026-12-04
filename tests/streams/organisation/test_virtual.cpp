#include <catch2/catch_test_macros.hpp>
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/Organiser.h"

using namespace sv::virt;
using orgtest::OrgDb;

// D-09 in the organisation: Move keeps identity, Copy is independent by default (a new virtual sample
// from Stream C's recipe store; here a test fixture standing in for it), linked references are
// marked, and no organisation operation changes a virtual sample, a recipe or an original file.
namespace {
// Stands in for Stream C's recipe store: one new virtual_samples row from the original (same source,
// same recipe row), new identity. No recipe logic.
struct FixtureCopier final : VirtualSampleCopier
{
    int calls = 0;
    bool tamper = false;
    Result<std::int64_t> independentCopy (sv::db::Database& db, std::int64_t virtualId) override
    {
        ++calls;
        if (tamper) db.prepare ("UPDATE virtual_samples SET name = name || ' (changed)' WHERE id = ?1").bind (1, virtualId).exec();
        db.prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, out_duration_ms, out_root_midi, out_bpm, out_channels, rating, favourite,"
                    " colour, notes, created_at, updated_at) SELECT ?1, source_sample_id, recipe_id, name, out_duration_ms, out_root_midi, out_bpm, out_channels, rating,"
                    " favourite, colour, notes, ?2, ?2 FROM virtual_samples WHERE id = ?3")
            .bind (1, sv::newUuid()).bind (2, sv::nowIso()).bind (3, virtualId).exec();
        return db.lastInsertId();
    }
};

NodeId make (Organiser& o, NodeKind k, const std::string& name, std::optional<NodeId> parent = {})
{
    NewNode n; n.kind = k; n.name = name; n.parent = parent;
    auto r = o.create (n);
    if (! r) FAIL ("create " << name << ": " << r.error().message);
    return *r;
}

// Two recipes and three virtual samples made directly in the test database (Stream C's tables used as fixtures).
std::vector<std::int64_t> makeVirtualSamples (sv::db::Database& db, std::int64_t source)
{
    for (char c : { '\x01', '\x02' })
        db.prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?1, '1.0.0', '0.1.0', ?2, 'now')")
            .bindBlob (1, std::string (32, c).data(), 32).bind (2, std::string ("{\"stages\":[") + (c == 1 ? "" : "1") + "]}").exec();
    std::vector<std::int64_t> ids;
    for (auto [name, recipe] : { std::pair { "Reese_Fsharp", 1 }, std::pair { "Reese_F", 2 }, std::pair { "Reese_G", 2 } })
    {
        db.prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, created_at, updated_at) VALUES (?1, ?2, ?3, ?4, 'now', 'now')")
            .bind (1, sv::newUuid()).bind (2, source).bind (3, recipe).bind (4, name).exec();
        ids.push_back (db.lastInsertId());
    }
    return ids;
}

} // namespace

namespace {
std::string snapshot (sv::db::Database& db, const char* table)
{
    std::vector<std::string> cols;
    { auto st = db.prepare (std::string ("SELECT name FROM pragma_table_info('") + table + "') ORDER BY cid"); while (st.step()) cols.push_back (st.text (0)); }
    std::string sql = "SELECT ";
    for (std::size_t i = 0; i < cols.size(); ++i) sql += (i ? " || '|' || " : "") + std::string ("quote(\"") + cols[i] + "\")";
    sql += std::string (" FROM \"") + table + "\" ORDER BY 1";
    std::string out = std::string (table) + "\n";
    auto st = db.prepare (sql);
    while (st.step()) out += st.text (0) + "\n";
    return out;
}
std::string originalsAndRecipes (sv::db::Database& db)
{
    return snapshot (db, "sample_files") + snapshot (db, "recipes") + snapshot (db, "virtual_recipe_history") + snapshot (db, "virtual_labels") + snapshot (db, "virtual_tags");
}
} // namespace

TEST_CASE ("D-09: moving a virtual sample keeps its identity; copying makes an independent one; linked references are marked", "[organisation][virtual][d09]")
{
    OrgDb t (true);
    const auto source = t.samples (1)[0];
    const auto v = makeVirtualSamples (*t.db, source);
    Organiser o (*t.db);
    const auto a = make (o, NodeKind::folder, "A");
    const auto b = make (o, NodeKind::folder, "B");
    ORG_REQUIRE_OK (o.addItems (a, { { ItemRef::Kind::virtualSample, v[0] }, { ItemRef::Kind::virtualSample, v[1] }, { ItemRef::Kind::sample, source } }));
    const std::string protectedBefore = originalsAndRecipes (*t.db);
    const std::string virtualBefore = snapshot (*t.db, "virtual_samples");

    // Move: the same virtual sample, nothing else changes.
    auto items = *o.items (a);
    ORG_REQUIRE_OK (o.moveItems ({ items[0].itemId }, b, std::nullopt));
    CHECK ((*o.items (b))[0].ref == ItemRef { ItemRef::Kind::virtualSample, v[0] });
    CHECK ((*o.items (b))[0].links == 1);
    CHECK (snapshot (*t.db, "virtual_samples") == virtualBefore);

    // Copy without the recipe store: refused, nothing changes.
    const std::string tables = orgtest::dumpTables (*t.db);
    items = *o.items (a);
    auto refused = o.moveItems ({ items[0].itemId }, b, std::nullopt, true);
    REQUIRE_FALSE (refused.ok());
    CHECK (refused.error().code == errc::unsupported);
    CHECK (refused.error().message.find ("linked reference") != std::string::npos);
    CHECK (orgtest::dumpTables (*t.db) == tables);

    // Copy with the recipe store: a new identity, the original untouched; one undo step removes both.
    FixtureCopier copier;
    o.setVirtualSampleCopier (&copier);
    ORG_REQUIRE_OK (o.moveItems ({ items[0].itemId }, b, std::nullopt, true));
    CHECK (copier.calls == 1);
    const auto copied = (*o.items (b)).back();
    REQUIRE (copied.ref.kind == ItemRef::Kind::virtualSample);
    CHECK (copied.ref.id != v[1]);
    CHECK (copied.links == 1);
    CHECK ((*o.items (a))[0].links == 1);                  // the original is not linked to the copy
    CHECK (t.db->scalarText ("SELECT uuid FROM virtual_samples WHERE id = " + std::to_string (copied.ref.id))
           != t.db->scalarText ("SELECT uuid FROM virtual_samples WHERE id = " + std::to_string (v[1])));
    CHECK (t.db->scalarInt ("SELECT recipe_id FROM virtual_samples WHERE id = " + std::to_string (copied.ref.id)) == 2);   // the same immutable recipe
    CHECK (snapshot (*t.db, "virtual_samples").find (virtualBefore.substr (virtualBefore.find ('\n') + 1)) != std::string::npos);   // old rows unchanged
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (*t.db) == tables);          // includes virtual_samples: the copy is gone
    ORG_REQUIRE_OK (o.redo());
    CHECK (t.db->scalarInt ("SELECT count(*) FROM virtual_samples") == 4);
    ORG_REQUIRE_OK (o.undo());

    // Linked reference: the same identity in both folders, marked on both.
    ORG_REQUIRE_OK (o.moveItems ({ items[0].itemId }, b, std::nullopt, true, VirtualCopy::linked));
    auto inB = *o.items (b);
    CHECK (inB.back().ref == ItemRef { ItemRef::Kind::virtualSample, v[1] });
    CHECK (inB.back().links == 2);
    CHECK ((*o.items (a))[0].links == 2);
    CHECK (*o.virtualReferences (v[1]) == 2);
    // Removing one reference, or a whole folder, never deletes the virtual sample.
    ORG_REQUIRE_OK (o.removeItems ({ inB.back().itemId }));
    CHECK ((*o.items (a))[0].links == 1);
    ORG_REQUIRE_OK (o.remove (a));
    CHECK (t.db->scalarInt ("SELECT count(*) FROM virtual_samples") == 3);
    CHECK (*o.virtualReferences (v[1]) == 0);
    CHECK (originalsAndRecipes (*t.db) == protectedBefore);
}

TEST_CASE ("D-09: duplicating a folder copies its virtual samples independently by default, keeping links inside the copy", "[organisation][virtual][d09]")
{
    OrgDb t (true);
    const auto source = t.samples (1)[0];
    const auto v = makeVirtualSamples (*t.db, source);
    Organiser o (*t.db);
    const auto song = make (o, NodeKind::songProject, "Track");
    const auto bass = make (o, NodeKind::folder, "Bass", song);
    const auto picks = make (o, NodeKind::folder, "Picks", song);
    ORG_REQUIRE_OK (o.addItems (bass, { { ItemRef::Kind::virtualSample, v[0] }, { ItemRef::Kind::virtualSample, v[2] }, { ItemRef::Kind::sample, source } }));
    ORG_REQUIRE_OK (o.addItems (picks, { { ItemRef::Kind::virtualSample, v[0] } }));       // linked inside the song
    const std::string protectedBefore = originalsAndRecipes (*t.db);
    const std::string tables = orgtest::dumpTables (*t.db);

    CHECK (o.duplicate (song).error().code == errc::unsupported);      // no recipe store: refused
    CHECK (orgtest::dumpTables (*t.db) == tables);

    FixtureCopier copier;
    o.setVirtualSampleCopier (&copier);
    auto copy = o.duplicate (song);
    ORG_REQUIRE_OK (copy);
    CHECK (copier.calls == 2);                                              // v[0] once (shared inside the copy), v[2] once
    const auto kids = *o.children (*copy);
    const auto bassCopy = *o.items (kids[0]);
    const auto picksCopy = *o.items (kids[1]);
    CHECK (bassCopy[0].ref.id != v[0]);
    CHECK (bassCopy[0].ref == picksCopy[0].ref);                            // still one sample, linked inside the copy
    CHECK (bassCopy[0].links == 2);
    CHECK ((*o.items (bass))[0].links == 2);                                // the originals keep their own link count
    CHECK (bassCopy[2].ref == ItemRef { ItemRef::Kind::sample, source });  // originals are references, never copied
    CHECK (originalsAndRecipes (*t.db) == protectedBefore);
    ORG_REQUIRE_OK (o.undo());
    CHECK (orgtest::dumpTables (*t.db) == tables);

    auto linked = o.duplicate (song, VirtualCopy::linked);
    ORG_REQUIRE_OK (linked);
    CHECK ((*o.items ((*o.children (*linked))[0]))[0].ref == ItemRef { ItemRef::Kind::virtualSample, v[0] });
    CHECK ((*o.items (bass))[0].links == 4);
}

TEST_CASE ("D-09: a recipe store that misbehaves, or later changes to a copy, never let the organisation corrupt virtual samples", "[organisation][virtual][d09]")
{
    OrgDb t (true);
    const auto source = t.samples (1)[0];
    const auto v = makeVirtualSamples (*t.db, source);
    Organiser o (*t.db);
    const auto a = make (o, NodeKind::folder, "A");
    const auto b = make (o, NodeKind::folder, "B");
    ORG_REQUIRE_OK (o.addItems (a, { { ItemRef::Kind::virtualSample, v[0] } }));
    FixtureCopier copier;
    o.setVirtualSampleCopier (&copier);
    const std::string tables = orgtest::dumpTables (*t.db);

    copier.tamper = true;                                                   // changes the original while copying
    auto r = o.moveItems ({ (*o.items (a))[0].itemId }, b, std::nullopt, true);
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == errc::conflict);
    CHECK (orgtest::dumpTables (*t.db) == tables);                          // rolled back, original unchanged
    copier.tamper = false;

    ORG_REQUIRE_OK (o.moveItems ({ (*o.items (a))[0].itemId }, b, std::nullopt, true));
    const auto copyId = (*o.items (b))[0].ref.id;
    // Stream C later records history for the copy: undoing the copy would orphan it, so undo refuses.
    t.db->prepare ("INSERT INTO virtual_recipe_history (virtual_id, seq, recipe_id, saved_at) VALUES (?1, 1, 1, 'now')").bind (1, copyId).exec();
    const std::string withHistory = orgtest::dumpTables (*t.db);
    auto u = o.undo();
    REQUIRE_FALSE (u.ok());
    CHECK (u.error().code == errc::conflict);
    CHECK (orgtest::dumpTables (*t.db) == withHistory);

    // Change sets can never reach into an existing virtual sample.
    auto bad = sv::json::parse ("{\"format\":\"sonic-vault/organisation-change\",\"version\":1,\"label\":\"x\",\"rows\":[{\"table\":\"virtual_samples\",\"rowid\":"
                                + std::to_string (v[0]) + ",\"before\":{\"id\":1},\"after\":null}]}");
    CHECK (ChangeSet::fromJson (*bad).error().code == errc::damaged);
}

TEST_CASE ("D-09: restore and import plans say when they would make virtual samples linked", "[organisation][virtual][d09]")
{
    OrgDb t (true);
    const auto source = t.samples (1)[0];
    const auto v = makeVirtualSamples (*t.db, source);
    Organiser o (*t.db);
    const auto a = make (o, NodeKind::folder, "A");
    ORG_REQUIRE_OK (o.addItems (a, { { ItemRef::Kind::virtualSample, v[0] }, { ItemRef::Kind::virtualSample, v[1] } }));
    auto doc = makeBackup (o, BackupOptions {});
    ORG_REQUIRE_OK (doc);
    auto backup = readBackup (backupText (*doc));
    ORG_REQUIRE_OK (backup);
    auto plan = planRestore (o, *backup);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->virtualSamples == 2);
    CHECK (plan->linkedVirtual == 2);
    REQUIRE_FALSE (plan->warnings.empty());
    CHECK (plan->warnings[0].find ("linked references (D-09)") != std::string::npos);
    auto archive = exportCollection (o, a, CollectionExportOptions {});
    ORG_REQUIRE_OK (archive);
    auto vc = readCollection (*archive);
    ORG_REQUIRE_OK (vc);
    auto cplan = planCollectionImport (o, *vc);
    ORG_REQUIRE_OK (cplan);
    CHECK (cplan->linkedVirtual == 2);
    // Neither planning nor the import's linking changes a virtual sample.
    const auto before = snapshot (*t.db, "virtual_samples");
    ORG_REQUIRE_OK (importCollection (o, *cplan, CollectionImportOptions {}));
    CHECK (snapshot (*t.db, "virtual_samples") == before);
    CHECK (*o.virtualReferences (v[0]) == 2);
}
