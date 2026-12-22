// Vector indexes (Stream E). Exactness is checked against a naive full sort written here; parity with
// the Python prototype against fixtures/index_parity.json (made by make_cpp_fixtures.py).
#include <catch2/catch_test_macros.hpp>
#include "Support.h"
#include "sv/similarity/IvfFlat.h"
#include "sv/similarity/MockEmbedding.h"
#include "sv/similarity/VectorIndex.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <atomic>
#include <chrono>
#include <mutex>
#include <shared_mutex>
#include <thread>

using namespace sv::similarity;

namespace {

std::string itemHash (std::int64_t i)
{
    char h[33];
    std::snprintf (h, sizeof h, "%016llx%016llx", (unsigned long long) ((std::uint64_t) (i + 1) * 0x9E3779B97F4A7C15ull), (unsigned long long) i);
    return h;
}

/** The mock vectors of fixtures/index_parity.json (same rule as make_cpp_fixtures.py). */
std::vector<float> parityVectors (int n, int dim, int families)
{
    mock::MockEmbeddingProvider p (dim);
    for (int i = 0; i < n; ++i)
    {
        mock::Plant pl;
        if (i % 8 == 7)
        {
            pl.base = itemHash (i - 1);
            pl.t = 0.15 + 0.05 * (i % 3);
        }
        else
        {
            pl.family = (i * 7) % families;
            pl.spread = 0.8 + 0.1 * (i % 7);
        }
        p.plant (itemHash (i), pl);
    }
    std::vector<float> X;
    X.reserve ((std::size_t) n * (std::size_t) dim);
    for (int i = 0; i < n; ++i)
    {
        auto v = p.vector (itemHash (i));
        X.insert (X.end(), v.value().begin(), v.value().end());
    }
    return X;
}

/** Naive exact reference over float16-rounded rows: full sort by (score desc, id asc). */
std::vector<std::int64_t> naiveTop (const std::vector<float>& X, int dim, const float* q, int k, std::int64_t exclude,
                                    const std::set<std::int64_t>& removed = {})
{
    const std::size_t n = X.size() / (std::size_t) dim;
    std::vector<std::pair<double, std::int64_t>> s;
    for (std::size_t i = 0; i < n; ++i)
    {
        if ((std::int64_t) i == exclude || removed.count ((std::int64_t) i))
            continue;
        double acc = 0;
        for (int d = 0; d < dim; ++d)
            acc += (double) q[d] * halfToFloat (floatToHalf (X[i * (std::size_t) dim + (std::size_t) d]));
        s.push_back ({ -acc, (std::int64_t) i });
    }
    std::sort (s.begin(), s.end());
    std::vector<std::int64_t> out;
    for (int j = 0; j < k && j < (int) s.size(); ++j)
        out.push_back (s[(std::size_t) j].second);
    return out;
}

std::vector<std::int64_t> idsOf (const std::vector<Neighbour>& r)
{
    std::vector<std::int64_t> out;
    for (const auto& n : r)
        out.push_back (n.id);
    return out;
}

double recall (const std::vector<std::int64_t>& got, const std::vector<std::int64_t>& truth)
{
    std::set<std::int64_t> t (truth.begin(), truth.end());
    int hit = 0;
    for (auto id : got)
        hit += t.count (id) ? 1 : 0;
    return truth.empty() ? 1.0 : (double) hit / (double) truth.size();
}

struct Fixture
{
    int n = 2000, dim = 32;
    std::vector<float> X = parityVectors (2000, 32, 8);
};

} // namespace

TEST_CASE ("TopK keeps the best k by score, then id", "[similarity][index]")
{
    TopK t (3);
    for (auto [id, s] : std::vector<std::pair<std::int64_t, float>> { { 5, 0.1f }, { 2, 0.9f }, { 7, 0.9f }, { 1, 0.5f }, { 3, 0.9f } })
        t.offer (id, s);
    const auto r = t.sorted();
    REQUIRE (r.size() == 3);
    CHECK (r[0].id == 2);
    CHECK (r[1].id == 3);
    CHECK (r[2].id == 7);
}

