// HNSW (own implementation, Stream E's index trade-off study): exact scores, exclusion, tombstones,
// determinism, persistence and refusals, on generated unit vectors only.
#include <catch2/catch_test_macros.hpp>
#include "Support.h"
#include "sv/similarity/Hnsw.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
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

TEST_CASE ("HNSW: graph statistics count reachable nodes and nodes without incoming links", "[similarity][hnsw]")
{
    const int dim = 16;
    HnswIndex empty (dim, { 8, 50, 3 });
    CHECK (empty.graphStats().nodes == 0);
    CHECK (empty.graphStats().reachableFromEntry == 0);
    const auto x = clustered (500, dim, 21);
    HnswIndex h (dim, { 8, 50, 3 });
    h.add (0, x.data());
    auto g = h.graphStats();
    CHECK ((g.nodes == 1 && g.reachableFromEntry == 1 && g.withoutInLinks == 1));   // the entry point alone
    for (std::size_t i = 1; i < 500; ++i)
        h.add ((ItemId) i, x.data() + i * dim);
    g = h.graphStats();
    CHECK (g.nodes == 500);
    CHECK (g.reachableFromEntry >= 1);
    CHECK (g.reachableFromEntry <= g.nodes);
    CHECK (g.withoutInLinks < g.nodes);
    // Reading the statistics changes nothing: the same answers before and after.
    SearchParams sp;
    sp.k = 10;
    sp.ef = 64;
    const auto before = h.search (x.data() + 7 * dim, sp);
    (void) h.graphStats();
    const auto after = h.search (x.data() + 7 * dim, sp);
    REQUIRE (before.size() == after.size());
    for (std::size_t i = 0; i < before.size(); ++i)
        CHECK (before[i].id == after[i].id);
}

TEST_CASE ("HNSW: keepPrunedConnections is a separate method version, off by default, and is not saved in SVHN v1", "[similarity][hnsw]")
{
    svtest::TempDir tmp;
    const int dim = 32;
    const std::size_t n = 3000;
    const auto x = clustered (n, dim, 11);
    HnswIndex off (dim, { 12, 100, 5 });
    HnswIndex on (dim, { 12, 100, 5, true });
    CHECK (off.method() == "ann-index/hnsw-f16-0.1-proto");
    CHECK (on.method() == "ann-index/hnsw-f16-0.2-proto");
    CHECK_FALSE (HnswParams {}.keepPrunedConnections);
    BruteForceIndex exact (dim);
    for (std::size_t i = 0; i < n; ++i)
    {
        off.add ((ItemId) i, x.data() + i * dim);
        on.add ((ItemId) i, x.data() + i * dim);
        exact.add ((ItemId) i, x.data() + i * dim);
    }
    // Filling the pruned slots only adds links: never fewer at level 0, and every node keeps its fill.
    CHECK (on.level0Links() >= off.level0Links());
    CHECK (on.graphStats().reachableFromEntry >= 1);
    double rec = 0;
    int queries = 0;
    for (std::size_t q = 0; q < n; q += 30, ++queries)
    {
        SearchParams sp;
        sp.exclude = (ItemId) q;
        sp.ef = 64;
        std::set<ItemId> want;
        for (const auto& r : exact.search (x.data() + q * dim, sp))
            want.insert (r.id);
        for (const auto& r : on.search (x.data() + q * dim, sp))
            rec += want.count (r.id) ? 0.1 : 0.0;
    }
    rec /= queries;
    std::printf ("similarity hnsw 0.2 (keepPrunedConnections): n %zu dim %d M 12 efC 100 ef 64: recall@10 %.4f\n", n, dim, rec);
    CHECK (rec >= 0.95);
    const auto r = on.save (tmp.path ("on.svhn"));
    REQUIRE_FALSE (r.ok());
    CHECK (r.error().code == "unsupported");
    CHECK_FALSE (std::filesystem::exists (tmp.path ("on.svhn")));
    CHECK (off.save (tmp.path ("off.svhn")).ok());
}

