// sv_similarity_bench: measures the C++ indexes and fingerprints (Stream E). Not run by ctest.
//
//   sv_similarity_bench index --dir DIR --n N --dim 512 --nlist 256 --m 64 --train 100000
//                       [--nprobe 16 32 64] [--rerank 100 500] [--bf-queries 200] [--external] [--delta D]
//                       [--save INDEXFILE] [--answers PREFIX] --out FILE
//   sv_similarity_bench fingerprint --out FILE
//   sv_similarity_bench idmap --n N --out FILE        (heap bytes of the two id indexes on their own)
//   sv_similarity_bench pitchinv --dir POOLDIR --out FILE
//                       (the pitch-invariant vector of every item of a generated pool, computed from C1 PCM,
//                        compared with Python, then searched through BruteForceIndex; POOLDIR is written by
//                        prototypes/similarity/export_pitch_pool.py; tolerances: RESULTS.md section 4.2)
//   sv_similarity_bench generate --out DIR --n N [--dim 512] [--queries 1000] [--seed 20261202]
//                       (generated vectors in C++, no Python: the clustered space of prototypes/similarity/vectors.py,
//                        ported (same model and parameters, not the same numbers), exact float32 ground truth;
//                        writes the sv-e-bench-vectors/1 directory the other modes read)
//   sv_similarity_bench compare --dir DIR --n N --dim 512 --out FILE [--repeats 5] [--work WORKDIR] [--hnsw-m 16]
//                       [--hnsw-efc 200] [--incremental 10000] [--train N] [--build-repeats 2]
//                       (exact search, IVF-Flat, IVF-PQ and HNSW on the same vectors, queries and truth: build
//                        and rebuild times, heap, repeated query runs, persistence with warm and cold page cache,
//                        incremental adds, merge and removals; Review 02 item 4. Cold cache: Linux only)
//   sv_similarity_bench hnswbuild --dir DIR --n N [--dim 512] [--m 16] [--efc 200] [--keep-pruned] [--mapped] [--queries] [--ef 64 128 256] --out FILE
//                       (HNSW alone: build time, insert cost per item, peak memory, and recall@10 and latency per ef;
//                        DIR from generate with exactly --n N, so its truth is over these rows)
//   sv_similarity_bench pitchvar --dir POOLDIR --restorer polyphase|r8brain [--version 0.2 --threshold T] --out FILE
//                       (the pitch-variant check on every pair of POOLDIR/pairs.json, items prepared from C1
//                        PCM, compared with Python's results pair by pair; tolerances: RESULTS.md section 4.3, P2)
// --flat also builds IVF-Flat on the same data and lists and runs it at the same nprobe values.
//
// DIR holds what prototypes/similarity/export_vectors.py wrote: vectors.f16 (row-major float16),
// query_ids.i64, query_vectors.f32 and truth_top10.i64 (exact float32 top 10, as in bench_index.py), so
// C++ and Python are measured on the same vectors, queries and ground truth.
// --delta D builds on the first N - D vectors, then adds the last D one by one (exact delta list), searches,
// merges, removes 1,000 items and searches again (incremental updates). One query at a time, one thread; wall time by steady_clock. Memory: index bytes reported by the index,
// and the process's resident set (VmRSS, VmHWM) from /proc/self/status (Linux only).
#include "BenchRecord.h"
#include "sv/core/Hash.h"
#include "sv/core/Json.h"
#include "sv/similarity/Fingerprint.h"
#include "sv/similarity/Hnsw.h"
#include "sv/similarity/IvfFlat.h"
#include "sv/similarity/PitchInvariant.h"
#include "sv/similarity/PitchVariant.h"
#include "sv/similarity/VectorIndex.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <random>
#include <thread>
#include <unordered_map>
#include <vector>

#if defined(__linux__)
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#if defined(__GLIBC__)
#include <malloc.h>
#elif defined(__APPLE__)
#include <malloc/malloc.h>
#endif

using namespace sv::similarity;
using Clock = std::chrono::steady_clock;

namespace {

double since (Clock::time_point t0) { return std::chrono::duration<double> (Clock::now() - t0).count(); }

/** Bytes the allocator has handed out and not yet had back (heap in use), or -1 where unsupported.
    glibc: mallinfo2() uordblks (arena chunks in use, headers included) + hblkhd (mmapped blocks);
    macOS: malloc_zone_statistics size_in_use. Unlike RSS, freed memory the process keeps resident does
    not count, so the difference across a build is what the built structure holds. */
long long heapInUse()
{
#if defined(__GLIBC__)
    const auto m = mallinfo2();
    return (long long) (m.uordblks + m.hblkhd);
#elif defined(__APPLE__)
    malloc_statistics_t st {};
    malloc_zone_statistics (nullptr, &st);
    return (long long) st.size_in_use;
#else
    return -1;
#endif
}

std::string procStatus (const char* key)
{
    std::ifstream in ("/proc/self/status");
    std::string line;
    while (std::getline (in, line))
        if (line.rfind (key, 0) == 0)
        {
            std::istringstream ss (line.substr (std::strlen (key)));
            double kb = 0;
            ss >> kb;
            char buf[32];
            std::snprintf (buf, sizeof buf, "%.1f", kb / 1024.0);
            return buf;
        }
    return "null";
}

// anon: heap and other private memory; file: pages of mapped files (the page cache, reclaimable). Linux only.
std::string rssJson() { return "{\"current_mib\":" + procStatus ("VmRSS:") + ",\"peak_mib\":" + procStatus ("VmHWM:") + ",\"anon_mib\":" + procStatus ("RssAnon:")
                               + ",\"file_mib\":" + procStatus ("RssFile:") + "}"; }

std::string cpuModel()
{
    std::ifstream in ("/proc/cpuinfo");
    std::string line;
    while (std::getline (in, line))
        if (line.rfind ("model name", 0) == 0)
            return line.substr (line.find (':') + 2);
    return "unknown";
}

template <typename T>
std::vector<T> readAll (const std::string& path)
{
    std::ifstream in (path, std::ios::binary);
    std::vector<char> raw ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());
    std::vector<T> out (raw.size() / sizeof (T));
    std::memcpy (out.data(), raw.data(), out.size() * sizeof (T));
    return out;
}

struct Lat { double p50 = 0, p95 = 0, mean = 0; std::size_t n = 0; };
Lat stats (std::vector<double> ms)
{
    Lat l;
    l.n = ms.size();
    if (ms.empty()) return l;
    std::sort (ms.begin(), ms.end());
    auto pct = [&] (double q) { const double pos = q * (double) (ms.size() - 1); const auto i = (std::size_t) pos; const double f = pos - (double) i;
                                return i + 1 < ms.size() ? ms[i] * (1 - f) + ms[i + 1] * f : ms[i]; };   // linear, as NumPy
    l.p50 = pct (0.5);
    l.p95 = pct (0.95);
    for (double v : ms) l.mean += v;
    l.mean /= (double) ms.size();
    return l;
}

std::string latJson (const Lat& l)
{
    char b[160];
    std::snprintf (b, sizeof b, "{\"n\":%zu,\"p50_ms\":%.4f,\"p95_ms\":%.4f,\"mean_ms\":%.4f}", l.n, l.p50, l.p95, l.mean);
    return b;
}

std::string loadAverage()
{
    std::ifstream in ("/proc/loadavg");
    double a = 0, b = 0, c = 0;
    in >> a >> b >> c;
    char buf[64];
    std::snprintf (buf, sizeof buf, "[%.2f,%.2f,%.2f]", a, b, c);
    return buf;
}

std::string environment (const std::string& commit)
{
    std::string compiler =
#if defined(__clang__)
        "clang " __clang_version__;
#elif defined(__GNUC__)
        "gcc " __VERSION__;
#else
        "unknown";
#endif
#if defined(NDEBUG)
    const char* asserts = "off (NDEBUG)";
#else
    const char* asserts = "on";
#endif
#if defined(__SANITIZE_ADDRESS__)
    const char* asan = "yes";
#else
    const char* asan = "no";
#endif
    // SV_BENCH_MACHINE names the machine in the result (for example "Linux cloud workspace, 2 vCPU"); the
    // default is the sandbox wording of the earlier increments.
    const char* label = std::getenv ("SV_BENCH_MACHINE");
    const std::string machine = label && *label ? std::string (label) + " (NOT the reference Mac)" : "sandbox VM (shared with other agents), NOT the reference Mac";
    return "{\"machine\":\"" + machine + "\",\"logical_cpus\":" + std::to_string (std::thread::hardware_concurrency()) + ",\"cpu\":\"" + cpuModel() + "\",\"compiler\":\"" + compiler
         + "\",\"asserts\":\"" + asserts + "\",\"asan\":\"" + asan + "\",\"f16c\":" + (dotHalfUsesF16c() ? "true" : "false")
         + ",\"kernels\":\"" + (dotHalfUsesF16c() ? "F16C" : "portable") + "\",\"threads\":1,\"load_average_at_start\":" + loadAverage() + ",\"git_commit\":\"" + commit + "\"}";
}

