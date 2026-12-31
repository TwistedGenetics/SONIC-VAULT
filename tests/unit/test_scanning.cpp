// Round 5: repeated scans (SV-R25) and scan statistics (SV-R27).
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "LockTiming.h"
#include "sv/db/Database.h"
#include "sv/library/Changes.h"
#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/audio_io/AudioReader.h"
#include <functional>
#include "sv/library/ml_Suggestions.h"
#include <atomic>
#include <chrono>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <vector>

using namespace svtest;
namespace lib = sv::library;
using sv::platform::FileEvent;

namespace {
void writeBytes (const fs::path& p, const std::string& bytes)
{
    fs::create_directories (p.parent_path());
    std::ofstream (p, std::ios::binary).write (bytes.data(), (std::streamsize) bytes.size());
}
FileEvent ev (const fs::path& p, std::uint32_t flags) { return { sv::pathToUtf8 (p), flags }; }

struct Scan
{
    std::int64_t analysed, failed, skipped, failedUnchanged, bytes, queued;
    double analysisSeconds, wallSeconds;
};
Scan scan (const fs::path& dbFile, bool full = false, int threads = 2)
{
    lib::ScanOptions o; o.threads = (std::size_t) threads; o.full = full; o.reason = "test";
    lib::Scanner s (dbFile, o);
    s.start(); s.wait();
    REQUIRE (s.lastError().empty());
    const auto& p = s.progress();
    return { p.analysed.load(), p.failed.load(), p.skipped.load(), p.failedUnchanged.load(), p.bytes.load(), p.queued.load(),
             p.analysisSeconds.load(), p.finishedAt.load() - p.startedAt.load() };
}
} // namespace

TEST_CASE ("Filesystem notifications that cannot change the catalogue are ignored (SV-R25)", "[scan][watch]")
{
    TempDir t;
    const fs::path root = t.path / "Samples";
    const std::vector<fs::path> roots { root };
    using R = lib::EventRelevance;
    const auto file = FileEvent::isFile, dir = FileEvent::isDirectory;
    // Noise the scanner never reads.
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / ".DS_Store", file | FileEvent::contentModified)) == R::ignored);
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / "._kick.wav", file | FileEvent::created)) == R::ignored);
    CHECK (lib::classifyEvent (roots, ev (root / ".Spotlight-V100" / "Store-V2" / "x" / "live.0.indexHead", file | FileEvent::contentModified)) == R::ignored);
    CHECK (lib::classifyEvent (roots, ev (root / ".fseventsd" / "0000001", file | FileEvent::created)) == R::ignored);
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / "kick.asd", file | FileEvent::created)) == R::ignored);       // DAW analysis file
    CHECK (lib::classifyEvent (roots, ev (root / "notes.txt", file | FileEvent::contentModified)) == R::ignored);
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / "kick.wav", file | FileEvent::attributesModified)) == R::ignored);   // xattr / Finder info only
    CHECK (lib::classifyEvent (roots, ev (root, dir | FileEvent::attributesModified)) == R::ignored);
    CHECK (lib::classifyEvent (roots, ev (t.path / "Elsewhere" / "kick.wav", file | FileEvent::created)) == R::ignored);
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks", dir | FileEvent::metadataModified)) == R::ignored);
    // Changes a scan would see.
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / "kick.wav", file | FileEvent::created)) == R::audioFile);
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / "KICK.WAV", file | FileEvent::contentModified)) == R::audioFile);
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / "kick.wav", file | FileEvent::metadataModified)) == R::audioFile);   // could be a new mtime
    CHECK (lib::classifyEvent (roots, ev (root / "Kicks" / "kick.wav", file | FileEvent::removed)) == R::audioFile);
    CHECK (lib::classifyEvent (roots, ev (root / "New pack", dir | FileEvent::created)) == R::folder);
    CHECK (lib::classifyEvent (roots, ev (root / "Old pack", dir | FileEvent::renamed)) == R::folder);
    CHECK (lib::classifyEvent (roots, ev (root, FileEvent::rescanRequired)) == R::rescanRequired);
}

