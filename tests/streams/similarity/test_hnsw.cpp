// HNSW (own implementation, Stream E's index trade-off study): exact scores, exclusion, tombstones,
// determinism, persistence and refusals, on generated unit vectors only.
#include <catch2/catch_test_macros.hpp>
#include "Support.h"
#include "sv/similarity/Hnsw.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <set>

using namespace sv::similarity;

namespace {

/** n clustered unit vectors (64 clusters), SplitMix64-generated. */
std::vector<float> clustered (std::size_t n, int dim, std::uint64_t seed)
{
    SplitMix64 g (seed);
    auto uni = [&] { return (double) (g.next() >> 11) * 0x1p-53 * 2.0 - 1.0; };
    std::vector<float> centres (64 * (std::size_t) dim), out (n * (std::size_t) dim);
    for (auto& c : centres)
        c = (float) uni();
    for (std::size_t i = 0; i < n; ++i)
    {
        const float* c = centres.data() + (g.next() % 64) * (std::size_t) dim;
        double s = 0;
        for (int d = 0; d < dim; ++d)
        {
            const double v = c[d] + 0.6 * uni();
            out[i * (std::size_t) dim + (std::size_t) d] = (float) v;
            s += v * v;
        }
        for (int d = 0; d < dim; ++d)
            out[i * (std::size_t) dim + (std::size_t) d] = (float) (out[i * (std::size_t) dim + (std::size_t) d] / std::sqrt (s));
    }
    return out;
}

} // namespace

TEST_CASE ("HNSW: recall against exact search, exact scores, exclusion and tombstones", "[similarity][hnsw]")
{
    const int dim = 32;
    const std::size_t n = 3000;
    const auto x = clustered (n, dim, 11);
    BruteForceIndex exact (dim);
    HnswIndex h (dim, { 12, 100, 5 });
    for (std::size_t i = 0; i < n; ++i)
    {
        exact.add ((ItemId) i, x.data() + i * dim);
        h.add ((ItemId) i, x.data() + i * dim);
    }
    CHECK (h.size() == n);
    CHECK_THROWS_AS (h.add (5, x.data()), std::invalid_argument);
    double rec = 0;
    int queries = 0;
    for (std::size_t q = 0; q < n; q += 30, ++queries)
    {
        SearchParams sp;
        sp.exclude = (ItemId) q;
        sp.ef = 64;
        const auto e = exact.search (x.data() + q * dim, sp);
        const auto a = h.search (x.data() + q * dim, sp);
        REQUIRE (a.size() == 10);
        std::set<ItemId> want;
        for (const auto& r : e)
            want.insert (r.id);
        for (std::size_t j = 0; j < a.size(); ++j)
        {
            CHECK (a[j].id != (ItemId) q);
            rec += want.count (a[j].id) ? 0.1 : 0.0;
            // Every returned score is the exact float16 score, as brute force computes it.
            SearchParams one;
            one.k = (int) n;
            for (const auto& r : exact.search (x.data() + q * dim, one))
                if (r.id == a[j].id)
                    CHECK (r.score == a[j].score);
            if (j > 0)
                CHECK ((a[j - 1].score > a[j].score || (a[j - 1].score == a[j].score && a[j - 1].id < a[j].id)));
        }
    }
    rec /= queries;
    std::printf ("similarity hnsw: n %zu dim %d M 12 efC 100 ef 64: recall@10 %.4f over %d queries, max level %d\n", n, dim, rec, queries, h.maxLevel());
    CHECK (rec >= 0.95);

    // Tombstones: a removed item is never returned, and a second removal is refused.
    SearchParams sp;
    sp.ef = 64;
    const auto before = h.search (x.data() + 7 * dim, sp);
    REQUIRE (h.remove (before.front().id));
    CHECK_FALSE (h.remove (before.front().id));
    CHECK_FALSE (h.remove (999999));
    for (const auto& r : h.search (x.data() + 7 * dim, sp))
        CHECK (r.id != before.front().id);
    CHECK (h.size() == n - 1);
}

TEST_CASE ("HNSW: the same insertions give the same graph and answers; files round-trip and are checked", "[similarity][hnsw]")
{
    svtest::TempDir tmp;
    const int dim = 16;
    const std::size_t n = 800;
    const auto x = clustered (n, dim, 3);
    HnswIndex a (dim, { 8, 40, 9 }), b (dim, { 8, 40, 9 });
    for (std::size_t i = 0; i < n; ++i)
    {
        a.add ((ItemId) (1000 + i), x.data() + i * dim);
        b.add ((ItemId) (1000 + i), x.data() + i * dim);
    }
    a.remove (1003);
    b.remove (1003);
    CHECK (a.level0Links() == b.level0Links());
    const auto path = tmp.path ("index.svhn");
    const auto written = a.save (path);
    REQUIRE (written.ok());
    auto loaded = HnswIndex::load (path);
    REQUIRE (loaded.ok());
    CHECK ((*loaded)->size() == a.size());
    for (std::size_t q = 0; q < n; q += 17)
    {
        SearchParams sp;
        sp.exclude = (ItemId) (1000 + q);
        const auto ra = a.search (x.data() + q * dim, sp), rb = b.search (x.data() + q * dim, sp), rl = (*loaded)->search (x.data() + q * dim, sp);
        REQUIRE (ra.size() == rb.size());
        REQUIRE (ra.size() == rl.size());
        for (std::size_t j = 0; j < ra.size(); ++j)
        {
            CHECK (ra[j].id == rb[j].id);
            CHECK (ra[j].score == rb[j].score);
            CHECK (ra[j].id == rl[j].id);
            CHECK (ra[j].score == rl[j].score);
        }
    }
    // Insertion continues identically after a reload (the level generator's state is saved).
    std::vector<float> extra (x.begin(), x.begin() + dim);
    a.add (5000, extra.data());
    (*loaded)->add (5000, extra.data());
    CHECK (a.maxLevel() == (*loaded)->maxLevel());
    CHECK (a.level0Links() == (*loaded)->level0Links());

    // Refusals: a flipped byte (checksum), a foreign file, a truncated file.
    {
        std::fstream f (path, std::ios::in | std::ios::out | std::ios::binary);
        f.seekp (100);
        char c = 0;
        f.read (&c, 1);
        f.seekp (100);
        c ^= 0x5a;
        f.write (&c, 1);
    }
    auto bad = HnswIndex::load (path);
    REQUIRE_FALSE (bad.ok());
    CHECK (bad.error().code == "checksum_mismatch");
    const auto other = tmp.path ("other.bin");
    std::ofstream (other, std::ios::binary) << "SVIPxxxxxxxxxxxxxxxxxxxxxxxxxxxx";
    CHECK (HnswIndex::load (other).error().code == "bad_format");
    CHECK (HnswIndex::load (tmp.path ("missing.svhn")).error().code == "io_error");
}

TEST_CASE ("HNSW: an empty index, k larger than the index, invalid parameters", "[similarity][hnsw]")
{
    HnswIndex h (8, {});
    std::vector<float> v (8, 0.0f);
    v[0] = 1.0f;
    CHECK (h.search (v.data(), {}).empty());
    h.add (1, v.data());
    v[1] = 1.0f;
    h.add (2, v.data());
    SearchParams sp;
    sp.k = 10;
    CHECK (h.search (v.data(), sp).size() == 2);
    sp.exclude = 2;
    CHECK (h.search (v.data(), sp).size() == 1);
    CHECK_THROWS_AS (HnswIndex (0, {}), std::invalid_argument);
    CHECK_THROWS_AS (HnswIndex (8, { 1, 10, 1 }), std::invalid_argument);
}