int runIndex (std::map<std::string, std::vector<std::string>>& a)
{
    const std::string dir = a["dir"].at (0);
    const auto dataRec = svbench::datasetRecord (dir);         // the data set this result describes (BenchRecord.h)
    if (! dataRec)
    {
        std::fprintf (stderr, "ERROR: %s: %s (missing data is ERROR)\n", dataRec.error().code.c_str(), dataRec.error().message.c_str());
        return 3;
    }
    const std::string data = dataRec.value();
    const auto n = (std::size_t) std::stoull (a["n"].at (0));
    const int dim = std::stoi (a["dim"].at (0));
    const int nlist = std::stoi (a["nlist"].at (0)), m = std::stoi (a["m"].at (0));
    const auto ntrain = std::min (n, (std::size_t) std::stoull (a["train"].at (0)));
    const bool external = a.count ("external") > 0;
    const int bfQueries = a.count ("bf-queries") ? std::stoi (a["bf-queries"].at (0)) : 0;
    std::vector<int> nprobes, reranks;
    for (const auto& s : a["nprobe"]) nprobes.push_back (std::stoi (s));
    for (const auto& s : a["rerank"]) reranks.push_back (std::stoi (s));
    const auto qids = readAll<std::int64_t> (dir + "/query_ids.i64");
    const auto qv = readAll<float> (dir + "/query_vectors.f32");
    const auto truth = readAll<std::int64_t> (dir + "/truth_top10.i64");
    const std::size_t nq = qids.size();
    auto file = std::make_shared<VectorFile> (dir + "/vectors.f16", dim);
    if (! file->ok() || file->rows() < n || qv.size() != nq * (std::size_t) dim || truth.size() != nq * 10)
    {
        std::fprintf (stderr, "ERROR: inputs missing or inconsistent in %s\n", dir.c_str());
        return 2;
    }
    std::ostringstream js;
    js << "{\"environment\":" << environment (a.count ("commit") ? a["commit"].at (0) : "unknown") << ",\"n\":" << n << ",\"dim\":" << dim
       << ",\"queries\":" << nq << ",\"external_rerank_rows\":" << (external ? "true" : "false") << ",\"rss\":{\"start\":" << rssJson();

    // Training sample: every (n / ntrain)-th row, converted to float32.
    const long long heapBeforePq = heapInUse();
    std::vector<float> sample (ntrain * (std::size_t) dim);
    {
        std::vector<std::uint16_t> row ((std::size_t) dim);
        for (std::size_t i = 0; i < ntrain; ++i)
        {
            file->readRow (i * (n / ntrain), row.data());
            halfToFloat (row.data(), sample.data() + i * (std::size_t) dim, (std::size_t) dim);
        }
    }
    IvfPqIndex ivf (dim, { nlist, m, 15, 15, 7 });
    auto t0 = Clock::now();
    ivf.train (sample.data(), ntrain);
    const double trainS = since (t0);
    js << ",\"after_training\":" << rssJson();
    std::vector<float>().swap (sample);
    if (external)
        ivf.setExternalRows (file);
    const std::size_t deltaN = a.count ("delta") ? (std::size_t) std::stoull (a["delta"].at (0)) : 0;
    const std::size_t built = n - std::min (deltaN, n);
    double encodeS = 0;
    {
        const std::size_t chunk = 10000;
        std::vector<std::uint16_t> h (chunk * (std::size_t) dim);
        std::vector<float> f (chunk * (std::size_t) dim);
        std::vector<ItemId> ids (chunk);
        for (std::size_t first = 0; first < built; first += chunk)
        {
            const std::size_t c = std::min (chunk, built - first);
            file->readRows (first, c, h.data());
            halfToFloat (h.data(), f.data(), c * (std::size_t) dim);
            for (std::size_t i = 0; i < c; ++i) ids[i] = (ItemId) (first + i);
            t0 = Clock::now();
            ivf.encodeBatch (f.data(), ids.data(), c);
            encodeS += since (t0);
        }
    }
    t0 = Clock::now();
    ivf.finishBuild();
    const double layoutS = since (t0);
    const auto st = ivf.stats();
    const long long heapPq = heapInUse() - heapBeforePq;
    js << ",\"after_build\":" << rssJson() << "}";
    char b[512];
    std::snprintf (b, sizeof b, ",\"build_seconds\":{\"train\":%.2f,\"assign_and_encode\":%.2f,\"layout\":%.3f},\"list_sizes\":{\"nlist\":%d,\"min\":%zu,\"median\":%zu,\"max\":%zu,\"empty\":%zu}"
                   ",\"index_bytes\":%zu,\"rerank_row_bytes_in_memory\":%zu,\"heap_bytes_measured\":%lld",
                   trainS, encodeS, layoutS, nlist, st.minList, st.medianList, st.maxList, st.emptyLists, ivf.memoryBytes(), ivf.rerankRowBytes(), heapPq);
    js << b << ",\"methods\":[";
    bool firstRow = true;
    auto emit = [&] (const std::string& name, const std::string& params, const Lat& l, double rec, std::size_t bytes)
    {
        char buf[256];
        std::snprintf (buf, sizeof buf, ",\"recall_at_10\":%.4f,\"memory_bytes\":%zu}", rec, bytes);
        js << (firstRow ? "" : ",") << "{\"method\":\"" << name << "\",\"params\":" << params << ",\"latency\":" << latJson (l) << buf;
        firstRow = false;
        std::printf ("%-24s %-36s p50 %8.3f ms  p95 %8.3f ms  recall@10 %.4f  memory %.1f MiB\n", name.c_str(), params.c_str(), l.p50, l.p95, rec,
                     (double) bytes / 1048576.0);
        std::fflush (stdout);
    };
    auto recallOf = [&] (std::size_t qi, const std::vector<Neighbour>& r)
    {
        std::set<std::int64_t> t (truth.begin() + (std::ptrdiff_t) (qi * 10), truth.begin() + (std::ptrdiff_t) (qi * 10 + 10));
        int hit = 0;
        for (const auto& x : r) hit += t.count (x.id) ? 1 : 0;
        return hit / 10.0;
    };
    for (int np : nprobes)
        for (int rr : reranks)
        {
            std::vector<double> ms;
            double rec = 0;
            for (std::size_t qi = 0; qi < nq; ++qi)
            {
                SearchParams sp;
                sp.exclude = qids[qi];
                sp.nprobe = np;
                sp.rerank = rr;
                t0 = Clock::now();
                const auto r = ivf.search (qv.data() + qi * (std::size_t) dim, sp);
                ms.push_back (since (t0) * 1000.0);
                rec += recallOf (qi, r);
            }
            emit ("ivf_pq" + std::to_string (m) + "_rerank" + std::to_string (rr), "{\"nlist\":" + std::to_string (nlist) + ",\"nprobe\":" + std::to_string (np) + ",\"m\":" + std::to_string (m) + ",\"rerank\":" + std::to_string (rr) + "}",
                  stats (ms), rec / (double) nq, ivf.memoryBytes());
        }
    js << "]";
    std::unique_ptr<IvfFlatIndex> flat;
    if (a.count ("flat"))
    {
        // IVF-Flat on the same data, lists and nprobe values (one process; built after IVF-PQ).
        const long long heapBefore = heapInUse();
        std::vector<float> fsample (ntrain * (std::size_t) dim);
        {
            std::vector<std::uint16_t> row ((std::size_t) dim);
            for (std::size_t i = 0; i < ntrain; ++i)
            {
                file->readRow (i * (n / ntrain), row.data());
                halfToFloat (row.data(), fsample.data() + i * (std::size_t) dim, (std::size_t) dim);
            }
        }
        flat = std::make_unique<IvfFlatIndex> (dim, IvfFlatParams { nlist, 15, 7 });
        t0 = Clock::now();
        flat->train (fsample.data(), ntrain);
        const double ftrain = since (t0);
        std::vector<float>().swap (fsample);
        if (external)
            flat->setExternalRows (file);
        double fencode = 0;
        {
            const std::size_t chunk = 10000;
            std::vector<std::uint16_t> h (chunk * (std::size_t) dim);
            std::vector<float> f (chunk * (std::size_t) dim);
            std::vector<ItemId> ids (chunk);
            for (std::size_t first = 0; first < n; first += chunk)
            {
                const std::size_t c = std::min (chunk, n - first);
                file->readRows (first, c, h.data());
                halfToFloat (h.data(), f.data(), c * (std::size_t) dim);
                for (std::size_t i = 0; i < c; ++i) ids[i] = (ItemId) (first + i);
                t0 = Clock::now();
                flat->encodeBatch (f.data(), ids.data(), c);
                fencode += since (t0);
            }
        }
        t0 = Clock::now();
        flat->finishBuild();
        const double flayout = since (t0);
        const long long heapFlat = heapInUse() - heapBefore;
        const auto fst = flat->stats();
        char fb[512];
        std::snprintf (fb, sizeof fb, ",\"flat\":{\"build_seconds\":{\"train\":%.2f,\"assign\":%.2f,\"layout\":%.3f},\"list_sizes\":{\"min\":%zu,\"median\":%zu,\"max\":%zu,\"empty\":%zu},"
                       "\"index_bytes\":%zu,\"heap_bytes_measured\":%lld,\"methods\":[",
                       ftrain, fencode, flayout, fst.minList, fst.medianList, fst.maxList, fst.emptyLists, flat->memoryBytes(), heapFlat);
        js << fb;
        std::printf ("ivf_flat: train %.2f s, assign %.2f s, layout %.3f s, index %.1f MiB (heap measured %.1f MiB)\n", ftrain, fencode, flayout,
                     (double) flat->memoryBytes() / 1048576.0, (double) heapFlat / 1048576.0);
        bool firstFlat = true;
        for (int np : nprobes)
        {
            std::vector<double> ms;
            double rec = 0;
            for (std::size_t qi = 0; qi < nq; ++qi)
            {
                SearchParams sp;
                sp.exclude = qids[qi];
                sp.nprobe = np;
                t0 = Clock::now();
                const auto r = flat->search (qv.data() + qi * (std::size_t) dim, sp);
                ms.push_back (since (t0) * 1000.0);
                rec += recallOf (qi, r);
            }
            const auto l = stats (ms);
            char buf[256];
            std::snprintf (buf, sizeof buf, "{\"method\":\"ivf_flat_f16\",\"params\":{\"nlist\":%d,\"nprobe\":%d},\"latency\":%s,\"recall_at_10\":%.4f}",
                           nlist, np, latJson (l).c_str(), rec / (double) nq);
            js << (firstFlat ? "" : ",") << buf;
            firstFlat = false;
            std::printf ("%-24s nlist %d nprobe %-3d %18s p50 %8.3f ms  p95 %8.3f ms  recall@10 %.4f\n", "ivf_flat_f16", nlist, np, "", l.p50, l.p95, rec / (double) nq);
            std::fflush (stdout);
        }
        js << "]}";
    }
    if (a.count ("answers"))
    {
        // Every query's answer (id and score bits, k = 10) at the first nprobe and re-rank values, for
        // comparing two builds: PREFIX.pq.bin and, with --flat, PREFIX.flat.bin.
        auto dump = [&] (const std::string& path, auto& index)
        {
            std::ofstream out (path, std::ios::binary | std::ios::trunc);
            for (std::size_t qi = 0; qi < nq; ++qi)
            {
                SearchParams sp;
                sp.exclude = qids[qi];
                sp.nprobe = nprobes.front();
                sp.rerank = reranks.front();
                auto r = index.search (qv.data() + qi * (std::size_t) dim, sp);
                r.resize (10, Neighbour { -1, 0.0f });
                for (const auto& x : r)
                {
                    out.write (reinterpret_cast<const char*> (&x.id), sizeof x.id);
                    out.write (reinterpret_cast<const char*> (&x.score), sizeof x.score);
                }
            }
        };
        dump (a["answers"].at (0) + ".pq.bin", ivf);
        if (flat)
            dump (a["answers"].at (0) + ".flat.bin", *flat);
    }
    if (a.count ("save"))
    {
        // Persistence: save, load (verifying the vector file's digest when re-ranking from it), and check
        // that the loaded index gives the same ids and scores for every query.
        const std::string path = a["save"].at (0);
        t0 = Clock::now();
        const auto written = ivf.save (path);
        const double saveS = since (t0);
        if (! written.ok())
        {
            std::fprintf (stderr, "ERROR: save: %s\n", written.error().message.c_str());
            return 2;
        }
        t0 = Clock::now();
        auto loaded = IvfPqIndex::load (path, external ? std::shared_ptr<const RowSource> (file) : nullptr);
        const double loadS = since (t0);
        if (! loaded.ok())
        {
            std::fprintf (stderr, "ERROR: load: %s\n", loaded.error().message.c_str());
            return 2;
        }
        std::size_t differing = 0;
        for (std::size_t qi = 0; qi < nq; ++qi)
        {
            SearchParams sp;
            sp.exclude = qids[qi];
            sp.nprobe = nprobes.front();
            sp.rerank = reranks.front();
            const auto x = ivf.search (qv.data() + qi * (std::size_t) dim, sp), y = (*loaded)->search (qv.data() + qi * (std::size_t) dim, sp);
            bool same = x.size() == y.size();
            for (std::size_t j = 0; same && j < x.size(); ++j)
                same = x[j].id == y[j].id && x[j].score == y[j].score;
            differing += same ? 0 : 1;
        }
        char buf[256];
        std::snprintf (buf, sizeof buf, ",\"persistence\":{\"file_bytes\":%llu,\"save_seconds\":%.3f,\"load_seconds\":%.3f,\"queries_with_different_answers\":%zu}",
                       (unsigned long long) *written, saveS, loadS, differing);
        js << buf;
        std::printf ("persistence: %llu bytes, save %.3f s, load (with digest check) %.3f s, %zu of %zu queries answered differently\n",
                     (unsigned long long) *written, saveS, loadS, differing, nq);
        if (flat)
        {
            const std::string fpath = path + ".flat";
            t0 = Clock::now();
            const auto fw = flat->save (fpath);
            const double fsave = since (t0);
            if (! fw.ok())
            {
                std::fprintf (stderr, "ERROR: flat save: %s\n", fw.error().message.c_str());
                return 2;
            }
            t0 = Clock::now();
            auto fl = IvfFlatIndex::load (fpath, external ? std::shared_ptr<const RowSource> (file) : nullptr);
            const double fload = since (t0);
            if (! fl.ok())
            {
                std::fprintf (stderr, "ERROR: flat load: %s\n", fl.error().message.c_str());
                return 2;
            }
            std::size_t fdiff = 0;
            for (std::size_t qi = 0; qi < nq; ++qi)
            {
                SearchParams sp;
                sp.exclude = qids[qi];
                sp.nprobe = nprobes.front();
                const auto x = flat->search (qv.data() + qi * (std::size_t) dim, sp), y = (*fl)->search (qv.data() + qi * (std::size_t) dim, sp);
                bool same = x.size() == y.size();
                for (std::size_t j = 0; same && j < x.size(); ++j)
                    same = x[j].id == y[j].id && x[j].score == y[j].score;
                fdiff += same ? 0 : 1;
            }
            std::snprintf (buf, sizeof buf, ",\"flat_persistence\":{\"file_bytes\":%llu,\"save_seconds\":%.3f,\"load_seconds\":%.3f,\"queries_with_different_answers\":%zu}",
                           (unsigned long long) *fw, fsave, fload, fdiff);
            js << buf;
            std::printf ("flat persistence: %llu bytes, save %.3f s, load (with digest check and vector read-back) %.3f s, %zu of %zu queries answered differently\n",
                         (unsigned long long) *fw, fsave, fload, fdiff, nq);
        }
    }
    if (deltaN > 0)
    {
        // Incremental updates: the last deltaN rows arrive after the build (exact delta list), then are
        // merged; then 1,000 items outside every query's true top 10 are removed (tombstones).
        const int np = nprobes.back(), rr = reranks.back();
        auto runQueries = [&] (const char* label)
        {
            std::vector<double> ms;
            double rec = 0;
            for (std::size_t qi = 0; qi < nq; ++qi)
            {
                SearchParams sp;
                sp.exclude = qids[qi];
                sp.nprobe = np;
                sp.rerank = rr;
                const auto t = Clock::now();
                const auto r = ivf.search (qv.data() + qi * (std::size_t) dim, sp);
                ms.push_back (since (t) * 1000.0);
                rec += recallOf (qi, r);
            }
            const auto l = stats (ms);
            char buf[256];
            std::snprintf (buf, sizeof buf, "\"%s\":{\"latency\":%s,\"recall_at_10\":%.4f,\"index_bytes\":%zu}", label, latJson (l).c_str(), rec / (double) nq, ivf.memoryBytes());
            std::printf ("incremental %-22s nprobe %d rerank %d p50 %8.3f ms  p95 %8.3f ms  recall@10 %.4f\n", label, np, rr, l.p50, l.p95, rec / (double) nq);
            std::fflush (stdout);
            return std::string (buf);
        };
        std::vector<std::uint16_t> h ((std::size_t) dim);
        std::vector<float> f ((std::size_t) dim);
        std::vector<double> addUs;
        for (std::size_t r = built; r < n; ++r)
        {
            file->readRow (r, h.data());
            halfToFloat (h.data(), f.data(), (std::size_t) dim);
            const auto t = Clock::now();
            ivf.add ((ItemId) r, f.data());
            addUs.push_back (since (t) * 1e6);
        }
        const auto addStats = stats (addUs);
        const std::string withDelta = runQueries ("with_delta");
        t0 = Clock::now();
        ivf.mergeDelta();
        const double mergeS = since (t0);
        const std::string merged = runQueries ("after_merge");
        std::set<std::int64_t> keep (truth.begin(), truth.end());
        keep.insert (qids.begin(), qids.end());
        std::vector<double> removeUs;
        for (std::int64_t id = 0; id < (std::int64_t) n && removeUs.size() < 1000; id += 97)
            if (! keep.count (id))
            {
                const auto t = Clock::now();
                ivf.remove (id);
                removeUs.push_back (since (t) * 1e6);
            }
        const std::string removed = runQueries ("after_1000_removals");
        char buf[512];
        std::snprintf (buf, sizeof buf, ",\"incremental\":{\"built\":%zu,\"added\":%zu,\"nprobe\":%d,\"rerank\":%d,\"add_us\":{\"p50\":%.2f,\"p95\":%.2f,\"mean\":%.2f},"
                       "\"merge_seconds\":%.3f,\"remove_us\":{\"n\":%zu,\"p50\":%.2f,\"mean\":%.2f},",
                       built, n - built, np, rr, addStats.p50, addStats.p95, addStats.mean, mergeS, removeUs.size(), stats (removeUs).p50, stats (removeUs).mean);
        js << buf << withDelta << "," << merged << "," << removed << "}";
        std::printf ("incremental: add p50 %.2f us, merge of %zu %.3f s, remove p50 %.2f us\n", addStats.p50, n - built, mergeS, stats (removeUs).p50);
    }
    if (bfQueries > 0)
    {
        BruteForceIndex bf (dim);
        bf.reserve (n);
        {
            const std::size_t chunk = 10000;
            std::vector<std::uint16_t> h (chunk * (std::size_t) dim);
            std::vector<float> f (chunk * (std::size_t) dim);
            for (std::size_t first = 0; first < n; first += chunk)
            {
                const std::size_t c = std::min (chunk, n - first);
                file->readRows (first, c, h.data());
                halfToFloat (h.data(), f.data(), c * (std::size_t) dim);
                for (std::size_t i = 0; i < c; ++i)
                    bf.add ((ItemId) (first + i), f.data() + i * (std::size_t) dim);
            }
        }
        std::vector<double> ms;
        double rec = 0;
        const auto count = std::min<std::size_t> ((std::size_t) bfQueries, nq);
        for (std::size_t qi = 0; qi < count; ++qi)
        {
            SearchParams sp;
            sp.exclude = qids[qi];
            t0 = Clock::now();
            const auto r = bf.search (qv.data() + qi * (std::size_t) dim, sp);
            ms.push_back (since (t0) * 1000.0);
            rec += recallOf (qi, r);
        }
        js << ",\"bruteforce\":";
        const auto l = stats (ms);
        char buf[256];
        std::snprintf (buf, sizeof buf, "{\"latency\":%s,\"recall_at_10_on_timed_queries\":%.4f,\"memory_bytes\":%zu}", latJson (l).c_str(), rec / (double) count, bf.memoryBytes());
        js << buf;
        std::printf ("%-24s %-36s p50 %8.3f ms  p95 %8.3f ms  recall@10 %.4f  memory %.1f MiB\n", "bruteforce_f16", "{}", l.p50, l.p95, rec / (double) count,
                     (double) bf.memoryBytes() / 1048576.0);
    }
    js << ",\"rss_end\":" << rssJson() << "}";
    if (const int rc = svbench::writeResult (a["out"].at (0), svbench::withData (js.str(), data)))
        return rc;
    std::printf ("peak RSS %s MiB; wrote %s\n", procStatus ("VmHWM:").c_str(), a["out"].at (0).c_str());
    return 0;
}

