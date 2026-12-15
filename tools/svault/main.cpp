// svault — command-line access to the headless libraries (R-2.12). Every command opens the same
// database the app uses unless --db is given. Nothing here writes to library folders.
#include "Synthetic.h"
#include "sv/analysis/Features.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/library/Stages.h"
#include "sv/platform/Platform.h"
#include "sv/search/Search.h"
#include "sv/core/Json.h"
#include "sv/core/Util.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <thread>

namespace fs = std::filesystem;
using namespace sv;

namespace {

struct Args
{
    std::vector<std::string> positional;
    std::map<std::string, std::string> options;
    bool flag (const std::string& k) const { return options.count (k) > 0; }
    std::string get (const std::string& k, const std::string& d = {}) const { auto it = options.find (k); return it == options.end() ? d : it->second; }
};

Args parseArgs (int argc, char** argv)
{
    Args a;
    for (int i = 1; i < argc; ++i)
    {
        std::string s = argv[i];
        if (startsWith (s, "--"))
        {
            const auto eq = s.find ('=');
            if (eq != std::string::npos) a.options[s.substr (2, eq - 2)] = s.substr (eq + 1);
            else if (i + 1 < argc && ! startsWith (argv[i + 1], "--") && s != "--full" && s != "--json" && s != "--favourites" && s != "--all")
                a.options[s.substr (2)] = argv[++i];
            else a.options[s.substr (2)] = "1";
        }
        else a.positional.push_back (s);
    }
    return a;
}

fs::path dbPath (const Args& a) { return a.flag ("db") ? fs::path (a.get ("db")) : platform::appDataFolder() / "library.sqlite"; }
fs::path peaksPath (const Args& a) { return a.flag ("db") ? fs::path (a.get ("db")).parent_path() / "peaks.sqlite" : platform::cacheFolder() / "peaks.sqlite"; }

int usage()
{
    std::puts (SV_PRODUCT_NAME " command-line tool " SV_VERSION "\n"
               "usage: svault [--db FILE] <command> [options]\n"
               "  add-library PATH [--name NAME]      register a folder (read-only)\n"
               "  libraries                           list libraries and their state\n"
               "  scan [--library ID] [--full] [--threads N] [--suggestions]  (--suggestions: tempo, key and root-note suggestions, as the app)\n"
               "  query TEXT [--limit N] [--json]     search (\"dark reese bass F#\", \"breaks 165-180\")\n"
               "  info ID                             everything known about one sample\n"
               "  health                              library health report\n"
               "  integrity                           database integrity and foreign-key check\n"
               "  backup FILE                         online backup of the database\n"
               "  reclassify [--library ID] [--all]   re-run outdated name, folder and content-type classification (no decoding)\n"
               "  gen-rows --count N [--seed S]       synthetic rows for search benchmarks (no audio)\n"
               "  gen-library DIR --count N [--seed S] generated WAV files for scan benchmarks\n"
               "  gen-showcase DIR                    the small library used for GUI screenshots\n"
               "  gen-waveform-set DIR                reference signals for waveform renderings (SV-R32)\n"
               "  seed-showcase                       demo collections for screenshots (after scanning the showcase)\n"
               "  bench-search [--runs N] [--out FILE] search latency p50/p95/max per query\n"
               "  bench-scan DIR [--threads N] [--suggestions] [--out FILE]  scan throughput on a generated library");
    return 2;
}


json::Value environment (db::Database& db)
{
    json::Value e = json::Value::object();
#if defined(__APPLE__)
    e.set ("os", "macOS");
#elif defined(_WIN32)
    e.set ("os", "Windows");
#else
    e.set ("os", "Linux");
#endif
    e.set ("threads", (int) std::thread::hardware_concurrency());
    e.set ("sqlite", db.sqliteVersion());
    if (const char* c = std::getenv ("SV_COMMIT")) e.set ("commit", c);
    if (const char* r = std::getenv ("SV_RUNNER")) e.set ("runner", r);
    e.set ("measured_at", nowIso());
    return e;
}

void printProgress (const library::ScanProgress& p)
{
    static const char* states[] = { "idle", "discovering", "analysing", "paused", "finished", "cancelled", "failed" };
    const double eta = p.etaSeconds();
    std::fprintf (stderr, "\r%-11s found %lld  analysed %lld  skipped %lld  failed %lld  %s      ", states[p.state.load()],
                  (long long) p.discovered.load(), (long long) p.analysed.load(), (long long) p.skipped.load(), (long long) p.failed.load(),
                  eta >= 0 ? ("ETA " + std::to_string ((int) eta) + " s").c_str() : "");
}

} // namespace

