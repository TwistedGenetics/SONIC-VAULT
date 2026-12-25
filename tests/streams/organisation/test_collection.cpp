#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "OrgSupport.h"
#include <map>
#include "sv/virtual/Collection.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Zip.h"
#include "sv/library/Library.h"
#include "sv/core/Json.h"
#include <algorithm>
#include <random>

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

// The shape of a subtree as the person sees it, without identities or creation times: kinds, names,
// colours, icons, collapsed state, order, items (by content hash and display name) and smart rules.
std::string shape (sv::db::Database& db, std::int64_t root)
{
    std::string out;
    std::function<void (std::int64_t, int)> walk = [&] (std::int64_t id, int depth)
    {
        auto st = db.prepare ("SELECT n.kind, n.name, COALESCE(n.colour,''), COALESCE(i.builtin_key, i.sha256, ''), n.collapsed, COALESCE(n.description,''),"
                              " COALESCE((SELECT query_json FROM saved_queries q WHERE q.node_id = n.id), '') FROM collection_nodes n LEFT JOIN icons i ON i.id = n.icon_id WHERE n.id = ?1");
        st.bind (1, id);
        REQUIRE (st.step());
        out += std::string ((std::size_t) depth * 2, ' ') + st.text (0) + " \"" + st.text (1) + "\" " + st.text (2) + " " + st.text (3) + " " + std::to_string (st.int32 (4))
               + " " + st.text (5) + " " + st.text (6) + "\n";
        auto it = db.prepare ("SELECT c.item_kind, COALESCE(hex(s.content_hash), ''), COALESCE(v.uuid, ''), COALESCE(c.display_name, ''), c.sort_key FROM collection_items c"
                              " LEFT JOIN sample_files s ON s.id = c.sample_id LEFT JOIN virtual_samples v ON v.id = c.virtual_id WHERE c.node_id = ?1 ORDER BY c.sort_key, c.id");
        it.bind (1, id);
        while (it.step()) out += std::string ((std::size_t) depth * 2 + 4, ' ') + it.text (0) + " " + it.text (1) + it.text (2) + " " + it.text (3) + " " + it.text (4) + "\n";
        auto k = db.prepare ("SELECT id FROM collection_nodes WHERE parent_id = ?1 ORDER BY sort_key, id");
        k.bind (1, id);
        std::vector<std::int64_t> kids;
        while (k.step()) kids.push_back (k.int64 (0));
        for (auto c : kids) walk (c, depth + 1);
    };
    walk (root, 0);
    return out;
}

// A song project with nested folders, a custom icon, colours, display names, a smart folder and
// (with the migration) a collection.
NodeId buildProject (Organiser& o, const OrgDb& t, const fs::path& iconFolder)
{
    const auto s = t.samples (20);
    auto ref = [&] (int i) { return ItemRef { ItemRef::Kind::sample, s[(std::size_t) i] }; };
    NewNode song; song.kind = NodeKind::songProject; song.name = "Dark Jungle Track 001"; song.tempoBpm = 174; song.colour = "#33B9A9";
    const auto track = *o.create (song);
    const auto drums = make (o, NodeKind::folder, "Drums", track);
    ORG_REQUIRE_OK (o.setIcon (drums, *o.builtinIcon ("category.drums")));
    const auto kicks = make (o, NodeKind::folder, "Kicks", drums);
    ORG_REQUIRE_OK (o.addItems (kicks, { ref (0), ref (1), ref (2) }));
    ORG_REQUIRE_OK (o.setItemDisplayName ((*o.items (kicks))[0].itemId, std::string ("Main kick")));
    const auto bass = make (o, NodeKind::folder, "Bass", track);
    auto icon = importIcon (o, pngFixture ("rgba8-fixed-paeth.png"), iconFolder);
    ORG_REQUIRE_OK (icon);
    ORG_REQUIRE_OK (o.setIcon (bass, icon->iconId));
    ORG_REQUIRE_OK (o.addItems (bass, { ref (3), ref (4), ref (5), ref (6) }));
    ORG_REQUIRE_OK (o.setCollapsed (bass, true));
    sv::search::SmartQuery q; q.text = "kick"; q.durationMaxMs = 300;
    ORG_REQUIRE_OK (o.createSmartFolder ("Short kicks", track, q));
    if (o.capabilities().collectionKind) REQUIRE (o.addItems (make (o, NodeKind::collection, "Picks", track), { ref (7), ref (0) }).ok());
    ORG_REQUIRE_OK (o.move (bass, track, 0));
    return track;
}

