// Scale validation of sv_similarity_service (Stream E; docs/research/similarity/SCALE-VALIDATION-PROTOCOL.md, part B).
// Hidden ([.scale]): not run by ctest. Through the shared slot:
//   SV_SCALE_N=100000 svrun.sh E-scale build/local-gui/tests/sv_tests_similarity_service "[.scale]"
// SV_SCALE_DIR: where the generated library goes (default: a temporary folder; removed afterwards either way).
// Every figure: cloud workspace, generated data: not the reference Mac, not real-world.
#include <catch2/catch_test_macros.hpp>
#include "MemoryPcm.h"
#include "Synthetic.h"
#include "TestSupport.h"
#include "sv/db/Database.h"
#include "sv/library/Library.h"
#include "sv/similarity/SimilarityFeatures.h"
#include "sv/similarity/VectorStore.h"
#include "sv/similarity_service/LibrarySimilarity.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <random>
#include <sstream>
#if defined(__linux__)
#include <fcntl.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace svc = sv::similarity::service;
using clk = std::chrono::steady_clock;

namespace {

double ms (clk::duration d) { return std::chrono::duration<double, std::milli> (d).count(); }
double pct (std::vector<double> v, double p)
{
    if (v.empty()) return -1;
    std::sort (v.begin(), v.end());
    return v[(std::size_t) std::min<double> ((double) v.size() - 1, std::floor (p * (double) (v.size() - 1) + 0.5))];
}

/** Resident memory in MiB from /proc/self/status (Linux; -1 elsewhere): the whole resident set, its anonymous part
    (the heap: the service's own structures) and its file-backed part (SQLite's memory-mapped database pages, which
    the system reclaims under pressure), and the process peak. */
struct Memory { double rss = -1, anon = -1, file = -1, peak = -1; };
Memory memoryMiB()
{
    std::ifstream in ("/proc/self/status");
    std::string line;
    Memory m;
    while (std::getline (in, line))
    {
        if (line.rfind ("VmRSS:", 0) == 0) m.rss = std::atof (line.c_str() + 6) / 1024.0;
        if (line.rfind ("RssAnon:", 0) == 0) m.anon = std::atof (line.c_str() + 8) / 1024.0;
        if (line.rfind ("RssFile:", 0) == 0) m.file = std::atof (line.c_str() + 8) / 1024.0;
        if (line.rfind ("VmHWM:", 0) == 0) m.peak = std::atof (line.c_str() + 6) / 1024.0;
    }
    return m;
}

/** Drops a file's pages from the guest page cache (Linux); false where that is not possible. */
bool dropFromPageCache (const fs::path& file)
{
#if defined(__linux__)
    const int fd = ::open (file.c_str(), O_RDONLY);
    if (fd < 0) return false;
    ::fsync (fd);
    const bool ok = ::posix_fadvise (fd, 0, 0, POSIX_FADV_DONTNEED) == 0;
    ::close (fd);
    return ok;
#else
    (void) file;
    return false;
#endif
}

double fileMiB (const fs::path& f)
{
    std::error_code ec;
    const auto n = fs::file_size (f, ec);
    return ec ? 0.0 : (double) n / 1048576.0;
}

std::vector<float> sound (std::mt19937& g, double seconds, int rate)
{
    std::uniform_real_distribution<double> u (0.0, 1.0);
    const double base = 40.0 * std::pow (2.0, u (g) * 5.0), detune = 1.0 + 0.01 * u (g), tau = 0.05 + 0.3 * u (g);
    const bool noisy = u (g) < 0.3;
    std::uniform_real_distribution<float> nd (-1.0f, 1.0f);
    std::vector<float> x ((std::size_t) (seconds * rate));
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / rate;
        double s = 0.3 * (2.0 * std::fmod (base * t, 1.0) - 1.0) + 0.3 * (2.0 * std::fmod (base * detune * t + 0.3, 1.0) - 1.0);
        if (noisy) s += 0.4 * nd (g);
        x[i] = (float) (s * std::min (1.0, t / 0.005) * std::exp (-t / tau));
    }
    return x;
}

std::vector<std::uint8_t> perturbed (const std::vector<float>& v, std::mt19937& g, double amount)
{
    std::normal_distribution<float> d (0.0f, (float) (amount / std::sqrt ((double) v.size())));
    std::vector<float> y (v.size());
    double n = 0;
    for (std::size_t i = 0; i < v.size(); ++i) { y[i] = v[i] + d (g); n += (double) y[i] * y[i]; }
    for (auto& t : y) t = (float) (t / std::sqrt (n));
    std::vector<std::uint16_t> h (y.size());
    sv::similarity::floatToHalf (y.data(), h.data(), y.size());
    std::vector<std::uint8_t> b (h.size() * 2);
    std::memcpy (b.data(), h.data(), b.size());
    return b;
}

} // namespace