int runIdMap (std::map<std::string, std::vector<std::string>>& a)
{
    // The two id indexes on their own: heap bytes of an unordered_map<id, row> (the second increment's)
    // and of the sorted id and row arrays that replaced it, for n random distinct ids.
    const auto n = (std::size_t) std::stoull (a["n"].at (0));
    std::vector<ItemId> ids (n);
    std::mt19937_64 rng (7);
    for (std::size_t i = 0; i < n; ++i)
        ids[i] = (ItemId) (rng() >> 1);
    const long long h0 = heapInUse();
    long long mapBytes = 0, sortedBytes = 0;
    {
        std::unordered_map<ItemId, std::uint32_t> m;
        for (std::size_t i = 0; i < n; ++i)
            m[ids[i]] = (std::uint32_t) i;
        mapBytes = heapInUse() - h0;
    }
    const long long h1 = heapInUse();
    {
        std::vector<std::pair<ItemId, std::uint32_t>> tmp (n);
        for (std::size_t i = 0; i < n; ++i)
            tmp[i] = { ids[i], (std::uint32_t) i };
        std::sort (tmp.begin(), tmp.end());
        std::vector<ItemId> sortedIds (n);
        std::vector<std::uint32_t> sortedRows (n);
        for (std::size_t i = 0; i < n; ++i)
        {
            sortedIds[i] = tmp[i].first;
            sortedRows[i] = tmp[i].second;
        }
        std::vector<std::pair<ItemId, std::uint32_t>>().swap (tmp);
        sortedBytes = heapInUse() - h1;
    }
    char b[1536];
    std::snprintf (b, sizeof b, "{\"environment\":%s,\"n\":%zu,\"hash_map_heap_bytes\":%lld,\"sorted_arrays_heap_bytes\":%lld,"
                   "\"hash_map_bytes_per_item\":%.2f,\"sorted_arrays_bytes_per_item\":%.2f}",
                   environment (a.count ("commit") ? a["commit"].at (0) : "unknown").c_str(), n, mapBytes, sortedBytes,
                   (double) mapBytes / (double) n, (double) sortedBytes / (double) n);
    if (const int rc = svbench::writeResult (a["out"].at (0), svbench::withData (b, svbench::internalRecord ("internal:random-ids/1 (mt19937_64)", n, 7))))
        return rc;
    std::printf ("%s\n", b);
    return 0;
}

int runFingerprint (std::map<std::string, std::vector<std::string>>& a)
{
    // Generated material only: SplitMix64 noise bursts, decaying tones and chords of 0.05 to 4 s at 44.1 kHz.
    SplitMix64 rng (2026);
    std::vector<Fingerprint> fps;
    double audioSeconds = 0, extractSeconds = 0;
    for (int i = 0; i < 120; ++i)
    {
        const double dur = 0.05 + (double) (rng.next() >> 11) * 0x1p-53 * 3.95;
        const auto n = (std::size_t) (dur * 44100);
        std::vector<float> x (n);
        const double f0 = 60.0 + (double) (rng.next() % 2000);
        const double tau = 0.02 + (double) (rng.next() >> 11) * 0x1p-53;
        SplitMix64 nz (rng.next());
        for (std::size_t k = 0; k < n; ++k)
        {
            const double t = (double) k / 44100.0;
            const double noise = 2.0 * ((double) (nz.next() >> 11) * 0x1p-53) - 1.0;
            x[k] = (float) ((0.5 * std::sin (2 * 3.141592653589793 * f0 * t) + (i % 3 == 0 ? 0.5 * noise : 0.05 * noise)) * std::exp (-t / tau));
        }
        const auto t0 = Clock::now();
        fps.push_back (fingerprint (x.data(), (std::int64_t) n, 1, 44100));
        extractSeconds += since (t0);
        audioSeconds += std::min (dur, 10.0);
    }
    std::size_t pairs = 0;
    const auto t0 = Clock::now();
    for (std::size_t i = 0; i < fps.size(); ++i)
        for (std::size_t j = i + 1; j < fps.size(); ++j, ++pairs)
            (void) compare (fps[i], fps[j]);
    const double compareSeconds = since (t0);
    std::size_t bytes = 0;
    for (const auto& f : fps) bytes += f.packedBytes();
    char b[1536];
    std::snprintf (b, sizeof b, "{\"environment\":%s,\"items\":%zu,\"audio_seconds\":%.2f,\"extract_ms_per_audio_second\":%.4f,"
                   "\"pairs\":%zu,\"compare_ms_per_pair\":%.4f,\"packed_bytes_per_audio_second\":%.1f}",
                   environment (a.count ("commit") ? a["commit"].at (0) : "unknown").c_str(), fps.size(), audioSeconds,
                   1000.0 * extractSeconds / audioSeconds, pairs, 1000.0 * compareSeconds / (double) pairs, (double) bytes / audioSeconds);
    if (const int rc = svbench::writeResult (a["out"].at (0), svbench::withData (b, svbench::internalRecord ("internal:fingerprint-signals/1 (SplitMix64)", fps.size(), 2026))))
        return rc;
    std::printf ("%s\n", b);
    return 0;
}

/** Contract C1 over one item of pcm.f32 (interleaved float32), read from the file at each call. */
class F32FileSource final : public sv::contracts::PcmSource
{
public:
    F32FileSource (std::ifstream& file, std::int64_t offsetFloats, int channels, double rate, std::int64_t frames)
        : in (file), offset (offsetFloats)
    {
        meta.channels = channels;
        meta.sampleRate = rate;
        meta.frames = frames;
        meta.pcmHash = "xxh3-128:00000000000000000000000000000000";   // not used by the summary
    }
    const sv::contracts::PcmInfo& info() const override { return meta; }
    sv::Result<std::int64_t> read (std::int64_t start, std::int64_t count, float* const* channels) const override
    {
        if (start < 0 || count < 0 || start > meta.frames)
            return sv::Error { sv::contracts::pcmErrorReadRange, "out of range" };
        const std::int64_t n = std::min (count, meta.frames - start);
        buf.resize ((std::size_t) (n * meta.channels));
        in.clear();
        in.seekg ((std::streamoff) ((offset + start * meta.channels) * (std::int64_t) sizeof (float)));
        in.read (reinterpret_cast<char*> (buf.data()), (std::streamsize) (buf.size() * sizeof (float)));
        if (! in)
            return sv::Error { sv::contracts::pcmErrorRead, "short read from pcm.f32" };
        for (std::int64_t k = 0; k < n; ++k)
            for (int c = 0; c < meta.channels; ++c)
                channels[c][k] = buf[(std::size_t) (k * meta.channels + c)];
        return n;
    }
private:
    std::ifstream& in;
    std::int64_t offset;
    sv::contracts::PcmInfo meta;
    mutable std::vector<float> buf;
};