std::string repack (const std::string& archive, const std::function<void (std::vector<zip::Entry>&)>& change)
{
    auto entries = zip::read (archive);
    ORG_REQUIRE_OK (entries);
    auto e = *entries;
    change (e);
    return zip::write (e);
}

std::string resealManifest (sv::json::Value manifest)
{
    auto body = sv::json::Value::object();
    for (auto& [k, v] : manifest.members()) if (k != "integrity") body.set (k, v);
    auto i = sv::json::Value::object();
    i.set ("algorithm", "sha256");
    i.set ("value", sv::sha256Hex (sv::json::write (body, true)));
    body.set ("integrity", i);
    return sv::json::write (body);
}
} // namespace

TEST_CASE ("ZIP: stored archives are deterministic and read back exactly", "[organisation][zip]")
{
    std::vector<zip::Entry> entries { { "manifest.json", "{}" }, { "collection.json", std::string (5000, 'x') }, { "icons/a.png", std::string ("\x89PNG\0\1", 6) }, { "empty", "" } };
    const auto a = zip::write (entries), b = zip::write (entries);
    CHECK (a == b);
    auto back = zip::read (a);
    ORG_REQUIRE_OK (back);
    REQUIRE (back->size() == 4);
    for (std::size_t i = 0; i < 4; ++i) { CHECK ((*back)[i].name == entries[i].name); CHECK ((*back)[i].data == entries[i].data); }
}

TEST_CASE ("ZIP: anything but a clean stored archive is refused with a reason, and damage never crashes the reader", "[organisation][zip]")
{
    const auto good = zip::write ({ { "manifest.json", "{\"a\":1}" }, { "collection.json", "{\"b\":2}" } });
    auto code = [] (const std::string& s) { auto r = zip::read (s); return r.ok() ? std::string ("ok") : r.error().code; };
    CHECK (code ("") == "damaged");
    CHECK (code ("PK\x03\x04 not really") == "damaged");
    CHECK (code (good + "x") == "damaged");                      // trailing data
    CHECK (code (good.substr (0, good.size() - 1)) == "damaged");
    std::string flipped = good;
    flipped[40] ^= 0x20;                                          // inside the first entry's data
    CHECK (code (flipped) == "damaged");
    auto patch16 = [] (std::string s, std::size_t at, std::uint16_t v) { s[at] = (char) (v & 0xFF); s[at + 1] = (char) (v >> 8); return s; };
    const std::size_t cd = good.find ("PK\x01\x02");
    REQUIRE (cd != std::string::npos);
    CHECK (code (patch16 (patch16 (good, 8, 8), cd + 10, 8)) == "unsupported");               // deflated
    CHECK (code (patch16 (patch16 (good, 6, 0x0801), cd + 8, 0x0801)) == "unsupported");      // encrypted
    CHECK (code (patch16 (patch16 (good, 6, 0x0808), cd + 8, 0x0808)) == "unsupported");      // data descriptor
    CHECK (code (patch16 (good, cd + 10, 8)) == "unsupported");                                // headers disagree (method checked first)
    for (const char* bad : { "../escape.json", "/abs.json", "a\\b.json", "a//b", "./x" })
        CHECK (code (zip::write ({ { bad, "x" } })) == "damaged");
    CHECK (code (zip::write ({ { "same", "x" }, { "same", "y" } })) == "damaged");
    std::mt19937 g (7);
    int accepted = 0;
    for (int i = 0; i < 3000; ++i)
    {
        std::string m = good;
        for (int k = 0; k < 1 + (int) (g() % 3); ++k) m[g() % m.size()] ^= (char) (1 + g() % 255);
        auto r = zip::read (m);
        if (r.ok()) ++accepted;
    }
    CHECK (accepted < 300);                                       // only flips the CRCs do not cover (versions, attributes)
}