TEST_CASE ("Notified files are checked against the catalogue before any rescan (SV-R25)", "[scan][watch]")
{
    TempDir t;
    const fs::path root = t.path / "Samples";
    writeWav (root / "a.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    writeWav (root / "b.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    writeWav (root / "c.wav", sine (440, 0.3, 0.2, 8000), 8000, 1);
    const auto dbFile = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Samples"); }
    scan (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto f = FileEvent::isFile;

    // Read, opened, attributes touched: nothing a scan would act on.
    auto s = lib::verifyChanges (*db, { ev (root / "a.wav", f | FileEvent::metadataModified), ev (root / "b.wav", f | FileEvent::contentModified) });
    CHECK_FALSE (s.any());
    CHECK (s.unchanged == 2);
    CHECK (s.text().find ("no change") != std::string::npos);

    // Real changes.
    writeWav (root / "a.wav", sine (220, 0.3, 0.5, 8000), 8000, 1);              // new size
    writeWav (root / "d.wav", sine (550, 0.3, 0.2, 8000), 8000, 1);              // new file
    fs::remove (root / "c.wav");
    s = lib::verifyChanges (*db, { ev (root / "a.wav", f | FileEvent::contentModified), ev (root / "d.wav", f | FileEvent::created),
                                   ev (root / "c.wav", f | FileEvent::removed), ev (root / "b.wav", f | FileEvent::contentModified),
                                   ev (root / ".DS_Store", f | FileEvent::contentModified) });
    CHECK (s.modified == 1);
    CHECK (s.added == 1);
    CHECK (s.removed == 1);
    CHECK (s.unchanged == 1);
    CHECK (s.any());

    // Beyond the check limit, the rest counts as changed rather than being ignored.
    s = lib::verifyChanges (*db, { ev (root / "a.wav", f | FileEvent::contentModified), ev (root / "b.wav", f | FileEvent::contentModified) }, 1);
    CHECK (s.unchecked == 1);
    CHECK (s.any());
}

TEST_CASE ("Notifications are matched to a library however its folder is spelled (SV-R25)", "[scan][watch]")
{
    // macOS reports /private/var for /var and firmlinked data-volume paths; Windows can report short
    // names. The library is registered through a link here and notified through the real folder.
    TempDir t;
    const fs::path real = t.path / "RealSamples";
    writeWav (real / "a.wav", sine (220, 0.3, 0.2, 8000), 8000, 1);
    const fs::path link = t.path / "LinkedSamples";
    std::error_code ec;
    fs::create_directory_symlink (real, link, ec);
    if (ec) { WARN ("symbolic links unavailable here: " << ec.message()); return; }
    const auto dbFile = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, link, "Samples"); }
    scan (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const std::vector<fs::path> roots { link };
    CHECK (lib::classifyEvent (roots, ev (real / "a.wav", FileEvent::isFile | FileEvent::contentModified)) == lib::EventRelevance::audioFile);
    auto s = lib::verifyChanges (*db, { ev (real / "a.wav", FileEvent::isFile | FileEvent::contentModified) });
    CHECK (s.unchanged == 1);
    writeWav (real / "b.wav", sine (330, 0.3, 0.2, 8000), 8000, 1);
    s = lib::verifyChanges (*db, { ev (real / "b.wav", FileEvent::isFile | FileEvent::created) });
    CHECK (s.added == 1);
}

TEST_CASE ("Files that failed with this build's decoders are not decoded again while unchanged (SV-R25)", "[scan]")
{
    TempDir t;
    const fs::path root = t.path / "Samples";
    writeWav (root / "kick.wav", sine (55, 0.5, 0.3, 8000), 8000, 1);
    writeWav (root / "snare.wav", sine (200, 0.5, 0.2, 8000), 8000, 1);
    writeBytes (root / "notes.wav", std::string (4096, 'x'));                    // not audio
    writeBytes (root / "empty.wav", "");                                         // empty
    std::string truncated = "RIFF\x24\x00\x00\x00WAVEfmt ";
    writeBytes (root / "broken.wav", truncated);                                 // damaged header
    const auto dbFile = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Samples"); }

    const auto first = scan (dbFile);
    CHECK (first.analysed == 2);
    CHECK (first.failed == 3);

    // The owner's loop: every following scan re-read the failures ("0 analysed, 6 failed, 20.1 MB").
    const auto second = scan (dbFile);
    CHECK (second.analysed == 0);
    CHECK (second.failed == 0);
    CHECK (second.failedUnchanged == 3);
    CHECK (second.skipped == 5);
    CHECK (second.bytes == 0);
    CHECK (second.queued == 0);

    // Still reported as failures, with their reasons.
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE status IN ('corrupt', 'unsupported')") == 3);
        CHECK (lib::outdatedMeasurementCount (*db, false) == 0);              // and the start-up check agrees
    }

    // A changed file is retried.
    writeBytes (root / "notes.wav", std::string (5000, 'y'));
    const auto third = scan (dbFile);
    CHECK (third.failed == 1);
    CHECK (third.failedUnchanged == 2);

    // Re-analyse Every File retries them all.
    const auto full = scan (dbFile, true);
    CHECK (full.failed == 3);
    CHECK (full.failedUnchanged == 0);

    // Retry (Library Health or Retry All Failed) re-queues them.
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        db->exec ("UPDATE sample_files SET status = 'discovered', scan_stage = 0 WHERE status IN ('corrupt', 'unsupported')");
    }
    const auto retried = scan (dbFile);
    CHECK (retried.failed == 3);

    // A decoder change (an older decode version on the failure) retries them too.
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        db->exec ("UPDATE analysis_stages SET version = 'decode/1.0' WHERE stage = 'decode' AND state = 'failed'");
    }
    const auto upgraded = scan (dbFile);
    CHECK (upgraded.failed == 3);
    CHECK (upgraded.failedUnchanged == 0);
}

TEST_CASE ("Scan timing adds up over every library; zero-file scans have no throughput (SV-R27)", "[scan]")
{
    TempDir t;
    const fs::path big = t.path / "Big", small = t.path / "Small";
    for (int i = 0; i < 40; ++i) writeWav (big / ("tone" + std::to_string (i) + ".wav"), sine (100 + i, 0.3, 2.0, 22050), 22050, 1);
    writeWav (small / "one.wav", sine (440, 0.3, 0.1, 8000), 8000, 1);
    const auto dbFile = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, big, "Big"); lib::registerLibrary (*db, small, "Small"); }
    const auto s = scan (dbFile, false, 1);
    CHECK (s.analysed == 41);
    CHECK (s.queued == 41);                                                     // over both libraries, not the last one
    // The analysis stage of the big library dominates; previously only the last (small) library's
    // stage was counted, giving a tiny time and an impossible MB/s.
    CHECK (s.analysisSeconds > 0.5 * s.wallSeconds);
    CHECK (s.analysisSeconds <= s.wallSeconds + 1e-6);

    const auto again = scan (dbFile);
    CHECK (again.analysed == 0);
    CHECK (again.bytes == 0);
}

// ---- SV-R26 ---------------------------------------------------------------------------------------
#include "sv/search/Search.h"
#include "StallMonitor.h"

TEST_CASE ("A sample's position in the results is found with one query, in every sort order (SV-R26)", "[search][ui]")
{
    TempDir t;
    const fs::path root = t.path / "Samples";
    for (int i = 0; i < 60; ++i)
        writeWav (root / ((i % 2 ? "Kick_" : "Snare_") + std::to_string (100 - i) + ".wav"), sine (100 + i, 0.3, 0.05 + 0.01 * (i % 7), 8000), 8000, 1);
    const auto dbFile = t.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Samples"); }
    scan (dbFile);
    auto db = sv::db::openLibraryDatabase (dbFile);
    const auto vocab = lib::Vocabulary::load (*db);
    sv::search::Engine e (*db, vocab);
    using Sort = sv::search::Query::Sort;
    for (const char* text : { "", "kick" })
        for (auto sort : { Sort::name, Sort::duration, Sort::recent, Sort::rating })
            for (bool desc : { false, true })
            {
                auto q = sv::search::parseQueryText (vocab, text).query;
                q.sort = sort; q.descending = desc; q.limit = 1000;
                q.expectedMatches = e.count (q);
                const auto rows = e.run (q);
                REQUIRE (! rows.empty());
                for (std::size_t i = 0; i < rows.size(); i += 7)
                {
                    INFO ("text '" << text << "', sort " << (int) sort << (desc ? " desc" : "") << ", row " << i);
                    CHECK (e.indexOf (q, rows[i].id) == std::optional<std::int64_t> ((std::int64_t) i));
                }
            }
    auto kicks = sv::search::parseQueryText (vocab, "kick").query;
    kicks.expectedMatches = e.count (kicks);
    const auto snare = db->scalarInt ("SELECT id FROM sample_files WHERE filename LIKE 'Snare%' LIMIT 1");
    CHECK_FALSE (e.indexOf (kicks, snare).has_value());              // not in these results
}