int runPitchInvariant (std::map<std::string, std::vector<std::string>>& a)
{
    using PI = PitchInvariantSummary;
    const std::string dir = a["dir"].at (0);
    const auto dataRec = svbench::datasetRecord (dir);         // the data set this result describes (BenchRecord.h)
    if (! dataRec)
    {
        std::fprintf (stderr, "ERROR: %s: %s (missing data is ERROR)\n", dataRec.error().code.c_str(), dataRec.error().message.c_str());
        return 3;
    }
    const std::string data = dataRec.value();
    std::ifstream metaIn (dir + "/pool.json", std::ios::binary);
    std::stringstream ss;
    ss << metaIn.rdbuf();
    const auto parsed = sv::json::parse (ss.str());
    if (! parsed)
        throw std::runtime_error ("pool.json is not JSON");
    const auto& pool = *parsed;
    if (pool["format"].asString() != "sv-e-pitch-pool/2" || (int) pool["dimension"].asNumber() != PI::dimension)
        throw std::runtime_error ("not a sv-e-pitch-pool/2 directory of the right dimension");
    const auto& items = pool["items"].items();
    const std::size_t n = items.size(), dim = (std::size_t) PI::dimension;
    std::vector<float> py (n * dim);
    {
        std::ifstream vin (dir + "/python_vectors.f32", std::ios::binary);
        vin.read (reinterpret_cast<char*> (py.data()), (std::streamsize) (py.size() * sizeof (float)));
        if (! vin)
            throw std::runtime_error ("python_vectors.f32 is short");
    }
    std::ifstream pcm (dir + "/pcm.f32", std::ios::binary);
    if (! pcm)
        throw std::runtime_error ("pcm.f32 is missing");

    // T1: every vector from C1 PCM, against Python.
    std::vector<float> cpp (n * dim);
    double maxAbs = 0.0, minCos = 1.0, computeSeconds = 0.0, audioSeconds = 0.0;
    std::size_t over = 0, identical = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto& it = items[i];
        F32FileSource src (pcm, (std::int64_t) it["offset"].asNumber(), (int) it["channels"].asNumber(), it["sr"].asNumber(),
                           (std::int64_t) it["frames"].asNumber());
        const auto t0 = Clock::now();
        auto r = pitchInvariantSummary (src);
        computeSeconds += since (t0);
        audioSeconds += std::min (PI::maxSeconds, it["frames"].asNumber() / it["sr"].asNumber());
        if (! r)
            throw std::runtime_error ("item " + std::to_string (i) + ": " + r.error().code + ": " + r.error().message);
        std::copy (r->begin(), r->end(), cpp.begin() + (std::ptrdiff_t) (i * dim));
        double d = 0, ab = 0, aa = 0, bb = 0;
        for (std::size_t k = 0; k < dim; ++k)
        {
            const double x = (*r)[k], y = py[i * dim + k];
            d = std::max (d, std::abs (x - y));
            ab += x * y; aa += x * x; bb += y * y;
        }
        const double c = (aa > 0 && bb > 0) ? ab / std::sqrt (aa * bb) : (aa == bb ? 1.0 : 0.0);
        maxAbs = std::max (maxAbs, d);
        minCos = std::min (minCos, c);
        over += (d > 1e-6 || c < 1.0 - 1e-9);
        identical += (d == 0.0);
    }

    // T2: the C++ vectors through BruteForceIndex (float16 rows), each pitch-variant query excluding itself.
    BruteForceIndex index (PI::dimension);
    index.reserve (n);
    for (std::size_t i = 0; i < n; ++i)
        index.add ((ItemId) i, cpp.data() + i * dim);
    std::map<std::string, std::pair<int, int>> cells;          // cell -> (hits, queries)
    int hits = 0, nq = 0, disagreeReplica = 0, disagreeExact = 0, relHits = 0, relDisagreeReplica = 0, relDisagreeExact = 0;
    const auto t1 = Clock::now();
    for (const auto& q : pool["queries"].items())
    {
        const auto row = (std::size_t) q["row"].asNumber();
        SearchParams sp;
        sp.k = 10;
        sp.exclude = (ItemId) row;
        const auto res = index.search (cpp.data() + row * dim, sp);
        bool hit = false;
        for (const auto& nb : res)
            hit = hit || nb.id == (ItemId) q["origin"].asNumber();
        auto& c = cells[q["cell"].asString()];
        c.first += hit;
        c.second += 1;
        hits += hit;
        ++nq;
        disagreeReplica += hit != q["replica_f16_hit"].asBool();
        disagreeExact += hit != q["exact_hit"].asBool();
        // Related: the original or one of its unshifted copies among the 10 (RESULTS.md section 4.3, R).
        bool rel = false;
        for (const auto& t : q["related"].items())
            for (const auto& nb : res)
                rel = rel || nb.id == (ItemId) t.asNumber();
        relHits += rel;
        relDisagreeReplica += rel != q["related_replica_f16_hit"].asBool();
        relDisagreeExact += rel != q["related_exact_hit"].asBool();
    }
    const double searchSeconds = since (t1);
    const double recall = (double) hits / nq;
    const auto& pyExact = pool["python"]["exact"];
    const auto& pyReplica = pool["python"]["replica_f16"];
    const bool t1ok = over == 0;
    const bool t2a = std::abs (recall - pyReplica["overall"].asNumber()) <= 2.0 / nq + 1e-12;
    bool t2b = std::abs (recall - pyExact["overall"].asNumber()) <= 0.01 + 1e-12;
    std::string cellJson;
    for (const auto& [k, v] : cells)
    {
        const double r = (double) v.first / v.second, e = pyExact["cells"][k]["recall"].asNumber(), f = pyReplica["cells"][k]["recall"].asNumber();
        t2b = t2b && std::abs (r - e) <= 0.03 + 1e-12;
        char b[256];
        std::snprintf (b, sizeof b, "%s\"%s\":{\"cpp\":%.4f,\"python_exact\":%.4f,\"python_replica_f16\":%.4f,\"queries\":%d}",
                       cellJson.empty() ? "" : ",", k.c_str(), r, e, f, v.second);
        cellJson += b;
    }
    char b[4096];
    std::snprintf (b, sizeof b,
                   "{\"environment\":%s,\"seed\":%d,\"items\":%zu,\"queries\":%d,\"method\":\"%s\",\"index\":\"%s\","
                   "\"t1_vector_parity\":{\"max_abs_component_diff\":%.3e,\"min_cosine\":%.12f,\"items_over_tolerance\":%zu,"
                   "\"items_bit_identical\":%zu,\"pass\":%s},"
                   "\"cost\":{\"ms_per_item\":%.3f,\"ms_per_audio_second\":%.3f,\"search_ms_per_query\":%.4f},"
                   "\"recall_at_10\":{\"cpp\":%.4f,\"python_exact\":%.4f,\"python_replica_f16\":%.4f,"
                   "\"queries_disagreeing_with_replica\":%d,\"queries_disagreeing_with_exact\":%d,\"cells\":{%s}},"
                   "\"related_recall_at_10\":{\"cpp\":%.4f,\"python_exact\":%.4f,\"python_float64\":%.4f,\"python_replica_f16\":%.4f,"
                   "\"queries_disagreeing_with_replica\":%d,\"queries_disagreeing_with_exact\":%d},"
                   "\"strict_python_float64\":%.4f,"
                   "\"t2a_within_2_queries_of_replica\":%s,\"t2b_within_0.01_overall_0.03_per_cell_of_exact\":%s}",
                   environment (a.count ("commit") ? a["commit"].at (0) : "unknown").c_str(), (int) pool["seed"].asNumber(), n, nq,
                   PI::method, index.method().c_str(), maxAbs, minCos, over, identical, t1ok ? "true" : "false",
                   1000.0 * computeSeconds / (double) n, 1000.0 * computeSeconds / audioSeconds, 1000.0 * searchSeconds / nq,
                   recall, pyExact["overall"].asNumber(), pyReplica["overall"].asNumber(), disagreeReplica, disagreeExact, cellJson.c_str(),
                   (double) relHits / nq, pool["python"]["related_exact"]["overall"].asNumber(), pool["python"]["related_float64"]["overall"].asNumber(),
                   pool["python"]["related_replica_f16"]["overall"].asNumber(), relDisagreeReplica, relDisagreeExact,
                   pool["python"]["float64"]["overall"].asNumber(),
                   t2a ? "true" : "false", t2b ? "true" : "false");
    if (const int rc = svbench::writeResult (a["out"].at (0), svbench::withData (b, data)))
        return rc;
    std::printf ("%s\n", b);
    return (t1ok && t2a && t2b) ? 0 : 1;
}

// ---- generate: the clustered space, in C++ --------------------------------------------------------------

/** One standard normal from SplitMix64 (Box-Muller, the cosine branch only: simple and deterministic). */
double gaussian (SplitMix64& g)
{
    const double u1 = ((double) (g.next() >> 11) + 1.0) * 0x1p-53, u2 = (double) (g.next() >> 11) * 0x1p-53;
    return std::sqrt (-2.0 * std::log (u1)) * std::cos (2.0 * 3.141592653589793 * u2);
}

/** The model of prototypes/similarity/vectors.py SyntheticSpace (1,000 Zipf-weighted clusters of spread
    0.8-1.6, 20 % of items in planted groups of 2-5 near copies with noise 0.1-0.35), generated chunk by
    chunk of 10,000 rows from SplitMix64 streams, so any chunk can be regenerated on its own. */
struct CppSpace
{
    static constexpr std::size_t chunk = 10000;
    // /2 (14 December 2026): /1 seeded chunk c's stream at seed + golden * (c + 1). SplitMix64 itself adds that
    // golden-ratio constant at every draw, so chunk c's stream was chunk 0's shifted by c draws; once the two
    // parses fell into step they produced the same rows. /1 sets had 20,773 distinct rows in 100,000 and 45,196
    // in 1,000,000 (up to 77 copies of a row): not a catalogue of that size. /2 starts each chunk's stream at a
    // hashed state, and generate refuses to write a set whose rows are not all distinct.
    static constexpr const char* version = "sv-e-cpp-space/2";
    int dim;
    std::uint64_t seed;
    int clusters = 1000;
    std::vector<float> centres;
    std::vector<double> cumWeight;
    std::vector<float> spreads;
    double groupProbability;

    CppSpace (int d, std::uint64_t s) : dim (d), seed (s)
    {
        SplitMix64 g (seed ^ 0x5356535041434531ull);
        centres.resize ((std::size_t) clusters * (std::size_t) dim);
        for (int c = 0; c < clusters; ++c)
        {
            double n2 = 0;
            for (int k = 0; k < dim; ++k)
            {
                const double v = gaussian (g);
                centres[(std::size_t) c * (std::size_t) dim + (std::size_t) k] = (float) v;
                n2 += v * v;
            }
            for (int k = 0; k < dim; ++k)
                centres[(std::size_t) c * (std::size_t) dim + (std::size_t) k] = (float) (centres[(std::size_t) c * (std::size_t) dim + (std::size_t) k] / std::sqrt (n2));
        }
        double total = 0;
        for (int c = 1; c <= clusters; ++c)
        {
            total += 1.0 / c;
            cumWeight.push_back (total);
        }
        for (double& w : cumWeight)
            w /= total;
        for (int c = 0; c < clusters; ++c)
            spreads.push_back ((float) (0.8 + 0.8 * (double) (g.next() >> 11) * 0x1p-53));
        const double gMean = 3.5, f = 0.2;
        groupProbability = f / (gMean - (gMean - 1.0) * f);
    }