TEST_CASE ("Portable collection: export, check and import into another database reproduces the folder exactly, as one undo step", "[organisation][svcollection]")
{
    const bool proposed = GENERATE (false, true);
    CAPTURE (proposed);
    svtest::TempDir dir;
    OrgDb source (proposed);
    Organiser so (*source.db);
    const auto project = buildProject (so, source, dir.path / "icons-a");
    const std::string want = shape (*source.db, project.value);
    CollectionExportOptions eo; eo.iconFolder = dir.path / "icons-a";
    const auto file = dir.path / ("Dark Jungle Track 001" + std::string (collectionExtension));
    ORG_REQUIRE_OK (writeCollectionFile (so, project, file, eo));
    auto vc = readCollectionFile (file);
    ORG_REQUIRE_OK (vc);
    CHECK (vc->summary.rootName == "Dark Jungle Track 001");
    CHECK (vc->summary.rootKind == NodeKind::songProject);
    CHECK (vc->summary.nodes.items == (proposed ? 9 : 7));
    CHECK (vc->summary.sources == (proposed ? 8 : 7));
    CHECK (vc->summary.nodes.embeddedIcons == 1);
    CHECK (vc->summary.withUserMetadata > 0);            // the synthetic rows carry ratings
    // The archive is deterministic apart from its creation time.
    auto again = exportCollection (so, project, eo);
    ORG_REQUIRE_OK (again);
    CHECK (again->size() == fs::file_size (file));

    OrgDb target (proposed);
    Organiser to (*target.db);
    const auto home = make (to, NodeKind::group, "Imported");
    make (to, NodeKind::folder, "Already here", home);
    auto plan = planCollectionImport (to, *vc);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->byContent == (proposed ? 9 : 7));
    CHECK (plan->unresolved == 0);
    // The person's own rating and notes for one matched sample differ from the archive's (Review 02: imported
    // ratings and notes never silently overwrite existing user metadata).
    std::int64_t mine = 0;
    for (auto& m : plan->items)
    {
        if (! m.ref || m.ref->kind != ItemRef::Kind::sample) continue;
        for (auto& n : vc->document["nodes"].items())
        {
            if (n["uuid"].asString() != m.nodeUuid) continue;
            const auto& ref = n["items"].items()[m.index]["reference"];
            for (auto& src : vc->document["sources"].items())
                if (ref["kind"].asString() == "source" && src["id"].asString() == ref["id"].asString() && ! src["user"].isNull()) mine = m.ref->id;
        }
        if (mine > 0) break;
    }
    REQUIRE (mine > 0);                                  // a matched sample whose archive entry carries user metadata
    const auto theirRating = target.db->scalarText ("SELECT COALESCE(rating, '') FROM sample_user WHERE sample_id = " + std::to_string (mine));
    target.db->exec ("INSERT INTO sample_user (sample_id, rating, favourite, notes, updated_at) VALUES (" + std::to_string (mine) + ", 1, 0, 'mine', 'now')"
                     " ON CONFLICT(sample_id) DO UPDATE SET rating = 1, notes = 'mine'");
    const auto ratingsBefore = target.db->scalarText ("SELECT group_concat(sample_id || ':' || COALESCE(rating, '') || ':' || favourite || ':' || COALESCE(notes, ''), ';') FROM sample_user");
    const auto tables = orgtest::dumpTables (*target.db);
    CollectionImportOptions io; io.parent = home; io.position = 0; io.iconFolder = dir.path / "icons-b";
    auto report = importCollection (to, *plan, io);
    ORG_REQUIRE_OK (report);
    CHECK (report->iconsStored == 1);
    CHECK (report->userMetadataNotApplied == vc->summary.withUserMetadata);
    CHECK (shape (*target.db, report->root.value) == want);
    CHECK ((*to.children (home))[0] == report->root);
    CHECK (to.node (report->root)->uuid != so.node (project)->uuid);        // a copy with new identities
    CHECK (target.db->scalarText ("SELECT group_concat(sample_id || ':' || COALESCE(rating, '') || ':' || favourite || ':' || COALESCE(notes, ''), ';') FROM sample_user") == ratingsBefore);   // never applied
    // The differences are listed: the person's values (kept) and the archive's.
    std::map<std::string, UserMetadataDifference> forMine;
    for (auto& d : report->userMetadataDifferences) { CHECK (d.yours != d.imported); if (d.sampleId == mine) forMine[d.field] = d; }
    REQUIRE (forMine.count ("notes") == 1);
    CHECK (forMine["notes"].yours == "mine");
    CHECK (forMine["notes"].imported.empty());
    if (theirRating != "1")
    {
        REQUIRE (forMine.count ("rating") == 1);
        CHECK (forMine["rating"].yours == "1");
        CHECK (forMine["rating"].imported == theirRating);
    }
    // Samples whose metadata the person did not change show no difference (both libraries were generated alike).
    for (auto& d : report->userMetadataDifferences) CHECK (d.sampleId == mine);
    REQUIRE (to.undoLabel() == "Import collection “" "Dark Jungle Track 001" "”");
    ORG_REQUIRE_OK (to.undo());
    CHECK (orgtest::dumpTables (*target.db) == tables);
}