TEST_CASE ("Brute force is exact, excludes the query, and honours removals and re-adds", "[similarity][index]")
{
    Fixture f;
    BruteForceIndex bf (f.dim);
    for (int i = 0; i < f.n; ++i)
        bf.add (i, f.X.data() + (std::size_t) i * f.dim);
    REQUIRE (bf.size() == (std::size_t) f.n);
    for (int q : { 0, 7, 999, 1999 })
    {
        SearchParams sp;
        sp.k = 10;
        sp.exclude = q;
        const auto r = bf.search (f.X.data() + (std::size_t) q * f.dim, sp);
        CHECK (idsOf (r) == naiveTop (f.X, f.dim, f.X.data() + (std::size_t) q * f.dim, 10, q));
        for (std::size_t j = 1; j < r.size(); ++j)
            CHECK (r[j - 1].score >= r[j].score);
    }
    // Remove the best neighbour of query 7: it must disappear, before and after compaction.
    SearchParams sp;
    sp.exclude = 7;
    const auto before = bf.search (f.X.data() + 7 * f.dim, sp);
    const auto gone = before.front().id;
    REQUIRE (bf.remove (gone));
    CHECK_FALSE (bf.remove (gone));
    auto after = idsOf (bf.search (f.X.data() + 7 * f.dim, sp));
    CHECK (after == naiveTop (f.X, f.dim, f.X.data() + 7 * f.dim, 10, 7, { gone }));
    bf.mergeDelta();
    CHECK (bf.size() == (std::size_t) f.n - 1);
    CHECK (idsOf (bf.search (f.X.data() + 7 * f.dim, sp)) == after);
    // Re-adding an id replaces its vector (a re-scanned sample).
    bf.add (gone, f.X.data() + 7 * f.dim);                     // now identical to the query
    CHECK (bf.search (f.X.data() + 7 * f.dim, sp).front().id == gone);
    CHECK (bf.size() == (std::size_t) f.n);
}

TEST_CASE ("IVF-PQ probing every list and re-ranking everything is exact", "[similarity][index]")
{
    Fixture f;
    IvfPqIndex ivf (f.dim, { 8, 8, 8, 8, 3 });
    ivf.train (f.X.data(), (std::size_t) f.n);
    std::vector<ItemId> ids ((std::size_t) f.n);
    for (int i = 0; i < f.n; ++i)
        ids[(std::size_t) i] = i;
    ivf.encodeBatch (f.X.data(), ids.data(), (std::size_t) f.n);
    ivf.finishBuild();
    REQUIRE (ivf.size() == (std::size_t) f.n);
    const auto st = ivf.stats();
    CHECK (st.indexed == (std::size_t) f.n);
    CHECK (st.maxList >= st.medianList);
    for (int q : { 3, 777, 1500 })
    {
        SearchParams sp;
        sp.exclude = q;
        sp.nprobe = 8;
        sp.rerank = f.n;
        CHECK (idsOf (ivf.search (f.X.data() + (std::size_t) q * f.dim, sp)) == naiveTop (f.X, f.dim, f.X.data() + (std::size_t) q * f.dim, 10, q));
    }
}

TEST_CASE ("IVF-PQ delta list, tombstones and merge agree with brute force", "[similarity][index]")
{
    Fixture f;
    const int built = 1500;
    IvfPqIndex ivf (f.dim, { 8, 8, 8, 8, 3 });
    ivf.train (f.X.data(), (std::size_t) built);
    std::vector<ItemId> ids ((std::size_t) built);
    for (int i = 0; i < built; ++i)
        ids[(std::size_t) i] = i;
    ivf.encodeBatch (f.X.data(), ids.data(), (std::size_t) built);
    ivf.finishBuild();
    for (int i = built; i < f.n; ++i)                            // new samples arrive: exact delta list
        ivf.add (i, f.X.data() + (std::size_t) i * f.dim);
    std::set<std::int64_t> removed { 10, 11, 1600, 1601 };       // two indexed, two in the delta list
    for (auto r : removed)
        REQUIRE (ivf.remove (r));
    CHECK_FALSE (ivf.remove (10));
    CHECK_FALSE (ivf.remove (123456));
    CHECK (ivf.size() == (std::size_t) f.n - removed.size());
    CHECK (ivf.stats().delta == (std::size_t) (f.n - built - 2));
    SearchParams sp;
    sp.nprobe = 8;
    sp.rerank = f.n;
    auto check = [&]
    {
        for (int q : { 12, 1599, 1700 })
        {
            sp.exclude = q;
            CHECK (idsOf (ivf.search (f.X.data() + (std::size_t) q * f.dim, sp)) == naiveTop (f.X, f.dim, f.X.data() + (std::size_t) q * f.dim, 10, q, removed));
        }
    };
    check();
    ivf.mergeDelta();                                            // fold the delta list into the lists
    CHECK (ivf.stats().delta == 0);
    CHECK (ivf.stats().indexed == (std::size_t) f.n - removed.size());
    CHECK (ivf.size() == (std::size_t) f.n - removed.size());
    check();
    REQUIRE (ivf.remove (1700));                                 // removal after the merge
    removed.insert (1700);
    sp.exclude = 1699;
    CHECK (idsOf (ivf.search (f.X.data() + 1699 * f.dim, sp)) == naiveTop (f.X, f.dim, f.X.data() + 1699 * f.dim, 10, 1699, removed));
}