TEST_CASE ("Long interface intervals keep the operations that ran inside them; none are filtered (SV-R26)", "[ui]")
{
    auto& m = sv::gui::StallMonitor::get();
    m.reset();
    m.tick (0, true);
    m.tick (33, true);
    m.beginOp ("refresh results", 40);
    m.beginOp ("count review queue", 45);
    m.endOp (70);
    m.endOp (130);
    m.beginOp ("paint window", 131);
    m.endOp (135);
    m.tick (150, true);                                             // 117 ms: a stall
    m.tick (183, true);
    m.tick (400, false);                                            // 217 ms with nothing timed: still kept
    REQUIRE (m.stalls().size() == 2);
    const auto& s = m.stalls()[0];
    CHECK (s.intervalMs == 117);
    CHECK (s.scanning);
    REQUIRE (s.ops.size() == 3);
    CHECK (s.ops[0].name == "refresh results");                     // longest first
    CHECK (s.ops[1].name == "count review queue");
    CHECK (s.ops[1].depth == 1);
    CHECK (s.attributedMs == 94);                                   // top-level only: 90 + 4
    CHECK (m.stalls()[1].ops.empty());
    CHECK (m.intervals (true).size() == 3);                         // every interval kept
    CHECK (m.counts (true).over83 == 1);
    CHECK (m.counts (false).over83 == 1);
    CHECK (m.counts (false).maxMs == 217);
    const auto totals = m.totals();
    REQUIRE (! totals.empty());
    CHECK (totals[0].name == "refresh results");
    m.reset();
}

TEST_CASE ("Long intervals record message-thread CPU, page faults, input and system events (SV-R35)", "[ui]")
{
    auto& m = sv::gui::StallMonitor::get();
    m.reset();
    m.setCountersForTests (1000, 10);
    m.tick (0, false);
    m.setCountersForTests (1030, 10);
    m.tick (33, false);
    m.noteInput (40);
    m.noteState ("menu tracking", true, 50);
    m.noteEvent ("app became active", 60);
    m.setCountersForTests (1042, 25);                               // 12 ms of CPU in a 467 ms interval, 15 pages read
    m.tick (500, false);
    m.noteState ("menu tracking", false, 510);                      // still counts for the next interval
    m.noteState ("window live resize", false, 515);                 // never active: not recorded
    m.setCountersForTests (1150, 25);
    m.tick (620, false);                                            // 120 ms, busy
    m.setCountersForTests (1160, 25);
    m.tick (700, false);                                            // 80 ms: kept (>= 60), no states left
    REQUIRE (m.stalls().size() == 3);
    const auto& a = m.stalls()[0];
    CHECK (a.intervalMs == 467);
    CHECK (a.threadCpuMs == 12);                                    // waiting or not scheduled, not busy
    CHECK (a.majorFaults == 15);
    CHECK (a.sinceInputMs == 460);
    CHECK (a.events == std::vector<std::string> { "app became active", "menu tracking (during)" });
    const auto& b = m.stalls()[1];
    CHECK (b.threadCpuMs == 108);                                   // busy
    CHECK (b.majorFaults == 0);
    CHECK (b.events == std::vector<std::string> { "menu tracking (during)" });
    CHECK (m.stalls()[2].events.empty());
    m.reset();
}

