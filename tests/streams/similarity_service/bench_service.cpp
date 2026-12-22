// Measurements for sv_similarity_service (Stream E, session of 15 December 2026). Hidden ([.]): not run by ctest.
// Run through the shared slot:
//   svrun.sh E-bench build/local-libs/tests/sv_tests_similarity_service "[.bench]" --out FILE
// 1. Exact search (BruteForceIndex, float16) at the two vector sizes the app stores (66 and 160 values), at 10k
//    and 100k items: random unit vectors (the cost of exact search does not depend on the values), 200 queries
//    each, one thread: p50 and p95 latency, and heap bytes.
// 2. The service end to end on a generated library of SV_BENCH_FILES WAV files (default 1,000; random detuned
//    saw one-shots, some with noise, and gain and 48 kHz variants of some): scan, indexing time per decoded audio,
//    fingerprint comparisons, cache bytes per item, findSimilar + duplicatesOf latency with rows (the query the
//    Similar tab makes on its worker), p50 and p95 over every sample, and the near-duplicate suggestions against the
//    generator's truth (variants share a file stem): precision and recall on this generated set only.
// 3. near-duplicate/0.2-proto (NEAR-DUPLICATE-0.2-PROTOCOL.md): the same suggestions through the duration gate.
//    SV_BENCH_SEED: the generator's seed (default 20261215, development; 602 is the fresh set F2, run once).
//    SV_BENCH_GRID=1: every grid setting of the protocol (development seed only; refused on any other seed).
//    SV_BENCH_GATE="minRatio,slackSeconds": the one setting to report (the frozen one, for F2).
// Generated data only: these are cost measurements, not accuracy.
#include <catch2/catch_test_macros.hpp>
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/similarity/Fingerprint.h"
#include "sv/similarity/NearDuplicates.h"
#include "sv/similarity/VectorIndex.h"
#include "sv/similarity_service/LibrarySimilarity.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <optional>
#include <random>
#include <set>

namespace fs = std::filesystem;
namespace svc = sv::similarity::service;
using clk = std::chrono::steady_clock;

namespace {

double ms (clk::duration d) { return std::chrono::duration<double, std::milli> (d).count(); }

double percentile (std::vector<double> v, double p)
{
    if (v.empty()) return -1;
    std::sort (v.begin(), v.end());
    return v[(std::size_t) std::min<double> ((double) v.size() - 1, std::floor (p * (double) (v.size() - 1) + 0.5))];
}

std::vector<float> unitVector (std::mt19937_64& g, int dim)
{
    std::normal_distribution<float> d;
    std::vector<float> v ((std::size_t) dim);
    double n = 0;
    for (auto& x : v) { x = d (g); n += (double) x * x; }
    for (auto& x : v) x = (float) (x / std::sqrt (n));
    return v;
}

} // namespace

TEST_CASE ("bench: exact search at the app's vector sizes", "[.bench][similarity]")
{
    for (const int dim : { 66, 160 })
        for (const int n : { 10000, 100000 })
        {
            std::mt19937_64 g (20261215 + (unsigned) dim + (unsigned) n);
            sv::similarity::BruteForceIndex index (dim);
            for (int i = 0; i < n; ++i)
            {
                const auto v = unitVector (g, dim);
                index.add (i + 1, v.data());
            }
            std::vector<double> t;
            for (int q = 0; q < 200; ++q)
            {
                const auto v = unitVector (g, dim);
                sv::similarity::SearchParams sp;
                sp.k = 48;
                const auto t0 = clk::now();
                const auto r = index.search (v.data(), sp);
                t.push_back (ms (clk::now() - t0));
                REQUIRE (r.size() == 48);
            }
            std::printf ("exact float16 search, dim %d, %d items: p50 %.3f ms, p95 %.3f ms, index %.1f MiB (200 queries, k 48)\n", dim, n,
                         percentile (t, 0.5), percentile (t, 0.95), (double) index.memoryBytes() / 1048576.0);
        }
}