TEST_CASE ("IVF-PQ sorted id index: unique ids, removal, re-adding and merging", "[similarity][index]")
{
    Fixture f;
    const int built = 1000;
    std::vector<ItemId> ids ((std::size_t) built);
    for (int i = 0; i < built; ++i)
        ids[(std::size_t) i] = 5000 - 3 * i;                     // ids in descending, non-contiguous order
    {
        IvfPqIndex dup (f.dim, { 8, 8, 4, 4, 3 });
        dup.train (f.X.data(), (std::size_t) built);
        auto twice = ids;
        twice[10] = twice[20];                                    // a duplicate id is refused at finishBuild
        dup.encodeBatch (f.X.data(), twice.data(), (std::size_t) built);
        CHECK_THROWS_AS (dup.finishBuild(), std::invalid_argument);
    }
    IvfPqIndex ivf (f.dim, { 8, 8, 4, 4, 3 });
    ivf.train (f.X.data(), (std::size_t) built);
    ivf.encodeBatch (f.X.data(), ids.data(), (std::size_t) built);
    ivf.finishBuild();
    SearchParams all;
    all.nprobe = 8;
    all.rerank = f.n;
    all.k = 1;
    // Remove an item, then add it back with another vector (a re-scanned sample): before and after a merge
    // it is found under its id with the new vector, exactly once.
    const ItemId id = ids[100];
    REQUIRE (ivf.remove (id));
    CHECK_FALSE (ivf.remove (id));
    const float* moved = f.X.data() + (std::size_t) 1500 * f.dim;  // a vector not in the build
    ivf.add (id, moved);
    CHECK (ivf.size() == (std::size_t) built);
    for (int pass = 0; pass < 2; ++pass)
    {
        const auto r = ivf.search (moved, all);
        REQUIRE (r.size() == 1);
        CHECK (r[0].id == id);
        CHECK (r[0].score > 0.999f);
        ivf.mergeDelta();
    }
    CHECK (ivf.size() == (std::size_t) built);
    CHECK (ivf.stats().indexed == (std::size_t) built);
    REQUIRE (ivf.remove (id));                                    // found through the rebuilt sorted index
    REQUIRE (ivf.remove (ids[999]));
    CHECK_FALSE (ivf.remove (4));                                 // never present
    CHECK (ivf.size() == (std::size_t) built - 2);
}