TEST_CASE ("HNSW: rows from a mapped vector file give the same graph and answers without a second copy", "[similarity][hnsw]")
{
    svtest::TempDir tmp;
    const int dim = 32;
    const std::size_t n = 2000;
    const auto x = clustered (n, dim, 17);
    std::vector<std::uint16_t> h (x.size());
    floatToHalf (x.data(), h.data(), h.size());
    {
        std::ofstream f (tmp.path ("rows.f16"), std::ios::binary);
        f.write (reinterpret_cast<const char*> (h.data()), (std::streamsize) (h.size() * sizeof (std::uint16_t)));
    }
    auto file = std::make_shared<const MappedVectorFile> (tmp.path ("rows.f16"), dim);
    REQUIRE (file->ok());
    CHECK (file->rows() == n);
#if ! defined(_WIN32)
    CHECK (file->mapped());
#endif
    std::vector<std::uint16_t> one ((std::size_t) dim);
    file->readRow (5, one.data());
    CHECK (std::memcmp (one.data(), h.data() + 5 * dim, (std::size_t) dim * 2) == 0);

    HnswIndex inMemory (dim, { 12, 100, 5 });
    HnswIndex external (dim, { 12, 100, 5 });
    external.setExternalRows (file);
    CHECK (external.externalRows());
    std::vector<float> row ((std::size_t) dim);
    for (std::size_t i = 0; i < n; ++i)
    {
        halfToFloat (h.data() + i * dim, row.data(), (std::size_t) dim);     // what a caller would read from the file
        inMemory.add ((ItemId) (100 + i), row.data());
        external.add ((ItemId) (100 + i), row.data());
    }
    CHECK (external.size() == n);
    CHECK (external.level0Links() == inMemory.level0Links());
    // No second copy: the external index holds ids and the graph only.
    CHECK (inMemory.memoryBytes() - external.memoryBytes() >= n * (std::size_t) dim * 2);
    SearchParams sp;
    sp.ef = 64;
    for (std::size_t q = 0; q < n; q += 37)
    {
        sp.exclude = (ItemId) (100 + q);
        const auto a = inMemory.search (x.data() + q * dim, sp), b = external.search (x.data() + q * dim, sp);
        REQUIRE (a.size() == b.size());
        for (std::size_t j = 0; j < a.size(); ++j)
            CHECK ((a[j].id == b[j].id && a[j].score == b[j].score));
    }
    // The saved file is the same SVHN v1 file, rows included, and loads with in-memory rows.
    REQUIRE (inMemory.save (tmp.path ("a.svhn")).ok());
    REQUIRE (external.save (tmp.path ("b.svhn")).ok());
    std::ifstream fa (tmp.path ("a.svhn"), std::ios::binary), fb (tmp.path ("b.svhn"), std::ios::binary);
    const std::string sa ((std::istreambuf_iterator<char> (fa)), std::istreambuf_iterator<char>());
    const std::string sb ((std::istreambuf_iterator<char> (fb)), std::istreambuf_iterator<char>());
    CHECK (sa == sb);
    // Refusals: a vector that is not its row, rows beyond the file, and external rows on a non-empty index.
    HnswIndex wrong (dim, { 12, 100, 5 });
    wrong.setExternalRows (file);
    halfToFloat (h.data() + 1 * dim, row.data(), (std::size_t) dim);
    CHECK_THROWS_AS (wrong.add (0, row.data()), std::invalid_argument);        // row 1 offered as node 0
    CHECK (wrong.size() == 0);
    CHECK_THROWS_AS (inMemory.setExternalRows (file), std::invalid_argument);
    CHECK_THROWS_AS (external.add (99999, row.data()), std::invalid_argument); // the file has no row n
    CHECK_THROWS_AS (HnswIndex (16, {}).setExternalRows (file), std::invalid_argument);   // another dimension
    // A damaged file (not a whole number of rows) is not ok.
    {
        std::ofstream f (tmp.path ("short.f16"), std::ios::binary);
        f.write (reinterpret_cast<const char*> (h.data()), 63);
    }
    CHECK_FALSE (MappedVectorFile (tmp.path ("short.f16"), dim).ok());
    CHECK_FALSE (MappedVectorFile (tmp.path ("missing.f16"), dim).ok());
}
