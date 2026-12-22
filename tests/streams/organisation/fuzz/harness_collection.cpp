// libFuzzer harness (Stream B, doc 15 "portable-collection import"; Review 02 / E-115): .svcollection import.
// Each input is read as a portable collection archive (readCollection: the stored-only ZIP, the manifest,
// every entry's hash, the content's structure); when accepted it is planned against a small organisation
// (planCollectionImport) and imported under a destination group with unresolved items accepted
// (importCollection); an import that succeeded must add exactly the nodes it reports and then undo,
// leaving the organisation exactly as it was. Builds with libFuzzer (SV_ORG_LIBFUZZER, or run.sh
// libfuzzer) or the in-house driver (run.sh).
// LLVMFuzzerCustomMutator unpacks the archive, edits a parsed JSON value of collection.json (or the
// manifest, or an icon's bytes), then rewrites every manifest hash and the manifest's checksum and packs
// the ZIP again, so mutations reach the structure checks, the matching and the import instead of stopping
// at a CRC or a checksum. When the input is not an archive it falls back to libFuzzer's own mutations.
#include "sv/virtual/Collection.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/Zip.h"
#include "sv/db/Database.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "Synthetic.h"
#include "Internal.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>
#include <unistd.h>

using namespace sv::virt;
namespace fs = std::filesystem;
namespace json = sv::json;

extern "C" std::size_t LLVMFuzzerMutate (std::uint8_t* data, std::size_t size, std::size_t maxSize) __attribute__ ((weak));

namespace {
[[noreturn]] void broken (const std::string& what)
{
    std::fprintf (stderr, "INVARIANT FAILED: %s\n", what.c_str());
    std::fflush (stderr);
    std::abort();
}

std::string readFile (const fs::path& p) { std::ifstream in (p, std::ios::binary); std::ostringstream s; s << in.rdbuf(); return s.str(); }

struct World
{
    std::unique_ptr<sv::db::Database> db;
    std::unique_ptr<Organiser> organiser;
    fs::path icons;
    NodeId song, destination;
    std::string base;          // the organisation tables as they must be after every input