namespace {
// KI-66 / D-42: one interface write in the SV-R26 test, and what it spent its time on.
struct WriteSample
{
    double atMs = 0, ms = 0, beginMs = 0, updateMs = 0, commitMs = 0;   // atMs: from the test's start
    double cpuMs = 0;                                   // CPU time of the whole process meanwhile
    double threadCpuMs = 0, runWaitMs = -1;             // this thread's CPU, and (Linux) its wait for a processor
    double procRunnableMs = -1;                         // (macOS) the process's threads runnable but not running, together
    double readMs = 0, writeMs = 0, syncMs = 0, sleepMs = 0;   // this thread, inside SQLite's file calls
    int busy = 0;                                       // failed attempts at the write lock (busy-handler calls)
    double firstBusyMs = -1, lastBusyMs = -1, longestBusyGapMs = 0;   // from the write's start
    std::int64_t discovered = 0, analysed = 0;
    int scanState = 0;
};
struct Oversleep { double atMs = 0, ms = 0; };          // a 5 ms sleep of the control thread, and how late it woke

double nearestRank (std::vector<double> v, double p)
{
    if (v.empty()) return 0;
    std::sort (v.begin(), v.end());
    const auto n = (double) v.size();
    const auto i = (std::size_t) std::max (0.0, std::ceil (p * n) - 1.0);
    return v[std::min (i, v.size() - 1)];
}

double overlap (double a0, double a1, double b0, double b1) { return std::max (0.0, std::min (a1, b1) - std::max (a0, b0)); }

/** What a thread holding the write lock did meanwhile (see LockTimingVfs::Event). */
std::string holdText (const LockTimingVfs::Event& e)
{
    std::ostringstream t;
    t.setf (std::ios::fixed); t.precision (1);
    t << "its CPU " << e.cpuMs << " ms, SQLite file calls " << e.fileMs << " ms (fsync " << e.syncMs << "), SQLite sleeps " << e.sleepMs << " ms";
    if (e.runWaitMs >= 0) t << ", waiting for a processor " << e.runWaitMs << " ms";
    if (e.procRunnableMs >= 0) t << ", process threads runnable but not running " << e.procRunnableMs << " ms (all together)";
    return t.str();
}

std::string writeWaitReport (const std::vector<WriteSample>& writes, const std::vector<Oversleep>& control,
                             const std::vector<LockTimingVfs::Event>& events, int editorThread, double wallMs, double cpuMs,
                             double runnableMs)
{
    using Kind = LockTimingVfs::Kind;
    std::ostringstream r;
    r.setf (std::ios::fixed); r.precision (1);
    const char* tag = "[SV-R26 timing] ";
    std::vector<double> waits, holds, late;
    for (const auto& w : writes) waits.push_back (w.ms);
    for (const auto& c : control) late.push_back (c.ms);
    int database = 0;                                   // the library database: the one the editor writes
    for (const auto& e : events) if (e.kind == Kind::writeLock && e.thread == editorThread) { database = e.database; break; }
    const LockTimingVfs::Event* longestHold = nullptr;
    int longHolds = 0, checkpoints = 0, recoveries = 0, syncs = 0, otherDatabaseHolds = 0;
    double longestCheckpoint = 0, longestSync = 0;
    for (const auto& e : events)
    {
        if (e.kind == Kind::writeLock && e.database != database) ++otherDatabaseHolds;
        if (e.kind == Kind::writeLock && e.thread != editorThread && e.database == database)
        {
            holds.push_back (e.ms);
            if (e.ms >= 100.0) ++longHolds;
            if (! longestHold || e.ms > longestHold->ms) longestHold = &e;
        }
        if (e.kind == Kind::checkpoint) { ++checkpoints; longestCheckpoint = std::max (longestCheckpoint, e.ms); }
        if (e.kind == Kind::recovery) ++recoveries;
        if (e.kind == Kind::sync) { ++syncs; longestSync = std::max (longestSync, e.ms); }
    }
    r << tag << "writes: " << writes.size() << "; wait p50 / p95 / p99 / max: " << nearestRank (waits, 0.5) << " / " << nearestRank (waits, 0.95)
      << " / " << nearestRank (waits, 0.99) << " / " << nearestRank (waits, 1.0) << " ms (limit 250 ms, unchanged)\n";
    r << tag << "whole test: wall " << wallMs << " ms, process CPU " << cpuMs << " ms (" << std::setprecision (2) << (wallMs > 0 ? cpuMs / wallMs : 0.0)
      << std::setprecision (1) << " threads busy on average); hardware threads: " << std::thread::hardware_concurrency();
    if (runnableMs >= 0) r << "; process threads runnable but not running " << runnableMs << " ms (all together)";
    r << "\n";
    r << tag << "write lock held by background connections: " << holds.size() << " times, p50 / p99 / max " << nearestRank (holds, 0.5) << " / "
      << nearestRank (holds, 0.99) << " / " << nearestRank (holds, 1.0) << " ms";
    if (longestHold) r << " (longest from " << longestHold->atMs << " ms, thread #" << longestHold->thread << ": " << holdText (*longestHold) << ")";
    r << "; holds of 100 ms or more: " << longHolds << " (write-lock holds on other database files, not counted: " << otherDatabaseHolds << ")\n";
    r << tag << "checkpoints: " << checkpoints << ", longest " << longestCheckpoint << " ms; fsyncs: " << syncs << ", longest " << longestSync
      << " ms; WAL-index recoveries (when a connection opens): " << recoveries << "\n";
    // D-42: who ran them. A checkpoint run by the interface's connection is inside its COMMIT, so inside
    // the measured wait (the app's interface connection runs none: wal_autocheckpoint = 0). An fsync
    // while its thread holds the write lock (the WAL header, written again after a restart) delays every
    // write waiting for the lock.
    {
        int ckEditor = 0, ckBackground = 0, syncHeld = 0, syncHeldEditor = 0, writesWithCheckpoint = 0, writes100 = 0;
        double ckEditorMax = 0, ckBackgroundMax = 0, syncHeldMax = 0, writeWithCheckpointMax = 0;
        for (const auto& e : events)
        {
            if (e.database != database) continue;
            if (e.kind == Kind::checkpoint)
            {
                if (e.thread == editorThread) { ++ckEditor; ckEditorMax = std::max (ckEditorMax, e.ms); }
                else { ++ckBackground; ckBackgroundMax = std::max (ckBackgroundMax, e.ms); }
            }
            if (e.kind == Kind::sync)
                for (const auto& h : events)
                    if (h.kind == Kind::writeLock && h.thread == e.thread && h.database == database && e.atMs >= h.atMs && e.atMs + e.ms <= h.atMs + h.ms)
                    {
                        ++syncHeld; if (e.thread == editorThread) ++syncHeldEditor;
                        syncHeldMax = std::max (syncHeldMax, e.ms);
                        break;
                    }
        }
        for (const auto& w : writes)
        {
            if (w.ms >= 100.0) ++writes100;
            for (const auto& e : events)
                if (e.kind == Kind::checkpoint && e.thread == editorThread && e.database == database && e.atMs >= w.atMs && e.atMs <= w.atMs + w.ms)
                { ++writesWithCheckpoint; writeWithCheckpointMax = std::max (writeWithCheckpointMax, w.ms); break; }
        }
        r << tag << "checkpoints of the library database by the interface's connection: " << ckEditor << " (longest " << ckEditorMax
          << " ms), by background connections: " << ckBackground << " (longest " << ckBackgroundMax << " ms); interface writes with a checkpoint in them: "
          << writesWithCheckpoint << " (longest such write " << writeWithCheckpointMax << " ms)\n";
        r << tag << "fsyncs while their thread held the write lock: " << syncHeld << " (by the interface " << syncHeldEditor << "), longest " << syncHeldMax
          << " ms; interface writes of 100 ms or more: " << writes100 << "\n";
    }
    r << tag << "control thread (5 ms sleeps): " << control.size() << " sleeps, woke late by p50 / p99 / max " << nearestRank (late, 0.5) << " / "
      << nearestRank (late, 0.99) << " / " << nearestRank (late, 1.0) << " ms\n";
    if (writes.empty()) return r.str();

    const auto& w = *std::max_element (writes.begin(), writes.end(), [] (const auto& a, const auto& b) { return a.ms < b.ms; });
    const double w0 = w.atMs, w1 = w.atMs + w.ms;
    double lockAt = -1;                                 // when this write got the write lock, from its start
    for (const auto& e : events)
        if (e.kind == Kind::writeLock && e.thread == editorThread && e.atMs >= w0 && e.atMs <= w1) { lockAt = e.atMs - w0; break; }
    r << tag << "slowest write: " << w.ms << " ms, from " << w0 << " ms; scanner state " << w.scanState << ", " << w.discovered << " discovered, "
      << w.analysed << " analysed\n";
    r << tag << "  BEGIN IMMEDIATE " << w.beginMs << " ms (write lock taken " << lockAt << " ms after the start), UPDATE " << w.updateMs
      << " ms, COMMIT " << w.commitMs << " ms\n";
    r << tag << "  waiting for the lock: " << w.busy << " failed attempts (one busy-handler call each, 1 ms sleep)";
    if (w.busy > 0) r << " from " << w.firstBusyMs << " to " << w.lastBusyMs << " ms, longest gap between attempts " << w.longestBusyGapMs << " ms";
    r << "\n";
    // Who held the write lock while this write waited for it.
    const double waitEnd = lockAt >= 0 ? w0 + lockAt : w1;
    std::vector<LockTimingVfs::Event> holders;
    std::vector<std::pair<double, double>> covered;
    for (const auto& e : events)
        if (e.kind == Kind::writeLock && e.thread != editorThread && e.database == database && overlap (e.atMs, e.atMs + e.ms, w0, waitEnd) > 0)
        { holders.push_back (e); covered.push_back ({ std::max (e.atMs, w0), std::min (e.atMs + e.ms, waitEnd) }); }
    std::sort (covered.begin(), covered.end());
    double coveredMs = 0, reach = w0;
    for (const auto& [a, b] : covered) { if (b > reach) { coveredMs += b - std::max (a, reach); reach = b; } }
    std::sort (holders.begin(), holders.end(), [] (const auto& a, const auto& b) { return a.ms > b.ms; });
    r << tag << "  write lock held meanwhile by background connections for " << coveredMs << " of the " << (waitEnd - w0) << " ms before this write had it:";
    if (holders.empty()) r << " none";
    for (std::size_t i = 0; i < holders.size() && i < 5; ++i)
        r << " thread #" << holders[i].thread << " " << holders[i].ms << " ms (from " << (holders[i].atMs - w0) << "; " << holdText (holders[i]) << ");";
    r << "\n";
    r << tag << "  this thread in SQLite's file calls: read " << w.readMs << ", write " << w.writeMs << ", fsync " << w.syncMs << ", SQLite's own sleeps "
      << w.sleepMs << " ms\n";
    int ckOver = 0, syncOver = 0;
    double ckMax = 0, syncTotal = 0, syncMax = 0;
    for (const auto& e : events)
    {
        if (overlap (e.atMs, e.atMs + e.ms, w0, w1) <= 0) continue;
        if (e.kind == Kind::checkpoint) { ++ckOver; ckMax = std::max (ckMax, e.ms); }
        if (e.kind == Kind::sync) { ++syncOver; syncTotal += e.ms; syncMax = std::max (syncMax, e.ms); }
    }
    r << tag << "  meanwhile, any thread: checkpoints " << ckOver << " (longest " << ckMax << " ms), fsyncs " << syncOver << " (total " << syncTotal
      << ", longest " << syncMax << " ms)\n";
    double lateMax = 0, lateTotal = 0;
    for (const auto& c : control)
        if (overlap (c.atMs, c.atMs + 5.0 + c.ms, w0, w1) > 0) { lateMax = std::max (lateMax, c.ms); lateTotal += c.ms; }
    r << tag << "  process CPU meanwhile " << w.cpuMs << " ms over " << w.ms << " ms (this thread " << w.threadCpuMs << " ms";
    if (w.runWaitMs >= 0) r << ", waiting for a processor " << w.runWaitMs << " ms";
    if (w.procRunnableMs >= 0) r << "; process threads runnable but not running " << w.procRunnableMs << " ms, all together";
    r << "); control thread woke late by up to " << lateMax << " ms (total " << lateTotal << " ms) meanwhile\n";
    return r.str();
}
} // namespace