    /** Rows [c * chunk, (c + 1) * chunk), float32 unit vectors. */
    std::vector<float> rowsOf (std::size_t c) const
    {
        SplitMix64 g (SplitMix64 (seed ^ 0x43485553504143ull ^ ((std::uint64_t) c * 0xD1B54A32D192ED03ull)).next());
        std::vector<float> x (chunk * (std::size_t) dim);
        std::vector<double> base ((std::size_t) dim);
        std::size_t i = 0;
        const double invSqrt = 1.0 / std::sqrt ((double) dim);
        while (i < chunk)
        {
            std::size_t size = 1;
            if ((double) (g.next() >> 11) * 0x1p-53 < groupProbability)
                size = 2 + (std::size_t) (g.next() % 4);
            const double u = (double) (g.next() >> 11) * 0x1p-53;
            const int k = (int) (std::lower_bound (cumWeight.begin(), cumWeight.end(), u) - cumWeight.begin());
            const int cl = std::min (k, clusters - 1);
            double n2 = 0;
            for (int d = 0; d < dim; ++d)
            {
                base[(std::size_t) d] = centres[(std::size_t) cl * (std::size_t) dim + (std::size_t) d] + spreads[(std::size_t) cl] * gaussian (g) * invSqrt;
                n2 += base[(std::size_t) d] * base[(std::size_t) d];
            }
            for (double& v : base)
                v /= std::sqrt (n2);
            for (std::size_t m = 0; m < size && i < chunk; ++m, ++i)
            {
                const double t = m == 0 ? 0.0 : 0.1 + 0.25 * (double) (g.next() >> 11) * 0x1p-53;
                double r2 = 0;
                float* row = x.data() + i * (std::size_t) dim;
                std::vector<double> v ((std::size_t) dim);
                for (int d = 0; d < dim; ++d)
                {
                    v[(std::size_t) d] = base[(std::size_t) d] + (t > 0 ? t * gaussian (g) * invSqrt : 0.0);
                    r2 += v[(std::size_t) d] * v[(std::size_t) d];
                }
                for (int d = 0; d < dim; ++d)
                    row[d] = (float) (v[(std::size_t) d] / std::sqrt (r2));
            }
        }
        return x;
    }
};

int runGenerate (std::map<std::string, std::vector<std::string>>& a)
{
    const std::string dir = a["out"].at (0);
    const auto n = (std::size_t) std::stoull (a["n"].at (0));
    const int dim = a.count ("dim") ? std::stoi (a["dim"].at (0)) : 512;
    const std::size_t nq = a.count ("queries") ? (std::size_t) std::stoull (a["queries"].at (0)) : 1000;
    const std::uint64_t seed = a.count ("seed") ? std::stoull (a["seed"].at (0)) : 20261202ull;
    if (n % CppSpace::chunk != 0 || nq > n)
        throw std::runtime_error ("n must be a multiple of 10000 and at least the number of queries");
    std::filesystem::create_directories (dir);
    const auto t0 = Clock::now();
    const CppSpace space (dim, seed);
    // Queries: nq distinct rows, chosen with their own stream, sorted.
    std::set<std::int64_t> qset;
    SplitMix64 qg (seed ^ 0x51554552494553ull);
    while (qset.size() < nq)
        qset.insert ((std::int64_t) (qg.next() % n));
    const std::vector<std::int64_t> qids (qset.begin(), qset.end());
    std::vector<float> qv (nq * (std::size_t) dim);
    // Pass 1: write the rows as float16 and keep the query vectors (float32); hash every stored row.
    std::vector<std::uint64_t> rowHashes;
    rowHashes.reserve (n);
    {
        std::ofstream vf (dir + "/vectors.f16", std::ios::binary | std::ios::trunc);
        std::vector<std::uint16_t> h (CppSpace::chunk * (std::size_t) dim);
        std::size_t qi = 0;
        for (std::size_t c = 0; c < n / CppSpace::chunk; ++c)
        {
            const auto x = space.rowsOf (c);
            floatToHalf (x.data(), h.data(), x.size());
            for (std::size_t r = 0; r < CppSpace::chunk; ++r)
            {
                const auto d = sv::xxh3_128 (h.data() + r * (std::size_t) dim, (std::size_t) dim * sizeof (std::uint16_t));
                std::uint64_t k;
                std::memcpy (&k, d.bytes.data(), sizeof k);
                rowHashes.push_back (k);
            }
            vf.write (reinterpret_cast<const char*> (h.data()), (std::streamsize) (h.size() * sizeof (std::uint16_t)));
            while (qi < nq && (std::size_t) qids[qi] < (c + 1) * CppSpace::chunk)
            {
                std::copy_n (x.data() + ((std::size_t) qids[qi] - c * CppSpace::chunk) * (std::size_t) dim, dim, qv.data() + qi * (std::size_t) dim);
                ++qi;
            }
        }
        if (! vf)
            throw std::runtime_error ("cannot write vectors.f16");
    }
    // Every stored row must be distinct (a planted variant has noise, never an exact copy): a set with copies is
    // not a catalogue of its size (sv-e-cpp-space/1's defect). 64 bits of xxh3-128 per row; a collision would
    // only make the check stricter.
    std::sort (rowHashes.begin(), rowHashes.end());
    const auto distinct = (std::size_t) (std::unique (rowHashes.begin(), rowHashes.end()) - rowHashes.begin());
    std::vector<std::uint64_t>().swap (rowHashes);
    if (distinct != n)
        throw std::runtime_error ("generated rows are not all distinct: " + std::to_string (distinct) + " of " + std::to_string (n));
    const double genS = since (t0);
    // Pass 2: exact float32 top 10 of every query over the float32 rows, each query excluding itself.
    const auto t1 = Clock::now();
    std::vector<TopK> tops (nq, TopK (10));
    for (std::size_t c = 0; c < n / CppSpace::chunk; ++c)
    {
        const auto x = space.rowsOf (c);
        for (std::size_t r = 0; r < CppSpace::chunk; ++r)          // each row once; the queries stay in cache
        {
            const auto id = (ItemId) (c * CppSpace::chunk + r);
            const float* row = x.data() + r * (std::size_t) dim;
            for (std::size_t qi = 0; qi < nq; ++qi)
                if (id != qids[qi])
                    tops[qi].offer (id, dot (qv.data() + qi * (std::size_t) dim, row, dim));
        }
    }
    std::vector<std::int64_t> truth;
    for (const auto& t : tops)
        for (const auto& nb : t.sorted())
            truth.push_back (nb.id);
    const double truthS = since (t1);
    std::ofstream (dir + "/query_ids.i64", std::ios::binary).write (reinterpret_cast<const char*> (qids.data()), (std::streamsize) (qids.size() * 8));
    std::ofstream (dir + "/query_vectors.f32", std::ios::binary).write (reinterpret_cast<const char*> (qv.data()), (std::streamsize) (qv.size() * 4));
    std::ofstream (dir + "/truth_top10.i64", std::ios::binary).write (reinterpret_cast<const char*> (truth.data()), (std::streamsize) (truth.size() * 8));
    char b[2048];
    std::snprintf (b, sizeof b, "{\"format\":\"sv-e-bench-vectors/1\",\"generator\":\"%s\",\"environment\":%s,\"n\":%zu,\"dim\":%d,\"queries\":%zu,"
                   "\"seed\":%llu,\"distinct_rows\":%zu,\"space\":{\"clusters\":1000,\"zipf\":1.0,\"spread\":[0.8,1.6],\"planted_fraction\":0.2,\"group_size\":[2,5],"
                   "\"variant_noise\":[0.1,0.35]},\"truth\":\"exact float32 inner product over the float32 rows, the query itself excluded, score desc then id asc\","
                   "\"seconds\":{\"generate\":%.1f,\"truth\":%.1f}}",
                   CppSpace::version, environment (a.count ("commit") ? a["commit"].at (0) : "unknown").c_str(), n, dim, nq,
                   (unsigned long long) seed, distinct, genS, truthS);
    const std::string own = "{\"source\":\"generated\",\"generator\":" + svbench::jsonQuoted (CppSpace::version) + ",\"n\":" + std::to_string (n)
                          + ",\"seed\":" + std::to_string (seed) + ",\"distinct_rows\":" + std::to_string (distinct) + "}";
    if (const int rc = svbench::writeResult (dir + "/meta.json", svbench::withData (b, own)))
        return rc;
    std::printf ("%s\n", b);
    return 0;
}

// ---- compare: exact, IVF-Flat, IVF-PQ and HNSW ---------------------------------------------------------

/** Fraction of a file's pages in the page cache (mincore), or -1 where unsupported. */
double residentFraction (const std::string& path)
{
#if defined(__linux__)
    const int fd = ::open (path.c_str(), O_RDONLY);
    if (fd < 0)
        return -1;
    struct stat st {};
    if (::fstat (fd, &st) != 0 || st.st_size == 0)
    {
        ::close (fd);
        return -1;
    }
    void* m = ::mmap (nullptr, (std::size_t) st.st_size, PROT_READ, MAP_SHARED, fd, 0);
    ::close (fd);
    if (m == MAP_FAILED)
        return -1;
    const long page = ::sysconf (_SC_PAGESIZE);
    const std::size_t pages = ((std::size_t) st.st_size + (std::size_t) page - 1) / (std::size_t) page;
    std::vector<unsigned char> vec (pages);
    double frac = -1;
    if (::mincore (m, (std::size_t) st.st_size, vec.data()) == 0)
    {
        std::size_t in = 0;
        for (unsigned char c : vec)
            in += c & 1;
        frac = (double) in / (double) pages;
    }
    ::munmap (m, (std::size_t) st.st_size);
    return frac;
#else
    (void) path;
    return -1;
#endif
}

/** Asks the kernel to drop a file's pages from the page cache: written back first (fdatasync; dirty pages
    cannot be dropped), then posix_fadvise DONTNEED. True if both calls succeeded; residentFraction() says
    whether it worked. */
bool evictFile (const std::string& path)
{
#if defined(__linux__)
    const int fd = ::open (path.c_str(), O_RDONLY);
    if (fd < 0)
        return false;
    const bool synced = ::fdatasync (fd) == 0;
    const bool ok = synced && ::posix_fadvise (fd, 0, 0, POSIX_FADV_DONTNEED) == 0;
    ::close (fd);
    return ok;
#else
    (void) path;
    return false;
#endif
}

struct Repeated
{
    std::vector<double> p50, p95, mean, recall;
};

std::string repeatedJson (const Repeated& r)
{
    auto med = [] (std::vector<double> v) { std::sort (v.begin(), v.end()); return v.empty() ? 0.0 : (v.size() % 2 ? v[v.size() / 2] : 0.5 * (v[v.size() / 2 - 1] + v[v.size() / 2])); };
    auto mn = [] (const std::vector<double>& v) { return v.empty() ? 0.0 : *std::min_element (v.begin(), v.end()); };
    auto mx = [] (const std::vector<double>& v) { return v.empty() ? 0.0 : *std::max_element (v.begin(), v.end()); };
    char b[512];
    std::snprintf (b, sizeof b, "{\"repeats\":%zu,\"recall_at_10\":{\"min\":%.4f,\"max\":%.4f},\"p50_ms\":{\"median\":%.4f,\"min\":%.4f,\"max\":%.4f},"
                   "\"p95_ms\":{\"median\":%.4f,\"min\":%.4f,\"max\":%.4f},\"mean_ms\":{\"median\":%.4f}}",
                   r.p50.size(), mn (r.recall), mx (r.recall), med (r.p50), mn (r.p50), mx (r.p50), med (r.p95), mn (r.p95), mx (r.p95), med (r.mean));
    return b;
}

