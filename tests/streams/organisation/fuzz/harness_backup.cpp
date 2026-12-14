// libFuzzer harness (Stream B, Review 02 / E-115): organisation backup import (C7). Each input is read as a
// backup file (readBackup); when accepted it is planned against a small organisation (planRestore) and
// restored as a new group (restore, the D-37 default); a restore that succeeded must then undo, leaving
// the organisation exactly as it was. Builds with libFuzzer (SV_ORG_LIBFUZZER) or the in-house driver.
// LLVMFuzzerCustomMutator edits parsed JSON values and recomputes the integrity member, so mutations
// reach the structure checks, the planning and the restore instead of stopping at the checksum.
#include "sv/virtual/Backup.h"
#include "sv/virtual/Icons.h"
#include "sv/virtual/Organiser.h"
#include "sv/db/Database.h"
#include "sv/core/Json.h"
#include "Synthetic.h"
#include "Internal.h"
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
    std::string base;          // the organisation tables as they must be after every input

    std::string dump()
    {
        std::string out;
        for (const char* t : { "collection_nodes", "collection_items", "saved_queries", "icons", "collection_pending_items" })
        {
            auto st = db->prepare (std::string ("SELECT count(*), COALESCE(max(rowid), 0) FROM ") + t);
            st.step();
            out += std::string (t) + ":" + std::to_string (st.int64 (0)) + ";";
        }
        out += db->scalarText ("SELECT group_concat(id || name || COALESCE(parent_id, '') || sort_key || collapsed, ',') FROM collection_nodes");
        out += db->scalarText ("SELECT group_concat(node_id || COALESCE(sample_id, '') || sort_key, ',') FROM collection_items");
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
        svault::generateRows (*x.db, 60, 7);
        x.organiser = std::make_unique<Organiser> (*x.db);
        x.icons = fs::temp_directory_path() / ("sv-fuzz-icons-" + std::to_string ((long long) ::getpid()));
        auto& o = *x.organiser;
        NewNode g; g.kind = NodeKind::group; g.name = "My projects";
        const auto group = *o.create (g);
        NewNode s; s.kind = NodeKind::songProject; s.name = "Dark Jungle Track 001"; s.parent = group; s.tempoBpm = 174; s.keyText = "F minor"; s.colour = "#33B9A9";
        const auto song = *o.create (s);
        NewNode f; f.name = "Breaks"; f.parent = song;
        const auto breaks = *o.create (f);
        std::vector<ItemRef> refs;
        auto st = x.db->prepare ("SELECT id FROM sample_files ORDER BY id LIMIT 12");
        while (st.step()) refs.push_back ({ ItemRef::Kind::sample, st.int64 (0) });
        (void) o.addItems (breaks, refs);
        NewNode c; c.kind = NodeKind::collection; c.name = "Rollers set"; c.parent = group;
        if (auto coll = o.create (c)) (void) o.addItems (*coll, { refs[0], refs[3] });
        auto icon = importIcon (o, fs::path (SV_SOURCE_DIR) / "tests" / "streams" / "organisation" / "fixtures" / "png" / "rgba8-fixed-paeth.png", x.icons);
        if (icon) (void) o.setIcon (breaks, icon->iconId);
        sv::search::SmartQuery q; q.text = "reese"; q.bpmMin = 170; q.bpmMax = 176;
        (void) o.createSmartFolder ("Rolling Reese", group, q);
        q.match = sv::search::SmartQuery::Match::any;
        (void) o.saveSearch ("Any reese or tempo", q);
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
        switch (g() % 10)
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
} // namespace

extern "C" int LLVMFuzzerTestOneInput (const std::uint8_t* data, std::size_t size)
{
    auto& w = world();
    const std::string text (reinterpret_cast<const char*> (data), size);
    auto backup = readBackup (text);
    if (! backup) return 0;
    auto plan = planRestore (*w.organiser, *backup);
    if (! plan) return 0;
    RestoreOptions ro;
    ro.iconFolder = w.icons;
    ro.acceptUnresolved = true;
    auto report = restore (*w.organiser, *plan, ro);
    if (report)
    {
        if (! report->undoable) broken ("a small restore was not undoable");
        auto u = w.organiser->undo();
        if (! u) broken ("undo of a restore failed: " + u.error().message);
        (void) w.organiser->clearRedo();
    }
    if (w.dump() != w.base) broken ("the organisation changed");
    return 0;
}

extern "C" std::size_t LLVMFuzzerCustomMutator (std::uint8_t* data, std::size_t size, std::size_t maxSize, unsigned int seed)
{
    std::mt19937 g (seed);
    // Not JSON (or one time in four): libFuzzer's own byte mutations; the in-house driver, which has no
    // LLVMFuzzerMutate, mutates bytes itself when this returns 0.
    auto fallback = [&]() -> std::size_t { return LLVMFuzzerMutate ? LLVMFuzzerMutate (data, size, maxSize) : 0; };
    if (g() % 4 == 0) return fallback();
    auto doc = json::parse (std::string_view (reinterpret_cast<const char*> (data), size));
    if (! doc || ! doc->isObject()) return fallback();
    std::vector<std::string> strings;
    collectStrings (*doc, strings);
    int target = (int) (g() % countValues (*doc));
    auto mutated = mutateValue (*doc, target, g, strings);
    if (mutated.isObject() && g() % 8 != 0)
    {
        auto integrity = json::Value::object();
        integrity.set ("algorithm", sv::contracts::backupIntegrityAlgorithm);
        integrity.set ("value", sv::virt::detail::digest (mutated));
        mutated.set (sv::contracts::backupIntegrityMember, std::move (integrity));
    }
    const auto out = json::write (mutated);
    if (out.size() > maxSize) return fallback();
    std::memcpy (data, out.data(), out.size());
    return out.size();
}

// The seed inputs: backups of the organisation above (with and without embedded icons).
extern "C" int SvFuzzWriteSeeds (const char* dir)
{
    auto& w = world();
    int n = 0;
    for (bool icons : { true, false })
    {
        BackupOptions bo;
        bo.iconFolder = w.icons;
        bo.embedCustomIcons = icons;
        auto doc = makeBackup (*w.organiser, bo);
        if (! doc) return n;
        std::ofstream (fs::path (dir) / (icons ? "seed-with-icons.json" : "seed-without-icons.json"), std::ios::binary) << backupText (*doc);
        ++n;
    }
    return n;
}

// Under libFuzzer: SV_FUZZ_WRITE_SEEDS=DIR writes the seeds before fuzzing starts.
extern "C" int LLVMFuzzerInitialize (int*, char***)
{
    if (const char* dir = std::getenv ("SV_FUZZ_WRITE_SEEDS")) { fs::create_directories (dir); std::printf ("wrote %d seeds to %s\n", SvFuzzWriteSeeds (dir), dir); }
    return 0;
}
