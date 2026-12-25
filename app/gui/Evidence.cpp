// Evidence collected by the app for the Phase 1 exit criteria (independent review §21): scan
// throughput, interface responsiveness while scanning, search latency on the user's own database,
// and selection-to-sound latency on the user's audio device. The report holds counts and timings
// only; it never contains file names, folder names or paths, so it can be shared as it is.
#include "AppModel.h"
#include "sv/library/SamplePaths.h"
#include "StallMonitor.h"
#include "sv/library/Discovery.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include "sv/db/Database.h"
#include "Synthetic.h"
#include <algorithm>
#include <map>
#include <sstream>
#include <thread>
#if JUCE_MAC || JUCE_LINUX
  #include <sys/resource.h>
#endif

#ifndef SV_GIT_COMMIT
  #define SV_GIT_COMMIT "unknown"
#endif

namespace sv::gui {
namespace fs = std::filesystem;

double processCpuSeconds()
{
#if JUCE_MAC || JUCE_LINUX
    rusage u {};
    if (getrusage (RUSAGE_SELF, &u) != 0) return 0;
    return (double) u.ru_utime.tv_sec + (double) u.ru_utime.tv_usec / 1e6 + (double) u.ru_stime.tv_sec + (double) u.ru_stime.tv_usec / 1e6;
#else
    return 0;
#endif
}

double processPeakRssMb()
{
#if JUCE_MAC
    rusage u {};
    return getrusage (RUSAGE_SELF, &u) == 0 ? (double) u.ru_maxrss / (1024.0 * 1024.0) : 0;   // bytes on macOS
#elif JUCE_LINUX
    rusage u {};
    return getrusage (RUSAGE_SELF, &u) == 0 ? (double) u.ru_maxrss / 1024.0 : 0;              // kilobytes on Linux
#else
    return 0;
#endif
}

void AppModel::recordFinishedScan()
{
    if (! scanner) return;
    const auto& p = scanner->progress();
    ScanRecord r;
    r.full = scanFull;
    const int st = p.state.load();
    r.outcome = st == 4 ? "completed" : st == 5 ? "cancelled" : "failed";
    r.reason = scanReason;
    r.discovered = p.discovered; r.analysed = p.analysed; r.failed = p.failed; r.skipped = p.skipped; r.missing = p.missing; r.bytes = p.bytes;
    r.failedUnchanged = p.failedUnchanged; r.remeasured = p.remeasured; r.queued = p.queued; r.workerLimitReductions = p.workerLimitReductions;
    const double end = p.finishedAt.load() > 0 ? p.finishedAt.load() : monotonicSeconds();
    r.wallSeconds = end - p.startedAt.load();
    r.metadataSeconds = p.metadataSeconds; r.discoverySeconds = p.discoverySeconds;
    r.analysisSeconds = p.analysisElapsed();                 // summed over every library (SV-R27)
    r.processCpuSeconds = processCpuSeconds() - scanStartCpu;
    r.processPeakRssMb = processPeakRssMb();
    r.analysisThreads = scanner->workerCount();              // the pool the scan actually used
    scans.push_back (r);
}

void AppModel::startSyntheticBenchmark (std::function<void()> done)
{
    StallScope stallScope ("start 100k benchmark");
    if (benchmarkRunning()) return;
    if (perfThread.joinable()) perfThread.join();
    synth = PerformanceCheck {};
    synth.running = true;
    synth.runs = 50;
    synth.scanWasRunning = scanner && scanner->running();
    auto flag = alive;
    const fs::path file = platform::cacheFolder() / "benchmark-100k.sqlite";
    const bool scanning = synth.scanWasRunning;
    perfThread = std::thread ([this, flag, file, scanning, done]
    {
        PerformanceCheck result;
        result.runs = 50;
        result.scanWasRunning = scanning;
        auto removeFiles = [&file]
        {
            std::error_code ec;
            for (auto* suffix : { "", "-wal", "-shm" }) fs::remove (fs::path (file.string() + suffix), ec);
        };
        try
        {
            removeFiles();
            fs::create_directories (file.parent_path());
            {
                auto conn = db::openLibraryDatabase (file);
                const double g0 = monotonicSeconds();
                const auto truth = svault::generateRows (*conn, 100000, 1);      // the same rows as `svault gen-rows --count 100000 --seed 1`
                conn->exec ("ANALYZE");
                result.generationSeconds = monotonicSeconds() - g0;
                const auto vocabulary = library::Vocabulary::load (*conn);
                search::Engine e (*conn, vocabulary);
                result.samples = conn->scalarInt ("SELECT count(*) FROM sample_files");
                // SV-R21: every query is checked against the generator's ground truth.
                auto cases = search::standardBenchmarkCases();
                for (auto& c : cases) if (const auto n = svault::expectedMatches (truth, c.name); n >= 0) c.expectedMatches = n;
                const double t0 = monotonicSeconds();
                result.results = search::runBenchmark (e, vocabulary, cases, result.runs, [flag] { return ! flag->load(); });
                result.seconds = monotonicSeconds() - t0;
            }
            removeFiles();
        }
        catch (const std::exception& ex) { result.error = ex.what(); removeFiles(); }
        result.done = true;
        juce::MessageManager::callAsync ([this, flag, result, done]
        {
            if (! flag->load()) return;
            synth = result;
            if (done) done();
        });
    });
}

void AppModel::startPerformanceCheck (std::function<void()> done)
{
    StallScope stallScope ("start performance check");
    if (benchmarkRunning()) return;
    if (perfThread.joinable()) perfThread.join();
    perf = PerformanceCheck {};
    perf.running = true;
    perf.runs = 30;
    perf.scanWasRunning = scanner && scanner->running();
    auto flag = alive;
    const auto file = opts.database;
    const int runs = perf.runs;
    const bool scanning = perf.scanWasRunning;
    perfThread = std::thread ([this, flag, file, runs, scanning, done]
    {
        PerformanceCheck result;
        result.runs = runs;
        result.scanWasRunning = scanning;
        try
        {
            // Its own read-only connection, so the benchmark never blocks the interface or the scanner.
            auto conn = db::Database::open (file, db::Database::Mode::readOnly);
            const auto vocabulary = library::Vocabulary::load (*conn);
            search::Engine e (*conn, vocabulary);
            result.samples = conn->scalarInt ("SELECT count(*) FROM sample_files");
            const double t0 = monotonicSeconds();
            result.results = search::runBenchmark (e, vocabulary, search::standardBenchmarkCases(), runs, [flag] { return ! flag->load(); });
            result.seconds = monotonicSeconds() - t0;
        }
        catch (const std::exception& ex) { result.error = ex.what(); }
        result.done = true;
        juce::MessageManager::callAsync ([this, flag, result, done]
        {
            if (! flag->load()) return;
            perf = result;
            if (done) done();
        });
    });
}

fs::path AppModel::evidenceFolder()
{
    const fs::path desktop = juce::File::getSpecialLocation (juce::File::userDesktopDirectory).getFullPathName().toStdString();
    std::error_code ec;
    const auto desk = fs::weakly_canonical (desktop, ec);
    for (auto& l : library::listLibraries (*db))
    {
        const auto root = fs::weakly_canonical (l.root, ec);
        if (std::mismatch (root.begin(), root.end(), desk.begin(), desk.end()).first == root.end())
            return platform::appDataFolder() / "Evidence";            // the Desktop is inside a library: never write there
    }
    return desktop.empty() ? platform::appDataFolder() / "Evidence" : desktop;
}

namespace {

std::string fixed (double v, int decimals = 1)
{
    std::ostringstream o;
    o.setf (std::ios::fixed);
    o.precision (decimals);
    o << v;
    return o.str();
}

struct Stats { std::size_t n = 0; double p50 = 0, p95 = 0, p99 = 0, max = 0; };
Stats stats (const std::vector<double>& v)
{
    Stats s;
    s.n = v.size();
    if (v.empty()) return s;
    s.p50 = percentileOf (v, 0.50); s.p95 = percentileOf (v, 0.95); s.p99 = percentileOf (v, 0.99);
    s.max = *std::max_element (v.begin(), v.end());
    return s;
}

json::Value statsJson (const Stats& s)
{
    json::Value j = json::Value::object();
    j.set ("count", (std::int64_t) s.n);
    if (s.n > 0) { j.set ("p50_ms", s.p50); j.set ("p95_ms", s.p95); j.set ("p99_ms", s.p99); j.set ("max_ms", s.max); }
    return j;
}

std::string statsRow (const std::string& label, const Stats& s)
{
    if (s.n == 0) return "| " + label + " | 0 | not measured | | |\n";
    return "| " + label + " | " + std::to_string (s.n) + " | " + fixed (s.p50) + " | " + fixed (s.p95) + " | " + fixed (s.max) + " |\n";
}

const char* architecture()
{
#if defined(__arm64__) || defined(__aarch64__)
    return "arm64";
#elif defined(__x86_64__)
    return "x86_64";
#else
    return "other";
#endif
}

double fileMb (const fs::path& p) { std::error_code ec; const auto n = fs::file_size (p, ec); return ec ? 0 : (double) n / 1e6; }

} // namespace

/** The library counts in the report (codes and counts only), on any connection, so the report can
    be assembled without querying on the message thread (SV-R26). */
json::Value libraryStatsJson (db::Database& conn, const fs::path& dbFile, const fs::path& peaksFile)
{
    library::refreshVolumeStates (conn);
    library::refreshLibraryLinks (conn);       // SV-R44: alias and link targets as they are now
    const auto h = library::healthReport (conn);
    json::Value lib = json::Value::object();
    std::int64_t online = 0, offline = 0;
    for (auto& l : library::listLibraries (conn)) (l.online ? online : offline)++;
    lib.set ("libraries_online", online); lib.set ("libraries_offline", offline);
    lib.set ("samples", h.samples); lib.set ("analysed", h.analysed); lib.set ("pending", h.pending);
    lib.set ("missing", h.missing); lib.set ("offline", h.offline); lib.set ("corrupt", h.corrupt); lib.set ("unsupported", h.unsupported);
    lib.set ("clipped", h.clipped); lib.set ("duplicate_groups", h.duplicateGroups); lib.set ("duplicate_files", h.duplicateFiles);
    lib.set ("user_edited", h.userEdited);
    lib.set ("behind_unavailable_links", h.behindUnavailableLinks);   // SV-R44: kept, not missing
    lib.set ("total_gb", (double) conn.scalarInt ("SELECT COALESCE(sum(size_bytes), 0) FROM sample_files WHERE status <> 'trashed'") / 1e9);
    lib.set ("total_hours", (double) conn.scalarInt ("SELECT COALESCE(sum(duration_ms), 0) FROM sample_files WHERE status = 'analysed'") / 3.6e6);
    json::Value formats = json::Value::object();
    auto st = conn.prepare ("SELECT COALESCE(container, extension), count(*) FROM sample_files WHERE status <> 'trashed' GROUP BY 1 ORDER BY 2 DESC");
    while (st.step()) formats.set (st.text (0), st.int64 (1));
    lib.set ("files_by_format", formats);
    // SV-R13, SV-R14, SV-R16 breakdowns (codes and counts only).
    auto countBy = [&] (const std::string& sql)
    {
        json::Value o = json::Value::object();
        auto q = conn.prepare (sql);
        while (q.step()) o.set (q.isNull (0) ? std::string ("not set") : q.text (0), q.int64 (1));
        return o;
    };
    lib.set ("content_types", countBy ("SELECT COALESCE(content_type_user, content_type), count(*) FROM sample_files WHERE status = 'analysed' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("clip_status", countBy ("SELECT f.clip_status, count(*) FROM sample_features f JOIN sample_files s ON s.id = f.sample_id WHERE s.status = 'analysed' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("unreadable_by_reason", countBy ("SELECT error_code, count(*) FROM sample_files WHERE status = 'corrupt' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("unsupported_by_reason", countBy ("SELECT error_code, count(*) FROM sample_files WHERE status = 'unsupported' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("failures_by_extension", countBy ("SELECT extension, count(*) FROM sample_files WHERE status IN ('corrupt', 'unsupported') GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("truncated_but_analysed", conn.scalarInt ("SELECT count(*) FROM sample_features WHERE json_extract(extra_json, '$.warning') LIKE 'truncated%'"));
    lib.set ("decoded_by_platform_fallback", conn.scalarInt ("SELECT count(*) FROM sample_features WHERE json_extract(extra_json, '$.decoder') LIKE '%fallback%'"));
    lib.set ("database_mb", fileMb (dbFile));
    lib.set ("peak_cache_mb", fileMb (peaksFile));
    // SV-R42: the latest folder walk of each library: counts, reasons and extensions, no names or
    // paths (privacy: the report may be shared; Library Health › Folder walk shows the folders).
    {
        json::Value arr = json::Value::array();
        auto q = conn.prepare ("SELECT l.id, (SELECT count(*) FROM sample_files s WHERE s.library_id = l.id AND s.status <> 'trashed'),"
                               " (SELECT j.discovery_json FROM scan_jobs j WHERE j.library_id = l.id AND j.discovery_json IS NOT NULL ORDER BY j.id DESC LIMIT 1),"
                               " (SELECT j.finished_at FROM scan_jobs j WHERE j.library_id = l.id AND j.discovery_json IS NOT NULL ORDER BY j.id DESC LIMIT 1),"
                               " v.storage_kind, l.enabled, l.state FROM libraries l JOIN volumes v ON v.id = l.volume_id ORDER BY l.id");
        while (q.step())
        {
            json::Value v = json::Value::object();
            v.set ("library", "library #" + std::to_string (q.int64 (0)));
            v.set ("files_known", q.int64 (1));
            v.set ("storage", q.text (4));
            v.set ("enabled", q.int32 (5) != 0);
            v.set ("state", q.text (6));
            if (! q.isNull (2))
                if (auto d = json::parse (q.text (2)))
                {
                    json::Value w = json::Value::object();
                    for (const char* k : { "complete", "directories_visited", "directories_unreadable", "entries_seen", "files", "audio_candidates",
                                           "recognised_by_content", "folder_links_followed", "finder_aliases_followed", "excluded", "excluded_extensions" })
                        w.set (k, (*d)[k]);
                    json::Value codes = json::Value::object();
                    for (auto& e : (*d)["access_errors"].items()) codes.set (e["message"].asString(), codes[e["message"].asString()].asNumber() + 1);
                    w.set ("unreadable_folders_by_error", codes);
                    v.set ("latest_walk", w);
                    v.set ("latest_walk_at", q.isNull (3) ? std::string() : q.text (3));
                }
            arr.push (v);
        }
        lib.set ("folder_walks", arr);
    }
    // SV-R38: each volume's storage kind and what the system reported, without names or paths.
    {
        json::Value arr = json::Value::array();
        auto q = conn.prepare ("SELECT v.id, v.storage_kind, COALESCE(v.storage_evidence, ''), COALESCE(v.fs_type, ''), v.state, v.is_removable, v.is_network,"
                               " (SELECT count(*) FROM libraries l WHERE l.volume_id = v.id) FROM volumes v ORDER BY v.id");
        while (q.step())
        {
            json::Value v = json::Value::object();
            v.set ("volume", "volume #" + std::to_string (q.int64 (0)));
            v.set ("storage", q.text (1)); v.set ("evidence", q.text (2)); v.set ("file_system", q.text (3)); v.set ("state", q.text (4));
            v.set ("libraries", q.int64 (7));
            arr.push (v);
        }
        lib.set ("volumes", arr);
    }
    return lib;
}

std::string AppModel::evidenceJson (const json::Value* precomputedLibrary)
{
    StallScope stallScope ("build report");
    json::Value j = json::Value::object();
    j.set ("report", "sonic-vault-health-engineering/1");
    j.set ("generated_at", nowIso());
    // Closeout: the measurements below cover this session only (they are kept in memory).
    j.set ("session_started_at", sessionStartedAt);
    j.set ("note", "Measured by the application on this machine. Implementation-generated evidence, not independent verification. Contains no file names, folder names or paths.");

    json::Value build = json::Value::object();
    build.set ("app_version", SV_VERSION);
    build.set ("git_commit", SV_GIT_COMMIT);
#if JUCE_DEBUG
    build.set ("build_type", "debug");
#else
    build.set ("build_type", "optimised");
#endif
    build.set ("architecture", architecture());
    j.set ("build", build);

    json::Value machine = json::Value::object();
    machine.set ("os", juce::SystemStats::getOperatingSystemName().toStdString());
    machine.set ("model", juce::SystemStats::getDeviceDescription().toStdString());
    machine.set ("cpu", juce::SystemStats::getCpuModel().toStdString());
    machine.set ("logical_cores", juce::SystemStats::getNumCpus());
    machine.set ("physical_cores", juce::SystemStats::getNumPhysicalCpus());
    machine.set ("memory_gb", (double) juce::SystemStats::getMemorySizeInMegabytes() / 1024.0);
    j.set ("machine", machine);

    json::Value audio = json::Value::object();
    double outputLatencyMs = -1;
    if (devices)
        if (auto* d = devices->getCurrentAudioDevice())
        {
            outputLatencyMs = 1000.0 * (d->getOutputLatencyInSamples() + d->getCurrentBufferSizeSamples()) / d->getCurrentSampleRate();
            audio.set ("type", d->getTypeName().toStdString());
            audio.set ("device", d->getName().toStdString());
            audio.set ("sample_rate", d->getCurrentSampleRate());
            audio.set ("buffer_samples", d->getCurrentBufferSizeSamples());
            audio.set ("reported_output_latency_samples", d->getOutputLatencyInSamples());
            audio.set ("buffer_plus_output_latency_ms", outputLatencyMs);
            audio.set ("output_channels", d->getOutputChannelNames().size());
            audio.set ("output_channels_in_use", d->getActiveOutputChannels().countNumberOfSetBits());
        }
    if (audio.members().empty()) audio.set ("device", "none open");
    audio.set ("played_last", lastPlayed);
    j.set ("audio", audio);

    j.set ("library", precomputedLibrary ? *precomputedLibrary : libraryStatsJson (*db, opts.database, opts.peaks));
    if (! precomputedLibrary)
    {
        // Synchronous callers (the self-tests): each auditioned file's own volume is checked here.
        auditionFiles = library::locateSampleFiles (*db, auditionedSampleIds());
        auditionFilesChecked = true;
    }

    json::Value scanArr = json::Value::array();
    for (auto& r : scans)
    {
        json::Value s = json::Value::object();
        s.set ("reason", r.reason);
        s.set ("kind", r.full ? "full" : "incremental"); s.set ("outcome", r.outcome);
        s.set ("discovered", r.discovered); s.set ("analysed", r.analysed); s.set ("failed", r.failed); s.set ("unchanged_skipped", r.skipped); s.set ("missing", r.missing);
        s.set ("known_failures_not_retried", r.failedUnchanged); s.set ("remeasured", r.remeasured); s.set ("queued", r.queued);
        s.set ("bytes_read", r.bytes);
        // SV-R27: end-to-end wall-clock figures, and the analysis stage's own, kept apart. A scan
        // that decoded nothing has no throughput (null), however many files it found unchanged.
        s.set ("wall_seconds", r.wallSeconds);
        s.set ("metadata_pass_seconds", r.metadataSeconds); s.set ("folder_walk_seconds", r.discoverySeconds); s.set ("analysis_stage_seconds", r.analysisSeconds);
        const auto decoded = r.analysed + r.failed;
        auto rate = [] (double amount, double seconds) { return seconds > 0 ? json::Value (amount / seconds) : json::Value(); };
        s.set ("end_to_end_files_per_second", decoded > 0 ? rate ((double) decoded, r.wallSeconds) : json::Value());
        s.set ("end_to_end_mb_per_second", decoded > 0 ? rate ((double) r.bytes / 1e6, r.wallSeconds) : json::Value());
        s.set ("analysis_stage_files_per_second", decoded > 0 ? rate ((double) decoded, r.analysisSeconds) : json::Value());
        s.set ("analysis_stage_mb_per_second", decoded > 0 ? rate ((double) r.bytes / 1e6, r.analysisSeconds) : json::Value());
        s.set ("app_process_cpu_seconds_during_scan", r.processCpuSeconds); s.set ("app_process_peak_memory_mb_since_launch", r.processPeakRssMb);
        s.set ("analysis_threads", r.analysisThreads); s.set ("worker_limit_reductions", r.workerLimitReductions);
        scanArr.push (s);
    }
    j.set ("scans", scanArr);

    json::Value watchJ = json::Value::object();
    watchJ.set ("notifications", watchNotifications.load()); watchJ.set ("ignored_as_irrelevant", watchIgnored.load());
    watchJ.set ("checks_against_catalogue", watch.checks); watchJ.set ("checks_finding_no_change", watch.checksWithoutChange);
    watchJ.set ("scans_started_by_file_changes", watch.scansStarted); watchJ.set ("last_check", watch.lastCheck);
    j.set ("file_change_notifications", watchJ);

    // SV-R26: every interval is counted; long ones carry the message-thread operations inside them.
    const auto& mon = StallMonitor::get();
    json::Value ui = json::Value::object();
    ui.set ("method", "Intervals between 30 Hz timer callbacks on the message thread (expected 33.3 ms), all kept, none filtered. An interval of 83.3 ms means the thread was blocked about 50 ms. "
                      "Intervals from 60 ms are listed with the timed message-thread operations that ran inside them; time not covered by them was spent painting, in the system, or waiting to be scheduled.");
    auto counts = [&] (bool scanning)
    {
        const auto& c = mon.counts (scanning);
        json::Value v = statsJson (stats (mon.intervals (scanning)));
        v.set ("ticks_counted", c.ticks); v.set ("over_50ms", c.over50); v.set ("over_83ms", c.over83); v.set ("max_ms_exact", c.maxMs);
        // The same intervals split by whether the app was in front with a visible window; a subset
        // for diagnosis, not a substitute for the totals above.
        v.set ("in_front_max_ms", c.frontMaxMs); v.set ("in_front_over_50ms", c.frontOver50); v.set ("in_front_over_83ms", c.frontOver83);
        v.set ("background_ticks", c.backgroundTicks); v.set ("background_over_83ms", c.backgroundOver83); v.set ("background_max_ms", c.backgroundMaxMs);
        return v;
    };
    ui.set ("while_scanning", counts (true));
    ui.set ("not_scanning", counts (false));
    json::Value stallArr = json::Value::array();
    {
        auto list = mon.stalls();
        std::sort (list.begin(), list.end(), [] (const auto& a, const auto& b) { return a.intervalMs > b.intervalMs; });
        if (list.size() > 40) list.resize (40);
        for (const auto& st : list)
        {
            json::Value v = json::Value::object();
            v.set ("at_seconds", st.atSeconds); v.set ("interval_ms", st.intervalMs); v.set ("scanning", st.scanning); v.set ("in_front", st.inFront);
            v.set ("worker_limit", (std::int64_t) st.workerLimit); v.set ("workers", (std::int64_t) st.workers);
            v.set ("attributed_ms", st.attributedMs);
            // SV-R35
            if (st.threadCpuMs >= 0) v.set ("message_thread_cpu_ms", st.threadCpuMs);
            if (st.majorFaults >= 0) v.set ("major_page_faults", st.majorFaults);
            if (st.sinceInputMs >= 0) v.set ("ms_since_input", st.sinceInputMs);
            json::Value evs = json::Value::array();
            for (const auto& e : st.events) evs.push (e);
            v.set ("system_events", evs);
            json::Value ops = json::Value::array();
            for (const auto& op : st.ops)
            {
                json::Value o2 = json::Value::object();
                o2.set ("operation", op.name); o2.set ("ms", op.endMs - op.startMs); o2.set ("nested", op.depth > 0);
                ops.push (o2);
            }
            v.set ("operations", ops);
            stallArr.push (v);
        }
    }
    ui.set ("longest_intervals", stallArr);
    // SV-R35: every interval over 83 ms with the app in front while not scanning, kept apart from the
    // scanning responsiveness test.
    {
        json::Value arr = json::Value::array();
        for (const auto& st : mon.stalls())
        {
            if (st.scanning || ! st.inFront || st.intervalMs <= 83.3) continue;
            json::Value v = json::Value::object();
            v.set ("at_seconds", st.atSeconds); v.set ("interval_ms", st.intervalMs); v.set ("attributed_ms", st.attributedMs);
            if (st.threadCpuMs >= 0) v.set ("message_thread_cpu_ms", st.threadCpuMs);
            if (st.majorFaults >= 0) v.set ("major_page_faults", st.majorFaults);
            if (st.sinceInputMs >= 0) v.set ("ms_since_input", st.sinceInputMs);
            json::Value evs = json::Value::array();
            for (const auto& e : st.events) evs.push (e);
            v.set ("system_events", evs);
            json::Value ops = json::Value::array();
            for (const auto& op : st.ops) { json::Value o2 = json::Value::object(); o2.set ("operation", op.name); o2.set ("ms", op.endMs - op.startMs); o2.set ("nested", op.depth > 0); ops.push (o2); }
            v.set ("operations", ops);
            arr.push (v);
        }
        ui.set ("foreground_over_83ms_not_scanning", arr);
    }
    ui.set ("long_intervals_not_listed", mon.droppedStalls());
    json::Value totalsArr = json::Value::array();
    for (const auto& t : mon.totals())
    {
        json::Value v = json::Value::object();
        v.set ("operation", t.name); v.set ("count", t.count); v.set ("total_ms", t.totalMs); v.set ("max_ms", t.maxMs);
        totalsArr.push (v);
    }
    ui.set ("message_thread_operations", totalsArr);
    {
        const auto y = db::interactiveYieldStats();
        json::Value v = json::Value::object();
        v.set ("count", y.count); v.set ("total_ms", y.totalMs); v.set ("max_ms", y.maxMs);
        ui.set ("background_transactions_held_for_interface_writes", v);
    }
    j.set ("interface", ui);

    json::Value search = json::Value::object();
    search.set ("method", "Each query the app ran: count, then the first page of 200, on the interface's connection.");
    search.set ("idle", statsJson (stats (queryMsIdle)));
    search.set ("while_scanning", statsJson (stats (queryMsDuringScan)));
    if (perf.done)
    {
        json::Value pc = json::Value::object();
        pc.set ("samples", perf.samples); pc.set ("runs_per_query", perf.runs); pc.set ("while_scanning", perf.scanWasRunning);
        if (! perf.error.empty()) pc.set ("error", perf.error);
        json::Value rs = json::Value::array();
        for (auto& r : perf.results)
        {
            json::Value x = json::Value::object();
            x.set ("query", r.name); x.set ("matches", r.matches); x.set ("p50_ms", r.p50Ms); x.set ("p95_ms", r.p95Ms); x.set ("max_ms", r.maxMs);
            rs.push (x);
        }
        pc.set ("results", rs);
        search.set ("performance_check", pc);
    }
    if (synth.done)
    {
        json::Value pc = json::Value::object();
        pc.set ("samples", synth.samples); pc.set ("runs_per_query", synth.runs); pc.set ("while_scanning", synth.scanWasRunning);
        pc.set ("generation_seconds", synth.generationSeconds);
        pc.set ("method", "100,000 synthetic rows (svault gen-rows --seed 1) in a temporary database, then the standard search benchmark; the database is deleted afterwards");
        if (! synth.error.empty()) pc.set ("error", synth.error);
        json::Value rs = json::Value::array();
        bool allCorrect = true;
        for (auto& r : synth.results)
        {
            json::Value x = json::Value::object();
            x.set ("query", r.name); x.set ("matches", r.matches); x.set ("p50_ms", r.p50Ms); x.set ("p95_ms", r.p95Ms); x.set ("max_ms", r.maxMs);
            if (r.expected) x.set ("expected_matches", *r.expected);
            x.set ("correct", r.correct);
            allCorrect = allCorrect && r.correct && r.expected.has_value();
            rs.push (x);
        }
        pc.set ("results", rs);
        pc.set ("dataset", "genres from pack folders and ground truth per row (SV-R21); expected matches computed from the generator's record, not by the search engine");
        pc.set ("all_results_correct", allCorrect);
        search.set ("synthetic_100k", pc);
    }
    j.set ("search", search);

    json::Value au = json::Value::object();
    // SV-R36: every span names its start and end; the same auditions are counted in each.
    au.set ("session_started_at", sessionStartedAt);
    au.set ("method", "Auditions in this session only (since the app started; they are kept in memory, so auditions made before the app was last "
                      "started are not included). Selection to first audio block (authoritative): from the selection input event (key press or click; the audition request when there was "
                      "no selection event) to the audio thread starting to render the new sound, steady clock. Audition request to first audio block: the same "
                      "auditions and end point, from the audition request, after the interface has handled the selection. Audition request to play command: "
                      "decoding and conversion, or a cache hit. The device's buffer and reported output latency are added for the estimate at the output.");
    au.set ("authoritative_metric", "selection_to_first_block");
    au.set ("selection_to_first_block", statsJson (stats (auditionFirstBlockMs)));
    au.set ("request_to_first_block", statsJson (stats (auditionRequestToBlockMs)));
    // Round 4, Q4: progressive playback catching up with the loader (counted on the audio thread).
    au.set ("underruns", (std::int64_t) engine.underruns());
    au.set ("low_watermark_fades", (std::int64_t) engine.lowWatermarkEvents());
    au.set ("request_to_play_command", statsJson (stats (auditionLatencyMs)));
    // SV-R18: stages, and the totals by format, length and storage.
    {
        auto stage = [&] (double AuditionRecord::* m)
        { std::vector<double> v; for (auto& a : auditions) if (a.*m >= 0) v.push_back (a.*m); return statsJson (stats (v)); };
        json::Value st = json::Value::object();
        st.set ("selection_handling", stage (&AuditionRecord::selectionMs));
        st.set ("loader_queue", stage (&AuditionRecord::queueMs));
        st.set ("open_and_decoder_init", stage (&AuditionRecord::openMs));
        st.set ("decode_and_convert_until_playable", stage (&AuditionRecord::firstChunkMs));
        st.set ("handoff_to_play_command", stage (&AuditionRecord::handoffMs));
        st.set ("play_command_to_first_block", stage (&AuditionRecord::commandToBlockMs));
        st.set ("total_request_to_first_block", stage (&AuditionRecord::requestToBlockMs));
        st.set ("total_selection_to_first_block", stage (&AuditionRecord::totalMs));
        au.set ("stages", st);
        auto group = [&] (auto keyOf)
        {
            std::map<std::string, std::vector<double>> by;
            for (auto& a : auditions) if (a.totalMs >= 0) by[keyOf (a)].push_back (a.totalMs);
            json::Value o = json::Value::object();
            for (auto& [k, v] : by) o.set (k, statsJson (stats (v)));
            return o;
        };
        au.set ("by_format", group ([] (const AuditionRecord& a) { return a.extension; }));
        au.set ("by_length", group ([] (const AuditionRecord& a)
        {
            const double d = a.sourceSeconds;
            return std::string (d < 0 ? "length not yet known" : d < 1 ? "under 1 s" : d < 10 ? "1-10 s" : d < 60 ? "10-60 s" : d < 600 ? "1-10 min" : "over 10 min");
        }));
        // SV-R38: storage as the system reported it; a sound already decoded in memory is counted on its own.
        // Closeout: the storage is that of the volume holding the file itself, checked when the report
        // is made (off the interface thread), not that of the library's folder: a file found through a
        // folder link or Finder alias can be on another drive. Each audition's library and volume
        // (numbers only) are listed beside the volumes table.
        auto fileStorageOf = [this] (const AuditionRecord& a) -> std::string
        {
            const auto it = auditionFiles.find (a.sampleId);
            if (it == auditionFiles.end()) return a.location + " (its library's volume; the file's own volume not checked)";
            const auto& f = it->second;
            if (! f.reachable) return "unknown (the file was not at the path the app opens it by when the report was made)";
            return f.sameVolumeAsLibrary ? f.storageKind : f.storageKind + " (on another volume than its library's folder)";
        };
        au.set ("storage_method", "Each audition is attributed to the volume that holds its file, checked when the report is made: the file's device is "
                                  "compared with its library folder's; on the same volume the library volume's storage is used (see the volumes table), "
                                  "otherwise the other volume is asked what it is. The library rows give the library and volume numbers each audition "
                                  "belonged to, with that volume's recorded storage at the time of the audition.");
        au.set ("by_storage", group ([&] (const AuditionRecord& a) { return fileStorageOf (a) + (a.cacheHit ? ", decoded sound in memory" : ", read from storage"); }));
        au.set ("by_library", group ([] (const AuditionRecord& a)
        {
            return "library #" + std::to_string (a.libraryId) + " on volume #" + std::to_string (a.volumeId) + " (" + a.location + " when auditioned)";
        }));
        std::int64_t onOtherVolume = 0, notReachable = 0;
        for (auto& a : auditions)
            if (auto it = auditionFiles.find (a.sampleId); it != auditionFiles.end())
            {
                onOtherVolume += it->second.reachable && ! it->second.sameVolumeAsLibrary;
                notReachable += ! it->second.reachable;
            }
        au.set ("files_on_another_volume_than_their_library", onOtherVolume);
        au.set ("files_not_at_their_path_when_reported", notReachable);
        au.set ("file_volumes_checked", auditionFilesChecked);
        // Closeout: every audition requested in this session, including those that never reached an
        // audio block, by reason and by storage.
        au.set ("requested", (std::int64_t) (auditions.size() + auditionsNotPlayed.size()));
        au.set ("reached_first_block", (std::int64_t) auditions.size());
        {
            json::Value reasons = json::Value::object(), byStorage = json::Value::object();
            for (auto& a : auditionsNotPlayed)
            {
                reasons.set (a.notPlayed, reasons[a.notPlayed].asNumber() + 1);
                const auto k = fileStorageOf (a);
                byStorage.set (k, byStorage[k].asNumber() + 1);
            }
            au.set ("not_played_by_reason", reasons);
            au.set ("not_played_by_storage", byStorage);
        }
        std::int64_t hits = 0, progressive = 0, limited = 0;
        for (auto& a : auditions) { hits += a.cacheHit; progressive += a.progressive; limited += a.limited; }
        au.set ("cache_hits", hits); au.set ("progressive_starts", progressive); au.set ("limited_to_first_10_minutes", limited);
    }
    if (outputLatencyMs >= 0 && ! auditionFirstBlockMs.empty())
    {
        const auto s = stats (auditionFirstBlockMs);
        au.set ("estimated_selection_to_sound_p50_ms", s.p50 + outputLatencyMs);
        au.set ("estimated_selection_to_sound_p95_ms", s.p95 + outputLatencyMs);
    }
    j.set ("audition", au);
    {
        // SV-R37: what drawing waveforms asked for and what it cost, counted by the service. Paint
        // only looks in memory; disk reads and decoding happen on the service's workers.
        const auto w = waveformCounters();
        json::Value v = json::Value::object();
        v.set ("algorithm", waveform::algorithmVersion);
        v.set ("method", "Counted by the waveform service since the app started. A lookup is one waveform drawn (memory only); a miss queues a request; "
                         "requests for a key already queued are merged; workers read the disk cache or decode the source; both caches are bounded "
                         "and least-recently-used.");
        v.set ("lookups", w.lookups); v.set ("memory_hits", w.memoryHits); v.set ("memory_misses", w.memoryMisses);
        v.set ("requests", w.requests); v.set ("requests_merged", w.requestsMerged);
        v.set ("disk_reads", w.diskReads); v.set ("disk_hits", w.diskHits); v.set ("disk_writes", w.diskWrites);
        v.set ("generations", w.generations); v.set ("generation_failures", w.generationFailures); v.set ("stale_sources", w.staleSources);
        v.set ("generation_ms_total", w.generationMsTotal); v.set ("generation_ms_max", w.generationMsMax); v.set ("disk_read_ms_max", w.diskReadMsMax);
        v.set ("memory_evictions", w.memoryEvictions); v.set ("disk_evictions", w.diskEvictions); v.set ("outdated_removed", w.outdatedRemoved);
        v.set ("memory_bytes", w.memoryBytes); v.set ("memory_entries", w.memoryEntries); v.set ("disk_bytes", w.diskBytes);
        v.set ("disk_or_decoding_on_interface_thread", w.interfaceThreadDiskOrDecode);
        // Final cycle: why waveforms could not be made (reason codes, no file names), short reads,
        // retries, and the cache file's health (SV-R40).
        json::Value reasons = json::Value::object();
        for (auto& [code, n] : w.failuresByReason) reasons.set (code, n);
        v.set ("generation_failures_by_reason", reasons);
        v.set ("generations_incomplete", w.generationsIncomplete); v.set ("retries_after_failure", w.retriesAfterFailure);
        v.set ("disk_entries_rejected", w.diskRejected); v.set ("disk_errors", w.diskErrors); v.set ("disk_cache_rebuilt", w.diskRebuilt);
        v.set ("disk_cache_disabled", w.diskDisabled);
        j.set ("waveforms", v);
    }
    return json::write (j);
}

std::string AppModel::evidenceMarkdown (const json::Value* precomputedLibrary)
{
    const auto parsed = json::parse (evidenceJson (precomputedLibrary));
    const json::Value j = parsed ? *parsed : json::Value::object();
    auto get = [] (const json::Value& v, const std::string& k) -> const json::Value& { return v[k]; };
    auto num = [&] (const json::Value& v, const std::string& k, int decimals = 1) { const auto& x = get (v, k); return x.isNumber() ? fixed (x.asNumber(), decimals) : std::string ("-"); };
    auto str = [&] (const json::Value& v, const std::string& k) { const auto& x = get (v, k); return x.isString() && ! x.asString().empty() ? x.asString() : std::string ("-"); };

    std::ostringstream o;
    o << "# SONIC-VAULT health and engineering report\n\n";
    o << "Generated " << str (j, "generated_at") << " by the app on this computer. The measurements cover this session only: since the app started at "
      << str (j, "session_started_at") << ".\n\n";
    o << "These figures were measured by the application itself: they are implementation-generated evidence, not independent verification. "
         "The report contains counts and timings only, with no file names, folder names or paths.\n\n";

    const auto& b = get (j, "build");
    const auto& m = get (j, "machine");
    const auto& a = get (j, "audio");
    o << "## Build and machine\n\n| | |\n|---|---|\n";
    o << "| App | " << str (b, "app_version") << ", commit `" << str (b, "git_commit") << "`, " << str (b, "build_type") << ", " << str (b, "architecture") << " |\n";
    o << "| System | " << str (m, "os") << " |\n| Model | " << str (m, "model") << " |\n| CPU | " << str (m, "cpu") << ", " << num (m, "physical_cores", 0)
      << " physical / " << num (m, "logical_cores", 0) << " logical cores |\n| Memory | " << num (m, "memory_gb", 0) << " GB |\n";
    if (get (a, "sample_rate").isNumber())
        o << "| Audio output | " << str (a, "type") << ": " << str (a, "device") << ", " << num (a, "sample_rate", 0) << " Hz, buffer " << num (a, "buffer_samples", 0)
          << " samples, buffer + reported output latency " << num (a, "buffer_plus_output_latency_ms") << " ms |\n\n";
    else o << "| Audio output | none open |\n\n";

    const auto& l = get (j, "library");
    o << "## Library\n\n| | |\n|---|---|\n";
    o << "| Libraries | " << num (l, "libraries_online", 0) << " online, " << num (l, "libraries_offline", 0) << " offline |\n";
    o << "| Samples | " << num (l, "samples", 0) << " (" << num (l, "analysed", 0) << " analysed, " << num (l, "pending", 0) << " pending, " << num (l, "missing", 0)
      << " missing, " << num (l, "offline", 0) << " offline, " << num (l, "corrupt", 0) << " unreadable, " << num (l, "unsupported", 0) << " unsupported) |\n";
    o << "| Size | " << num (l, "total_gb", 2) << " GB, " << num (l, "total_hours", 1) << " hours of analysed audio |\n";
    o << "| Formats | ";
    bool first = true;
    for (auto& [k, v] : get (l, "files_by_format").members()) { o << (first ? "" : ", ") << k << " " << fixed (v.asNumber(), 0); first = false; }
    o << " |\n| Duplicates | " << num (l, "duplicate_files", 0) << " files in " << num (l, "duplicate_groups", 0) << " groups of identical files |\n";
    o << "| Database | " << num (l, "database_mb") << " MB, peak cache " << num (l, "peak_cache_mb") << " MB |\n";
    auto listCounts = [&] (const char* label, const json::Value& obj)
    {
        o << "| " << label << " | ";
        bool firstItem = true;
        for (auto& [k, v] : obj.members()) { o << (firstItem ? "" : ", ") << k << " " << fixed (v.asNumber(), 0); firstItem = false; }
        if (firstItem) o << "none";
        o << " |\n";
    };
    listCounts ("Content types (analysed)", get (l, "content_types"));
    listCounts ("Clipping classes", get (l, "clip_status"));
    listCounts ("Unreadable, by reason", get (l, "unreadable_by_reason"));
    listCounts ("Unsupported, by reason", get (l, "unsupported_by_reason"));
    listCounts ("Failures, by extension", get (l, "failures_by_extension"));
    o << "| Truncated but analysed | " << num (l, "truncated_but_analysed", 0) << " |\n| Decoded by Core Audio fallback | " << num (l, "decoded_by_platform_fallback", 0) << " |\n\n";

    // SV-R42: what each library's latest folder walk saw (Library Health › Folder walk lists the folders).
    o << "### Folder walks (latest scan of each library)\n\n"
         "| Library | Storage | Files known | Folders read | Folders not read | Files seen | Audio files | By content | Folder links / Finder aliases followed | Left out | Every folder read |\n|---|---|---|---|---|---|---|---|---|---|---|\n";
    for (auto& w : get (l, "folder_walks").items())
    {
        const auto& d = get (w, "latest_walk");
        if (! d.isObject())
        {
            o << "| " << str (w, "library") << " | " << str (w, "storage") << " | " << num (w, "files_known", 0) << " | not recorded (no scan by this version yet) | | | | | | | |\n";
            continue;
        }
        std::string left;
        for (auto& [k, v] : get (d, "excluded").members()) left += (left.empty() ? "" : "; ") + library::exclusionReasonText (k) + " " + fixed (v.asNumber(), 0);
        for (auto& [k, v] : get (d, "excluded_extensions").members()) left += std::string (left.empty() ? "" : "; ") + (k.front() == '(' ? k : "." + k) + " " + fixed (v.asNumber(), 0);
        std::string errors;
        for (auto& [k, v] : get (d, "unreadable_folders_by_error").members()) errors += (errors.empty() ? " (" : ", ") + k + " " + fixed (v.asNumber(), 0);
        if (! errors.empty()) errors += ")";
        o << "| " << str (w, "library") << " | " << str (w, "storage") << " | " << num (w, "files_known", 0) << " | " << num (d, "directories_visited", 0)
          << " | " << num (d, "directories_unreadable", 0) << errors << " | " << num (d, "files", 0) << " | " << num (d, "audio_candidates", 0) << " | "
          << num (d, "recognised_by_content", 0) << " | " << num (d, "folder_links_followed", 0) << " / " << num (d, "finder_aliases_followed", 0) << " | "
          << (left.empty() ? std::string ("nothing") : left) << " | "
          << (get (d, "complete").isBool() && get (d, "complete").asBool() ? "yes" : "**no**") << " |\n";
    }
    o << "\n### Volumes (SV-R38)\n\n| Volume | Storage | What the system reported | File system | State | Libraries |\n|---|---|---|---|---|---|\n";
    for (auto& v : get (l, "volumes").items())
        o << "| " << str (v, "volume") << " | " << str (v, "storage") << " | " << (str (v, "evidence").empty() ? std::string ("not recorded yet") : str (v, "evidence"))
          << " | " << str (v, "file_system") << " | " << str (v, "state") << " | " << num (v, "libraries", 0) << " |\n";
    o << "\n";

    o << "## Scans in this session\n\n";
    if (get (j, "scans").items().empty()) o << "No scan finished while the app was open. Use Library › Rescan or add a library, then create the report again.\n\n";
    else
    {
        o << "| Why it started | Kind | Outcome | Analysed | Failed | Known failures not retried | Unchanged | Data read |\n|---|---|---|---|---|---|---|---|\n";
        for (auto& s : get (j, "scans").items())
            o << "| " << str (s, "reason") << " | " << str (s, "kind") << " | " << str (s, "outcome") << " | " << num (s, "analysed", 0) << " | " << num (s, "failed", 0)
              << " | " << num (s, "known_failures_not_retried", 0) << " | " << num (s, "unchanged_skipped", 0) << " | " << fixed (get (s, "bytes_read").asNumber() / 1e6, 1) << " MB |\n";
        auto rateText = [&] (const json::Value& s, const char* key) { const auto& v = get (s, key); return v.isNumber() ? fixed (v.asNumber(), 1) : std::string ("n/a (nothing decoded)"); };
        o << "\n| Wall time | Metadata pass | Folder walk | Analysis stage | End to end: files/s, MB/s | Analysis stage: files/s, MB/s | Workers | App CPU time | App peak memory |\n|---|---|---|---|---|---|---|---|---|\n";
        for (auto& s : get (j, "scans").items())
            o << "| " << num (s, "wall_seconds") << " s | " << num (s, "metadata_pass_seconds") << " s | " << num (s, "folder_walk_seconds") << " s | " << num (s, "analysis_stage_seconds") << " s | "
              << rateText (s, "end_to_end_files_per_second") << ", " << rateText (s, "end_to_end_mb_per_second") << " | "
              << rateText (s, "analysis_stage_files_per_second") << ", " << rateText (s, "analysis_stage_mb_per_second") << " | "
              << num (s, "analysis_threads", 0) << (get (s, "worker_limit_reductions").asNumber() > 0 ? " (lowered " + fixed (get (s, "worker_limit_reductions").asNumber(), 0) + "×)" : std::string())
              << " | " << num (s, "app_process_cpu_seconds_during_scan") << " s | " << num (s, "app_process_peak_memory_mb_since_launch", 0) << " MB |\n";
        o << "\nEnd to end is from the start of the scan to its end, over all libraries. The analysis stage is decoding, measuring and writing results, summed over all libraries "
             "(it overlaps reading the drive). Analysis threads run at background priority, and the app halves them for 10 s when the interface misses a frame. "
             "CPU time and peak memory are the whole app's (interface and audio included); peak memory is the highest since the app started, not the scan's own.\n\n";
    }

    const auto& fw = get (j, "file_change_notifications");
    o << "## File change notifications\n\n| Notifications | Ignored (hidden files, not audio, attributes only) | Checked against the catalogue | Checks finding no change | Scans started by changes |\n|---|---|---|---|---|\n| "
      << num (fw, "notifications", 0) << " | " << num (fw, "ignored_as_irrelevant", 0) << " | " << num (fw, "checks_against_catalogue", 0) << " | " << num (fw, "checks_finding_no_change", 0) << " | "
      << num (fw, "scans_started_by_file_changes", 0) << " |\n\n";

    const auto& ui = get (j, "interface");
    o << "## Interface responsiveness\n\n" << str (ui, "method") << "\n\n";
    o << "| When | Timer intervals | p50 | p95 | p99 | max | over 50 ms | over 83 ms |\n|---|---|---|---|---|---|---|---|\n";
    for (auto [label, key] : { std::pair { "While scanning", "while_scanning" }, std::pair { "Not scanning", "not_scanning" } })
    {
        const auto& g = get (ui, key);
        o << "| " << label << " | " << num (g, "ticks_counted", 0) << " | " << num (g, "p50_ms") << " ms | " << num (g, "p95_ms") << " ms | " << num (g, "p99_ms") << " ms | "
          << num (g, "max_ms_exact") << " ms | " << num (g, "over_50ms", 0) << " | " << num (g, "over_83ms", 0) << " |\n";
    }
    o << "\nPhase 1 target: no message-thread stall longer than 50 ms while scanning (no interval over 83 ms), judged on all intervals above.\n\n";
    o << "The same intervals by whether SONIC-VAULT was the active app with a visible window. When it is not, macOS may throttle its timers (App Nap) and intervals lengthen without any work on the message thread; "
         "this split explains intervals, it does not remove them from the totals. During scans the app asks macOS not to nap it.\n\n"
         "| When | In front: max | In front: over 50 ms | In front: over 83 ms | In background or hidden: intervals | over 83 ms | max |\n|---|---|---|---|---|---|---|\n";
    for (auto [label, key] : { std::pair { "While scanning", "while_scanning" }, std::pair { "Not scanning", "not_scanning" } })
    {
        const auto& g = get (ui, key);
        o << "| " << label << " | " << num (g, "in_front_max_ms") << " ms | " << num (g, "in_front_over_50ms", 0) << " | " << num (g, "in_front_over_83ms", 0) << " | "
          << num (g, "background_ticks", 0) << " | " << num (g, "background_over_83ms", 0) << " | " << num (g, "background_max_ms") << " ms |\n";
    }
    o << "\n";
    // SV-R35: foreground intervals over 83 ms outside scanning, each with what the message thread and
    // the system were doing. CPU near the interval means the message thread was busy (in timed
    // operations or in untimed drawing and event handling); CPU near zero means it was waiting or
    // not scheduled, and the events column shows what the system reported meanwhile.
    {
        const auto& fg = get (ui, "foreground_over_83ms_not_scanning").items();
        o << "Foreground intervals over 83 ms while not scanning (SV-R35; kept apart from the scanning test): " << fg.size() << ".\n\n";
        if (! fg.empty())
        {
            o << "| At | Interval | Timed operations (ms) | Not covered | Message thread CPU | Pages read from disk | Since last input | System events and states |\n|---|---|---|---|---|---|---|---|\n";
            for (auto& st : fg)
            {
                std::string ops, evs;
                for (auto& op : get (st, "operations").items())
                    ops += (ops.empty() ? "" : ", ") + std::string (get (op, "nested").asBool() ? "↳ " : "") + str (op, "operation") + " " + fixed (get (op, "ms").asNumber(), 0);
                for (auto& e : get (st, "system_events").items()) evs += (evs.empty() ? "" : "; ") + e.asString();
                const double uncovered = get (st, "interval_ms").asNumber() - 33.3 - get (st, "attributed_ms").asNumber();
                o << "| " << num (st, "at_seconds") << " s | " << num (st, "interval_ms") << " ms | " << (ops.empty() ? "none timed" : ops) << " | "
                  << fixed (std::max (0.0, uncovered), 0) << " ms | "
                  << (get (st, "message_thread_cpu_ms").isNumber() ? num (st, "message_thread_cpu_ms") + " ms" : std::string ("not measured")) << " | "
                  << (get (st, "major_page_faults").isNumber() ? num (st, "major_page_faults", 0) : std::string ("not measured")) << " | "
                  << (get (st, "ms_since_input").isNumber() ? num (st, "ms_since_input", 0) + " ms" : std::string ("no input yet")) << " | "
                  << (evs.empty() ? "none" : evs) << " |\n";
            }
            o << "\n";
        }
    }
    if (! get (ui, "longest_intervals").items().empty())
    {
        o << "Longest intervals, with the operations that ran inside them:\n\n| At | Interval | Scanning | App in front | Workers | Operations (ms) | Not covered by them |\n|---|---|---|---|---|---|---|\n";
        for (auto& st : get (ui, "longest_intervals").items())
        {
            std::string ops;
            for (auto& op : get (st, "operations").items())
                ops += (ops.empty() ? "" : ", ") + std::string (get (op, "nested").asBool() ? "↳ " : "") + str (op, "operation") + " " + fixed (get (op, "ms").asNumber(), 0);
            const double uncovered = get (st, "interval_ms").asNumber() - 33.3 - get (st, "attributed_ms").asNumber();
            o << "| " << num (st, "at_seconds") << " s | " << num (st, "interval_ms") << " ms | " << (get (st, "scanning").asBool() ? "yes" : "no") << " | "
              << (get (st, "in_front").asBool() ? "yes" : "no") << " | " << num (st, "worker_limit", 0) << " of " << num (st, "workers", 0) << " | " << (ops.empty() ? "none timed" : ops) << " | " << fixed (std::max (0.0, uncovered), 0) << " ms |\n";
        }
        o << "\n";
    }
    {
        const auto& y = get (ui, "background_transactions_held_for_interface_writes");
        o << "Interface writes (edits, ratings, undo) take the database lock ahead of the scanner: background transactions held back "
          << num (y, "count", 0) << " times, " << num (y, "total_ms", 0) << " ms in total, longest " << num (y, "max_ms") << " ms. "
             "The time an edit waited is in \"edit metadata\" below.\n\n";
    }
    if (! get (ui, "message_thread_operations").items().empty())
    {
        o << "Timed message-thread operations over the session:\n\n| Operation | Count | Total | Longest |\n|---|---|---|---|\n";
        for (auto& t : get (ui, "message_thread_operations").items())
            o << "| " << str (t, "operation") << " | " << num (t, "count", 0) << " | " << num (t, "total_ms", 0) << " ms | " << num (t, "max_ms") << " ms |\n";
        o << "\n";
    }

    const auto& se = get (j, "search");
    auto statsFromJson = [&] (const json::Value& v) { Stats s; s.n = (std::size_t) get (v, "count").asNumber(); s.p50 = get (v, "p50_ms").asNumber(); s.p95 = get (v, "p95_ms").asNumber(); s.max = get (v, "max_ms").asNumber(); return s; };
    o << "## Search latency\n\n" << str (se, "method") << "\n\n| When | Queries | p50 ms | p95 ms | max ms |\n|---|---|---|---|---|\n";
    o << statsRow ("Idle", statsFromJson (get (se, "idle"))) << statsRow ("While scanning", statsFromJson (get (se, "while_scanning")));
    const auto& pc = get (se, "performance_check");
    if (pc.isObject())
    {
        o << "\nPerformance check (Help › Run Performance Check) on " << num (pc, "samples", 0) << " samples, " << num (pc, "runs_per_query", 0) << " timed runs per query"
          << (get (pc, "while_scanning").isBool() && get (pc, "while_scanning").asBool() ? ", while a scan was running" : "") << ":\n\n";
        if (get (pc, "error").isString()) o << "Failed: " << str (pc, "error") << "\n\n";
        o << "| Query | Matches | p50 ms | p95 ms | max ms |\n|---|---|---|---|---|\n";
        for (auto& r : get (pc, "results").items())
            o << "| " << str (r, "query") << " | " << num (r, "matches", 0) << " | " << num (r, "p50_ms") << " | " << num (r, "p95_ms") << " | " << num (r, "max_ms") << " |\n";
        o << "\nOn your own library; the exit criterion is measured on 100,000 samples (below).\n\n";
    }
    else o << "\nThe performance check has not been run. Use Help › Run Performance Check, then create the report again.\n\n";
    const auto& sy = get (se, "synthetic_100k");
    if (sy.isObject())
    {
        o << "100,000-sample benchmark (Help › Run 100,000-Sample Search Benchmark): synthetic rows generated in " << num (sy, "generation_seconds")
          << " s in a temporary database, " << num (sy, "runs_per_query", 0) << " timed runs per query"
          << (get (sy, "while_scanning").isBool() && get (sy, "while_scanning").asBool() ? ", while a scan was running" : "") << ":\n\n";
        if (get (sy, "error").isString()) o << "Failed: " << str (sy, "error") << "\n\n";
        o << "| Query | Matches | Expected | Result | p50 ms | p95 ms | max ms |\n|---|---|---|---|---|---|---|\n";
        for (auto& r : get (sy, "results").items())
        {
            const bool ok = get (r, "correct").isBool() && get (r, "correct").asBool() && get (r, "expected_matches").isNumber();
            o << "| " << str (r, "query") << " | " << num (r, "matches", 0) << " | " << (get (r, "expected_matches").isNumber() ? num (r, "expected_matches", 0) : std::string ("unknown"))
              << " | " << (ok ? "correct" : "**WRONG**") << " | " << num (r, "p50_ms") << " | " << num (r, "p95_ms") << " | " << num (r, "max_ms") << " |\n";
        }
        o << "\nPhase 1 exit criterion: p95 below 100 ms for every query at 100,000 samples on the reference Mac, with every result correct "
             "(the expected counts come from the generator's own record of what it wrote; a fast wrong answer is a failure).\n\n";
        if (get (sy, "all_results_correct").isBool() && ! get (sy, "all_results_correct").asBool())
            o << "**At least one query returned the wrong number of results: the benchmark does not pass.**\n\n";
    }
    else o << "The 100,000-sample benchmark has not been run. Use Help › Run 100,000-Sample Search Benchmark, then create the report again.\n\n";

    const auto& au = get (j, "audition");
    o << "## Selection-to-sound latency\n\n" << str (au, "method") << "\n\n| Measurement | Auditions | p50 ms | p95 ms | max ms |\n|---|---|---|---|---|\n";
    o << statsRow ("Selection to first audio block (authoritative)", statsFromJson (get (au, "selection_to_first_block")));
    o << statsRow ("Audition request to first audio block", statsFromJson (get (au, "request_to_first_block")));
    o << statsRow ("Audition request to play command", statsFromJson (get (au, "request_to_play_command")));
    o << "\nThe two first-block rows cover the same auditions and end at the same point; the difference is the interface's handling of the "
         "selection before the audition is requested. The stage totals below are the same two spans.\n";
    o << "\nStages (SV-R18), in milliseconds:\n\n| Stage | Auditions | p50 | p95 | max |\n|---|---|---|---|---|\n";
    for (auto& [k, v] : get (au, "stages").members()) { std::string label = k; std::replace (label.begin(), label.end(), '_', ' '); o << statsRow (label, statsFromJson (v)); }
    o << "\nSelection to first audio block by format, length, storage and library:\n\n| Group | Auditions | p50 | p95 | max |\n|---|---|---|---|---|\n";
    for (const char* g : { "by_format", "by_length", "by_storage", "by_library" })
        for (auto& [k, v] : get (au, g).members()) o << statsRow (std::string (g + 3) + ": " + k, statsFromJson (v));
    o << "\n" << str (au, "storage_method") << " Files on another volume than their library's folder: " << num (au, "files_on_another_volume_than_their_library", 0)
      << "; files not at their path when the report was made: " << num (au, "files_not_at_their_path_when_reported", 0) << ".\n";
    o << "\nAuditions requested in this session: " << num (au, "requested", 0) << "; reached an audio block: " << num (au, "reached_first_block", 0) << ".";
    if (! get (au, "not_played_by_reason").members().empty())
    {
        o << " Not played:\n\n| Reason | Count |\n|---|---|\n";
        for (auto& [k, v] : get (au, "not_played_by_reason").members()) o << "| " << k << " | " << fixed (v.asNumber(), 0) << " |\n";
        o << "\n| Storage of the files not played | Count |\n|---|---|\n";
        for (auto& [k, v] : get (au, "not_played_by_storage").members()) o << "| " << k << " | " << fixed (v.asNumber(), 0) << " |\n";
    }
    o << "\n";
    o << "\nCache hits " << num (au, "cache_hits", 0) << ", playback started while loading " << num (au, "progressive_starts", 0)
      << ", limited to the first 10 minutes " << num (au, "limited_to_first_10_minutes", 0) << ".\n";
    o << "Playback caught up with loading (underruns, faded to silence and resumed): " << num (au, "underruns", 0)
      << "; low-watermark fades started: " << num (au, "low_watermark_fades", 0) << ".\n";
    if (get (au, "estimated_selection_to_sound_p95_ms").isNumber())
        o << "\nEstimated selection to sound at the output (first block + buffer + reported output latency): p50 " << num (au, "estimated_selection_to_sound_p50_ms")
          << " ms, p95 " << num (au, "estimated_selection_to_sound_p95_ms") << " ms. The device's reported latency is not checked against a loopback measurement.\n\n";
    else o << "\nNo auditions yet, or no audio device open.\n\n";

    {
        const auto& w = get (j, "waveforms");
        o << "## Waveforms\n\n" << str (w, "method") << " Algorithm " << str (w, "algorithm") << ".\n\n"
          << "| Measure | Count |\n|---|---|\n"
          << "| Lookups (waveforms drawn) | " << num (w, "lookups", 0) << " |\n"
          << "| Found in memory | " << num (w, "memory_hits", 0) << " |\n"
          << "| Not in memory (request queued) | " << num (w, "memory_misses", 0) << " |\n"
          << "| Requests / merged with a queued one | " << num (w, "requests", 0) << " / " << num (w, "requests_merged", 0) << " |\n"
          << "| Disk cache reads / hits / writes | " << num (w, "disk_reads", 0) << " / " << num (w, "disk_hits", 0) << " / " << num (w, "disk_writes", 0) << " |\n"
          << "| Decoded from the source (generations) / failed | " << num (w, "generations", 0) << " / " << num (w, "generation_failures", 0) << " |\n"
          << "| Generation time, total / longest | " << num (w, "generation_ms_total", 0) << " ms / " << num (w, "generation_ms_max") << " ms |\n"
          << "| Evicted from memory / from disk / outdated removed | " << num (w, "memory_evictions", 0) << " / " << num (w, "disk_evictions", 0) << " / " << num (w, "outdated_removed", 0) << " |\n"
          << "| Memory in use | " << fixed (get (w, "memory_bytes").asNumber() / 1048576.0, 1) << " MB in " << num (w, "memory_entries", 0) << " waveforms |\n"
          << "| Disk cache | " << fixed (get (w, "disk_bytes").asNumber() / 1048576.0, 1) << " MB |\n"
          << "| Disk reads or decoding on the interface thread | " << num (w, "disk_or_decoding_on_interface_thread", 0) << " (must be 0) |\n"
          << "| Decoded fewer frames than the file declares (drawn, not cached) | " << num (w, "generations_incomplete", 0) << " |\n"
          << "| Tried again after the file was not available or a read failed | " << num (w, "retries_after_failure", 0) << " |\n"
          << "| Cache entries rejected (damaged; made again) / cache file errors / cache file set aside | " << num (w, "disk_entries_rejected", 0) << " / "
          << num (w, "disk_errors", 0) << " / " << num (w, "disk_cache_rebuilt", 0) << (get (w, "disk_cache_disabled").isBool() && get (w, "disk_cache_disabled").asBool() ? " (memory only for this session)" : "") << " |\n\n";
        // Why generation failed, by reason (no file names).
        const auto& reasons = get (w, "generation_failures_by_reason");
        if (reasons.isObject() && ! reasons.members().empty())
        {
            auto label = [] (const std::string& c) -> std::string
            {
                if (c == "not_available") return "the file was not reachable (moved, renamed, or its drive asleep or away)";
                if (c == "cloud_placeholder") return "online-only file, not downloaded";
                if (c == "no_audio") return "the file holds no audio";
                if (c == "empty") return "empty file";
                if (c == "read_error") return "could not be read from the disk";
                if (c == "decode_error") return "could not be decoded";
                if (c == "truncated") return "shorter than its header says";
                if (c == "bad_header") return "damaged header";
                if (c == "not_audio") return "not recognised as audio";
                if (c == "codec_unsupported") return "a codec this build does not decode";
                if (c == "open_failed") return "could not be opened";
                return c;
            };
            o << "Waveforms that could not be made, by reason (files whose analysis already failed are not asked for; Library Health lists them):\n\n"
              << "| Reason | Count |\n|---|---|\n";
            for (auto& [code, n] : reasons.members()) o << "| " << label (code) << " (" << code << ") | " << (std::int64_t) n.asNumber() << " |\n";
            o << "\n";
        }
    }
    o << "## Not covered by this report\n\n"
         "Visual comparison with the mockup, drag-and-drop into a DAW, running on macOS 13, and screenshot-baseline approval are checked by hand "
         "(see the testing guide).\n";
    return o.str();
}

void AppModel::reportAsync (std::function<void (std::string markdown, std::string json, std::string error)> done)
{
    StallScope stallScope ("report: request");
    const auto flag = alive;
    const fs::path file = opts.database, peaksFile = opts.peaks;
    const auto auditioned = auditionedSampleIds();
    background.push_back (std::async (std::launch::async, [this, flag, file, peaksFile, done, auditioned]
    {
        json::Value lib;
        std::map<std::int64_t, library::SampleFileLocation> files;
        std::string error;
        try
        {
            auto conn = db::Database::open (file);
            lib = libraryStatsJson (*conn, file, peaksFile);
            files = library::locateSampleFiles (*conn, auditioned);      // closeout: each auditioned file's own volume
        }
        catch (const std::exception& e) { error = e.what(); }
        // The rest of the report is the app's own measurements: assembled on the message thread.
        juce::MessageManager::callAsync ([this, flag, done, lib = std::move (lib), files = std::move (files), error]
        {
            if (! *flag || ! done) return;
            if (! error.empty()) { done ({}, {}, error); return; }
            auditionFiles = files;
            auditionFilesChecked = true;
            done (evidenceMarkdown (&lib), evidenceJson (&lib), {});
        });
    }));
}

} // namespace sv::gui