TEST_CASE ("IVF-PQ re-ranks from a vector file exactly as from memory", "[similarity][index]")
{
    svtest::TempDir tmp;                                        // destroyed last: after every reader is closed
    Fixture f;
    const auto file = tmp.path ("ivf-rows.f16");
    {
        std::vector<std::uint16_t> h (f.X.size());
        floatToHalf (f.X.data(), h.data(), h.size());
        std::ofstream out (file, std::ios::binary | std::ios::trunc);
        out.write (reinterpret_cast<const char*> (h.data()), (std::streamsize) (h.size() * 2));
    }
    std::vector<ItemId> ids ((std::size_t) f.n);
    for (int i = 0; i < f.n; ++i)
        ids[(std::size_t) i] = 1000 + i;
    IvfPqIndex mem (f.dim, { 8, 8, 8, 8, 3 }), ext (f.dim, { 8, 8, 8, 8, 3 });
    mem.train (f.X.data(), (std::size_t) f.n);
    ext.train (f.X.data(), (std::size_t) f.n);
    auto vf = std::make_shared<VectorFile> (file, f.dim);
    REQUIRE (vf->ok());
    ext.setExternalRows (vf);
    mem.encodeBatch (f.X.data(), ids.data(), (std::size_t) f.n);
    ext.encodeBatch (f.X.data(), ids.data(), (std::size_t) f.n);
    mem.finishBuild();
    ext.finishBuild();
    CHECK (ext.rerankRowBytes() == 0);
    CHECK (ext.memoryBytes() < mem.memoryBytes());
    for (int q : { 0, 50, 1999 })
    {
        SearchParams sp;
        sp.exclude = 1000 + q;
        sp.nprobe = 2;
        sp.rerank = 50;
        const auto a = mem.search (f.X.data() + (std::size_t) q * f.dim, sp), b = ext.search (f.X.data() + (std::size_t) q * f.dim, sp);
        REQUIRE (a.size() == b.size());
        for (std::size_t j = 0; j < a.size(); ++j)
        {
            CHECK (a[j].id == b[j].id);
            CHECK (a[j].score == b[j].score);
        }
    }
    // Adding after an external build, then merging, keeps the external rows and the new ones apart.
    std::vector<float> extra (f.X.begin(), f.X.begin() + f.dim);
    ext.add (99999, extra.data());
    ext.mergeDelta();
    SearchParams sp;
    sp.nprobe = 8;
    sp.rerank = f.n + 1;
    const auto r = ext.search (f.X.data(), sp);
    REQUIRE (r.size() >= 2);
    CHECK (std::set<std::int64_t> { r[0].id, r[1].id } == std::set<std::int64_t> { 1000, 99999 });
}

TEST_CASE ("Parity with the Python prototype: exact neighbours and IVF-PQ recall@10", "[similarity][index][parity]")
{
    const auto fx = svtest::loadFixture ("index_parity.json");
    const int n = (int) fx["n"].asNumber(), dim = (int) fx["dim"].asNumber();
    const auto X = parityVectors (n, dim, (int) fx["families"].asNumber());
    BruteForceIndex bf (dim);
    for (int i = 0; i < n; ++i)
        bf.add (i, X.data() + (std::size_t) i * dim);

    // Exact neighbours: the same ids as NumPy's float16 brute force. A difference is allowed only where
    // NumPy's own scores tie within 1e-6 at the boundary (summation order differs; stated tolerance).
    int boundaryTies = 0;
    for (const auto& q : fx["queries"].items())
    {
        const int qi = (int) q["query"].asNumber();
        SearchParams sp;
        sp.exclude = qi;
        const auto got = bf.search (X.data() + (std::size_t) qi * dim, sp);
        const auto& ids = q["ids"].items();
        const auto& scores = q["scores"].items();
        for (std::size_t j = 0; j < got.size(); ++j)
        {
            CHECK (std::fabs (got[j].score - scores[j].asNumber()) <= 1e-6);
            if (got[j].id != (std::int64_t) ids[j].asNumber())
            {
                const bool tie = std::fabs (scores[j].asNumber() - scores[j + 1 < scores.size() ? j + 1 : j].asNumber()) <= 1e-6
                              || (j > 0 && std::fabs (scores[j].asNumber() - scores[j - 1].asNumber()) <= 1e-6);
                CHECK (tie);
                ++boundaryTies;
            }
        }
    }
    std::printf ("similarity parity: brute force, %zu queries: %d neighbour positions differ from NumPy (ties within 1e-6 only)\n",
                 fx["queries"].items().size(), boundaryTies);
    CHECK (boundaryTies <= 2);

    // IVF-PQ: same parameters as the Python prototype. Its k-means starts from a different random draw,
    // so recall@10 is compared within a stated tolerance of 0.05; probing everything is exact in both.
    const int first = (int) fx["recall_queries"]["first"].asNumber(), step = (int) fx["recall_queries"]["step"].asNumber(),
              count = (int) fx["recall_queries"]["count"].asNumber();
    for (const auto& cfg : fx["ivfpq"].items())
    {
        IvfPqIndex ivf (dim, { (int) cfg["nlist"].asNumber(), (int) cfg["m"].asNumber(), 15, 15, 3 });
        ivf.train (X.data(), (std::size_t) n);
        std::vector<ItemId> ids ((std::size_t) n);
        for (int i = 0; i < n; ++i)
            ids[(std::size_t) i] = i;
        ivf.encodeBatch (X.data(), ids.data(), (std::size_t) n);
        ivf.finishBuild();
        double total = 0;
        for (int k = 0; k < count; ++k)
        {
            const int qi = first + k * step;
            SearchParams sp;
            sp.exclude = qi;
            sp.nprobe = (int) cfg["nprobe"].asNumber();
            sp.rerank = (int) cfg["rerank"].asNumber();
            SearchParams ex;
            ex.exclude = qi;
            total += recall (idsOf (ivf.search (X.data() + (std::size_t) qi * dim, sp)), idsOf (bf.search (X.data() + (std::size_t) qi * dim, ex)));
        }
        const double cpp = total / count, py = cfg["python_recall_at_10"].asNumber();
        std::printf ("similarity parity: IVF-PQ nlist %d m %d nprobe %d rerank %d: C++ recall@10 %.4f, Python %.4f\n",
                     (int) cfg["nlist"].asNumber(), (int) cfg["m"].asNumber(), (int) cfg["nprobe"].asNumber(), (int) cfg["rerank"].asNumber(), cpp, py);
        INFO ("nprobe " << cfg["nprobe"].asNumber() << ", rerank " << cfg["rerank"].asNumber() << ": C++ recall@10 " << cpp << ", Python " << py);
        CHECK (std::fabs (cpp - py) <= 0.05);
        if (py == 1.0)
            CHECK (cpp == 1.0);
    }
}