int runCompare (std::map<std::string, std::vector<std::string>>& a)
{
    const std::string dir = a["dir"].at (0);
    const auto dataRec = svbench::datasetRecord (dir);         // the data set this result describes (BenchRecord.h)
    if (! dataRec)
    {
        std::fprintf (stderr, "ERROR: %s: %s (missing data is ERROR)\n", dataRec.error().code.c_str(), dataRec.error().message.c_str());
        return 3;
    }
    const std::string data = dataRec.value();
    const auto n = (std::size_t) std::stoull (a["n"].at (0));
    const int dim = std::stoi (a["dim"].at (0));
    const int repeats = a.count ("repeats") ? std::stoi (a["repeats"].at (0)) : 5;
    const std::string work = a.count ("work") ? a["work"].at (0) : dir;
    const int hnswM = a.count ("hnsw-m") ? std::stoi (a["hnsw-m"].at (0)) : 16;
    const int hnswEfc = a.count ("hnsw-efc") ? std::stoi (a["hnsw-efc"].at (0)) : 200;
    const std::size_t incN = a.count ("incremental") ? (std::size_t) std::stoull (a["incremental"].at (0)) : 10000;
    const std::size_t trainN = a.count ("train") ? (std::size_t) std::stoull (a["train"].at (0)) : n;
    const int buildRepeats = a.count ("build-repeats") ? std::max (1, std::stoi (a["build-repeats"].at (0))) : 2;
    const int nlist = 256, pqM = 64, rerank = 500;
    const std::string vecPath = dir + "/vectors.f16";
    const auto qids = readAll<std::int64_t> (dir + "/query_ids.i64");
    const auto qv = readAll<float> (dir + "/query_vectors.f32");
    const auto truth = readAll<std::int64_t> (dir + "/truth_top10.i64");
    const std::size_t nq = qids.size();
    auto file = std::make_shared<VectorFile> (vecPath, dim);
    if (! file->ok() || file->rows() < n || qv.size() != nq * (std::size_t) dim || truth.size() != nq * 10 || incN >= n)
        throw std::runtime_error ("inputs missing or inconsistent in " + dir);
    // All rows as float32, once (the indexes take float32 input).
    std::vector<float> rows (n * (std::size_t) dim);
    {
        std::vector<std::uint16_t> h (n * (std::size_t) dim);
        file->readRows (0, n, h.data());
        halfToFloat (h.data(), rows.data(), h.size());
    }
    auto recallOf = [&] (std::size_t qi, const std::vector<Neighbour>& r)
    {
        std::set<std::int64_t> t (truth.begin() + (std::ptrdiff_t) (qi * 10), truth.begin() + (std::ptrdiff_t) (qi * 10 + 10));
        int hit = 0;
        for (const auto& x : r) hit += t.count (x.id) ? 1 : 0;
        return hit / 10.0;
    };
    auto runQueries = [&] (const VectorIndex& ix, SearchParams sp, Repeated* rep, std::vector<std::vector<Neighbour>>* answers = nullptr)
    {
        std::vector<double> ms;
        double rec = 0;
        for (std::size_t qi = 0; qi < nq; ++qi)
        {
            sp.exclude = qids[qi];
            const auto t0 = Clock::now();
            auto r = ix.search (qv.data() + qi * (std::size_t) dim, sp);
            ms.push_back (since (t0) * 1000.0);
            rec += recallOf (qi, r);
            if (answers)
                answers->push_back (std::move (r));
        }
        const auto l = stats (ms);
        if (rep)
        {
            rep->p50.push_back (l.p50);
            rep->p95.push_back (l.p95);
            rep->mean.push_back (l.mean);
            rep->recall.push_back (rec / (double) nq);
        }
        return std::make_pair (l, rec / (double) nq);
    };
    auto sameAnswers = [] (const std::vector<std::vector<Neighbour>>& x, const std::vector<std::vector<Neighbour>>& y)
    {
        std::size_t diff = 0;
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            bool same = x[i].size() == y[i].size();
            for (std::size_t j = 0; same && j < x[i].size(); ++j)
                same = x[i][j].id == y[i][j].id && x[i][j].score == y[i][j].score;
            diff += same ? 0 : 1;
        }
        return diff;
    };
    struct Config { std::string label; SearchParams sp; };
    struct Kind
    {
        std::string name;
        std::vector<Config> configs;
        bool saves;
        std::size_t mainConfig;            // used for persistence, cold runs and incremental checks
    };
    std::vector<Kind> kinds;
    auto cfg = [] (const std::string& label, int nprobe, int rr, int ef) { SearchParams sp; sp.nprobe = nprobe; sp.rerank = rr; sp.ef = ef; return Config { label, sp }; };
    kinds.push_back ({ "exact_f16", { cfg ("exact", 0, 0, 0) }, false, 0 });
    kinds.push_back ({ "ivf_flat_f16", { cfg ("nprobe 16", 16, 0, 0), cfg ("nprobe 32", 32, 0, 0), cfg ("nprobe 64", 64, 0, 0) }, true, 1 });
    kinds.push_back ({ "ivf_pq64_rerank500", { cfg ("nprobe 16", 16, rerank, 0), cfg ("nprobe 32", 32, rerank, 0), cfg ("nprobe 64", 64, rerank, 0) }, true, 1 });
    kinds.push_back ({ "hnsw_f16", { cfg ("ef 32", 0, 0, 32), cfg ("ef 64", 0, 0, 64), cfg ("ef 128", 0, 0, 128), cfg ("ef 256", 0, 0, 256) }, true, 2 });

    // Builds one index from rows [0, count) (sample for training: the same rows). Returns the index and
    // the build seconds (training included).
    auto build = [&] (const std::string& name, std::size_t count, double* seconds, std::string* detail) -> std::unique_ptr<VectorIndex>
    {
        const auto t0 = Clock::now();
        std::unique_ptr<VectorIndex> out;
        char b[256] = "{}";
        if (name == "exact_f16")
        {
            auto ix = std::make_unique<BruteForceIndex> (dim);
            ix->reserve (count);
            for (std::size_t i = 0; i < count; ++i)
                ix->add ((ItemId) i, rows.data() + i * (std::size_t) dim);
            out = std::move (ix);
        }
        else if (name == "ivf_flat_f16" || name == "ivf_pq64_rerank500")
        {
            std::vector<ItemId> ids (count);
            for (std::size_t i = 0; i < count; ++i) ids[i] = (ItemId) i;
            const std::size_t nt = std::min (count, trainN);
            std::vector<float> sample;
            const float* trainRows = rows.data();
            if (nt < count)
            {
                sample.resize (nt * (std::size_t) dim);
                for (std::size_t i = 0; i < nt; ++i)
                    std::copy_n (rows.data() + (i * (count / nt)) * (std::size_t) dim, dim, sample.data() + i * (std::size_t) dim);
                trainRows = sample.data();
            }
            double train = 0;
            if (name == "ivf_flat_f16")
            {
                auto ix = std::make_unique<IvfFlatIndex> (dim, IvfFlatParams { nlist, 15, 7 });
                const auto t1 = Clock::now();
                ix->train (trainRows, nt);
                train = since (t1);
                ix->setExternalRows (file);
                ix->encodeBatch (rows.data(), ids.data(), count);
                ix->finishBuild();
                out = std::move (ix);
            }
            else
            {
                auto ix = std::make_unique<IvfPqIndex> (dim, IvfPqParams { nlist, pqM, 15, 15, 7 });
                const auto t1 = Clock::now();
                ix->train (trainRows, nt);
                train = since (t1);
                ix->setExternalRows (file);
                ix->encodeBatch (rows.data(), ids.data(), count);
                ix->finishBuild();
                out = std::move (ix);
            }
            std::snprintf (b, sizeof b, "{\"train_seconds\":%.2f,\"train_rows\":%zu,\"nlist\":%d%s}", train, nt, nlist, name == "ivf_pq64_rerank500" ? ",\"m\":64" : "");
        }
        else
        {
            auto ix = std::make_unique<HnswIndex> (dim, HnswParams { hnswM, hnswEfc, 7 });
            ix->reserve (count);
            for (std::size_t i = 0; i < count; ++i)
                ix->add ((ItemId) i, rows.data() + i * (std::size_t) dim);
            std::snprintf (b, sizeof b, "{\"M\":%d,\"efConstruction\":%d,\"max_level\":%d,\"level0_links_per_node\":%.2f}", hnswM, hnswEfc, ix->maxLevel(),
                           (double) ix->level0Links() / (double) count);
            out = std::move (ix);
        }
        *seconds = since (t0);
        *detail = b;
        return out;
    };

    std::ostringstream js;
    js << "{\"environment\":" << environment (a.count ("commit") ? a["commit"].at (0) : "unknown") << ",\"n\":" << n << ",\"dim\":" << dim << ",\"queries\":" << nq
       << ",\"repeats\":" << repeats << ",\"cold_cache\":\"" <<
#if defined(__linux__)
        "posix_fadvise DONTNEED on the index and vector files, residency checked with mincore; the hypervisor's own cache is not controlled"
#else
        "not supported on this platform (not measured)"