TEST_CASE ("Portable collection: sources are matched by content, then audio, then path, then a unique name and size; the rest is kept or refused", "[organisation][svcollection]")
{
    const bool proposed = GENERATE (false, true);
    CAPTURE (proposed);
    svtest::TempDir dir;
    OrgDb source (proposed);
    Organiser so (*source.db);
    const auto s = source.samples (6);
    const auto f = make (so, NodeKind::folder, "Folder");
    std::vector<ItemRef> refs;
    for (auto id : s) refs.push_back ({ ItemRef::Kind::sample, id });
    ORG_REQUIRE_OK (so.addItems (f, refs));
    auto archive = exportCollection (so, f, CollectionExportOptions {});
    ORG_REQUIRE_OK (archive);
    auto vc = readCollection (*archive);
    ORG_REQUIRE_OK (vc);

    OrgDb target (proposed);
    const auto t = target.samples (6);
    auto exec = [&] (const std::string& sql) { target.db->exec (sql); };
    exec ("UPDATE sample_files SET content_hash = randomblob(16) WHERE id = " + std::to_string (t[1]));                       // re-encoded: same audio
    exec ("UPDATE sample_files SET content_hash = randomblob(16), audio_hash = randomblob(16), rel_path = 'Moved/' || filename WHERE id = " + std::to_string (t[2]));   // only name and size
    exec ("UPDATE sample_files SET content_hash = randomblob(16), audio_hash = randomblob(16), rel_path = 'Gone/x.wav', filename = 'x.wav' WHERE id = " + std::to_string (t[3]));   // gone
    // Two files with the same name and size: not guessed.
    exec ("UPDATE sample_files SET content_hash = randomblob(16), audio_hash = randomblob(16), rel_path = 'A/' || filename WHERE id = " + std::to_string (t[4]));
    exec ("UPDATE sample_files SET filename = (SELECT filename FROM sample_files WHERE id = " + std::to_string (t[4]) + "), size_bytes = (SELECT size_bytes FROM sample_files WHERE id = "
          + std::to_string (t[4]) + "), content_hash = randomblob(16), audio_hash = randomblob(16) WHERE id = " + std::to_string (t[5]));
    Organiser to (*target.db);
    auto plan = planCollectionImport (to, *vc);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->byContent == 1);
    CHECK (plan->byAudio == 1);
    CHECK (plan->byNameAndSize == 1);
    CHECK (plan->unresolved == 3);
    bool sawGuessRefusal = false;
    for (auto& m : plan->items) if (m.reason.find ("not guessed") != std::string::npos) sawGuessRefusal = true;
    CHECK (sawGuessRefusal);
    const auto tables = orgtest::dumpTables (*target.db);
    CollectionImportOptions io;
    if (! proposed)
    {
        CHECK (importCollection (to, *plan, io).error().code == errc::unresolved);
        CHECK (orgtest::dumpTables (*target.db) == tables);
        io.acceptUnresolved = true;
    }
    auto report = importCollection (to, *plan, io);
    ORG_REQUIRE_OK (report);
    CHECK (report->items == 3);
    CHECK (report->unresolved.size() == 3);
    CHECK (report->pending == (proposed ? 3 : 0));
}