// ---- IVF-Flat ------------------------------------------------------------------------------------------

namespace {
std::unique_ptr<IvfFlatIndex> buildFlat (const std::vector<float>& X, int dim, int count, int nlist, ItemId firstId = 0)
{
    auto ix = std::make_unique<IvfFlatIndex> (dim, IvfFlatParams { nlist, 8, 3 });
    ix->train (X.data(), (std::size_t) count);
    std::vector<ItemId> ids ((std::size_t) count);
    for (int i = 0; i < count; ++i)
        ids[(std::size_t) i] = firstId + i;
    ix->encodeBatch (X.data(), ids.data(), (std::size_t) count);
    ix->finishBuild();
    return ix;
}
} // namespace

TEST_CASE ("IVF-Flat probing every list is exact search, with exact scores", "[similarity][index][ivfflat]")
{
    Fixture f;
    auto ivf = buildFlat (f.X, f.dim, f.n, 8);
    REQUIRE (ivf->size() == (std::size_t) f.n);
    CHECK (ivf->stats().indexed == (std::size_t) f.n);
    BruteForceIndex bf (f.dim);
    for (int i = 0; i < f.n; ++i)
        bf.add (i, f.X.data() + (std::size_t) i * f.dim);
    for (int q : { 3, 777, 1500, 1999 })
    {
        SearchParams sp;
        sp.exclude = q;
        sp.nprobe = 8;
        const auto r = ivf->search (f.X.data() + (std::size_t) q * f.dim, sp);
        const auto e = bf.search (f.X.data() + (std::size_t) q * f.dim, sp);
        CHECK (idsOf (r) == naiveTop (f.X, f.dim, f.X.data() + (std::size_t) q * f.dim, 10, q));
        REQUIRE (r.size() == e.size());
        for (std::size_t j = 0; j < r.size(); ++j)
            CHECK (r[j].score == e[j].score);                   // the same exact float16 score as brute force
    }
    // Fewer lists: approximate choice of lists, still exact scores for what it returns.
    SearchParams one;
    one.exclude = 5;
    one.nprobe = 1;
    for (const auto& nb : ivf->search (f.X.data() + 5 * f.dim, one))
    {
        std::vector<std::uint16_t> h ((std::size_t) f.dim);
        floatToHalf (f.X.data() + (std::size_t) nb.id * f.dim, h.data(), h.size());
        CHECK (nb.score == dotHalf (f.X.data() + 5 * f.dim, h.data(), f.dim));
    }
}