    std::int64_t nodes() { return db->scalarInt ("SELECT count(*) FROM collection_nodes"); }
    std::string dump()
    {
        std::string out;
        for (const char* t : { "collection_nodes", "collection_items", "saved_queries", "icons", "collection_pending_items", "virtual_samples", "sample_user" })
        {
            auto st = db->prepare (std::string ("SELECT count(*), COALESCE(max(rowid), 0) FROM ") + t);
            st.step();
            out += std::string (t) + ":" + std::to_string (st.int64 (0)) + ";";
        }
        out += db->scalarText ("SELECT group_concat(id || name || COALESCE(parent_id, '') || sort_key || collapsed, ',') FROM collection_nodes");
        out += db->scalarText ("SELECT group_concat(node_id || COALESCE(sample_id, '') || COALESCE(virtual_id, '') || sort_key, ',') FROM collection_items");
        // Imported ratings, favourites and notes are never applied (E-115).
        out += db->scalarText ("SELECT group_concat(sample_id || COALESCE(rating, '') || favourite || COALESCE(notes, ''), ',') FROM sample_user");
        return out;
    }
};

World& world()
{
    static World w = []
    {
        World x;
        x.db = sv::db::Database::openInMemory();
        sv::db::migrate (*x.db, fs::temp_directory_path());
        sv::db::seedTaxonomy (*x.db);
        // The proposed migration 9, as the organisation tests apply it: collections and pending items.
        // After integration the runner has applied it as 0009 already (schema 9 or later): not again.
        if (sv::db::schemaVersion (*x.db) < 9)
        {
            const auto sql = readFile (fs::path (SV_SOURCE_DIR) / "schema" / "proposed" / "B-organisation.sql");
            x.db->exec ("PRAGMA foreign_keys = OFF");
            x.db->exec (sql);
            x.db->exec ("PRAGMA foreign_keys = ON");
        }
        svault::generateRows (*x.db, 60, 11);
        x.organiser = std::make_unique<Organiser> (*x.db);
        x.icons = fs::temp_directory_path() / ("sv-fuzz-collection-icons-" + std::to_string ((long long) ::getpid()));
        auto& o = *x.organiser;
        NewNode g; g.kind = NodeKind::group; g.name = "My projects";
        const auto group = *o.create (g);
        NewNode s; s.kind = NodeKind::songProject; s.name = "Dark Jungle Track 001"; s.parent = group; s.tempoBpm = 174; s.keyText = "F minor"; s.colour = "#33B9A9";
        x.song = *o.create (s);
        NewNode f; f.name = "Breaks"; f.parent = x.song; f.description = "Chopped and full breaks";
        const auto breaks = *o.create (f);
        NewNode sub; sub.name = "Ghost snares"; sub.parent = breaks;
        const auto ghost = *o.create (sub);
        std::vector<ItemRef> refs;
        auto st = x.db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT 12");
        while (st.step()) refs.push_back ({ ItemRef::Kind::sample, st.int64 (0) });
        (void) o.addItems (breaks, refs);
        (void) o.addItems (ghost, { refs[1], refs[2] });
        NewNode c; c.kind = NodeKind::collection; c.name = "Rollers set"; c.parent = x.song;
        if (auto coll = o.create (c)) (void) o.addItems (*coll, { refs[0], refs[3], refs[5] });
        auto icon = importIcon (o, fs::path (SV_SOURCE_DIR) / "tests" / "streams" / "organisation" / "fixtures" / "png" / "rgba8-fixed-paeth.png", x.icons);
        if (icon) (void) o.setIcon (breaks, icon->iconId);
        if (auto builtin = o.builtinIcon ("genre.jungle")) (void) o.setIcon (x.song, *builtin);
        sv::search::SmartQuery q; q.text = "reese"; q.bpmMin = 170; q.bpmMax = 176;
        (void) o.createSmartFolder ("Rolling Reese", x.song, q);
        q.match = sv::search::SmartQuery::Match::any;
        (void) o.createSmartFolder ("Reese or 170-176", x.song, q);
        // Ratings and notes, so the archive carries user metadata the import must report and never apply.
        x.db->prepare ("INSERT INTO sample_user (sample_id, rating, favourite, notes, updated_at) VALUES (?1, 4, 1, 'keep', 'now')"
                       " ON CONFLICT (sample_id) DO UPDATE SET rating = 4, favourite = 1, notes = 'keep'").bind (1, refs[0].id).exec();
        NewNode d; d.kind = NodeKind::group; d.name = "Imported";
        x.destination = *o.create (d);
        (void) o.clearRedo();
        x.base = x.dump();
        return x;
    }();
    return w;
}

json::Value mutateValue (const json::Value& v, int& target, std::mt19937& g, const std::vector<std::string>& strings)
{
    const bool here = target-- == 0;
    if (here)
    {
        switch (g() % 11)
        {
            case 0: return json::Value();
            case 1: return json::Value ((double) (int) (g() % 7) - 1);
            case 2: return json::Value (std::string());
            case 3: return strings.empty() ? json::Value ("x") : json::Value (strings[g() % strings.size()]);
            case 4: return json::Value (v.isNumber() ? v.asNumber() + 1 : 1e300);
            case 5: return json::Value (! v.asBool());
            case 6: if (v.isString() && ! v.asString().empty()) return json::Value (v.asString().substr (0, g() % v.asString().size())); break;
            case 7: return json::Value::array();
            case 8: return json::Value::object();
            case 9: return json::Value ((double) (std::int64_t) g() * (g() % 2 ? 1 : -1));
            default: break;
        }
    }
    if (v.isArray())
    {
        auto out = json::Value::array();
        const auto& items = v.items();
        const std::size_t drop = here && ! items.empty() && g() % 2 ? g() % items.size() : items.size();
        const std::size_t dup = here && ! items.empty() ? g() % items.size() : items.size() + 1;
        for (std::size_t i = 0; i < items.size(); ++i)
        {
            if (i == drop) continue;
            out.push (mutateValue (items[i], target, g, strings));
            if (i == dup) out.push (items[i]);
        }
        return out;
    }
    if (v.isObject())
    {
        auto out = json::Value::object();
        const auto& members = v.members();
        const std::size_t drop = here && ! members.empty() ? g() % members.size() : members.size();
        for (std::size_t i = 0; i < members.size(); ++i)
            if (i != drop) out.set (members[i].first, mutateValue (members[i].second, target, g, strings));
        if (here && g() % 4 == 0) out.set ("unexpected", json::Value (1));
        return out;
    }
    return v;
}

void collectStrings (const json::Value& v, std::vector<std::string>& out)
{
    if (v.isString() && out.size() < 512) out.push_back (v.asString());
    for (auto& i : v.items()) collectStrings (i, out);
    for (auto& [k, m] : v.members()) collectStrings (m, out);
}

std::size_t countValues (const json::Value& v)
{
    std::size_t n = 1;
    for (auto& i : v.items()) n += countValues (i);
    for (auto& [k, m] : v.members()) n += countValues (m);
    return n;
}

json::Value mutateDocument (const json::Value& doc, std::mt19937& g)
{
    std::vector<std::string> strings;
    collectStrings (doc, strings);
    int target = (int) (g() % countValues (doc));
    return mutateValue (doc, target, g, strings);
}

// Rewrites the manifest's file list (sizes and SHA-256 of every other entry) and its checksum, as the
// exporter writes them; `keep` leaves some inconsistencies in so the refusals stay reachable.
void resign (std::vector<zip::Entry>& entries, std::mt19937& g)
{
    auto it = std::find_if (entries.begin(), entries.end(), [] (const zip::Entry& e) { return e.name == "manifest.json"; });
    if (it == entries.end()) return;
    auto manifest = json::parse (it->data);
    if (! manifest || ! manifest->isObject()) return;
    if (g() % 8 != 0)
    {
        auto files = json::Value::array();
        for (auto& e : entries)
        {
            if (e.name == "manifest.json") continue;
            auto f = json::Value::object();
            f.set ("name", e.name);
            f.set ("bytes", (std::int64_t) e.data.size());
            f.set ("sha256", sv::sha256Hex (e.data));
            files.push (std::move (f));
        }
        manifest->set ("files", std::move (files));
    }
    if (g() % 8 != 0)
    {
        auto integrity = json::Value::object();
        integrity.set ("algorithm", "sha256");
        integrity.set ("value", sv::virt::detail::digest (*manifest));
        manifest->set ("integrity", std::move (integrity));
    }
    it->data = json::write (*manifest) + "\n";
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput (const std::uint8_t* data, std::size_t size)
{
    auto& w = world();
    const std::string_view archive (reinterpret_cast<const char*> (data), size);
    auto collection = readCollection (archive);
    if (! collection) return 0;
    auto plan = planCollectionImport (*w.organiser, *collection);
    if (! plan) { if (w.dump() != w.base) broken ("planning changed the organisation"); return 0; }
    if (w.dump() != w.base) broken ("planning changed the organisation");
    CollectionImportOptions io;
    io.parent = w.destination;
    io.acceptUnresolved = true;
    io.iconFolder = w.icons;
    const auto before = w.nodes();
    auto report = importCollection (*w.organiser, *plan, io);
    if (report)
    {
        if (w.nodes() != before + report->nodes) broken ("the import added a different number of nodes than it reported");
        if (! w.organiser->node (report->root)) broken ("the imported root does not exist");
        auto u = w.organiser->undo();
        if (! u) broken ("undo of an import failed: " + u.error().message);
        (void) w.organiser->clearRedo();
    }
    if (w.dump() != w.base) broken ("the organisation changed");
    return 0;
}

extern "C" std::size_t LLVMFuzzerCustomMutator (std::uint8_t* data, std::size_t size, std::size_t maxSize, unsigned int seed)
{
    std::mt19937 g (seed);
    auto fallback = [&]() -> std::size_t { return LLVMFuzzerMutate ? LLVMFuzzerMutate (data, size, maxSize) : 0; };
    if (g() % 4 == 0) return fallback();                       // byte-level changes keep the container checks covered
    auto entries = zip::read (std::string_view (reinterpret_cast<const char*> (data), size));
    if (! entries || entries->empty()) return fallback();
    auto& pick = (*entries)[g() % entries->size()];
    if (pick.name.size() > 5 && pick.name.compare (pick.name.size() - 5, 5, ".json") == 0)
    {
        auto doc = json::parse (pick.data);
        if (! doc) return fallback();
        pick.data = json::write (mutateDocument (*doc, g)) + "\n";
    }
    else if (! pick.data.empty())
    {
        // An icon: change one byte (the import re-validates and re-encodes it, Review 02).
        pick.data[g() % pick.data.size()] = (char) g();
    }
    if (g() % 16 == 0) entries->push_back ({ "icons/" + std::string (64, 'a') + ".png", "x" });
    if (g() % 16 == 0 && entries->size() > 1) entries->erase (entries->begin() + (std::ptrdiff_t) (1 + g() % (entries->size() - 1)));
    resign (*entries, g);
    const auto out = zip::write (*entries);
    if (out.size() > maxSize) return fallback();
    std::memcpy (data, out.data(), out.size());
    return out.size();
}

// The seed inputs: the song project exported with and without its custom icon and user metadata.
extern "C" int SvFuzzWriteSeeds (const char* dir)
{
    auto& w = world();
    fs::create_directories (dir);
    int n = 0;
    for (bool full : { true, false })
    {
        CollectionExportOptions eo;
        eo.iconFolder = w.icons;
        eo.embedCustomIcons = full;
        eo.includeUserMetadata = full;
        auto bytes = exportCollection (*w.organiser, w.song, eo);
        if (! bytes) { std::fprintf (stderr, "seed: %s\n", bytes.error().message.c_str()); return n; }
        std::ofstream (fs::path (dir) / (full ? "seed-full.svcollection" : "seed-plain.svcollection"), std::ios::binary) << *bytes;
        ++n;
    }
    return n;
}

// Under libFuzzer: SV_FUZZ_WRITE_SEEDS=DIR writes the seeds before fuzzing starts.
extern "C" int LLVMFuzzerInitialize (int*, char***)
{
    if (const char* dir = std::getenv ("SV_FUZZ_WRITE_SEEDS")) std::printf ("wrote %d seeds to %s\n", SvFuzzWriteSeeds (dir), dir);
    return 0;
}
