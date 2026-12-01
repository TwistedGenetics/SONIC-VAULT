// Evidence collected by the app for the Phase 1 exit criteria (independent review §21): scan
// throughput, interface responsiveness while scanning, search latency on the user's own database,
// and selection-to-sound latency on the user's audio device. The report holds counts and timings
// only; it never contains file names, folder names or paths, so it can be shared as it is.
#include "AppModel.h"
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
    r.discovered = p.discovered; r.analysed = p.analysed; r.failed = p.failed; r.skipped = p.skipped; r.missing = p.missing; r.bytes = p.bytes;
    const double end = p.finishedAt.load() > 0 ? p.finishedAt.load() : monotonicSeconds();
    r.wallSeconds = end - p.startedAt.load();
    r.analysisSeconds = p.analysingSince.load() > 0 ? end - p.analysingSince.load() : 0;
    r.cpuSeconds = processCpuSeconds() - scanStartCpu;
    r.peakRssMb = processPeakRssMb();
    r.analysisThreads = (int) std::max (1u, std::thread::hardware_concurrency() - 1);   // ScanOptions::threads = 0
    scans.push_back (r);
}

void AppModel::startSyntheticBenchmark (std::function<void()> done)
{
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

std::string AppModel::evidenceJson()
{
    json::Value j = json::Value::object();
    j.set ("report", "sonic-vault-health-engineering/1");
    j.set ("generated_at", nowIso());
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
        }
    if (audio.members().empty()) audio.set ("device", "none open");
    j.set ("audio", audio);

    library::refreshVolumeStates (*db);
    const auto h = library::healthReport (*db);
    json::Value lib = json::Value::object();
    std::int64_t online = 0, offline = 0;
    for (auto& l : library::listLibraries (*db)) (l.online ? online : offline)++;
    lib.set ("libraries_online", online); lib.set ("libraries_offline", offline);
    lib.set ("samples", h.samples); lib.set ("analysed", h.analysed); lib.set ("pending", h.pending);
    lib.set ("missing", h.missing); lib.set ("offline", h.offline); lib.set ("corrupt", h.corrupt); lib.set ("unsupported", h.unsupported);
    lib.set ("clipped", h.clipped); lib.set ("duplicate_groups", h.duplicateGroups); lib.set ("duplicate_files", h.duplicateFiles);
    lib.set ("user_edited", h.userEdited);
    lib.set ("total_gb", (double) db->scalarInt ("SELECT COALESCE(sum(size_bytes), 0) FROM sample_files WHERE status <> 'trashed'") / 1e9);
    lib.set ("total_hours", (double) db->scalarInt ("SELECT COALESCE(sum(duration_ms), 0) FROM sample_files WHERE status = 'analysed'") / 3.6e6);
    json::Value formats = json::Value::object();
    auto st = db->prepare ("SELECT COALESCE(container, extension), count(*) FROM sample_files WHERE status <> 'trashed' GROUP BY 1 ORDER BY 2 DESC");
    while (st.step()) formats.set (st.text (0), st.int64 (1));
    lib.set ("files_by_format", formats);
    // SV-R13, SV-R14, SV-R16 breakdowns (codes and counts only).
    auto countBy = [&] (const std::string& sql)
    {
        json::Value o = json::Value::object();
        auto q = db->prepare (sql);
        while (q.step()) o.set (q.isNull (0) ? std::string ("not set") : q.text (0), q.int64 (1));
        return o;
    };
    lib.set ("content_types", countBy ("SELECT COALESCE(content_type_user, content_type), count(*) FROM sample_files WHERE status = 'analysed' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("clip_status", countBy ("SELECT f.clip_status, count(*) FROM sample_features f JOIN sample_files s ON s.id = f.sample_id WHERE s.status = 'analysed' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("unreadable_by_reason", countBy ("SELECT error_code, count(*) FROM sample_files WHERE status = 'corrupt' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("unsupported_by_reason", countBy ("SELECT error_code, count(*) FROM sample_files WHERE status = 'unsupported' GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("failures_by_extension", countBy ("SELECT extension, count(*) FROM sample_files WHERE status IN ('corrupt', 'unsupported') GROUP BY 1 ORDER BY 2 DESC"));
    lib.set ("truncated_but_analysed", db->scalarInt ("SELECT count(*) FROM sample_features WHERE json_extract(extra_json, '$.warning') LIKE 'truncated%'"));
    lib.set ("decoded_by_platform_fallback", db->scalarInt ("SELECT count(*) FROM sample_features WHERE json_extract(extra_json, '$.decoder') LIKE '%fallback%'"));
    lib.set ("database_mb", fileMb (opts.database));
    lib.set ("peak_cache_mb", fileMb (opts.peaks));
    j.set ("library", lib);

    json::Value scanArr = json::Value::array();
    for (auto& r : scans)
    {
        json::Value s = json::Value::object();
        s.set ("kind", r.full ? "full" : "incremental"); s.set ("outcome", r.outcome);
        s.set ("discovered", r.discovered); s.set ("analysed", r.analysed); s.set ("failed", r.failed); s.set ("unchanged_skipped", r.skipped); s.set ("missing", r.missing);
        s.set ("bytes_read", r.bytes); s.set ("wall_seconds", r.wallSeconds); s.set ("analysis_seconds", r.analysisSeconds);
        s.set ("files_per_second", r.analysisSeconds > 0 ? (double) (r.analysed + r.failed) / r.analysisSeconds : 0.0);
        s.set ("mb_per_second", r.analysisSeconds > 0 ? (double) r.bytes / 1e6 / r.analysisSeconds : 0.0);
        s.set ("process_cpu_seconds", r.cpuSeconds); s.set ("peak_memory_mb", r.peakRssMb); s.set ("analysis_threads", r.analysisThreads);
        scanArr.push (s);
    }
    j.set ("scans", scanArr);

    json::Value ui = json::Value::object();
    ui.set ("method", "Gaps between 30 Hz timer callbacks on the message thread while a scan runs (expected 33.3 ms). A gap of 83.3 ms means the thread was blocked about 50 ms.");
    ui.set ("gaps", statsJson (stats (stallsDuringScanMs)));
    ui.set ("gaps_over_50ms", (std::int64_t) std::count_if (stallsDuringScanMs.begin(), stallsDuringScanMs.end(), [] (double g) { return g > 50; }));
    ui.set ("gaps_over_83ms", (std::int64_t) std::count_if (stallsDuringScanMs.begin(), stallsDuringScanMs.end(), [] (double g) { return g > 83.3; }));
    j.set ("interface_while_scanning", ui);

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
    au.set ("method", "Selection to the first audio block that contains the new sound (steady clock, read on the audio thread), and to the play command; the device's buffer and reported output latency are added for the estimate at the output.");
    au.set ("selection_to_first_block", statsJson (stats (auditionFirstBlockMs)));
    // Round 4, Q4: progressive playback catching up with the loader (counted on the audio thread).
    au.set ("underruns", (std::int64_t) engine.underruns());
    au.set ("low_watermark_fades", (std::int64_t) engine.lowWatermarkEvents());
    au.set ("selection_to_play_command", statsJson (stats (auditionLatencyMs)));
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
        st.set ("selection_to_first_block", stage (&AuditionRecord::totalMs));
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
        au.set ("by_storage", group ([] (const AuditionRecord& a) { return a.location; }));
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
    return json::write (j);
}

std::string AppModel::evidenceMarkdown()
{
    const auto parsed = json::parse (evidenceJson());
    const json::Value j = parsed ? *parsed : json::Value::object();
    auto get = [] (const json::Value& v, const std::string& k) -> const json::Value& { return v[k]; };
    auto num = [&] (const json::Value& v, const std::string& k, int decimals = 1) { const auto& x = get (v, k); return x.isNumber() ? fixed (x.asNumber(), decimals) : std::string ("-"); };
    auto str = [&] (const json::Value& v, const std::string& k) { const auto& x = get (v, k); return x.isString() && ! x.asString().empty() ? x.asString() : std::string ("-"); };

    std::ostringstream o;
    o << "# SONIC-VAULT health and engineering report\n\n";
    o << "Generated " << str (j, "generated_at") << " by the app on this computer.\n\n";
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

    o << "## Scans in this session\n\n";
    if (get (j, "scans").items().empty()) o << "No scan finished while the app was open. Use Library › Rescan or add a library, then create the report again.\n\n";
    else
    {
        o << "| Kind | Outcome | Analysed | Failed | Unchanged | Data read | Time | Files/s | MB/s | CPU time | Peak memory |\n|---|---|---|---|---|---|---|---|---|---|---|\n";
        for (auto& s : get (j, "scans").items())
            o << "| " << str (s, "kind") << " | " << str (s, "outcome") << " | " << num (s, "analysed", 0) << " | " << num (s, "failed", 0) << " | " << num (s, "unchanged_skipped", 0)
              << " | " << fixed (get (s, "bytes_read").asNumber() / 1e6, 1) << " MB | " << num (s, "wall_seconds") << " s (analysis " << num (s, "analysis_seconds") << " s) | "
              << num (s, "files_per_second") << " | " << num (s, "mb_per_second") << " | " << num (s, "process_cpu_seconds") << " s | " << num (s, "peak_memory_mb", 0) << " MB |\n";
        const auto threads = get (get (j, "scans").items().back(), "analysis_threads").asNumber();
        o << "\nCPU time is the whole app's, and peak memory is the app's highest so far. Analysis used " << fixed (threads, 0) << (threads == 1 ? " thread" : " threads")
          << "; MB/s and files/s are over the analysis stage.\n\n";
    }

    const auto& ui = get (j, "interface_while_scanning");
    const auto& gaps = get (ui, "gaps");
    o << "## Interface responsiveness while scanning\n\n" << str (ui, "method") << "\n\n";
    if (get (gaps, "count").asNumber() <= 0) o << "Not measured: no scan ran while the app was open.\n\n";
    else
        o << "| Timer ticks | p50 | p95 | p99 | max | gaps > 50 ms | gaps > 83 ms |\n|---|---|---|---|---|---|---|\n| " << num (gaps, "count", 0) << " | " << num (gaps, "p50_ms") << " ms | "
          << num (gaps, "p95_ms") << " ms | " << num (gaps, "p99_ms") << " ms | " << num (gaps, "max_ms") << " ms | " << num (ui, "gaps_over_50ms", 0) << " | " << num (ui, "gaps_over_83ms", 0) << " |\n\n"
          << "Phase 1 target: no message-thread stall longer than 50 ms.\n\n";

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
    o << statsRow ("Selection to first audio block", statsFromJson (get (au, "selection_to_first_block")));
    o << statsRow ("Selection to play command", statsFromJson (get (au, "selection_to_play_command")));
    o << "\nStages (SV-R18), in milliseconds:\n\n| Stage | Auditions | p50 | p95 | max |\n|---|---|---|---|---|\n";
    for (auto& [k, v] : get (au, "stages").members()) { std::string label = k; std::replace (label.begin(), label.end(), '_', ' '); o << statsRow (label, statsFromJson (v)); }
    o << "\nSelection to first audio block by format, length and storage:\n\n| Group | Auditions | p50 | p95 | max |\n|---|---|---|---|---|\n";
    for (const char* g : { "by_format", "by_length", "by_storage" })
        for (auto& [k, v] : get (au, g).members()) o << statsRow (std::string (g + 3) + ": " + k, statsFromJson (v));
    o << "\nCache hits " << num (au, "cache_hits", 0) << ", playback started while loading " << num (au, "progressive_starts", 0)
      << ", limited to the first 10 minutes " << num (au, "limited_to_first_10_minutes", 0) << ".\n";
    o << "Playback caught up with loading (underruns, faded to silence and resumed): " << num (au, "underruns", 0)
      << "; low-watermark fades started: " << num (au, "low_watermark_fades", 0) << ".\n";
    if (get (au, "estimated_selection_to_sound_p95_ms").isNumber())
        o << "\nEstimated selection to sound at the output (first block + buffer + reported output latency): p50 " << num (au, "estimated_selection_to_sound_p50_ms")
          << " ms, p95 " << num (au, "estimated_selection_to_sound_p95_ms") << " ms. The device's reported latency is not checked against a loopback measurement.\n\n";
    else o << "\nNo auditions yet, or no audio device open.\n\n";

    o << "## Not covered by this report\n\n"
         "Visual comparison with the mockup, drag-and-drop into a DAW, running on macOS 13, and screenshot-baseline approval are checked by hand "
         "(see the testing guide).\n";
    return o.str();
}

} // namespace sv::gui