TEST_CASE ("IVF-Flat delta list, tombstones and merge agree with brute force", "[similarity][index][ivfflat]")
{
    Fixture f;
    const int built = 1500;
    auto ivf = buildFlat (f.X, f.dim, built, 8);
    for (int i = built; i < f.n; ++i)
        ivf->add (i, f.X.data() + (std::size_t) i * f.dim);
    std::set<std::int64_t> removed { 10, 11, 1600, 1601 };
    for (auto r : removed)
        REQUIRE (ivf->remove (r));
    CHECK_FALSE (ivf->remove (10));
    CHECK (ivf->size() == (std::size_t) f.n - removed.size());
    SearchParams sp;
    sp.nprobe = 8;
    auto check = [&]
    {
        for (int q : { 12, 1599, 1700 })
        {
            sp.exclude = q;
            CHECK (idsOf (ivf->search (f.X.data() + (std::size_t) q * f.dim, sp)) == naiveTop (f.X, f.dim, f.X.data() + (std::size_t) q * f.dim, 10, q, removed));
        }
    };
    check();
    ivf->mergeDelta();
    CHECK (ivf->stats().delta == 0);
    CHECK (ivf->stats().indexed == (std::size_t) f.n - removed.size());
    check();
    REQUIRE (ivf->remove (1700));
    removed.insert (1700);
    sp.exclude = 1699;
    CHECK (idsOf (ivf->search (f.X.data() + 1699 * f.dim, sp)) == naiveTop (f.X, f.dim, f.X.data() + 1699 * f.dim, 10, 1699, removed));
    // Re-adding a removed id with another vector: found once, with the new vector, before and after a merge.
    const float* moved = f.X.data() + 42 * f.dim;
    ivf->add (1700, moved);
    SearchParams one;
    one.k = 2;
    one.nprobe = 8;
    one.exclude = 42;
    for (int pass = 0; pass < 2; ++pass)
    {
        const auto r = ivf->search (moved, one);
        REQUIRE_FALSE (r.empty());
        CHECK (r[0].id == 1700);
        ivf->mergeDelta();
    }
}

TEST_CASE ("IVF-Flat refuses duplicate ids and misuse", "[similarity][index][ivfflat]")
{
    Fixture f;
    IvfFlatIndex dup (f.dim, { 8, 4, 3 });
    dup.train (f.X.data(), 500);
    std::vector<ItemId> ids (500);
    for (int i = 0; i < 500; ++i)
        ids[(std::size_t) i] = i;
    ids[7] = ids[8];
    dup.encodeBatch (f.X.data(), ids.data(), 500);
    CHECK_THROWS_AS (dup.finishBuild(), std::invalid_argument);
    IvfFlatIndex untrained (f.dim, { 8, 4, 3 });
    CHECK_THROWS_AS (untrained.encodeBatch (f.X.data(), ids.data(), 1), std::logic_error);
    CHECK_THROWS_AS (IvfFlatIndex (0, { 8, 4, 3 }), std::invalid_argument);
}

TEST_CASE ("Parity with the Python prototype: IVF-Flat recall@10", "[similarity][index][ivfflat][parity]")
{
    const auto fx = svtest::loadFixture ("index_parity.json");
    const int n = (int) fx["n"].asNumber(), dim = (int) fx["dim"].asNumber();
    const auto X = parityVectors (n, dim, (int) fx["families"].asNumber());
    BruteForceIndex bf (dim);
    for (int i = 0; i < n; ++i)
        bf.add (i, X.data() + (std::size_t) i * dim);
    const int first = (int) fx["recall_queries"]["first"].asNumber(), step = (int) fx["recall_queries"]["step"].asNumber(),
              count = (int) fx["recall_queries"]["count"].asNumber();
    // Same parameters as the Python IVF (nlist 16, 15 iterations); the k-means starts differ, so recall is
    // compared within 0.05, and probing every list must be exact in both.
    IvfFlatIndex ivf (dim, { 16, 15, 3 });
    ivf.train (X.data(), (std::size_t) n);
    std::vector<ItemId> ids ((std::size_t) n);
    for (int i = 0; i < n; ++i)
        ids[(std::size_t) i] = i;
    ivf.encodeBatch (X.data(), ids.data(), (std::size_t) n);
    ivf.finishBuild();
    for (const auto& cfg : fx["ivfflat"].items())
    {
        double total = 0;
        for (int k = 0; k < count; ++k)
        {
            const int qi = first + k * step;
            SearchParams sp;
            sp.exclude = qi;
            sp.nprobe = (int) cfg["nprobe"].asNumber();
            total += recall (idsOf (ivf.search (X.data() + (std::size_t) qi * dim, sp)), idsOf (bf.search (X.data() + (std::size_t) qi * dim, sp)));
        }
        const double cpp = total / count, py = cfg["python_recall_at_10"].asNumber();
        std::printf ("similarity parity: IVF-Flat nlist %d nprobe %d: C++ recall@10 %.4f, Python %.4f\n",
                     (int) cfg["nlist"].asNumber(), (int) cfg["nprobe"].asNumber(), cpp, py);
        CHECK (std::fabs (cpp - py) <= 0.05);
        if ((int) cfg["nprobe"].asNumber() == (int) cfg["nlist"].asNumber())
        {
            CHECK (cpp == 1.0);
            CHECK (py == 1.0);
        }
    }
}