#endif
       << "\",\"indexes\":[";
    bool firstKind = true;
    for (const auto& k : kinds)
    {
        std::printf ("== %s\n", k.name.c_str());
        std::fflush (stdout);
        js << (firstKind ? "" : ",") << "{\"index\":\"" << k.name << "\"";
        firstKind = false;
        // Build buildRepeats times (each a full rebuild from the rows), keep the last.
        std::vector<double> buildS;
        std::vector<long long> heaps;
        std::string d2;
        std::unique_ptr<VectorIndex> ix;
        for (int r = 0; r < buildRepeats; ++r)
        {
            ix.reset();
            const long long h0 = heapInUse();
            double bs = 0;
            ix = build (k.name, n, &bs, &d2);
            buildS.push_back (bs);
            heaps.push_back (heapInUse() - h0);
        }
        std::string bl, hl;
        for (std::size_t r = 0; r < buildS.size(); ++r)
        {
            bl += (r ? "," : "") + std::to_string (buildS[r]);
            hl += (r ? "," : "") + std::to_string (heaps[r]);
        }
        char b[512];
        js << ",\"method\":\"" << ix->method() << "\",\"build_seconds\":[" << bl << "],\"build\":" << d2 << ",\"memory_bytes\":" << ix->memoryBytes()
           << ",\"heap_bytes_measured\":[" << hl << "],\"configs\":[";
        std::printf ("builds %s s, memory %.1f MiB (heap %.1f MiB)\n", bl.c_str(), (double) ix->memoryBytes() / 1048576.0, (double) heaps.back() / 1048576.0);
        // Repeated query runs, warm.
        for (std::size_t c = 0; c < k.configs.size(); ++c)
        {
            Repeated rep;
            for (int r = 0; r < repeats; ++r)
                runQueries (*ix, k.configs[c].sp, &rep);
            js << (c ? "," : "") << "{\"params\":\"" << k.configs[c].label << "\",\"warm\":" << repeatedJson (rep) << "}";
            std::printf ("  %-10s recall@10 %.4f  p50 %.3f ms (range %.3f-%.3f)  p95 %.3f ms over %d repeats\n", k.configs[c].label.c_str(), rep.recall[0],
                         rep.p50[0], *std::min_element (rep.p50.begin(), rep.p50.end()), *std::max_element (rep.p50.begin(), rep.p50.end()), rep.p95[0], repeats);
            std::fflush (stdout);
        }
        js << "]";
        // Persistence: save, then load warm and cold; answers compared with the built index.
        const auto& main = k.configs[k.mainConfig];
        std::vector<std::vector<Neighbour>> ref;
        runQueries (*ix, main.sp, nullptr, &ref);
        if (k.saves)
        {
            const std::string path = work + "/compare-" + k.name + ".idx";
            auto t0 = Clock::now();
            sv::Result<std::uint64_t> written = sv::Error { "x", "x" };
            if (k.name == "ivf_flat_f16") written = static_cast<IvfFlatIndex&> (*ix).save (path);
            else if (k.name == "ivf_pq64_rerank500") written = static_cast<IvfPqIndex&> (*ix).save (path);
            else written = static_cast<HnswIndex&> (*ix).save (path);
            const double saveS = since (t0);
            if (! written.ok())
                throw std::runtime_error ("save failed: " + written.error().message);
            auto loadOnce = [&] (bool cold, double* resIdx, double* resVec, double* loadS, std::size_t* differ, Lat* firstPass, Lat* secondPass)
            {
                if (cold)
                {
                    evictFile (path);
                    evictFile (vecPath);
                }
                *resIdx = residentFraction (path);
                *resVec = residentFraction (vecPath);
                const auto t1 = Clock::now();
                std::unique_ptr<VectorIndex> loaded;
                std::shared_ptr<VectorFile> vf;
                if (k.name == "hnsw_f16")
                {
                    auto r = HnswIndex::load (path);
                    if (! r) throw std::runtime_error ("load: " + r.error().message);
                    loaded = std::move (*r);
                }
                else
                {
                    vf = std::make_shared<VectorFile> (vecPath, dim);
                    if (k.name == "ivf_flat_f16")
                    {
                        auto r = IvfFlatIndex::load (path, vf);
                        if (! r) throw std::runtime_error ("load: " + r.error().message);
                        loaded = std::move (*r);
                    }
                    else
                    {
                        auto r = IvfPqIndex::load (path, vf);
                        if (! r) throw std::runtime_error ("load: " + r.error().message);
                        loaded = std::move (*r);
                    }
                }
                *loadS = since (t1);
                if (cold && k.name == "ivf_pq64_rerank500")
                    evictFile (vecPath);       // the digest check read it; re-ranking should meet a cold file
                std::vector<std::vector<Neighbour>> got;
                *firstPass = runQueries (*loaded, main.sp, nullptr, &got).first;
                *differ = sameAnswers (ref, got);
                *secondPass = runQueries (*loaded, main.sp, nullptr).first;
            };
            double ri = 0, rv = 0, lw = 0, lc = 0, ric = 0, rvc = 0;
            std::size_t dw = 0, dc = 0;
            Lat w1, w2, c1, c2;
            loadOnce (false, &ri, &rv, &lw, &dw, &w1, &w2);
            loadOnce (true, &ric, &rvc, &lc, &dc, &c1, &c2);
            std::snprintf (b, sizeof b, ",\"persistence\":{\"params\":\"%s\",\"file_bytes\":%llu,\"save_seconds\":%.3f,"
                           "\"warm\":{\"resident_index\":%.3f,\"resident_vectors\":%.3f,\"load_seconds\":%.3f,\"queries_differing\":%zu,\"first_pass\":%s,\"second_pass\":%s},",
                           main.label.c_str(), (unsigned long long) *written, saveS, ri, rv, lw, dw, latJson (w1).c_str(), latJson (w2).c_str());
            js << b;
            std::snprintf (b, sizeof b, "\"cold\":{\"resident_index\":%.3f,\"resident_vectors\":%.3f,\"load_seconds\":%.3f,\"queries_differing\":%zu,\"first_pass\":%s,\"second_pass\":%s}}",
                           ric, rvc, lc, dc, latJson (c1).c_str(), latJson (c2).c_str());
            js << b;
            std::printf ("  persistence %llu bytes: save %.3f s; load warm %.3f s, cold %.3f s (resident before: index %.2f, vectors %.2f); "
                         "first pass p50 warm %.3f ms, cold %.3f ms; answers differing %zu / %zu\n", (unsigned long long) *written, saveS, lw, lc, ric, rvc,
                         w1.p50, c1.p50, dw, dc);
            std::filesystem::remove (path);
        }
        else
        {
            // Exact search keeps only the vectors: "loading" it is reading the vector file.
            auto readVectors = [&] (bool cold, double* res, double* secs)
            {
                if (cold) evictFile (vecPath);
                *res = residentFraction (vecPath);
                const auto t1 = Clock::now();
                VectorFile vf (vecPath, dim);
                std::vector<std::uint16_t> h (n * (std::size_t) dim);
                vf.readRows (0, n, h.data());
                *secs = since (t1);
            };
            double rw = 0, sw = 0, rc = 0, sc = 0;
            readVectors (false, &rw, &sw);
            readVectors (true, &rc, &sc);
            std::snprintf (b, sizeof b, ",\"persistence\":{\"note\":\"the vector file is the whole index\",\"warm\":{\"resident_vectors\":%.3f,\"read_seconds\":%.3f},"
                           "\"cold\":{\"resident_vectors\":%.3f,\"read_seconds\":%.3f}}", rw, sw, rc, sc);
            js << b;
            std::printf ("  vector file read: warm %.3f s, cold %.3f s (resident before: %.2f / %.2f)\n", sw, sc, rw, rc);
        }
        ix.reset();
        // Incremental: build on the first n - incN rows, add the rest one by one, search, merge, search,
        // remove 1,000 items outside every query's true top 10, search.
        {
            double bs = 0;
            std::string d;
            auto inc = build (k.name, n - incN, &bs, &d);
            std::vector<double> addUs;
            for (std::size_t r = n - incN; r < n; ++r)
            {
                const auto t1 = Clock::now();
                inc->add ((ItemId) r, rows.data() + r * (std::size_t) dim);
                addUs.push_back (since (t1) * 1e6);
            }
            const auto afterAdd = runQueries (*inc, main.sp, nullptr);
            const auto t1 = Clock::now();
            inc->mergeDelta();
            const double mergeS = since (t1);
            const auto afterMerge = runQueries (*inc, main.sp, nullptr);
            std::set<std::int64_t> keep (truth.begin(), truth.end());
            for (auto q : qids) keep.insert (q);
            std::vector<double> removeUs;
            for (std::size_t r = 0, removedN = 0; r < n && removedN < 1000; r += 7)
                if (! keep.count ((std::int64_t) r))
                {
                    const auto t2 = Clock::now();
                    inc->remove ((ItemId) r);
                    removeUs.push_back (since (t2) * 1e6);
                    ++removedN;
                }
            const auto afterRemove = runQueries (*inc, main.sp, nullptr);
            const auto addL = stats (addUs), remL = stats (removeUs);
            std::snprintf (b, sizeof b, ",\"incremental\":{\"params\":\"%s\",\"base_rows\":%zu,\"base_build_seconds\":%.2f,\"added\":%zu,"
                           "\"add_us\":{\"p50\":%.2f,\"p95\":%.2f,\"mean\":%.2f},\"merge_seconds\":%.3f,\"removed\":%zu,\"remove_us_mean\":%.3f,",
                           main.label.c_str(), n - incN, bs, incN, addL.p50, addL.p95, addL.mean, mergeS, removeUs.size(), remL.mean);
            js << b;
            std::snprintf (b, sizeof b, "\"after_adds\":{\"recall_at_10\":%.4f,\"latency\":%s},\"after_merge\":{\"recall_at_10\":%.4f,\"latency\":%s},"
                           "\"after_removals\":{\"recall_at_10\":%.4f,\"latency\":%s}}",
                           afterAdd.second, latJson (afterAdd.first).c_str(), afterMerge.second, latJson (afterMerge.first).c_str(), afterRemove.second,
                           latJson (afterRemove.first).c_str());
            js << b;
            std::printf ("  incremental: base %zu built in %.2f s; add p50 %.1f us; recall after adds %.4f, after merge (%.3f s) %.4f, after 1000 removals %.4f\n",
                         n - incN, bs, addL.p50, afterAdd.second, mergeS, afterMerge.second, afterRemove.second);
            std::fflush (stdout);
        }
        js << ",\"rss_after\":" << rssJson() << "}";
    }
    js << "]}";
    return svbench::writeResult (a["out"].at (0), svbench::withData (js.str(), data));
}

// ---- hnswbuild: HNSW build, insert cost and search on their own (before/after comparisons; 1M) -----------
//
// Rows are read from vectors.f16 in blocks and converted per insert, so the process holds the index (its
// float16 rows and graph) and one block, not a second copy of the vectors (about 1 GiB less at 1M).
// Insert cost: wall time of each add(), steady_clock, one thread. Search: every query with an id below n, at
// each --ef (default 64 128 256), one query at a time, recall@10 against truth_top10.i64 (which must have been
// computed for exactly these n rows: generate with --n n). answers_digest: FNV-1a over every query's ids at
// ef 128, so two builds of one graph give the same digest.

int runHnswBuild (std::map<std::string, std::vector<std::string>>& a)
{
    const std::string dir = a["dir"].at (0);
    const auto dataRec = svbench::datasetRecord (dir);         // the data set this result describes (BenchRecord.h)
    if (! dataRec)
    {
        std::fprintf (stderr, "ERROR: %s: %s (missing data is ERROR)\n", dataRec.error().code.c_str(), dataRec.error().message.c_str());
        return 3;
    }
    const std::string data = dataRec.value();
    const auto n = (std::size_t) std::stoull (a["n"].at (0));
    const int dim = a.count ("dim") ? std::stoi (a["dim"].at (0)) : 512;
    const int M = a.count ("m") ? std::stoi (a["m"].at (0)) : 16;
    const int efc = a.count ("efc") ? std::stoi (a["efc"].at (0)) : 200;
    std::vector<int> efs;
    for (const auto& s : a["ef"])
        efs.push_back (std::stoi (s));
    if (efs.empty())
        efs = { 64, 128, 256 };
    VectorFile file (dir + "/vectors.f16", dim);
    if (! file.ok() || file.rows() < n)
        throw std::runtime_error ("vectors missing in " + dir);
    const std::string rssBefore = rssJson();
    HnswIndex ix (dim, HnswParams { M, efc, 7, a.count ("keep-pruned") > 0 });
    // --mapped: the index uses the rows of vectors.f16 in place (a read-only mapping) instead of a copy.
    std::shared_ptr<const MappedVectorFile> mappedRows;
    if (a.count ("mapped"))
    {
        mappedRows = std::make_shared<const MappedVectorFile> (dir + "/vectors.f16", dim);
        if (! mappedRows->ok())
            throw std::runtime_error ("cannot map " + dir + "/vectors.f16");
        ix.setExternalRows (mappedRows);
    }
    ix.reserve (n);
    std::vector<double> us (n);
    constexpr std::size_t block = 4096;
    std::vector<std::uint16_t> h (block * (std::size_t) dim);
    std::vector<float> row ((std::size_t) dim);
    double readSeconds = 0;
    const auto t0 = Clock::now();
    for (std::size_t first = 0; first < n; first += block)
    {
        const std::size_t count = std::min (block, n - first);
        const auto tr = Clock::now();
        file.readRows (first, count, h.data());
        readSeconds += since (tr);
        for (std::size_t r = 0; r < count; ++r)
        {
            halfToFloat (h.data() + r * (std::size_t) dim, row.data(), (std::size_t) dim);
            const auto t1 = Clock::now();
            ix.add ((ItemId) (first + r), row.data());
            us[first + r] = since (t1) * 1e6;
        }
    }
    const double total = since (t0);
    const std::string rssAfterBuild = rssJson();
    const auto graph = ix.graphStats();
    // Steady state: the last 10 % of inserts; and every insert.
    const auto tail = stats (std::vector<double> (us.end() - (std::ptrdiff_t) std::max<std::size_t> (1, n / 10), us.end()));
    const auto all = stats (us);
    std::string searches = "[";
    std::uint64_t digest = 1469598103934665603ull;
    std::size_t nq = 0;
    if (a.count ("queries"))
    {
        const auto qids = readAll<std::int64_t> (dir + "/query_ids.i64");
        const auto qv = readAll<float> (dir + "/query_vectors.f32");
        const auto truth = readAll<std::int64_t> (dir + "/truth_top10.i64");
        for (std::size_t e = 0; e < efs.size(); ++e)
        {
            double rec = 0;
            std::vector<double> ms;
            nq = 0;
            for (std::size_t qi = 0; qi < qids.size(); ++qi)
            {
                if ((std::size_t) qids[qi] >= n) continue;
                SearchParams sp;
                sp.exclude = qids[qi];
                sp.ef = efs[e];
                const auto t2 = Clock::now();
                const auto r = ix.search (qv.data() + qi * (std::size_t) dim, sp);
                ms.push_back (since (t2) * 1e3);
                std::set<std::int64_t> t (truth.begin() + (std::ptrdiff_t) (qi * 10), truth.begin() + (std::ptrdiff_t) (qi * 10 + 10));
                for (const auto& x : r)
                {
                    rec += t.count (x.id) ? 0.1 : 0.0;
                    if (efs[e] == 128)
                        digest = (digest ^ (std::uint64_t) x.id) * 1099511628211ull;
                }
                ++nq;
            }
            char b[256];
            std::snprintf (b, sizeof b, "%s{\"ef\":%d,\"recall_at_10\":%.4f,\"latency\":%s}", e ? "," : "", efs[e],
                           nq ? rec / (double) nq : 0.0, latJson (stats (ms)).c_str());
            searches += b;
        }
    }
    searches += "]";
    std::ostringstream o;
    char b[2048];
    std::snprintf (b, sizeof b, "{\"mode\":\"hnswbuild\",\"method\":\"%s\",\"environment\":%s,\"n\":%zu,\"dim\":%d,\"M\":%d,\"efConstruction\":%d,"
                   "\"rows\":\"%s\",\"build_seconds\":%.2f,\"read_seconds_included\":%.2f,\"insert_us_last_10_percent\":{\"p50\":%.1f,\"p95\":%.1f,\"mean\":%.1f},"
                   "\"insert_us_all\":{\"p50\":%.1f,\"p95\":%.1f,\"mean\":%.1f},\"level0_links_per_node\":%.2f,\"max_level\":%d,"
                   "\"index_bytes\":%zu,\"queries\":%zu,",
                   ix.method().c_str(), environment (a.count ("commit") ? a["commit"].at (0) : "unknown").c_str(), n, dim, M, efc,
                   mappedRows ? (mappedRows->mapped() ? "mapped vector file" : "external, read into memory (no mapping on this platform)") : "in memory",
                   total, readSeconds,
                   tail.p50, tail.p95, tail.mean, all.p50, all.p95, all.mean, (double) ix.level0Links() / (double) n, ix.maxLevel(),
                   ix.memoryBytes(), nq);
    o << b << "\"level0_graph\":{\"nodes\":" << graph.nodes << ",\"reachable_from_entry\":" << graph.reachableFromEntry
      << ",\"without_in_links\":" << graph.withoutInLinks << "},\"rss_before_build\":" << rssBefore << ",\"rss_after_build\":" << rssAfterBuild << ",\"rss_at_end\":" << rssJson()
      << ",\"searches\":" << searches << ",\"answers_digest_ef128\":\"";
    std::snprintf (b, sizeof b, "%016llx", (unsigned long long) digest);
    o << b << "\"}";
    if (const int rc = svbench::writeResult (a["out"].at (0), svbench::withData (o.str(), data)))
        return rc;
    std::printf ("%s\n", o.str().c_str());
    return 0;
}