TEST_CASE ("scale: the similarity service on a seeded library of SV_SCALE_N samples", "[.scale][similarity]")
{
    const int N = std::getenv ("SV_SCALE_N") ? std::atoi (std::getenv ("SV_SCALE_N")) : 10000;
    const int added = std::getenv ("SV_SCALE_ADD") ? std::atoi (std::getenv ("SV_SCALE_ADD")) : 200;
    const int rate = 44100;
    svtest::TempDir tmp;
    const fs::path dir = std::getenv ("SV_SCALE_DIR") ? fs::path (std::getenv ("SV_SCALE_DIR")) / ("sv-e-scale-" + sv::newUuid()) : tmp.path;
    fs::create_directories (dir);
    struct Cleanup { fs::path p; ~Cleanup() { std::error_code ec; fs::remove_all (p, ec); } } cleanup { dir };
    const auto dbFile = dir / "library.sqlite", cacheFile = dir / "cache" / "similarity-cache.sqlite";
    std::printf ("scale N = %d (cloud workspace, generated data: not the reference Mac, not real-world)\n", N);

    // ---- seed: the catalogue, the stored vectors, the cache ----------------------------------------------------
    auto t0 = clk::now();
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        svault::generateRows (*db, N, 20261222u);
    }
    const double rowsSeconds = ms (clk::now() - t0) / 1000.0;
    const double dbBeforeVectors = fileMiB (dbFile);
    struct PoolItem { std::vector<float> spectral, pitch; std::vector<std::uint8_t> fingerprint; };
    std::vector<PoolItem> pool;
    {
        std::mt19937 g (7);
        std::uniform_real_distribution<double> u (0.15, 0.4);
        while (pool.size() < 64)
        {
            svtest::MemoryPcmSource src (sound (g, u (g), rate), 1, rate);
            auto f = sv::similarity::computeSimilarityFeatures (src);
            REQUIRE (f.ok());
            if (f->spectral.empty() || f->pitchInvariant.empty()) continue;
            pool.push_back ({ f->spectral, f->pitchInvariant, sv::similarity::encodeFingerprint (f->fingerprint) });
        }
    }
    std::int64_t distinct = 0;
    t0 = clk::now();
    {
        auto db = sv::db::openLibraryDatabase (dbFile);
        fs::create_directories (cacheFile.parent_path());
        auto cache = sv::db::Database::open (cacheFile);
        // the service's own cache layout (similarity-cache/1); if it differed the service would rebuild it and the
        // run would be void (checked below: nothing pending, nothing computed)
        cache->exec ("CREATE TABLE meta (key TEXT PRIMARY KEY, value TEXT NOT NULL);"
                     "CREATE TABLE items (audio_hash BLOB PRIMARY KEY, features_version TEXT NOT NULL, outcome TEXT NOT NULL, reason TEXT, fingerprint BLOB,"
                     " candidates_checked INTEGER NOT NULL DEFAULT 0, decoder TEXT, computed_at TEXT NOT NULL);"
                     "CREATE TABLE pairs (audio_lo BLOB NOT NULL, audio_hi BLOB NOT NULL, method TEXT NOT NULL, score REAL NOT NULL, offset_frames INTEGER NOT NULL,"
                     " PRIMARY KEY (audio_lo, audio_hi, method));"
                     "INSERT INTO meta (key, value) VALUES ('format', 'similarity-cache/1');");
        std::vector<std::vector<std::uint8_t>> hashes;
        {
            auto q = db->prepare ("SELECT DISTINCT audio_hash FROM sample_files WHERE audio_hash IS NOT NULL");
            while (q.step()) hashes.push_back (q.blob (0));
        }
        distinct = (std::int64_t) hashes.size();
        std::mt19937 g (11);
        const auto version = svc::featuresVersion();
        sv::db::Transaction tl (*db), tc (*cache);
        auto fv = db->prepare ("INSERT INTO feature_vectors (audio_hash, sample_id, mode, algo_version, segment, decoder, vector, created_at)"
                               " VALUES (?, NULL, ?, ?, -1, 'generated', ?, '2026-12-22T00:00:00Z')");
        auto item = cache->prepare ("INSERT INTO items (audio_hash, features_version, outcome, fingerprint, candidates_checked, decoder, computed_at)"
                                    " VALUES (?, ?, 'ok', ?, 1, 'generated', '2026-12-22T00:00:00Z')");
        auto pair = cache->prepare ("INSERT OR IGNORE INTO pairs (audio_lo, audio_hi, method, score, offset_frames) VALUES (?, ?, ?, 0.95, 0)");
        for (std::size_t i = 0; i < hashes.size(); ++i)
        {
            const auto& p = pool[i % pool.size()];
            const auto a = perturbed (p.spectral, g, 0.35), b = perturbed (p.pitch, g, 0.35);
            fv.bindBlob (1, hashes[i].data(), 16).bind (2, svc::modeInfo (svc::CompareBy::spectral).storedMode).bind (3, svc::modeInfo (svc::CompareBy::spectral).algoVersion)
              .bindBlob (4, a.data(), a.size()).exec();
            fv.bindBlob (1, hashes[i].data(), 16).bind (2, svc::modeInfo (svc::CompareBy::pitchIndependent).storedMode)
              .bind (3, svc::modeInfo (svc::CompareBy::pitchIndependent).algoVersion).bindBlob (4, b.data(), b.size()).exec();
            item.bindBlob (1, hashes[i].data(), 16).bind (2, version).bindBlob (3, p.fingerprint.data(), p.fingerprint.size()).exec();
            if (i % 100 == 1)
            {
                const bool lo = hashes[i - 1] < hashes[i];
                pair.bindBlob (1, hashes[lo ? i - 1 : i].data(), 16).bindBlob (2, hashes[lo ? i : i - 1].data(), 16).bind (3, svc::nearMethod).exec();
            }
        }
        tl.commit();
        tc.commit();
        db->exec ("PRAGMA wal_checkpoint(TRUNCATE)");
        cache->exec ("PRAGMA wal_checkpoint(TRUNCATE)");
    }
    std::printf ("seeded: %lld distinct decoded audio; rows %.1f s, vectors and cache %.1f s (not results)\n", (long long) distinct, rowsSeconds, ms (clk::now() - t0) / 1000.0);
    std::printf ("storage: library database %.1f MiB without the vectors, %.1f MiB with them (%.0f bytes per decoded audio for both vectors); cache %.1f MiB (%.0f bytes per item; pool sounds of 0.15 to 0.4 s)\n",
                 dbBeforeVectors, fileMiB (dbFile), (fileMiB (dbFile) - dbBeforeVectors) * 1048576.0 / (double) distinct, fileMiB (cacheFile), fileMiB (cacheFile) * 1048576.0 / (double) distinct);

    // ---- start-up, cold ------------------------------------------------------------------------------------------
    const bool dropped = dropFromPageCache (dbFile) && dropFromPageCache (cacheFile);
    auto reader = sv::db::Database::open (dbFile, sv::db::Database::Mode::readOnly);
    std::vector<std::int64_t> ids;
    {
        auto q = reader->prepare ("SELECT id FROM sample_files ORDER BY id");
        while (q.step()) ids.push_back (q.int64 (0));
    }
    dropFromPageCache (dbFile);
    const auto memBefore = memoryMiB();
    svc::Options opt;
    opt.database = dbFile;
    opt.cache = cacheFile;
    opt.lowerPriority = false;
    opt.experimentalNearDuplicates = true;   // measured with the switch on, as the recorded runs were (off by default since D-58)
    t0 = clk::now();
    auto service = std::make_unique<svc::LibrarySimilarity> (opt);
    REQUIRE (service->waitIdle (std::chrono::minutes (10)));
    const double startup = ms (clk::now() - t0);
    const auto memAfter = memoryMiB();
    REQUIRE (service->status().lastError.empty());
    REQUIRE (service->status().indexed == distinct);
    std::mt19937 g (3);
    auto pick = [&] { return ids[g() % ids.size()]; };
    t0 = clk::now();
    {
        const auto id = pick();
        const auto r = service->findSimilar (*reader, id, svc::CompareBy::spectral, 20);
        (void) service->duplicatesOf (*reader, id);
        REQUIRE (r.state == svc::SimilarResult::State::ok);
        REQUIRE (r.matches.size() == 20);
    }
    const double coldQuery = ms (clk::now() - t0);
    std::printf ("start-up until searchable: %.0f ms (page cache dropped first: %s); cold first query (findSimilar + duplicatesOf): %.1f ms\n",
                 startup, dropped ? "yes" : "NO", coldQuery);
    std::printf ("memory: resident %.0f MiB before the service, %.0f MiB after start-up (added %.0f MiB: %.0f MiB anonymous, the service's own structures, "
                 "and %.0f MiB file-backed, memory-mapped database pages); process peak %.0f MiB\n",
                 memBefore.rss, memAfter.rss, memAfter.rss - memBefore.rss, memAfter.anon - memBefore.anon, memAfter.file - memBefore.file, memAfter.peak);

    // ---- a pass with nothing new ------------------------------------------------------------------------------------
    t0 = clk::now();
    service->requestUpdate();
    REQUIRE (service->waitIdle (std::chrono::minutes (12)));
    const double idlePass = ms (clk::now() - t0);
    {
        const auto st = service->status();
        REQUIRE (st.done == 0);          // the seed was accepted as the service's own: nothing recomputed
        REQUIRE (st.unreadable == 0);
        std::printf ("a pass with nothing new (catalogue scan and regrouping): %.0f ms; %lld near pairs in %lld groups\n", idlePass, (long long) st.nearPairs, (long long) st.nearGroups);
        const auto m = memoryMiB();
        std::printf ("memory after that pass: added %.0f MiB (%.0f MiB anonymous, %.0f MiB file-backed)\n", m.rss - memBefore.rss, m.anon - memBefore.anon, m.file - memBefore.file);
    }

    // ---- warm queries -------------------------------------------------------------------------------------------------
    std::vector<double> spectral, pitch, dup, tab;
    std::uint64_t digest = 1469598103934665603ull;   // FNV-1a over the answers: equal before and after an optimisation
    for (int i = 0; i < 200; ++i)
    {
        const auto id = pick();
        const auto a = clk::now();
        const auto r1 = service->findSimilar (*reader, id, svc::CompareBy::spectral, 20);
        const auto b = clk::now();
        const auto d = service->duplicatesOf (*reader, id);
        const auto c = clk::now();
        const auto r2 = service->findSimilar (*reader, id, svc::CompareBy::pitchIndependent, 20);
        const auto e = clk::now();
        spectral.push_back (ms (b - a));
        dup.push_back (ms (c - b));
        pitch.push_back (ms (e - c));
        tab.push_back (ms (c - a));
        auto mix = [&] (std::uint64_t v) { digest = (digest ^ v) * 1099511628211ull; };
        for (const auto* r : { &r1, &r2 })
            for (const auto& m : r->matches)
            {
                std::uint32_t bits;
                const float s = (float) m.score;
                std::memcpy (&bits, &s, 4);
                mix ((std::uint64_t) m.sampleId);
                mix (bits);
                mix ((std::uint64_t) m.copies);
            }
        for (const auto& x : d.entries) { mix ((std::uint64_t) x.sampleId); mix ((std::uint64_t) x.kind); }
    }
    std::printf ("warm, 200 random samples: findSimilar spectral p50 %.2f p95 %.2f ms; pitch-independent p50 %.2f p95 %.2f ms; duplicatesOf p50 %.2f p95 %.2f ms; "
                 "Similar-tab query (findSimilar + duplicatesOf) p50 %.2f p95 %.2f ms\n",
                 pct (spectral, 0.5), pct (spectral, 0.95), pct (pitch, 0.5), pct (pitch, 0.95), pct (dup, 0.5), pct (dup, 0.95), pct (tab, 0.5), pct (tab, 0.95));
    std::printf ("answers digest (200 queries, ids, float scores, copies, duplicates): %016llx\n", (unsigned long long) digest);

    // ---- new sounds at N -----------------------------------------------------------------------------------------------
    {
        const auto root = dir / "New sounds";
        std::mt19937 ng (99);
        std::uniform_real_distribution<double> u (0.3, 2.0);
        for (int i = 0; i < added; ++i)
            svtest::writeWav (root / ("new " + std::to_string (i) + ".wav"), sound (ng, u (ng), rate), rate, 1);
        std::int64_t lib = 0;
        {
            auto db = sv::db::openLibraryDatabase (dbFile);
            lib = sv::library::registerLibrary (*db, root, "New sounds");
        }
        sv::library::ScanOptions so;
        so.threads = 1;
        sv::library::Scanner scanner (dbFile, so);
        scanner.start (lib);
        scanner.wait();
        REQUIRE (scanner.lastError().empty());
        const auto before = service->status();
        t0 = clk::now();
        service->requestUpdate (true);
        REQUIRE (service->waitIdle (std::chrono::minutes (12)));
        const double wall = ms (clk::now() - t0);
        const auto st = service->status();
        REQUIRE (st.lastError.empty());
        const auto n = st.done - before.done;
        REQUIRE (n > 0);
        std::printf ("new sounds at N: %lld indexed in %.0f ms wall (pass and regrouping included): %.1f ms per sound; working time %.1f ms per sound; %lld fingerprint comparisons\n",
                     (long long) n, wall, wall / (double) n, 1000.0 * (st.secondsWorking - before.secondsWorking) / (double) n, (long long) (st.comparisons - before.comparisons));
    }
    service.reset();
    reader.reset();
}