TEST_CASE ("Interface writes during a scan wait only for the current short transaction (SV-R26)", "[scan][responsiveness][print-on-pass]")
{
    TempDir dir;
    const auto root = dir.path / "Lib";
    for (int i = 0; i < 300; ++i) writeWav (root / ("Folder" + std::to_string (i / 50)) / ("tone_" + std::to_string (i) + ".wav"), sine (220, 0.3, 0.02, 8000), 8000, 1);
    const auto dbFile = dir.path / "library.sqlite";
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        sv::library::registerLibrary (*db, root, "Lib");
    }
    // Round 6, reproduced here before the fix: an interface write waited 229-334 ms, because (1) the
    // folder walk kept one write transaction open across the reads of up to 500 files (here the whole
    // walk: a slow drive, 3 ms per file), and (2) the analysis writer began its next transaction
    // straight after each commit, so SQLite's busy handler kept missing the lock (starvation, up to
    // the 5 s timeout on a large library). Now: no filesystem calls inside transactions, and
    // background transactions yield to a waiting interface connection.
    //
    // KI-66 / D-42 (hosted CI: one macOS arm64 failure at 1,092.92 ms, Windows and Linux before): every
    // write is timed in parts, every connection's hold of the write lock, checkpoints and fsyncs are
    // recorded (LockTimingVfs, a pass-through VFS), and a control thread sleeping 5 ms at a time records
    // how late it wakes, so a wait can be put down to another connection's transaction, file-system
    // calls, or the process not being run. Printed on every run (print-on-pass) as a baseline and with a
    // failure. The 250 ms limit is unchanged.
    using Clock = std::chrono::steady_clock;
    const auto testStart = Clock::now();
    auto msFromStart = [&] (Clock::time_point t) { return std::chrono::duration<double, std::milli> (t - testStart).count(); };
    const double cpuAtStart = processCpuMs(), runnableAtStart = processRunnableMs();
    LockTimingVfs vfs (testStart);                      // before the scanner and the editor open a connection
    sv::library::ScanOptions o;
    o.threads = 1;
    o.onFileFoundForTests = [] { std::this_thread::sleep_for (std::chrono::milliseconds (5)); };   // a 1.5 s walk
    sv::library::Scanner s (dbFile, o);
    std::atomic<bool> stop { false };
    std::vector<WriteSample> samples;
    std::vector<Oversleep> control;
    int editorThread = 0;
    std::thread controlThread ([&]
    {
        while (! stop)
        {
            const auto a = Clock::now();
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
            control.push_back ({ msFromStart (a), msFromStart (Clock::now()) - msFromStart (a) - 5.0 });
        }
    });
    std::thread editor ([&]
    {
        editorThread = vfs.threadNumber();
        auto& io = threadIoTimes;
        io.collectBusyTimes = true;
        auto ui = sv::db::Database::open (dbFile);
        ui->setInteractive();                  // as the interface's connection is
        while (! stop)
        {
            const double r0 = io.readMs, wr0 = io.writeMs, s0 = io.syncMs, sl0 = io.sleepMs;
            const int b0 = io.writeLockBusy;
            io.busyAt.clear();
            const double cpu0 = processCpuMs(), tcpu0 = threadCpuMs(), rw0 = threadRunWaitMs(), pr0 = processRunnableMs();
            const auto t0 = Clock::now();
            Clock::time_point t1, t2;
            {
                sv::db::Transaction t (*ui);   // BEGIN IMMEDIATE, as an edit does
                t1 = Clock::now();
                ui->exec ("UPDATE libraries SET name = name");
                t2 = Clock::now();
                t.commit();
            }
            const auto t3 = Clock::now();
            WriteSample w;
            w.cpuMs = processCpuMs() - cpu0;
            w.threadCpuMs = threadCpuMs() - tcpu0;
            if (rw0 >= 0) w.runWaitMs = threadRunWaitMs() - rw0;
            if (pr0 >= 0) w.procRunnableMs = processRunnableMs() - pr0;
            w.atMs = msFromStart (t0);
            w.ms = msFromStart (t3) - w.atMs;
            w.beginMs = msFromStart (t1) - w.atMs; w.updateMs = msFromStart (t2) - msFromStart (t1); w.commitMs = msFromStart (t3) - msFromStart (t2);
            w.readMs = io.readMs - r0; w.writeMs = io.writeMs - wr0; w.syncMs = io.syncMs - s0; w.sleepMs = io.sleepMs - sl0;
            w.busy = io.writeLockBusy - b0;
            if (! io.busyAt.empty())
            {
                w.firstBusyMs = io.busyAt.front() - w.atMs;
                w.lastBusyMs = io.busyAt.back() - w.atMs;
                for (std::size_t i = 1; i < io.busyAt.size(); ++i) w.longestBusyGapMs = std::max (w.longestBusyGapMs, io.busyAt[i] - io.busyAt[i - 1]);
            }
            w.discovered = s.progress().discovered.load(); w.analysed = s.progress().analysed.load(); w.scanState = s.progress().state.load();
            samples.push_back (w);
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
        }
    });
    s.start(); s.wait();
    stop = true;
    editor.join();
    controlThread.join();
    const double wallMs = msFromStart (Clock::now()), cpuMs = processCpuMs() - cpuAtStart;
    const double runnableMs = runnableAtStart >= 0 ? processRunnableMs() - runnableAtStart : -1.0;
    double longestWaitMs = 0;
    for (const auto& w : samples) longestWaitMs = std::max (longestWaitMs, w.ms);
    const auto writes = samples.size();
    const std::string report = writeWaitReport (samples, control, vfs.events(), editorThread, wallMs, cpuMs, runnableMs);
    std::printf ("%s", report.c_str());
    std::fflush (stdout);
    REQUIRE (s.lastError().empty());
    CHECK (s.progress().discovered.load() == 300);
    INFO ("longest wait for a write: " << longestWaitMs << " ms over " << writes << " writes");
    INFO (report);
    CHECK (writes > 20);
    // The old walk held the lock for the whole 1.5 s walk. Sandbox 13-23 ms; hosted Windows up to
    // 111 ms (slower storage); the limit leaves room for slow runners and still catches the old walk.
    CHECK (longestWaitMs < 250.0);
    CHECK (sv::db::interactiveYieldStats().count > 0);   // background transactions did hold back
}