TEST_CASE ("bench: the similarity service on a generated library", "[.bench][similarity]")
{
    const int files = std::getenv ("SV_BENCH_FILES") ? std::atoi (std::getenv ("SV_BENCH_FILES")) : 1000;
    const unsigned seed = std::getenv ("SV_BENCH_SEED") ? (unsigned) std::strtoul (std::getenv ("SV_BENCH_SEED"), nullptr, 10) : 20261215u;
    const bool grid = std::getenv ("SV_BENCH_GRID") != nullptr;
    REQUIRE ((! grid || seed == 20261215u));   // the grid is development: only on the development seed (protocol)
    std::optional<sv::similarity::DurationGate> frozen;
    if (const char* gate = std::getenv ("SV_BENCH_GATE"))
    {
        sv::similarity::DurationGate d;
        REQUIRE (std::sscanf (gate, "%lf,%lf", &d.minRatio, &d.slackSeconds) == 2);
        frozen = d;
    }
    std::printf ("generator seed %u, %d files\n", seed, files);
    svtest::TempDir t;
    const auto root = t.path / "Samples";
    const int rate = 44100;
    std::mt19937 g (seed);
    std::uniform_real_distribution<double> u (0.0, 1.0);
    int written = 0;
    for (int f = 0; written < files; ++f)
    {
        const double base = 40.0 * std::pow (2.0, u (g) * 4.0);
        const double secs = 0.3 + 1.7 * u (g);
        const auto n = (std::size_t) (secs * rate);
        std::vector<float> x (n);
        const double detune = 1.0 + 0.01 * u (g), tau = 0.1 + u (g);
        const bool noisy = u (g) < 0.3;
        std::mt19937 ng ((unsigned) f);
        std::uniform_real_distribution<float> nd (-1.0f, 1.0f);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double tt = (double) i / rate;
            double s = 0.3 * (2.0 * std::fmod (base * tt, 1.0) - 1.0) + 0.3 * (2.0 * std::fmod (base * detune * tt + 0.3, 1.0) - 1.0);
            if (noisy) s += 0.4 * nd (ng);
            x[i] = (float) (s * std::min (1.0, tt / 0.005) * std::exp (-tt / tau));
        }
        const auto dir = root / ("Family " + std::to_string (f / 50)) ;
        svtest::writeWav (dir / ("s" + std::to_string (f) + ".wav"), x, rate, 1);
        ++written;
        if (written < files && u (g) < 0.5)   // a gain variant
        {
            auto y = x;
            for (auto& v : y) v *= 0.6f;
            svtest::writeWav (dir / ("s" + std::to_string (f) + " -4dB.wav"), y, rate, 1);
            ++written;
        }
        if (written < files && u (g) < 0.2)   // a 48 kHz conversion
        {
            const auto y = sv::similarity::resamplePoly (std::vector<double> (x.begin(), x.end()), 160, 147);
            svtest::writeWav (dir / ("s" + std::to_string (f) + " 48k.wav"), std::vector<float> (y.begin(), y.end()), 48000, 1);
            ++written;
        }
    }
    const auto dbFile = t.path / "library.sqlite";
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        sv::library::registerLibrary (*db, root, "Samples");
    }
    const auto s0 = clk::now();
    {
        sv::library::ScanOptions o;
        o.threads = 1;
        sv::library::Scanner s (dbFile, o);
        s.start();
        s.wait();
        REQUIRE (s.lastError().empty());
    }
    const double scanSeconds = ms (clk::now() - s0) / 1000.0;
    svc::Options opt;
    opt.database = dbFile;
    opt.cache = t.path / "cache" / "similarity-cache.sqlite";
    opt.lowerPriority = false;
    opt.experimentalNearDuplicates = true;   // measured with the switch on, as the recorded runs were (off by default since D-58)
    auto service = std::make_unique<svc::LibrarySimilarity> (opt);
    const auto i0 = clk::now();
    service->requestUpdate();
    REQUIRE (service->waitIdle (std::chrono::minutes (14)));
    const double indexSeconds = ms (clk::now() - i0) / 1000.0;
    const auto st = service->status();
    REQUIRE (st.lastError.empty());
    auto db = sv::db::openLibraryDatabase (dbFile);
    std::vector<std::int64_t> ids;
    {
        auto q = db->prepare ("SELECT id FROM sample_files WHERE status = 'analysed' ORDER BY id");
        while (q.step()) ids.push_back (q.int64 (0));
    }
    // The generator's truth: files sharing a stem ("s12", "s12 -4dB", "s12 48k") are variants of one sound.
    std::map<std::int64_t, std::string> stem;
    std::map<std::int64_t, double> seconds;
    {
        auto q = db->prepare ("SELECT id, filename, COALESCE(duration_ms, -1) FROM sample_files");
        while (q.step())
        {
            auto f = q.text (1);
            f = f.substr (0, f.find_first_of (" ."));
            stem[q.int64 (0)] = f;
            seconds[q.int64 (0)] = (double) q.int64 (2) / 1000.0;
        }
    }
    std::map<std::string, int> perStem;
    for (const auto& [id, s] : stem) ++perStem[s];
    std::int64_t truePairs = 0;
    for (const auto& [s, n] : perStem) truePairs += (std::int64_t) n * (n - 1) / 2;
    std::set<std::pair<std::int64_t, std::int64_t>> suggested, suggestedHigh;
    std::vector<double> sim, dup;
    for (const auto id : ids)
    {
        const auto a = clk::now();
        const auto r = service->findSimilar (*db, id, svc::CompareBy::spectral, 20);
        const auto b = clk::now();
        const auto d = service->duplicatesOf (*db, id);
        dup.push_back (ms (clk::now() - b));
        sim.push_back (ms (b - a));
        REQUIRE (r.state == svc::SimilarResult::State::ok);
        for (const auto& e : d.entries)
            if (e.kind == sv::similarity::Classification::nearDuplicate)
            {
                suggested.insert ({ std::min (id, e.sampleId), std::max (id, e.sampleId) });
                if (e.confidence == sv::similarity::Confidence::high) suggestedHigh.insert ({ std::min (id, e.sampleId), std::max (id, e.sampleId) });
            }
    }
    std::int64_t correct = 0, highCorrect = 0;
    for (const auto& [x, y] : suggested)
        if (stem[x] == stem[y]) ++correct;
    for (const auto& [x, y] : suggestedHigh)
        if (stem[x] == stem[y]) ++highCorrect;
    auto gated = [&] (const sv::similarity::DurationGate& gt, const char* label)
    {
        for (int level = 0; level < 2; ++level)
        {
            const auto& set = level == 0 ? suggested : suggestedHigh;
            std::int64_t kept = 0, right = 0;
            for (const auto& [x, y] : set)
                if (gt.consistent (seconds[x], seconds[y]))
                {
                    ++kept;
                    if (stem[x] == stem[y]) ++right;
                }
            std::printf ("%s near-duplicate/0.2-proto minRatio %.2f slack %.2f s, %s: %lld pairs, %lld variants (precision %.3f), recall %.3f\n", label,
                         gt.minRatio, gt.slackSeconds, level == 0 ? "all" : "high confidence", (long long) kept, (long long) right,
                         kept == 0 ? 0.0 : (double) right / (double) kept, truePairs == 0 ? 0.0 : (double) right / (double) truePairs);
        }
    };
    if (grid)
        for (const double mr : { 0.50, 0.55, 0.60, 0.65, 0.70, 0.75, 0.80, 0.85 })
            for (const double sl : { 0.05, 0.10, 0.15, 0.20 })
                gated ({ mr, sl }, "grid");
    if (frozen)
        gated (*frozen, "frozen");
    std::printf ("near-duplicate/0.1-proto, high confidence only: %zu pairs, precision %.3f, recall %.3f\n", suggestedHigh.size(),
                 suggestedHigh.empty() ? 0.0 : (double) highCorrect / (double) suggestedHigh.size(), truePairs == 0 ? 0.0 : (double) highCorrect / (double) truePairs);
    std::printf ("near-duplicate suggestions on this generated set (one-shot saws and noise; not real-world accuracy): %zu pairs suggested, "
                 "%lld of them variants of one sound (precision %.3f); %lld of %lld variant pairs suggested (recall %.3f)\n",
                 suggested.size(), (long long) correct, suggested.empty() ? 0.0 : (double) correct / (double) suggested.size(),
                 (long long) correct, (long long) truePairs, truePairs == 0 ? 0.0 : (double) correct / (double) truePairs);
    service.reset();   // closes the cache (its write-ahead log is folded into the file)
    std::error_code ec;
    const auto cacheBytes = fs::file_size (opt.cache, ec);
    std::printf ("service on %d generated files (%lld decoded audio): scan %.1f s (1 thread); indexing %.1f s wall, %.1f s working, "
                 "%.1f ms per decoded audio; %lld fingerprint comparisons; %lld near pairs in %lld groups; cache %.1f KiB per item (main file only)\n",
                 written, (long long) st.indexed, scanSeconds, indexSeconds, st.secondsWorking, 1000.0 * st.secondsWorking / (double) std::max<std::int64_t> (1, st.done),
                 (long long) st.comparisons, (long long) st.nearPairs, (long long) st.nearGroups, (double) cacheBytes / 1024.0 / (double) std::max<std::int64_t> (1, st.done));
    std::printf ("queries on the worker's connection, every sample once: findSimilar (k 20, rows) p50 %.2f ms p95 %.2f ms; duplicatesOf p50 %.2f ms p95 %.2f ms\n",
                 percentile (sim, 0.5), percentile (sim, 0.95), percentile (dup, 0.5), percentile (dup, 0.95));
}