// ---- the shared row bookkeeping (detail::RowIds, detail::DeltaList) ------------------------------------

TEST_CASE ("RowIds: sorted live ids, tombstones, padding, duplicates", "[similarity][index][rowids]")
{
    detail::RowIds r;
    CHECK (r.appendLive (30) == 0);
    CHECK (r.appendLive (10) == 1);
    CHECK_FALSE (r.liveRowOf (10).has_value());                 // not indexed yet
    r.indexNewRows();
    CHECK (r.liveRowOf (10) == 1u);
    CHECK (r.liveRowOf (30) == 0u);
    r.markRemoved (1);
    CHECK_FALSE (r.liveRowOf (10).has_value());
    r.padTo (5);                                                // rows 2..4: removed, id -1
    CHECK (r.rows() == 5);
    CHECK (r.removed (3));
    CHECK (r.id (4) == -1);
    CHECK (r.appendLive (10) == 5);                             // the removed id comes back on a new row
    r.indexNewRows();
    CHECK (r.liveRowOf (10) == 5u);
    CHECK_FALSE (r.liveRowOf (-1).has_value());
    r.appendLive (30);                                          // 30 is still live: a duplicate
    CHECK_THROWS_AS (r.indexNewRows(), std::invalid_argument);
    detail::RowIds f;
    f.assign ({ 7, 8, 9 }, { 0, 1, 0 });
    CHECK (f.liveRowOf (9) == 2u);
    CHECK_FALSE (f.liveRowOf (8).has_value());
    CHECK_THROWS_AS (f.assign ({ 7, 7 }, { 0, 0 }), std::invalid_argument);
}

TEST_CASE ("DeltaList: exact search, removal, clear", "[similarity][index][rowids]")
{
    const float a[4] = { 1, 0, 0, 0 }, b[4] = { 0, 1, 0, 0 }, c[4] = { 0.6f, 0.8f, 0, 0 };
    detail::DeltaList d (4);
    d.add (1, a);
    d.add (2, b);
    d.add (3, c);
    CHECK (d.live() == 3);
    CHECK (d.remove (2));
    CHECK_FALSE (d.remove (2));
    CHECK (d.live() == 2);
    CHECK (d.removedCount() == 1);
    TopK top (5);
    d.search (c, 3, top);                                       // excludes 3 and the removed 2
    const auto r = top.sorted();
    REQUIRE (r.size() == 1);
    CHECK (r[0].id == 1);
    std::uint16_t h[4];
    floatToHalf (c, h, 4);
    CHECK (r[0].score == dotHalf (c, (floatToHalf (a, h, 4), h), 4));
    d.clear();
    CHECK (d.rows() == 0);
    CHECK (d.live() == 0);
}