namespace {
// D-74 (Review 13): what a scan does while it holds the write lock and need not do there. SQLite asks an authoriser about every table a statement uses
// WHILE IT COMPILES the statement, and never when it runs one, so questions asked inside a transaction are compilations with the lock held.
std::atomic<int> gCompiledWithTheLock { 0 };
int askedWhileCompiling (void* connection, int action, const char* table, const char*, const char*, const char*)
{
    // The full-text index keeps its own statements for its own tables (sample_fts_data and so on); they are SQLite's business.
    if ((action == SQLITE_INSERT || action == SQLITE_UPDATE || action == SQLITE_DELETE || action == SQLITE_READ)
        && std::string_view (table ? table : "").rfind ("sample_fts_", 0) != 0 && sqlite3_get_autocommit (static_cast<sqlite3*> (connection)) == 0) ++gCompiledWithTheLock;
    return SQLITE_OK;
}
int askOnEveryConnection (sqlite3* connection, const char**, const void*) { return sqlite3_set_authorizer (connection, askedWhileCompiling, connection); }
} // namespace

TEST_CASE ("A scan does not compile the same statements again for every file, nor ask the file system, while it holds the write lock (SV-R26, D-74)", "[scan][responsiveness]")
{
    const auto scan = [] (int files)
    {
        TempDir dir;
        const auto root = dir.path / "Lib";
        for (int i = 0; i < files; ++i) writeWav (root / ("Bass_" + std::to_string (100 + i) + "_F#1_170bpm.wav"), sine (220, 0.3, 0.02, 8000), 8000, 1);
        const auto dbFile = dir.path / "library.sqlite";
        { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Lib"); }
        std::atomic<int> outside { 0 }, inside { 0 };
        lib::ScanOptions o;
        o.threads = 1;
        o.onFileStatForTests = [&] (bool insideTransaction) { ++(insideTransaction ? inside : outside); };
        gCompiledWithTheLock = 0;
        const auto hook = reinterpret_cast<void (*)()> (askOnEveryConnection);
        REQUIRE (sqlite3_auto_extension (hook) == SQLITE_OK);
        {
            lib::Scanner s (dbFile, o);
            s.start(); s.wait();
            sqlite3_cancel_auto_extension (hook);
            REQUIRE (s.lastError().empty());
            REQUIRE (s.progress().analysed.load() == files);
        }
        CHECK (outside + inside == files);
        CHECK (inside == 0);                                     // a slow drive must not lengthen a transaction
        return gCompiledWithTheLock.load();
    };
    const int few = scan (40), many = scan (120);
    INFO ("tables asked about while compiling with the lock held: 40 files " << few << ", 120 files " << many);
    CHECK (few > 0);                                             // the count sees something
    CHECK (many < few * 3 / 2);                                  // each statement once for the scan, not once for each file
}

TEST_CASE ("Every scan records its reason, lifecycle and outcome: completed, cancelled, offline, interrupted (SV-R25, round 6)", "[scan][lifecycle]")
{
    TempDir dir;
    const auto a = dir.path / "A", b = dir.path / "B";
    for (int i = 0; i < 120; ++i) writeWav (a / ("tone_" + std::to_string (i) + ".wav"), sine (220, 0.3, 0.05, 8000), 8000, 1);
    for (int i = 0; i < 20; ++i) writeWav (b / ("hit_" + std::to_string (i) + ".wav"), sine (330, 0.3, 0.05, 8000), 8000, 1);
    const auto dbFile = dir.path / "library.sqlite";
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, a, "A"); lib::registerLibrary (*db, b, "B"); }
    auto job = [&] (const std::string& reason)
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        auto st = db->prepare ("SELECT group_concat(state || '/' || COALESCE(ended_by, '-'), ',') FROM scan_jobs WHERE reason = ?1 ORDER BY id");
        st.bind (1, reason);
        return st.step() ? st.text (0) : std::string();
    };

    // Cancelled part-way (a slow drive), then completed by the next scan without redoing finished work.
    {
        lib::ScanOptions o; o.threads = 1; o.reason = "test: cancelled";
        o.onFileFoundForTests = [] { std::this_thread::sleep_for (std::chrono::milliseconds (2)); };
        lib::Scanner s (dbFile, o);
        s.start();
        while (s.progress().discovered.load() < 30) std::this_thread::sleep_for (std::chrono::milliseconds (1));
        s.cancel(); s.wait();
        CHECK (s.progress().state.load() == 5);
    }
    CHECK (job ("test: cancelled").rfind ("cancelled/cancelled", 0) == 0);
    std::int64_t analysedAfterCancel = 0;
    { auto db = sv::db::openLibraryDatabase (dbFile); analysedAfterCancel = db->scalarInt ("SELECT count(*) FROM sample_files WHERE status = 'analysed'"); }
    {
        lib::ScanOptions o; o.threads = 2; o.reason = "test: both libraries";
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.progress().analysed.load() == 140 - analysedAfterCancel);      // nothing analysed twice
        CHECK (s.progress().discovered.load() == 140);                          // counts add up over both libraries
    }
    CHECK (job ("test: both libraries") == "completed/completed,completed/completed");   // one job per library
    // Unchanged files: an incremental scan reads nothing.
    {
        lib::ScanOptions o; o.threads = 2; o.reason = "test: unchanged";
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        CHECK (s.progress().analysed.load() == 0);
        CHECK (s.progress().skipped.load() == 140);
    }

    // An external drive disconnected: the library is offline, its samples keep their data and are not
    // marked missing; reconnected, nothing needs analysing again.
    const auto away = dir.path / "B-disconnected";
    fs::rename (b, away);
    {
        lib::ScanOptions o; o.threads = 2; o.reason = "test: drive away";
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
    }
    CHECK (job ("test: drive away") == "completed/completed,failed/offline");
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id = s.library_id WHERE l.name = 'B' AND s.status = 'analysed'") == 20);
    }
    fs::rename (away, b);
    {
        lib::ScanOptions o; o.threads = 2; o.reason = "test: drive back";
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.progress().analysed.load() == 0);
        CHECK (s.progress().missing.load() == 0);
    }
    CHECK (job ("test: drive back") == "completed/completed,completed/completed");

    // Interrupted: a scan left running when the app stopped is recorded as interrupted at the next start.
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        db->exec ("INSERT INTO scan_jobs (library_id, kind, state, started_at, updated_at, reason) SELECT id, 'full', 'running', '2026-12-01T00:00:00Z', '2026-12-01T00:01:00Z', 'test: interrupted' FROM libraries WHERE name = 'A'");
        CHECK (lib::markInterruptedScans (*db) == 1);
        CHECK (lib::markInterruptedScans (*db) == 0);
    }
    CHECK (job ("test: interrupted") == "failed/interrupted");

    // The scanner never writes into a library, and the app's own files there would not start a scan:
    // a database, its journal or a log inside a library folder are not audio.
    using R = lib::EventRelevance;
    using sv::platform::FileEvent;
    const std::vector<fs::path> roots { a, b };
    for (const char* own : { "library.sqlite", "library.sqlite-wal", "library.sqlite-shm", "peaks.sqlite", "sonic-vault.log" })
    {
        sv::platform::FileEvent e { sv::pathToUtf8 (a / own), FileEvent::isFile | FileEvent::contentModified };
        CHECK (lib::classifyEvent (roots, e) == R::ignored);
    }
}

