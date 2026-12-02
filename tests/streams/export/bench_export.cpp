// Phase 2 exit measurement (roadmap: "export of 1,000 originals as ZIP and folder with manifest, collision
// handling and failure injection ... reported correctly"). Generates 1,000 synthetic originals, exports
// them to a folder and to a ZIP several times, checks the results, and prints the timings. Not a ctest:
//   sv_export_bench [work folder] [runs]
// Timings depend on the machine and on what else runs on it; the caller records the machine with them.
#include "ExportTestSupport.h"

#include "sv/core/Json.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <random>

using namespace svtest::exp;

namespace {

double secondsSince (std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
}

std::string fileHash (const fs::path& p)
{
    const auto b = readBytes (p);
    return sv::xxh3_128 (b.data(), b.size()).hex();
}

std::map<std::string, std::string> hashTree (const fs::path& root)
{
    std::map<std::string, std::string> out;
    for (auto& e : fs::recursive_directory_iterator (root))
        if (e.is_regular_file()) out[sv::relativeUtf8 (e.path(), root)] = fileHash (e.path());
    return out;
}

struct Stats { double min = 0, median = 0, max = 0; };
Stats stats (std::vector<double> v)
{
    std::sort (v.begin(), v.end());
    return { v.front(), v[v.size() / 2], v.back() };
}

} // namespace