int main (int argc, char** argv)
{
    const Args a = parseArgs (argc, argv);
    if (a.positional.empty()) return usage();
    const std::string cmd = a.positional[0];
    try
    {
        if (cmd == "gen-library" || cmd == "gen-showcase" || cmd == "gen-waveform-set")
        {
            if (a.positional.size() < 2) return usage();
            if (cmd == "gen-showcase") svault::generateShowcase (a.positional[1]);
            else if (cmd == "gen-waveform-set") svault::generateWaveformSet (a.positional[1]);
            else svault::generateLibrary (a.positional[1], std::stoi (a.get ("count", "1000")), (unsigned) std::stoul (a.get ("seed", "1")));
            return 0;
        }
        auto db = db::openLibraryDatabase (dbPath (a));
        if (cmd == "add-library")
        {
            if (a.positional.size() < 2) return usage();
            const auto id = library::registerLibrary (*db, a.positional[1], a.get ("name"));
            std::printf ("registered library %lld\n", (long long) id);
        }
        else if (cmd == "libraries")
        {
            library::refreshVolumeStates (*db);
            for (auto& l : library::listLibraries (*db))
                std::printf ("%lld  %-24s %-8s %s\n", (long long) l.id, l.name.c_str(), l.online ? "online" : "offline", pathToUtf8 (l.root).c_str());
        }
        else if (cmd == "scan")
        {
            library::ScanOptions o;
            o.full = a.flag ("full");
            o.threads = (std::size_t) std::stoul (a.get ("threads", "0"));
            o.peaksDatabase = peaksPath (a);
            o.suggestions = a.flag ("suggestions");   // Stream D (D-51): as the app's scans
            db.reset();
            library::Scanner s (dbPath (a), o);
            s.start (std::stoll (a.get ("library", "0")));
            while (s.running()) { printProgress (s.progress()); std::this_thread::sleep_for (std::chrono::milliseconds (500)); }
            s.wait();
            printProgress (s.progress());
            std::fputc ('\n', stderr);
            for (auto& w : s.warnings()) std::fprintf (stderr, "warning: %s\n", w.c_str());   // SV-R42: folders that could not be read
            if (! s.lastError().empty()) { std::fprintf (stderr, "%s\n", s.lastError().c_str()); return 1; }
            if (o.suggestions)
                std::fprintf (stderr, "suggestions: %lld files in %.2f s\n", (long long) s.progress().suggestionDone.load(), s.progress().suggestionSeconds.load());
        }
        else if (cmd == "query")
        {
            const auto vocab = library::Vocabulary::load (*db);
            std::string text;
            for (std::size_t i = 1; i < a.positional.size(); ++i) text += (i > 1 ? " " : "") + a.positional[i];
            auto pq = search::parseQueryText (vocab, text);
            pq.query.limit = std::stoi (a.get ("limit", "50"));
            if (a.flag ("favourites")) pq.query.favouritesOnly = true;
            search::Engine e (*db, vocab);
            const auto total = e.count (pq.query);
            pq.query.expectedMatches = total;
            const auto rows = e.run (pq.query);
            if (a.flag ("json"))
            {
                json::Value out = json::Value::object();
                json::Value chips = json::Value::array();
                for (auto& c : pq.chips) { json::Value o = json::Value::object(); o.set ("kind", c.kind); o.set ("label", c.label); chips.push (o); }
                out.set ("chips", chips); out.set ("text", pq.query.text); out.set ("total", total);
                json::Value rs = json::Value::array();
                for (auto& r : rows)
                {
                    json::Value o = json::Value::object();
                    o.set ("id", r.id); o.set ("filename", r.filename); o.set ("folder", r.folder); o.set ("category", r.categorySlug);
                    if (r.bpm) o.set ("bpm", *r.bpm);
                    if (r.rootMidi) o.set ("root", midiNoteName (*r.rootMidi));
                    rs.push (o);
                }
                out.set ("rows", rs);
                std::puts (json::write (out).c_str());
            }
            else
            {
                for (auto& c : pq.chips) std::printf ("[%s] ", c.label.c_str());
                std::printf ("%s%lld results\n", pq.query.text.empty() ? "" : ("text \"" + pq.query.text + "\"  ").c_str(), (long long) total);
                for (auto& r : rows)
                    std::printf ("%6lld  %-46s %-18s %6s %4s %5.2fs\n", (long long) r.id, r.filename.c_str(), r.categoryName.c_str(),
                                 r.bpm ? std::to_string ((int) std::lround (*r.bpm)).c_str() : "", r.rootMidi ? midiNoteName (*r.rootMidi).c_str() : "",
                                 (double) r.durationMs / 1000.0);
            }
        }
        else if (cmd == "info")
        {
            if (a.positional.size() < 2) return usage();
            const auto id = std::stoll (a.positional[1]);
            auto st = db->prepare ("SELECT s.filename, fo.rel_path, s.status, s.container, s.codec, s.sample_rate, s.bit_depth, s.channels, s.duration_ms FROM sample_files s JOIN folders fo ON fo.id = s.folder_id WHERE s.id = ?1");
            st.bind (1, id);
            if (! st.step()) { std::fprintf (stderr, "no sample %lld\n", (long long) id); return 1; }
            std::printf ("%s\n  folder %s\n  status %s\n  format %s %s %d Hz %d-bit %d ch %.3f s\n", st.text (0).c_str(), st.text (1).c_str(), st.text (2).c_str(),
                         st.text (3).c_str(), st.text (4).c_str(), st.int32 (5), st.int32 (6), st.int32 (7), st.int64 (8) / 1000.0);
            auto at = db->prepare ("SELECT attr_key, COALESCE(value_text, CAST(value_num AS TEXT)), source, confidence, locked, has_conflict FROM sample_attributes WHERE sample_id = ?1");
            at.bind (1, id);
            while (at.step()) std::printf ("  %-10s %-12s %s %.2f%s%s\n", at.text (0).c_str(), at.text (1).c_str(), at.text (2).c_str(), at.real (3),
                                           at.int32 (4) ? " locked" : "", at.int32 (5) ? " (sources disagree)" : "");
            auto lb = db->prepare ("SELECT t.slug, l.state, l.source, l.confidence, l.is_primary FROM sample_labels l JOIN taxonomy t ON t.id = l.taxon_id WHERE l.sample_id = ?1 ORDER BY l.confidence DESC");
            lb.bind (1, id);
            while (lb.step()) std::printf ("  label %-24s %s %s %.2f%s\n", lb.text (0).c_str(), lb.text (1).c_str(), lb.text (2).c_str(), lb.real (3), lb.int32 (4) ? " primary" : "");
            auto fe = db->prepare ("SELECT peak_dbfs, rms_dbfs, loudness_lufs, true_peak_dbtp, f0_hz, f0_confidence, pitch_gate, clipped_samples, lead_silence_ms, tail_silence_ms,"
                                   " json_extract(extra_json, '$.loudness_convention'), json_extract(extra_json, '$.loudness_note') FROM sample_features WHERE sample_id = ?1");
            fe.bind (1, id);
            if (fe.step())
            {
                std::printf ("  peak %.2f dBFS  rms %.2f dBFS  loudness %s LUFS  true peak %.2f dBTP\n  pitch %s (%.1f Hz, conf %.2f)  clipped %lld  silence %.0f/%.0f ms\n",
                             fe.real (0), fe.real (1), fe.isNull (2) ? "n/a" : std::to_string (fe.real (2)).c_str(), fe.real (3), fe.text (6).c_str(),
                             fe.real (4), fe.real (5), (long long) fe.int64 (7), fe.real (8), fe.real (9));
                if (! fe.isNull (10))
                    std::printf ("  loudness method %s%s%s\n", fe.text (10).c_str(), fe.isNull (11) ? "" : "; ", fe.isNull (11) ? "" : fe.text (11).c_str());
            }
        }
        else if (cmd == "health")
        {
            library::refreshVolumeStates (*db);
            std::fputs (library::healthReport (*db).text().c_str(), stdout);
        }
        else if (cmd == "integrity")
        {
            const auto r = db->checkIntegrity (false);
            std::puts (r.ok ? "ok" : "problems found:");
            for (auto& p : r.problems) std::puts (p.c_str());
            return r.ok ? 0 : 1;
        }
        else if (cmd == "backup")
        {
            if (a.positional.size() < 2) return usage();
            db->backupTo (a.positional[1]);
            std::printf ("backed up to %s\n", a.positional[1].c_str());
        }
        else if (cmd == "reclassify")
        {
            // Metadata only: names, folders, content type and label resolution; no audio is decoded.
            const auto t0 = monotonicSeconds();
            library::MetadataFilter f;
            f.libraryId = std::stoll (a.get ("library", "0"));
            f.force = a.flag ("all");
            std::printf ("%lld files with outdated classification\n", (long long) library::outdatedMetadataCount (*db, f.libraryId));
            const auto n = library::updateMetadata (*db, f, false);
            std::printf ("reclassified %lld files in %.1f s (no audio decoded)\n", (long long) n, monotonicSeconds() - t0);
        }
        else if (cmd == "seed-showcase")
        {
            svault::seedShowcaseCollections (*db);
            std::puts ("seeded showcase collections");
        }
        else if (cmd == "gen-rows")
        {
            const auto t0 = monotonicSeconds();
            const auto truth = svault::generateRows (*db, std::stoi (a.get ("count", "100000")), (unsigned) std::stoul (a.get ("seed", "1")));
            db->exec ("ANALYZE");
            std::printf ("generated rows in %.1f s\nexpected matches (from the generator's record):\n", monotonicSeconds() - t0);
            for (const auto& c : search::standardBenchmarkCases())
                std::printf ("  %-36s %lld\n", c.name.c_str(), (long long) svault::expectedMatches (truth, c.name));
        }
        else if (cmd == "bench-search")
        {
            const auto vocab = library::Vocabulary::load (*db);
            search::Engine e (*db, vocab);
            const int runs = std::stoi (a.get ("runs", "50"));
            json::Value out = json::Value::object();
            out.set ("benchmark", "search");
            out.set ("samples", db->scalarInt ("SELECT count(*) FROM sample_files"));
            out.set ("runs_per_query", runs);
            out.set ("method", "Engine::count then Engine::run (first page of 200, sorted by name), as the app does; wall clock, warm cache, after one warm-up run");
            out.set ("environment", environment (*db));
            json::Value results = json::Value::array();
            std::printf ("%-36s %8s %8s %8s %8s\n", "query", "rows", "p50 ms", "p95 ms", "max ms");
            for (auto& r : search::runBenchmark (e, vocab, search::standardBenchmarkCases(), runs))
            {
                std::printf ("%-36s %8lld %8.1f %8.1f %8.1f\n", r.name.c_str(), (long long) r.matches, r.p50Ms, r.p95Ms, r.maxMs);
                json::Value j = json::Value::object();
                j.set ("query", r.name); j.set ("matches", r.matches);
                j.set ("p50_ms", r.p50Ms); j.set ("p95_ms", r.p95Ms); j.set ("max_ms", r.maxMs);
                results.push (j);
            }
            out.set ("results", results);
            if (a.flag ("out")) { fs::create_directories (fs::path (a.get ("out")).parent_path()); std::ofstream (a.get ("out")) << json::write (out) << "\n"; }
        }
        else if (cmd == "bench-scan")
        {
            if (a.positional.size() < 2) return usage();
            const fs::path root = a.positional[1];
            library::registerLibrary (*db, root, "bench");
            std::int64_t bytes = 0, files = 0;
            for (auto& f : fs::recursive_directory_iterator (root)) if (f.is_regular_file()) { bytes += (std::int64_t) f.file_size(); ++files; }
            library::ScanOptions o;
            o.threads = (std::size_t) std::stoul (a.get ("threads", "0"));
            o.peaksDatabase = dbPath (a).parent_path() / "peaks.sqlite";
            o.suggestions = a.flag ("suggestions");   // Stream D (D-51): the suggestion pass after the decode pass
            db.reset();
            library::Scanner s (dbPath (a), o);
            const auto t0 = monotonicSeconds();
            s.start();
            s.wait();
            const double secs = monotonicSeconds() - t0;
            auto db2 = db::openLibraryDatabase (dbPath (a));
            json::Value out = json::Value::object();
            out.set ("benchmark", "scan");
            out.set ("files", files); out.set ("bytes", bytes);
            out.set ("threads", (int) (o.threads ? o.threads : std::max (1u, std::thread::hardware_concurrency() - 1)));
            out.set ("seconds", secs); out.set ("files_per_second", (double) files / secs); out.set ("mb_per_second", (double) bytes / 1e6 / secs);
            out.set ("analysed", s.progress().analysed.load()); out.set ("failed", s.progress().failed.load());
            if (o.suggestions) { out.set ("suggestion_files", s.progress().suggestionDone.load()); out.set ("suggestion_seconds", s.progress().suggestionSeconds.load()); }
            out.set ("method", "full first scan of a generated library: discovery, decode, hashes, peaks, measurements, name parsing, database writes; files in the OS cache");
            out.set ("environment", environment (*db2));
            std::printf ("%lld files, %.1f MB in %.2f s: %.0f files/s, %.1f MB/s\n", (long long) files, bytes / 1e6, secs, files / secs, bytes / 1e6 / secs);
            if (a.flag ("out")) { fs::create_directories (fs::path (a.get ("out")).parent_path()); std::ofstream (a.get ("out")) << json::write (out) << "\n"; }
        }
        else return usage();
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "error: %s\n", e.what());
        return 1;
    }
    return 0;
}