TEST_CASE ("Portable collection: virtual samples travel with their recipes and are matched by UUID only", "[organisation][svcollection]")
{
    svtest::TempDir dir;
    OrgDb source (true);
    const auto sid = source.samples (1)[0];
    source.db->prepare ("INSERT INTO recipes (hash, schema_version, render_version, json, created_at) VALUES (?1, '1.0.0', '0.1.0', '{\"stages\":[]}', 'now')")
        .bindBlob (1, std::string (32, '\x11').data(), 32).exec();
    source.db->prepare ("INSERT INTO virtual_samples (uuid, source_sample_id, recipe_id, name, created_at, updated_at) VALUES ('virt-1', ?1, 1, 'Reese_Fsharp', 'now', 'now')")
        .bind (1, sid).exec();
    Organiser so (*source.db);
    const auto f = make (so, NodeKind::folder, "Variations");
    ORG_REQUIRE_OK (so.addItems (f, { { ItemRef::Kind::virtualSample, 1 }, { ItemRef::Kind::sample, sid } }));
    auto archive = exportCollection (so, f, CollectionExportOptions {});
    ORG_REQUIRE_OK (archive);
    auto vc = readCollection (*archive);
    ORG_REQUIRE_OK (vc);
    CHECK (vc->summary.virtualSamples == 1);
    CHECK (vc->summary.recipes == 1);
    CHECK (vc->document["recipes"].items()[0]["json"].asString() == "{\"stages\":[]}");

    // Another database without the virtual sample: kept pending, with the reason.
    OrgDb target (true);
    Organiser to (*target.db);
    auto plan = planCollectionImport (to, *vc);
    ORG_REQUIRE_OK (plan);
    CHECK (plan->unresolved == 1);
    CHECK (plan->byContent == 1);
    auto report = importCollection (to, *plan, CollectionImportOptions {});
    ORG_REQUIRE_OK (report);
    CHECK (report->pending == 1);
    CHECK (report->unresolved[0].reason.find ("recipe store") != std::string::npos);
    // The same database: matched by UUID.
    auto same = planCollectionImport (so, *vc);
    ORG_REQUIRE_OK (same);
    CHECK (same->virtualSamples == 1);
    CHECK (same->unresolved == 0);
}