int main (int argc, char** argv)
{
    const fs::path work = argc > 1 ? fs::path (argv[1]) : fs::temp_directory_path() / ("sv-export-bench-" + sv::newUuid());
    const int runs = argc > 2 ? std::max (1, std::atoi (argv[2])) : 3;
    const fs::path lib = work / "library";
    fs::create_directories (work);

    // ---- 1,000 synthetic originals in 10 folders of 100 ----
    const char* categories[] = { "Kicks", "Snares", "Hats", "Bass", "Pads", "FX", "Loops", "Breaks", "Vocals", "Perc" };
    MockTree tree;
    MockCatalogue cat;
    const auto root = tree.add ("Bench Pack", {}, NodeKind::packProject);
    std::mt19937 rng (2026);
    std::uniform_real_distribution<double> dur (0.1, 2.0), freq (40.0, 4000.0);
    auto t0 = std::chrono::steady_clock::now();
    std::int64_t id = 0;
    std::uint64_t sourceBytes = 0;
    int collisionsPlanted = 0;
    for (const char* c : categories)
    {
        const auto node = tree.add (c, root);
        for (int i = 1; i <= 100; ++i)
        {
            ++id;
            const int rate = rng() % 5 == 0 ? 48000 : 44100;
            const int channels = rng() % 2 == 0 ? 1 : 2;
            const int bits = rng() % 5 < 3 ? 16 : 24;
            const double seconds = dur (rng);
            std::vector<float> mono;
            switch (rng() % 3)
            {
                case 0: mono = svtest::sine (freq (rng), 0.7, seconds, rate); break;
                case 1: mono = svtest::saw (freq (rng), 0.5, seconds, rate); break;
                default: mono = svtest::noise (0.4, seconds, rate, (unsigned) id); break;
            }
            std::vector<float> data;
            if (channels == 1) data = mono;
            else { data.reserve (mono.size() * 2); for (float x : mono) { data.push_back (x); data.push_back (x * 0.9f); } }
            char file[64];
            std::snprintf (file, sizeof file, "%s_%03d.wav", c, i);
            auto info = makeOriginal (id, lib / c / file, data, rate, channels, bits);
            // Every 20th item takes the previous item's name: 50 planted name collisions in total.
            char name[64];
            std::snprintf (name, sizeof name, "%s %03d", c, (i % 20 == 0) ? i - 1 : i);
            info.name = name;
            if (i % 20 == 0) ++collisionsPlanted;
            sourceBytes += info.bytes;
            tree.addItem (node, cat.add (info));
        }
    }
    const double generateSeconds = secondsSince (t0);
    // Two catalogue rows point at missing files (an offline drive): reported per item, the job continues.
    cat.at ({ ItemRef::Kind::sample, 7 }).sourcePath = lib / "offline" / "missing-1.wav";
    cat.at ({ ItemRef::Kind::sample, 507 }).sourcePath = lib / "offline" / "missing-2.wav";

    t0 = std::chrono::steady_clock::now();
    const auto sourcesBefore = hashTree (lib);
    const double hashSeconds = secondsSince (t0);

    ExportSettings settings;
    settings.pack.name = "Bench Pack";
    std::vector<double> planTimes;
    ExportPlan plan;
    for (int r = 0; r < runs; ++r)
    {
        t0 = std::chrono::steady_clock::now();
        auto p = planExport (tree, cat, root, settings);
        planTimes.push_back (secondsSince (t0));
        if (! p.ok()) { std::cerr << "plan failed: " << p.error().message << "\n"; return 1; }
        plan = *p;
    }
    std::size_t renamed = 0;
    for (const auto& i : plan.issues) if (i.code == "collision-renamed") ++renamed;

    auto fsys = makeRealExportFs();
    CopyItemSource src (*fsys);
    bool ok = true;
    auto check = [&] (bool c, const std::string& what) { if (! c) { ok = false; std::cerr << "CHECK FAILED: " << what << "\n"; } };

    auto request = [&] (const fs::path& dest, TargetKind kind)
    {
        ExportRequest q;
        q.destinationParent = dest;
        q.kind = kind;
        q.guard.libraryRoots = { lib };
        q.jobId = sv::newUuid();
        q.createdAt = sv::nowIso();
        q.appVersion = "bench";
        return q;
    };

    std::vector<double> folderTimes, zipTimes;
    std::uint64_t folderBytes = 0, zipBytes = 0;
    for (int r = 0; r < runs; ++r)
    {
        for (auto kind : { TargetKind::folder, TargetKind::zip })
        {
            const auto dest = work / ("out-" + std::to_string (r) + (kind == TargetKind::zip ? "-zip" : "-folder"));
            fs::create_directories (dest);
            t0 = std::chrono::steady_clock::now();
            const auto rep = runExport (plan, request (dest, kind), *fsys, src);
            const double s = secondsSince (t0);
            (kind == TargetKind::zip ? zipTimes : folderTimes).push_back (s);
            check (rep.state == JobState::completedWithErrors, "job state completed_with_errors");
            check (rep.count (ItemState::done) == 998, "998 items done (got " + std::to_string (rep.count (ItemState::done)) + ")");
            check (rep.count (ItemState::failed) == 2, "2 items failed");
            check (rep.items[6].code == errc::sourceMissing && rep.items[506].code == errc::sourceMissing, "the two missing sources reported");
            auto m = sv::json::parse (rep.manifestJson);
            check (m && (*m)["items"].items().size() == 1000 && (*m)["summary"]["done"].asNumber() == 998, "manifest lists 1,000 items, 998 done");
            if (kind == TargetKind::folder)
            {
                std::size_t files = 0;
                std::uint64_t bytes = 0;
                for (auto& e : fs::recursive_directory_iterator (rep.target)) if (e.is_regular_file()) { ++files; bytes += e.file_size(); }
                check (files == 999, "998 audio files and the manifest");
                folderBytes = bytes;
                if (r == 0)
                    for (const auto& p : plan.items)
                        if (rep.items[p.index].state == ItemState::done)
                            check (sv::contracts::hashText (fileHash (rep.target / sv::utf8ToPath (p.relativePath))) == p.info.sourceContentHash, "output equals source: " + p.relativePath);
            }
            else
            {
                zipBytes = fs::file_size (rep.target);
                const std::string python = SV_PYTHON3;
                if (! python.empty() && r == 0)
                {
                    const std::string cmd = "\"" + python + "\" -I -c \"import sys, zipfile; z = zipfile.ZipFile(sys.argv[1]); "
                                            "bad = z.testzip(); n = len(z.namelist()); print('zipfile: entries', n, 'testzip', bad); "
                                            "sys.exit(0 if bad is None and n == 1010 else 1)\" \"" + sv::pathToUtf8 (rep.target) + "\"";
                    check (std::system (cmd.c_str()) == 0, "Python zipfile reads the archive: 1,010 entries (root, 10 folders, 998 files, manifest), all CRCs good");
                }
            }
            fs::remove_all (dest);
        }
    }

    // Failure injection at this size: disk full half-way, and a cancellation after 500 files.
    double diskFullSeconds = 0, cancelSeconds = 0;
    {
        const auto dest = work / "out-diskfull";
        fs::create_directories (dest);
        FaultFs faulty;
        faulty.faults().diskFullAfterBytes = sourceBytes / 2;
        CopyItemSource fsrc (faulty);
        t0 = std::chrono::steady_clock::now();
        const auto rep = runExport (plan, request (dest, TargetKind::folder), faulty, fsrc);
        diskFullSeconds = secondsSince (t0);
        check (rep.state == JobState::failed && rep.destinationError.code == errc::diskFull, "disk full: job failed with disk_full");
        check (listNames (dest).empty(), "disk full: nothing left in the destination");
        fs::remove_all (dest);
    }
    {
        const auto dest = work / "out-cancel";
        fs::create_directories (dest);
        CancelToken cancel;
        int created = 0;
        FaultFs faulty;
        faulty.faults().onCreateFile = [&] (const fs::path&) { if (++created == 501) cancel.cancel(); };
        CopyItemSource fsrc (faulty);
        auto q = request (dest, TargetKind::folder);   // counts file creations: the marker, then one per item
        q.cancel = &cancel;
        t0 = std::chrono::steady_clock::now();
        const auto rep = runExport (plan, q, faulty, fsrc);
        cancelSeconds = secondsSince (t0);
        (void) created;
        check (rep.state == JobState::cancelled, "cancel: job cancelled");
        check (listNames (dest).empty(), "cancel: nothing left in the destination");
        fs::remove_all (dest);
    }

    check (hashTree (lib) == sourcesBefore, "every source file unchanged (xxh3-128 before and after)");

    const auto pl = stats (planTimes), fo = stats (folderTimes), zi = stats (zipTimes);
    const double mb = (double) sourceBytes / 1e6;
    std::printf ("sources: 1000 files (%d planted collisions, 2 missing), %.1f MB, generated in %.1f s, hashed in %.2f s\n",
                 collisionsPlanted, mb, generateSeconds, hashSeconds);
    std::printf ("plan: %zu items, %zu collisions renamed; min %.3f / median %.3f / max %.3f s over %d runs\n",
                 plan.items.size(), renamed, pl.min, pl.median, pl.max, runs);
    std::printf ("folder export: min %.2f / median %.2f / max %.2f s (%.0f MB/s at the median), %.1f MB written\n",
                 fo.min, fo.median, fo.max, (double) folderBytes / 1e6 / fo.median, (double) folderBytes / 1e6);
    std::printf ("zip export:    min %.2f / median %.2f / max %.2f s (%.0f MB/s at the median), %.1f MB archive\n",
                 zi.min, zi.median, zi.max, (double) zipBytes / 1e6 / zi.median, (double) zipBytes / 1e6);
    std::printf ("disk full injected half-way: %.2f s to fail and clean up; cancel after 500 files (folder): %.2f s\n", diskFullSeconds, cancelSeconds);
    std::printf ("result: %s\n", ok ? "all checks passed" : "CHECKS FAILED");
    fs::remove_all (work);
    return ok ? 0 : 1;
}