int runPitchVariant (std::map<std::string, std::vector<std::string>>& a)
{
    const std::string dir = a["dir"].at (0);
    const auto dataRec = svbench::datasetRecord (dir);         // the data set this result describes (BenchRecord.h)
    if (! dataRec)
    {
        std::fprintf (stderr, "ERROR: %s: %s (missing data is ERROR)\n", dataRec.error().code.c_str(), dataRec.error().message.c_str());
        return 3;
    }
    const std::string data = dataRec.value();
    const std::string which = a.count ("restorer") ? a["restorer"].at (0) : "r8brain";
    if (which != "polyphase" && which != "r8brain")
        throw std::runtime_error ("--restorer must be polyphase or r8brain");
    const Restorer restorer = which == "polyphase" ? Restorer::polyphase : Restorer::r8brain;
    auto load = [&] (const std::string& name) {
        std::ifstream in (dir + "/" + name, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        auto v = sv::json::parse (ss.str());
        if (! v)
            throw std::runtime_error (name + " is not JSON");
        return *v;
    };
    const auto pool = load ("pool.json");
    const auto pairsDoc = load ("pairs.json");
    if (pool["format"].asString() != "sv-e-pitch-pool/2" || pairsDoc["format"].asString() != "sv-e-pitch-pairs/1")
        throw std::runtime_error ("not a sv-e-pitch-pool/2 directory with sv-e-pitch-pairs/1 pairs");
    const auto& items = pool["items"].items();
    std::ifstream pcm (dir + "/pcm.f32", std::ios::binary);
    if (! pcm)
        throw std::runtime_error ("pcm.f32 is missing");

    std::vector<PitchVariantItem> prepared (items.size());
    double prepareSeconds = 0, audioSeconds = 0;
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        const auto& it = items[i];
        F32FileSource src (pcm, (std::int64_t) it["offset"].asNumber(), (int) it["channels"].asNumber(), it["sr"].asNumber(),
                           (std::int64_t) it["frames"].asNumber());
        const auto t0 = Clock::now();
        auto r = preparePitchVariantItem (src, restorer);
        prepareSeconds += since (t0);
        audioSeconds += std::min (PitchVariantParams::maxSeconds, it["frames"].asNumber() / it["sr"].asNumber());
        if (! r)
            throw std::runtime_error ("item " + std::to_string (i) + ": " + r.error().code);
        prepared[i] = *std::move (r);
    }

    // --version 0.2: pitch-variant/0.2-proto. Python's 0.2 verdict comes from its exported score, shift and
    // unshifted score with the same expression as pitch_variants.effective_v02; --threshold gives 0.2's DEV point.
    const auto version = a.count ("version") && a["version"].at (0) == "0.2" ? PitchVariantVersion::v02 : PitchVariantVersion::v01;
    const double T = a.count ("threshold") ? std::stod (a["threshold"].at (0)) : pairsDoc["totals"]["threshold"].asNumber();
    auto pyEffective = [&] (const sv::json::Value& p)
    {
        if (version == PitchVariantVersion::v01)
            return p["effective"].asNumber();
        const double sc = p["score"].asNumber(), un = p["unshifted"].asNumber(), st = p["semitones"].asNumber();
        return (std::abs (st) >= PitchVariantParams::minShiftSemitones && sc - un >= PitchVariantParamsV02::tieMargin) ? sc : 0.0;
    };
    struct Count { int n = 0, cpp = 0, py = 0; };
    std::map<std::string, Count> byCategory;
    int pos = 0, posCpp = 0, posPy = 0, neg = 0, negCpp = 0, negPy = 0, flips = 0, scoreOver = 0, modeDiff = 0;
    double maxScoreDiff = 0, sumScoreDiff = 0;
    int npairs = 0;
    double verifySeconds = 0;
    for (const auto& p : pairsDoc["pairs"].items())
    {
        const auto ia = (std::size_t) p["a"].asNumber(), ib = (std::size_t) p["b"].asNumber();
        const auto t0 = Clock::now();
        const auto m = verifyPitchVariant (prepared[ia], prepared[ib]);
        verifySeconds += since (t0);
        const std::string cat = p["category"].asString();
        const bool cppAcc = m.effective (version) >= T, pyAcc = pyEffective (p) >= T;
        const double d = std::abs (m.score - p["score"].asNumber());
        maxScoreDiff = std::max (maxScoreDiff, d);
        sumScoreDiff += d;
        scoreOver += d > 0.005;
        flips += cppAcc != pyAcc;
        modeDiff += (pyAcc && cppAcc && m.mode != p["mode"].asString());
        auto& c = byCategory[cat];
        ++c.n; c.cpp += cppAcc; c.py += pyAcc;
        if (cat == "positive") { ++pos; posCpp += cppAcc; posPy += pyAcc; }
        else if (cat != "other_note") { ++neg; negCpp += cppAcc; negPy += pyAcc; }
        ++npairs;
    }
    const double recallCpp = (double) posCpp / pos, recallPy = (double) posPy / pos;
    const double fprCpp = (double) negCpp / neg, fprPy = (double) negPy / neg;
    const bool polyphase = restorer == Restorer::polyphase;
    const double recallTol = polyphase ? 0.005 : 0.01, fprTol = polyphase ? 0.001 : 0.002;
    const bool recallOk = std::abs (recallCpp - recallPy) <= recallTol + 1e-12;
    const bool fprOk = std::abs (fprCpp - fprPy) <= fprTol + 1e-12;
    const bool scoresOk = ! polyphase || (double) scoreOver <= 0.001 * npairs;
    std::string cats;
    for (const auto& [k, c] : byCategory)
    {
        char b[200];
        std::snprintf (b, sizeof b, "%s\"%s\":{\"pairs\":%d,\"accepted_cpp\":%d,\"accepted_python\":%d}", cats.empty() ? "" : ",", k.c_str(), c.n, c.cpp, c.py);
        cats += b;
    }
    char b[3072];
    std::snprintf (b, sizeof b,
                   "{\"environment\":%s,\"seed\":%d,\"method\":\"%s\",\"restorer\":\"%s\",\"threshold\":%.16g,\"items\":%zu,\"pairs\":%d,"
                   "\"recall\":{\"cpp\":%.4f,\"python\":%.4f,\"positives\":%d},\"fpr\":{\"cpp\":%.5f,\"python\":%.5f,\"negatives\":%d},"
                   "\"by_category\":{%s},\"pairs_with_a_different_verdict\":%d,\"accepted_pairs_with_a_different_mode\":%d,"
                   "\"score\":{\"max_abs_diff\":%.4g,\"mean_abs_diff\":%.4g,\"pairs_over_0.005\":%d},"
                   "\"cost\":{\"prepare_ms_per_audio_second\":%.3f,\"verify_ms_per_pair\":%.3f},"
                   "\"tolerance\":{\"recall\":%.3f,\"fpr\":%.3f,\"scores_within_0.005_except_0.1_percent\":\"%s\"},"
                   "\"pass\":{\"recall\":%s,\"fpr\":%s,\"scores\":%s}}",
                   environment (a.count ("commit") ? a["commit"].at (0) : "unknown").c_str(), (int) pairsDoc["seed"].asNumber(),
                   pitchVariantMethod (version), which.c_str(), T, items.size(), npairs, recallCpp, recallPy, pos, fprCpp, fprPy, neg, cats.c_str(),
                   flips, modeDiff, maxScoreDiff, sumScoreDiff / npairs, scoreOver, 1000.0 * prepareSeconds / audioSeconds,
                   1000.0 * verifySeconds / npairs, recallTol, fprTol, polyphase ? "checked" : "not applied (r8brain)",
                   recallOk ? "true" : "false", fprOk ? "true" : "false", scoresOk ? "true" : "false");
    if (const int rc = svbench::writeResult (a["out"].at (0), svbench::withData (b, data)))
        return rc;
    std::printf ("%s\n", b);
    return (recallOk && fprOk && scoresOk) ? 0 : 1;
}

} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::fprintf (stderr, "usage: sv_similarity_bench index|fingerprint [--key value ...]\n");
        return 2;
    }
    std::map<std::string, std::vector<std::string>> a;
    std::string key;
    for (int i = 2; i < argc; ++i)
    {
        const std::string s = argv[i];
        if (s.rfind ("--", 0) == 0) { key = s.substr (2); a[key]; }
        else a[key].push_back (s);
    }
    if (! a.count ("out"))
    {
        std::fprintf (stderr, "ERROR: --out is required\n");
        return 2;
    }
    const std::string mode = argv[1];
    try
    {
        if (mode == "index") return runIndex (a);
        if (mode == "fingerprint") return runFingerprint (a);
        if (mode == "idmap") return runIdMap (a);
        if (mode == "pitchinv") return runPitchInvariant (a);
        if (mode == "pitchvar") return runPitchVariant (a);
        if (mode == "compare") return runCompare (a);
        if (mode == "generate") return runGenerate (a);
        if (mode == "hnswbuild") return runHnswBuild (a);
    }
    catch (const std::exception& e)
    {
        std::fprintf (stderr, "ERROR: %s\n", e.what());
        return 2;
    }
    std::fprintf (stderr, "unknown mode %s\n", mode.c_str());
    return 2;
}