// Owner question D-11, option b (Stream A, 15 December 2026; the app's provisional default): a scan's suggestion
// pass covers the files that scan analysed because they were new or changed, not the existing library, which is
// measured when the person asks (Library > Measure Suggestions: a scan with SuggestionScope::all). Synthetic tones
// only; nothing here is about the suggestions' accuracy.
TEST_CASE ("Suggestions: new and changed files as part of their scan, the existing library only when asked (D-11 option b)", "[scan][suggestions]")
{
    TempDir d;
    const auto root = d.path / "Samples", dbFile = d.path / "library.sqlite";
    writeWav (root / "Tone_A.wav", sine (220, 0.5, 1.0, 44100), 44100, 1);
    writeWav (root / "Tone_B.wav", sine (330, 0.5, 1.0, 44100), 44100, 1);
    writeWav (root / "Tone_C.wav", sine (440, 0.5, 1.0, 44100), 44100, 1);
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Samples"); }

    struct Pass { std::int64_t analysed, remeasured, suggestionTotal, suggestionDone; };
    auto scanWith = [&] (bool suggestions, lib::ScanOptions::SuggestionScope scope, bool full)
    {
        lib::ScanOptions o;
        o.threads = 2; o.full = full; o.reason = "test"; o.suggestions = suggestions; o.suggestionScope = scope;
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        const auto& p = s.progress();
        return Pass { p.analysed.load(), p.remeasured.load(), p.suggestionTotal.load(), p.suggestionDone.load() };
    };
    auto measured = [&] (const std::string& filename)
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        auto st = db->prepare ("SELECT count(*) FROM analysis_stages a JOIN sample_files s ON s.id = a.sample_id WHERE s.filename = ?1"
                               " AND a.stage IN ('tempo', 'key', 'root_note', 'octave_check')");
        st.bind (1, filename);
        return st.step() ? st.int64 (0) : -1;
    };
    auto outdated = [&] { auto db = sv::db::openLibraryDatabase (dbFile); return lib::outdatedSuggestionCount (*db); };
    using Scope = lib::ScanOptions::SuggestionScope;

    // The library as an earlier build left it: analysed, no suggestions.
    REQUIRE (scanWith (false, Scope::all, false).analysed == 3);
    REQUIRE (outdated() == 3);

    // An incremental scan with nothing new or changed measures no suggestion (the start-up and Rescan case).
    {
        const auto p = scanWith (true, Scope::newOrChanged, false);
        CHECK (p.analysed == 0);
        CHECK (p.suggestionTotal == 0);
        CHECK (outdated() == 3);
        CHECK (measured ("Tone_A.wav") == 0);
    }

    // A new file and a changed one get theirs as part of the scan that finds them; the others do not.
    writeWav (root / "Tone_D.wav", sine (550, 0.5, 1.0, 44100), 44100, 1);
    writeWav (root / "Tone_A.wav", sine (220, 0.5, 1.5, 44100), 44100, 1);   // longer: a changed file
    {
        const auto p = scanWith (true, Scope::newOrChanged, false);
        CHECK (p.analysed == 2);
        CHECK (p.suggestionTotal == 2);
        CHECK (p.suggestionDone == 2);
        CHECK (measured ("Tone_A.wav") == 4);
        CHECK (measured ("Tone_D.wav") == 4);
        CHECK (measured ("Tone_B.wav") == 0);
        CHECK (measured ("Tone_C.wav") == 0);
        CHECK (outdated() == 2);
    }

    // Files analysed again only to re-measure (here every file of a full scan) are not new or changed: no suggestions.
    // (The app's full rescan uses Scope::all instead.)
    {
        const auto p = scanWith (true, Scope::newOrChanged, true);
        CHECK (p.analysed == 4);
        CHECK (p.remeasured == 4);
        CHECK (p.suggestionTotal == 0);
        CHECK (measured ("Tone_B.wav") == 0);
    }

    // Library > Measure Suggestions: the existing library's files are measured.
    {
        const auto p = scanWith (true, Scope::all, false);
        CHECK (p.suggestionTotal >= 2);
        CHECK (measured ("Tone_B.wav") == 4);
        CHECK (measured ("Tone_C.wav") == 4);
        CHECK (outdated() == 0);
    }
}