TEST_CASE ("Portable collection: damaged, edited, newer and malformed archives are refused; placement rules hold; nothing is written into a library", "[organisation][svcollection]")
{
    svtest::TempDir dir;
    OrgDb t (true);
    Organiser o (*t.db);
    const auto project = buildProject (o, t, dir.path / "icons");
    CollectionExportOptions eo; eo.iconFolder = dir.path / "icons";
    auto archive = exportCollection (o, project, eo);
    ORG_REQUIRE_OK (archive);
    ORG_REQUIRE_OK (readCollection (*archive));
    auto refusal = [] (const std::string& a) { auto r = readCollection (a); return r.ok() ? std::string ("ok") : r.error().code; };

    CHECK (refusal ("not a zip") == "damaged");
    CHECK (refusal (archive->substr (0, archive->size() / 2)) == "damaged");
    // collection.json edited: its hash no longer matches the manifest.
    CHECK (refusal (repack (*archive, [] (auto& e) { for (auto& x : e) if (x.name == "collection.json") x.data.replace (x.data.find ("Kicks"), 5, "Kickz"); })) == "damaged");
    // The manifest edited without its checksum.
    CHECK (refusal (repack (*archive, [] (auto& e) { for (auto& x : e) if (x.name == "manifest.json") x.data.replace (x.data.find ("Sonic Vault"), 5, "Sonik"); })) == "damaged");
    // A newer version is refused before the checksum is looked at.
    for (const char* v : { "1.1", "2.0" })
    {
        auto newer = repack (*archive, [&] (auto& e) {
            for (auto& x : e) if (x.name == "manifest.json") { auto m = *sv::json::parse (x.data); auto out = sv::json::Value::object(); for (auto& [k, val] : m.members()) out.set (k, k == "version" ? sv::json::Value (v) : val); x.data = sv::json::write (out); } });
        CHECK (refusal (newer) == "newer_version");
    }
    // An entry the manifest does not list, and a missing one.
    CHECK (refusal (repack (*archive, [] (auto& e) { e.push_back ({ "notes.txt", "hello" }); })) == "damaged");
    CHECK (refusal (repack (*archive, [] (auto& e) { e.erase (std::remove_if (e.begin(), e.end(), [] (auto& x) { return x.name.rfind ("icons/", 0) == 0; }), e.end()); })) == "damaged");
    // A structurally wrong collection.json with a correct manifest: two top nodes.
    auto twoRoots = repack (*archive, [] (auto& e) {
        sv::json::Value content;
        for (auto& x : e) if (x.name == "collection.json")
        {
            auto doc = *sv::json::parse (x.data);
            auto nodes = sv::json::Value::array();
            for (auto& n : doc["nodes"].items())
            {
                auto copy = sv::json::Value::object();
                for (auto& [k, v] : n.members()) copy.set (k, k == "parent" ? sv::json::Value() : v);
                nodes.push (copy);
            }
            auto out = sv::json::Value::object();
            for (auto& [k, v] : doc.members()) out.set (k, k == "nodes" ? nodes : v);
            x.data = sv::json::write (out);
            content = sv::json::Value (x.data);
        }
        for (auto& x : e) if (x.name == "manifest.json")
        {
            auto m = *sv::json::parse (x.data);
            auto files = sv::json::Value::array();
            for (auto& f : m["files"].items())
            {
                auto copy = sv::json::Value::object();
                for (auto& [k, v] : f.members())
                    copy.set (k, f["name"].asString() != "collection.json" ? v : k == "bytes" ? sv::json::Value ((std::int64_t) content.asString().size())
                                 : k == "sha256" ? sv::json::Value (sv::sha256Hex (content.asString())) : v);
                files.push (copy);
            }
            auto out = sv::json::Value::object();
            for (auto& [k, v] : m.members()) out.set (k, k == "files" ? files : v);
            x.data = resealManifest (out);
        }
    });
    CHECK (refusal (twoRoots) == "damaged");

    // Placement: a song project cannot go inside a collection; nesting limit; nothing changes when refused.
    auto vc = readCollection (*archive);
    ORG_REQUIRE_OK (vc);
    auto plan = planCollectionImport (o, *vc);
    ORG_REQUIRE_OK (plan);
    const auto crate = make (o, NodeKind::collection, "Crate");
    std::optional<NodeId> deep;
    for (int d = 0; d < maxDepth - 2; ++d) deep = make (o, NodeKind::folder, "L" + std::to_string (d), deep);
    const auto tables = orgtest::dumpTables (*t.db);
    CollectionImportOptions io; io.parent = crate;
    CHECK (importCollection (o, *plan, io).error().code == errc::notAllowed);
    io.parent = deep;
    CHECK (importCollection (o, *plan, io).error().code == errc::depthLimit);
    CHECK (orgtest::dumpTables (*t.db) == tables);

    // Never written into a library.
    const auto libRoot = dir.path / "Samples";
    svtest::writeWav (libRoot / "Kick.wav", svtest::sine (55, 0.5, 0.2, 44100), 44100, 1);
    sv::library::registerLibrary (*t.db, libRoot);
    CHECK (writeCollectionFile (o, project, libRoot / "x.svcollection", eo).error().code == errc::notAllowed);
    CHECK_FALSE (fs::exists (libRoot / "x.svcollection"));
}

