// Stream B performance harness (not a test: it asserts nothing and has no thresholds). It measures
// Organiser operations, smart-folder evaluation through C3, and backup/restore of a large organisation
// on synthetic catalogues of 10,000 and 100,000 rows, and prints the machine it ran on. Numbers are
// sandbox measurements for planning, not claims about the reference Mac.
//
//   sv_bench_organisation [--rows 10000,100000] [--runs 30] [--commit <sha>] [--json <file>]
#include "OrgSupport.h"
#include "sv/virtual/Backup.h"
#include "sv/virtual/Collection.h"
#include "sv/virtual/CollectionStore.h"
#include "sv/virtual/Organiser.h"
#include "sv/library/Library.h"
#include "sv/search/Search.h"
#include "sv/search/SmartQuery.h"
#include "sv/core/Json.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>

using namespace sv::virt;
namespace fs = std::filesystem;

#ifndef SV_BUILD_TYPE
#define SV_BUILD_TYPE "unknown"
#endif

namespace {
struct Stat { std::string name; int rows = 0; int runs = 0; double p50 = 0, p95 = 0, max = 0; std::string note; };
std::vector<Stat> results;

double percentile (std::vector<double> v, double p)
{
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    const double idx = p * (double) (v.size() - 1);
    const auto lo = (std::size_t) idx;
    const auto hi = std::min (v.size() - 1, lo + 1);
    return v[lo] + (v[hi] - v[lo]) * (idx - (double) lo);
}

double ms (const std::function<void()>& f)
{
    const auto t0 = std::chrono::steady_clock::now();
    f();
    return std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
}

void record (const std::string& name, int rows, std::vector<double> t, std::string note = {})
{
    Stat s;
    s.name = name; s.rows = rows; s.runs = (int) t.size(); s.note = std::move (note);
    s.p50 = percentile (t, 0.5); s.p95 = percentile (t, 0.95); s.max = t.empty() ? 0 : *std::max_element (t.begin(), t.end());
    std::printf ("| %-58s | %7d | %4d | %10.3f | %10.3f | %10.3f | %s\n", s.name.c_str(), rows, s.runs, s.p50, s.p95, s.max, s.note.c_str());
    std::fflush (stdout);
    results.push_back (std::move (s));
}

template <typename T> T must (sv::virt::Result<T> r, const char* what)
{
    if (! r) { std::fprintf (stderr, "%s failed: %s\n", what, r.error().message.c_str()); std::exit (2); }
    return std::move (r).value();
}
void must (sv::virt::Result<void> r, const char* what)
{
    if (! r) { std::fprintf (stderr, "%s failed: %s\n", what, r.error().message.c_str()); std::exit (2); }
}

// The compiler that built this, portably (MSVC has no __VERSION__).
std::string compilerName()
{
#if defined (_MSC_VER)
    return "MSVC " + std::to_string (_MSC_FULL_VER);
#elif defined (__clang__)
    return std::string ("clang ") + __clang_version__;
#elif defined (__GNUC__)
    return std::string ("GCC ") + __VERSION__;
#else
    return "unknown compiler";
#endif
}

std::string firstLine (const char* file, const char* key)
{
    std::ifstream in (file);
    std::string line;
    while (std::getline (in, line)) if (line.rfind (key, 0) == 0) return line;
    return {};
}

void bench (int rows, int runs, const fs::path& work)
{
    const auto dbFile = work / ("bench-" + std::to_string (rows) + ".sqlite");
    fs::remove (dbFile);
    std::unique_ptr<sv::db::Database> db;
    double setup = ms ([&] {
        db = sv::db::openLibraryDatabase (dbFile);
        orgtest::applyProposed (*db);
        svault::generateRows (*db, rows, 11);
    });
    record ("setup: synthetic catalogue (not an organisation operation)", rows, { setup });
    Organiser o (*db);
    const auto vocab = sv::library::Vocabulary::load (*db);
    auto store = makeDatabaseStore (*db, vocab);
    std::vector<std::int64_t> samples;
    { auto st = db->prepare ("SELECT id FROM sample_files ORDER BY id"); while (st.step()) samples.push_back (st.int64 (0)); }

    // A large organisation: groups x projects x folders, 50 items per folder (rows / 2 items in all).
    const int folders = rows / 100, perFolder = 50;
    std::vector<NodeId> leafs;
    double build = ms ([&] {
        const int groups = std::max (1, folders / 100);
        std::size_t next = 0;
        for (int gi = 0; gi < groups && (int) leafs.size() < folders; ++gi)
        {
            NewNode g; g.kind = NodeKind::group; g.name = "Group " + std::to_string (gi);
            const auto group = must (o.create (g), "create group");
            for (int p = 0; p < 10 && (int) leafs.size() < folders; ++p)
            {
                NewNode pr; pr.kind = NodeKind::songProject; pr.name = "Project " + std::to_string (p); pr.parent = group;
                const auto project = must (o.create (pr), "create project");
                for (int f = 0; f < 10 && (int) leafs.size() < folders; ++f)
                {
                    NewNode fo; fo.name = "Folder " + std::to_string (f); fo.parent = project;
                    const auto folder = must (o.create (fo), "create folder");
                    std::vector<ItemRef> refs;
                    for (int k = 0; k < perFolder; ++k) refs.push_back ({ ItemRef::Kind::sample, samples[next++ % samples.size()] });
                    must (o.addItems (folder, refs), "add items");
                    leafs.push_back (folder);
                }
            }
        }
    });
    record ("setup: build organisation (" + std::to_string (folders) + " folders, " + std::to_string (folders * perFolder) + " items)", rows, { build });
    std::printf ("|   journal after setup: %lld rows, %lld bytes\n", (long long) db->scalarInt ("SELECT count(*) FROM command_journal"),
                 (long long) db->scalarInt ("SELECT COALESCE(sum(length(payload_json)), 0) FROM command_journal"));

    const auto parent = *o.node (leafs[0])->parent;
    const auto other = *o.node (leafs.back())->parent;
    std::vector<double> t;
    auto loop = [&] (const std::string& name, const std::function<void (int)>& op, const std::function<void (int)>& after = {})
    {
        t.clear();
        for (int i = 0; i < runs; ++i) { t.push_back (ms ([&] { op (i); })); if (after) after (i); }
        record (name, rows, t);
    };
    loop ("create folder (end of 10 siblings)", [&] (int i) { NewNode n; n.name = "New " + std::to_string (i); n.parent = parent; must (o.create (n), "create"); },
          [&] (int) { must (o.undo(), "undo"); });
    loop ("create folder at position 0", [&] (int i) { NewNode n; n.name = "Front " + std::to_string (i); n.parent = parent; n.position = 0; must (o.create (n), "create"); },
          [&] (int) { must (o.undo(), "undo"); });
    loop ("rename", [&] (int i) { must (o.rename (leafs[1], "Renamed " + std::to_string (i)), "rename"); });
    loop ("set colour", [&] (int i) { must (o.setColour (leafs[1], i % 2 ? "#33B9A9" : "#F2AE45"), "colour"); });
    loop ("collapse / expand", [&] (int i) { must (o.setCollapsed (leafs[1], i % 2 == 0), "collapse"); });
    loop ("reorder within 10 siblings", [&] (int i) { must (o.move (leafs[2], parent, (std::size_t) (i % 10)), "reorder"); });
    loop ("move folder (50 items) to another project", [&] (int i) { must (o.move (leafs[3], i % 2 ? parent : other, std::nullopt), "move"); });
    loop ("add 1 item", [&] (int i) { must (o.addItems (leafs[4], { { ItemRef::Kind::sample, samples[(std::size_t) (rows - 1 - i)] } }), "add"); },
          [&] (int) { must (o.undo(), "undo"); });
    loop ("add 100 items", [&] (int i) {
        std::vector<ItemRef> refs;
        for (int k = 0; k < 100; ++k) refs.push_back ({ ItemRef::Kind::sample, samples[(std::size_t) ((rows / 2 + i * 100 + k) % rows)] });
        must (o.addItems (leafs[5], refs), "add 100"); }, [&] (int) { must (o.undo(), "undo"); });
    loop ("move 10 items to another folder", [&] (int) {
        auto items = must (o.items (leafs[6]), "items");
        std::vector<std::int64_t> ids;
        for (int k = 0; k < 10; ++k) ids.push_back (items[(std::size_t) k].itemId);
        must (o.moveItems (ids, leafs[7], std::nullopt), "move items"); }, [&] (int) { must (o.undo(), "undo"); });
    loop ("delete folder with 50 items", [&] (int) { must (o.remove (leafs[8]), "remove"); }, [&] (int) { must (o.undo(), "undo"); });
    must (o.remove (leafs[8]), "remove");
    loop ("undo of deleting a folder with 50 items", [&] (int) { must (o.undo(), "undo"); }, [&] (int) { must (o.redo(), "redo"); });
    // Leave the folder in place again (the last loop ended with it deleted).
    must (o.undo(), "undo");
    loop ("undo of a rename", [&] (int i) { if (i == 0) must (o.rename (leafs[9], "U"), "rename"); must (o.undo(), "undo"); }, [&] (int) { must (o.redo(), "redo"); });
    loop ("children() of a 10-child node", [&] (int) { must (o.children (parent), "children"); });
    loop ("C3 items() of a 50-item folder", [&] (int) { must (store->items (leafs[10]), "items"); });

    // Smart folders through C3: the standard benchmark queries.
    NewNode sg; sg.kind = NodeKind::group; sg.name = "Smart";
    const auto smartGroup = must (o.create (sg), "group");
    for (auto& c : sv::search::standardBenchmarkCases())
    {
        sv::search::SmartQuery q;
        q.text = c.text; q.durationMaxMs = c.durationMaxMs; q.favouritesOnly = c.favouritesOnly;
        const auto node = must (o.createSmartFolder (c.name, smartGroup, q), "smart folder");
        std::size_t n = 0;
        t.clear();
        for (int i = 0; i < std::max (3, runs / 3); ++i) t.push_back (ms ([&] { n = must (store->items (node), "evaluate").size(); }));
        record ("smart folder via C3: " + c.name, rows, t, std::to_string (n) + " results");
    }

    // Backup and restore of the whole organisation.
    BackupOptions bo;
    sv::json::Value doc;
    std::string text;
    record ("backup: makeBackup", rows, { ms ([&] { doc = must (makeBackup (o, bo), "backup"); }) });
    { const double tm = ms ([&] { text = backupText (doc); }); record ("backup: write text", rows, { tm }, std::to_string (text.size() / 1024) + " KiB"); }
    VerifiedBackup vb;
    record ("backup: readBackup (parse, checksum, structure)", rows, { ms ([&] { vb = must (readBackup (text), "read"); }) });
    RestorePlan plan;
    { const double tm = ms ([&] { plan = must (planRestore (o, vb), "plan"); }); record ("restore: planRestore (match every item)", rows, { tm }, std::to_string (plan.items.size()) + " items"); }
    RestoreOptions ro;
    ro.mode = RestoreMode::replace; ro.confirmReplace = true; ro.safetyBackup = work / ("bench-safety-" + std::to_string (rows) + ".json");
    record ("restore: replace (safety backup first, then one undo step)", rows, { ms ([&] { must (restore (o, plan, ro), "restore"); }) });
    if (o.lastStepUndoable())
    {
        std::printf ("|   journal entry for the restore: %lld bytes\n",
                     (long long) db->scalarInt ("SELECT length(payload_json) FROM command_journal ORDER BY id DESC LIMIT 1"));
        record ("restore: undo", rows, { ms ([&] { must (o.undo(), "undo restore"); }) });
        record ("restore: redo", rows, { ms ([&] { must (o.redo(), "redo restore"); }) });
    }
    else std::printf ("|   the restore was larger than the undo step bound (%zu bytes): no undo step, recoverable from the safety backup\n", undoStepByteLimit);

    // A portable collection of one project.
    const auto proj = (*o.children ((*o.children (std::nullopt))[0]))[0];
    std::string archive;
    { const double tm = ms ([&] { archive = must (exportCollection (o, proj, CollectionExportOptions {}), "export"); });
      record ("collection: export one project (10 folders, 500 items)", rows, { tm }, std::to_string (archive.size() / 1024) + " KiB"); }
    VerifiedCollection vc;
    record ("collection: read and check", rows, { ms ([&] { vc = must (readCollection (archive), "read"); }) });
    CollectionImportPlan cp;
    record ("collection: plan import", rows, { ms ([&] { cp = must (planCollectionImport (o, vc), "plan"); }) });
    record ("collection: import", rows, { ms ([&] { must (importCollection (o, cp, CollectionImportOptions {}), "import"); }) });
    db.reset();
    fs::remove (dbFile);
    fs::remove (fs::path (dbFile.string() + "-wal"));
    fs::remove (fs::path (dbFile.string() + "-shm"));
}
} // namespace