// ---- D-46: audio-hash successions (Stream A; schema/proposed/A-audio-hash-successions.sql) ------------------------
namespace {
std::string successionProposal()
{
    std::ifstream in (sourceDir() / "schema" / "proposed" / "A-audio-hash-successions.sql", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}
/** The proposal, applied as the runner applies a migration (one transaction). After integration its numbered
    migration is built in: that must be the proposal byte for byte, and nothing is applied twice. */
void applySuccessionProposal (sv::db::Database& db)
{
    const auto sql = successionProposal();
    REQUIRE_FALSE (sql.empty());
    for (const auto& m : sv::db::builtinMigrations())
        if (m.name.find ("audio_hash_successions") != std::string::npos) CHECK (m.sql == sql);
    if (lib::recordsAudioHashSuccessions (db)) return;
    sv::db::Transaction t (db);
    db.exec (sql);
    t.commit();
}
std::vector<std::uint8_t> audioHashOf (sv::db::Database& db, const std::string& filename)
{
    auto st = db.prepare ("SELECT audio_hash FROM sample_files WHERE filename = ?1");
    st.bind (1, filename);
    return st.step() ? st.blob (0) : std::vector<std::uint8_t>();
}
} // namespace

TEST_CASE ("Audio-hash successions: unchanged bytes decoded to a new audio hash are recorded with their evidence (D-46)", "[scan][successions]")
{
    TempDir d;
    const auto root = d.path / "Samples", dbFile = d.path / "library.sqlite";
    writeWav (root / "Tone_A.wav", sine (220, 0.5, 0.5, 44100), 44100, 1);
    writeWav (root / "Tone_B.wav", sine (330, 0.5, 0.5, 44100, 2), 44100, 2);
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        applySuccessionProposal (*db);
        REQUIRE (lib::recordsAudioHashSuccessions (*db));
        lib::registerLibrary (*db, root, "Samples");
    }
    using Frames = std::function<void (float*, std::int64_t, int)>;
    auto scanWith = [&] (const std::string& method, Frames frames)
    {
        lib::ScanOptions o;
        o.threads = 2; o.full = true; o.reason = "test";
        o.pcmHashMethodForTests = method;
        o.decodedFramesForTests = std::move (frames);
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        return s.progress().analysed.load();
    };
    auto successions = [&] (std::int64_t after) { auto db = sv::db::openLibraryDatabase (dbFile); return lib::audioHashSuccessions (*db, after); };
    auto lastId = [] (const std::vector<lib::AudioHashSuccession>& v) { return v.empty() ? (std::int64_t) 0 : v.back().id; };
    auto bytes = [] (const std::array<std::uint8_t, 16>& a) { return std::vector<std::uint8_t> (a.begin(), a.end()); };

    // The first scan records each row's hash method and decoder; nothing was decoded before, so no succession.
    REQUIRE (scanWith ("", {}) == 2);
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        CHECK (db->scalarInt ("SELECT count(*) FROM sample_files WHERE audio_hash_method = 'sv-pcm-f32le/1' AND audio_hash_decoder <> ''") == 2);
    }
    CHECK (successions (0).empty());

    // Decoded again to the same frames, by the same method: the same hash, no succession.
    REQUIRE (scanWith ("", {}) == 2);
    CHECK (successions (0).empty());

    // A new hash method over bit-identical frames (a stand-in for a future sv-pcm-f32le/2): frames_identical.
    std::vector<std::uint8_t> a1;
    { auto db = sv::db::openLibraryDatabase (dbFile); a1 = audioHashOf (*db, "Tone_A.wav"); }
    REQUIRE (scanWith ("sv-pcm-f32le/test-2", {}) == 2);
    const auto s1 = successions (0);
    REQUIRE (s1.size() == 2);
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        for (const auto& s : s1)
        {
            CHECK (s.evidence == "frames_identical");
            CHECK (s.oldHashMethod == "sv-pcm-f32le/1");
            CHECK (s.newHashMethod == "sv-pcm-f32le/test-2");
            CHECK_FALSE (s.newDecoder.empty());
            CHECK (s.oldDecoder == s.newDecoder);
            CHECK (s.oldDecodeVersion == std::string (sv::audio::decodeStageVersion));
            CHECK (s.newDecodeVersion == std::string (sv::audio::decodeStageVersion));
            auto row = db->prepare ("SELECT content_hash, audio_hash, audio_hash_method FROM sample_files WHERE id = ?1");
            row.bind (1, s.sampleId);
            REQUIRE (row.step());
            CHECK (row.blob (0) == bytes (s.contentHash));     // the bytes it was recorded for
            CHECK (row.blob (1) == bytes (s.newAudioHash));    // the row has the new hash
            CHECK (row.text (2) == "sv-pcm-f32le/test-2");
            CHECK (bytes (s.oldAudioHash) != bytes (s.newAudioHash));
        }
        const auto a = std::find_if (s1.begin(), s1.end(), [&] (const auto& s) { return bytes (s.newAudioHash) == audioHashOf (*db, "Tone_A.wav"); });
        REQUIRE (a != s1.end());
        CHECK (bytes (a->oldAudioHash) == a1);
    }

    // The decoder's output changes (here halved), with the same method: frames_differ.
    REQUIRE (scanWith ("sv-pcm-f32le/test-2", [] (float* x, std::int64_t n, int ch) { for (std::int64_t i = 0; i < n * ch; ++i) x[i] *= 0.5f; }) == 2);
    const auto s2 = successions (lastId (s1));
    REQUIRE (s2.size() == 2);
    for (const auto& s : s2) CHECK (s.evidence == "frames_differ");

    // The stored method cannot be computed by this scan (test-2 never shipped): not_checked.
    REQUIRE (scanWith ("", {}) == 2);
    const auto s3 = successions (lastId (s2));
    REQUIRE (s3.size() == 2);
    for (const auto& s : s3) { CHECK (s.evidence == "not_checked"); CHECK (s.oldHashMethod == "sv-pcm-f32le/test-2"); }

    // Changed bytes: the audio really is different; no succession (Stream E's rule calls it "source changed").
    writeWav (root / "Tone_A.wav", sine (220, 0.5, 0.75, 44100), 44100, 1);
    REQUIRE (scanWith ("", {}) == 2);
    CHECK (successions (lastId (s3)).empty());

    // History: a succession is never updated.
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        CHECK_THROWS (db->exec ("UPDATE audio_hash_successions SET evidence = 'frames_identical'"));
        CHECK (db->scalarInt ("SELECT count(*) FROM audio_hash_successions") == 6);
    }
}

TEST_CASE ("Audio-hash successions: a database without them is scanned as before and records none (D-46)", "[scan][successions]")
{
    TempDir d;
    const auto root = d.path / "Samples", dbFile = d.path / "library.sqlite";
    writeWav (root / "Tone_A.wav", sine (220, 0.5, 0.5, 44100), 44100, 1);
    { auto db = sv::db::openLibraryDatabase (dbFile); lib::registerLibrary (*db, root, "Samples"); }
    for (const auto* method : { "", "sv-pcm-f32le/test-2" })
    {
        lib::ScanOptions o;
        o.threads = 2; o.full = true; o.reason = "test"; o.pcmHashMethodForTests = method;
        lib::Scanner s (dbFile, o);
        s.start(); s.wait();
        REQUIRE (s.lastError().empty());
        CHECK (s.progress().analysed.load() == 1);
    }
    auto db = sv::db::openLibraryDatabase (dbFile);
    if (! lib::recordsAudioHashSuccessions (*db)) CHECK (lib::audioHashSuccessions (*db).empty());
    else SUCCEED ("the successions' migration is built in: the first test covers it");
}