TEST_CASE ("Portable collection: an archive whose root is marked as trashed imports visibly; nodes inside keep their state", "[organisation][svcollection]")
{
    // Found by libFuzzer (14 December 2026): the root's trashedAt was copied, so the import reported success
    // while everything it added was in the trash.
    svtest::TempDir dir;
    OrgDb source (true);
    Organiser so (*source.db);
    const auto project = buildProject (so, source, dir.path / "icons-a");
    CollectionExportOptions eo; eo.iconFolder = dir.path / "icons-a";
    auto archive = exportCollection (so, project, eo);
    ORG_REQUIRE_OK (archive);
    std::string trashedChild;
    auto edited = repack (*archive, [&] (auto& e)
    {
        std::string content;
        for (auto& x : e)
            if (x.name == "collection.json")
            {
                auto doc = *sv::json::parse (x.data);
                auto out = sv::json::Value::object();
                for (auto& [k, v] : doc.members())
                {
                    if (k != "nodes") { out.set (k, v); continue; }
                    auto nodes = sv::json::Value::array();
                    for (std::size_t i = 0; i < v.items().size(); ++i)
                    {
                        const auto& n = v.items()[i];
                        auto copy = sv::json::Value::object();
                        const bool mark = i == 0 || (i == 1 && n["parent"].isString());
                        if (i == 1) trashedChild = n["name"].asString();
                        for (auto& [nk, nv] : n.members()) copy.set (nk, nk == "trashedAt" && mark ? sv::json::Value ("2026-12-01T00:00:00Z") : nv);
                        nodes.push (copy);
                    }
                    out.set (k, nodes);
                }
                x.data = sv::json::write (out);
                content = x.data;
            }
        for (auto& x : e)
            if (x.name == "manifest.json")
            {
                auto m = *sv::json::parse (x.data);
                auto out = sv::json::Value::object();
                for (auto& [k, v] : m.members())
                {
                    if (k != "files") { out.set (k, v); continue; }
                    auto files = sv::json::Value::array();
                    for (auto& f : v.items())
                    {
                        auto g = sv::json::Value::object();
                        for (auto& [fk, fv] : f.members())
                            g.set (fk, f["name"].asString() != "collection.json" ? fv
                                       : fk == "bytes" ? sv::json::Value ((std::int64_t) content.size()) : fk == "sha256" ? sv::json::Value (sv::sha256Hex (content)) : fv);
                        files.push (g);
                    }
                    out.set (k, files);
                }
                x.data = resealManifest (out);
            }
    });
    auto vc = readCollection (edited);
    ORG_REQUIRE_OK (vc);
    OrgDb target (true);
    Organiser to (*target.db);
    auto plan = planCollectionImport (to, *vc);
    ORG_REQUIRE_OK (plan);
    CollectionImportOptions io;
    io.acceptUnresolved = true;
    io.iconFolder = dir.path / "icons-b";
    auto report = importCollection (to, *plan, io);
    ORG_REQUIRE_OK (report);
    auto root = to.node (report->root);
    ORG_REQUIRE_OK (root);                                       // visible, not in the trash
    auto top = to.children (std::nullopt);
    ORG_REQUIRE_OK (top);
    CHECK (std::find (top->begin(), top->end(), report->root) != top->end());
    REQUIRE_FALSE (trashedChild.empty());
    auto kids = to.children (report->root);
    ORG_REQUIRE_OK (kids);
    for (auto k : *kids) CHECK (to.node (k)->name != trashedChild);   // the marked child stays in the trash
    CHECK (target.db->scalarInt ("SELECT count(*) FROM collection_nodes WHERE trashed_at IS NOT NULL") == 1);
}