int main (int argc, char** argv)
{
    std::vector<int> rowCounts { 10000, 100000 };
    int runs = 30;
    std::string commit = "unknown", jsonOut;
    for (int i = 1; i + 1 < argc; i += 2)
    {
        const std::string a = argv[i], v = argv[i + 1];
        if (a == "--rows") { rowCounts.clear(); for (auto& p : sv::split (v, ',')) rowCounts.push_back (std::stoi (p)); }
        else if (a == "--runs") runs = std::stoi (v);
        else if (a == "--commit") commit = v;
        else if (a == "--json") jsonOut = v;
    }
    std::printf ("Stream B organisation benchmark\n");
    std::printf ("- commit: %s\n- build: %s, compiler %s\n", commit.c_str(), SV_BUILD_TYPE, compilerName().c_str());
    std::printf ("- machine: %s; %u hardware threads; %s\n", firstLine ("/proc/cpuinfo", "model name").c_str(), std::thread::hardware_concurrency(),
                 firstLine ("/proc/meminfo", "MemTotal").c_str());
    std::printf ("- load average at start: %s\n", [] { std::ifstream in ("/proc/loadavg"); std::string s; std::getline (in, s); return s; }().c_str());
    { auto db = sv::db::Database::openInMemory(); std::printf ("- SQLite %s; database file in %s (WAL)\n", db->sqliteVersion().c_str(), fs::temp_directory_path().string().c_str()); }
    std::printf ("- times in ms; p50/p95/max over the runs shown; one run = a single measurement\n\n");
    std::printf ("| %-58s | %7s | %4s | %10s | %10s | %10s | note\n", "operation", "rows", "runs", "p50 ms", "p95 ms", "max ms");
    svtest::TempDir work;
    for (int rows : rowCounts) bench (rows, runs, work.path);
    std::printf ("\n- load average at end: %s\n", [] { std::ifstream in ("/proc/loadavg"); std::string s; std::getline (in, s); return s; }().c_str());
    if (! jsonOut.empty())
    {
        auto a = sv::json::Value::array();
        for (auto& s : results)
        {
            auto o = sv::json::Value::object();
            o.set ("operation", s.name); o.set ("rows", s.rows); o.set ("runs", s.runs);
            o.set ("p50Ms", s.p50); o.set ("p95Ms", s.p95); o.set ("maxMs", s.max); o.set ("note", s.note);
            a.push (std::move (o));
        }
        auto doc = sv::json::Value::object();
        doc.set ("commit", commit); doc.set ("results", a);
        std::ofstream (jsonOut) << sv::json::write (doc) << "\n";
    }
    return 0;
}