TEST_CASE ("exact search with several threads gives the single-threaded result exactly, ties included", "[similarity][index][threads]")
{
    // Independent reference: the single-threaded scan. 140,000 rows (above BruteForceIndex::parallelRows) of 8 values,
    // with many exact ties (every vector appears about 20 times, under different ids), removals and an excluded id.
    const int dim = 8;
    BruteForceIndex index (dim);
    SplitMix64 g (20261222);
    std::vector<std::vector<float>> distinct (7000, std::vector<float> ((std::size_t) dim));
    for (auto& v : distinct)
    {
        double n = 0;
        for (auto& x : v) { x = (float) ((double) (g.next() >> 11) * (1.0 / 9007199254740992.0) - 0.5); n += (double) x * x; }
        for (auto& x : v) x = (float) (x / std::sqrt (n));
    }
    const int rows = 140000;
    REQUIRE ((std::size_t) rows >= BruteForceIndex::parallelRows);
    for (int i = 0; i < rows; ++i)
        index.add (1000000 - i, distinct[(std::size_t) (g.next() % distinct.size())].data());   // ids descending: ties are not in row order
    for (int i = 0; i < 500; ++i)
        index.remove (1000000 - (int) (g.next() % (std::uint64_t) rows));
    for (int q = 0; q < 12; ++q)
    {
        SearchParams one;
        one.k = q % 2 ? 48 : 10;
        one.exclude = 1000000 - q * 1000;
        const auto& query = distinct[(std::size_t) (q * 97) % distinct.size()];
        const auto expected = index.search (query.data(), one);
        REQUIRE ((int) expected.size() == one.k);
        for (const int threads : { 2, 3, 4, 7 })
        {
            auto many = one;
            many.threads = threads;
            const auto got = index.search (query.data(), many);
            REQUIRE (got.size() == expected.size());
            for (std::size_t i = 0; i < got.size(); ++i)
            {
                CHECK (got[i].id == expected[i].id);
                CHECK (std::memcmp (&got[i].score, &expected[i].score, sizeof (float)) == 0);
            }
        }
    }
}

TEST_CASE ("threaded exact searches from several threads while the index is updated under the service's locking", "[similarity][index][threads]")
{
    // The service's rule (LibrarySimilarity): queries search under a shared lock, the indexing thread changes the index
    // under the unique lock. Here three threads search a store above parallelRows with 3 threads each while a writer
    // adds and removes rows. Run under ThreadSanitizer. Every answer must be ordered (score, then id) and hold k items.
    const int dim = 8, rows = (int) BruteForceIndex::parallelRows + 2000;
    BruteForceIndex index (dim);
    SplitMix64 g (7);
    auto unit = [&]
    {
        std::vector<float> v ((std::size_t) dim);
        double n = 0;
        for (auto& x : v) { x = (float) ((double) (g.next() >> 11) * (1.0 / 9007199254740992.0) - 0.5); n += (double) x * x; }
        for (auto& x : v) x = (float) (x / std::sqrt (n));
        return v;
    };
    for (int i = 0; i < rows; ++i)
        index.add (i + 1, unit().data());
    std::vector<std::vector<float>> queries, extra;
    for (int i = 0; i < 8; ++i) queries.push_back (unit());
    for (int i = 0; i < 60; ++i) extra.push_back (unit());
    std::shared_mutex lock;
    std::atomic<bool> done { false };
    std::atomic<int> searches { 0 }, wrong { 0 };
    auto reader = [&] (int which)
    {
        for (int i = 0; ! done.load() || i < 2; ++i)
        {
            SearchParams p;
            p.k = 20;
            p.threads = 3;
            std::vector<Neighbour> r;
            {
                std::shared_lock<std::shared_mutex> s (lock);
                r = index.search (queries[(std::size_t) (which + i) % queries.size()].data(), p);
            }
            // Readers that take the shared lock back at once starve the writer (glibc prefers readers): the first
            // ThreadSanitizer run of this test timed out that way, with no report. A query in the app is followed by
            // other work, so the readers pause here.
            std::this_thread::sleep_for (std::chrono::milliseconds (2));
            if (r.size() != 20) ++wrong;
            for (std::size_t k = 1; k < r.size(); ++k)
                if (r[k].score > r[k - 1].score || (r[k].score == r[k - 1].score && r[k].id < r[k - 1].id)) ++wrong;
            ++searches;
        }
    };
    std::thread a (reader, 0), b (reader, 3), c (reader, 5);
    for (std::size_t i = 0; i < extra.size(); ++i)
    {
        {
            std::unique_lock<std::shared_mutex> u (lock);
            index.add (rows + 1 + (ItemId) i, extra[i].data());
            index.remove ((ItemId) (i * 37 + 1));
            if (i % 20 == 19) index.mergeDelta();
        }
        std::this_thread::yield();
    }
    done = true;
    a.join();
    b.join();
    c.join();
    CHECK (wrong.load() == 0);
    CHECK (searches.load() >= 6);
    CHECK (index.size() == (std::size_t) rows);   // 60 added, 60 removed
}
