// IVF-PQ persistence (Stream E): a saved and reloaded index answers exactly as the original; a damaged
// file, another version, or a vector file other than the one the index was built from is refused.
#include <catch2/catch_test_macros.hpp>
#include "Support.h"
#include "sv/similarity/IvfFlat.h"
#include "sv/similarity/MockEmbedding.h"
#include "sv/similarity/VectorIndex.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace sv::similarity;

namespace {

constexpr int dim = 32, n = 1500;

std::vector<float> vectors()
{
    mock::MockEmbeddingProvider p (dim);
    std::vector<float> X;
    for (int i = 0; i < n; ++i)
    {
        char h[33];
        std::snprintf (h, sizeof h, "%016llx%016llx", (unsigned long long) (i + 1) * 0x9E3779B97F4A7C15ull, (unsigned long long) i);
        if (i % 5 == 4)
            p.plant (h, { std::string (h).substr (0, 16) + "ffffffffffffffff", 0.2, std::nullopt, 1.0 });
        else
            p.plant (h, { std::nullopt, 0.0, i % 6, 0.9 });
        auto v = p.vector (h);
        X.insert (X.end(), v.value().begin(), v.value().end());
    }
    return X;
}

void writeRows (const std::filesystem::path& file, const std::vector<float>& X)
{
    std::vector<std::uint16_t> h (X.size());
    floatToHalf (X.data(), h.data(), h.size());
    std::ofstream out (file, std::ios::binary | std::ios::trunc);
    out.write (reinterpret_cast<const char*> (h.data()), (std::streamsize) (h.size() * 2));
}

void flipByte (const std::filesystem::path& file, std::uint64_t at)
{
    std::fstream f (file, std::ios::in | std::ios::out | std::ios::binary);
    f.seekg ((std::streamoff) at);
    char c = 0;
    f.read (&c, 1);
    c ^= 0x20;
    f.seekp ((std::streamoff) at);
    f.write (&c, 1);
}

/** The same answers: ids and exact scores for a set of queries. */
template <typename Index>
void requireSameAnswers (const Index& a, const Index& b, const std::vector<float>& X)
{
    REQUIRE (a.size() == b.size());
    for (int q : { 0, 7, 333, 1001, 1499 })
    {
        SearchParams sp;
        sp.exclude = q;
        sp.nprobe = 3;
        sp.rerank = 40;
        const auto ra = a.search (X.data() + (std::size_t) q * dim, sp), rb = b.search (X.data() + (std::size_t) q * dim, sp);
        REQUIRE (ra.size() == rb.size());
        for (std::size_t j = 0; j < ra.size(); ++j)
        {
            CHECK (ra[j].id == rb[j].id);
            CHECK (ra[j].score == rb[j].score);
        }
    }
}

std::unique_ptr<IvfPqIndex> build (const std::vector<float>& X, int count, std::shared_ptr<const RowSource> rows = nullptr)
{
    auto ix = std::make_unique<IvfPqIndex> (dim, IvfPqParams { 12, 8, 6, 6, 3 });
    ix->train (X.data(), (std::size_t) count);
    if (rows)
        ix->setExternalRows (std::move (rows));
    std::vector<ItemId> ids ((std::size_t) count);
    for (int i = 0; i < count; ++i)
        ids[(std::size_t) i] = i;
    ix->encodeBatch (X.data(), ids.data(), (std::size_t) count);
    ix->finishBuild();
    return ix;
}

std::unique_ptr<IvfFlatIndex> buildFlat (const std::vector<float>& X, int count, std::shared_ptr<const RowSource> rows = nullptr)
{
    auto ix = std::make_unique<IvfFlatIndex> (dim, IvfFlatParams { 12, 6, 3 });
    ix->train (X.data(), (std::size_t) count);
    if (rows)
        ix->setExternalRows (std::move (rows));
    std::vector<ItemId> ids ((std::size_t) count);
    for (int i = 0; i < count; ++i)
        ids[(std::size_t) i] = i;
    ix->encodeBatch (X.data(), ids.data(), (std::size_t) count);
    ix->finishBuild();
    return ix;
}

} // namespace

TEST_CASE ("index file: an index holding its own vectors round-trips exactly, tombstones and merges included", "[similarity][indexfile]")
{
    svtest::TempDir tmp;                                        // destroyed last: after every reader is closed
    const auto X = vectors();
    auto ix = build (X, 1200);
    for (int i = 1200; i < n; ++i)                                  // later samples, merged
        ix->add (i, X.data() + (std::size_t) i * dim);
    REQUIRE (ix->remove (5));
    ix->mergeDelta();
    REQUIRE (ix->remove (1300));                                    // a tombstone after the merge
    const auto file = tmp.path ("own.svip");
    const auto written = ix->save (file);
    REQUIRE (written.ok());
    CHECK (*written == std::filesystem::file_size (file));
    auto loaded = IvfPqIndex::load (file);
    REQUIRE (loaded.ok());
    requireSameAnswers (*ix, **loaded, X);
    CHECK ((*loaded)->stats().removed == ix->stats().removed);
    // The loaded index keeps working: removal, re-adding and merging.
    CHECK_FALSE ((*loaded)->remove (1300));
    REQUIRE ((*loaded)->remove (6));
    REQUIRE (ix->remove (6));
    (*loaded)->add (6, X.data() + 6 * dim);
    ix->add (6, X.data() + 6 * dim);
    (*loaded)->mergeDelta();
    ix->mergeDelta();
    requireSameAnswers (*ix, **loaded, X);
    std::filesystem::remove (file);
}

TEST_CASE ("index file: an index re-ranking from a vector file refuses any other vectors", "[similarity][indexfile]")
{
    svtest::TempDir tmp;                                        // destroyed last: after every reader is closed
    const auto X = vectors();
    const auto rowsFile = tmp.path ("rows.f16");
    writeRows (rowsFile, X);
    auto rows = std::make_shared<VectorFile> (rowsFile, dim);
    auto ix = build (X, 1400, rows);                                // built on part of the file
    ix->add (99999, X.data() + 3 * dim);                           // and one own row, merged
    ix->mergeDelta();
    const auto file = tmp.path ("ext.svip");
    REQUIRE (ix->save (file).ok());
    CHECK (std::filesystem::file_size (file) < X.size() * 2);      // the external vectors are not copied

    auto same = IvfPqIndex::load (file, std::make_shared<VectorFile> (rowsFile, dim));
    REQUIRE (same.ok());
    requireSameAnswers (*ix, **same, X);

    auto none = IvfPqIndex::load (file);
    REQUIRE_FALSE (none.ok());
    CHECK (none.error().code == "missing_row_source");

    // One half changed in a copy of the vector file: refused.
    const auto changed = tmp.path ("rows-changed.f16");
    std::filesystem::copy_file (rowsFile, changed, std::filesystem::copy_options::overwrite_existing);
    flipByte (changed, 2 * dim * 700 + 6);
    auto r1 = IvfPqIndex::load (file, std::make_shared<VectorFile> (changed, dim));
    REQUIRE_FALSE (r1.ok());
    CHECK (r1.error().code == "different_vectors");
    // One row fewer, or another dimension: refused.
    std::filesystem::copy_file (rowsFile, changed, std::filesystem::copy_options::overwrite_existing);
    std::filesystem::resize_file (changed, (std::uintmax_t) (n - 1) * dim * 2);
    auto r2 = IvfPqIndex::load (file, std::make_shared<VectorFile> (changed, dim));
    REQUIRE_FALSE (r2.ok());
    CHECK (r2.error().code == "different_vectors");
    auto r3 = IvfPqIndex::load (file, std::make_shared<VectorFile> (rowsFile, dim / 2));
    REQUIRE_FALSE (r3.ok());
    CHECK (r3.error().code == "different_vectors");
    // An index holding its own vectors is not given someone else's.
    const auto ownFile = tmp.path ("own2.svip");
    REQUIRE (build (X, 300)->save (ownFile).ok());
    auto r4 = IvfPqIndex::load (ownFile, std::make_shared<VectorFile> (rowsFile, dim));
    REQUIRE_FALSE (r4.ok());
    CHECK (r4.error().code == "unexpected_row_source");
}

TEST_CASE ("index file: damaged files and other versions are refused; nothing is saved half-built", "[similarity][indexfile]")
{
    svtest::TempDir tmp;                                        // destroyed last: after every reader is closed
    const auto X = vectors();
    auto ix = build (X, 800);
    const auto file = tmp.path ("damaged.svip");
    REQUIRE (ix->save (file).ok());
    const auto size = std::filesystem::file_size (file);
    auto code = [&] { auto r = IvfPqIndex::load (file); return r.ok() ? std::string ("ok") : r.error().code; };
    CHECK (code() == "ok");
    flipByte (file, size / 2);                                      // one bit in the codes
    CHECK (code() == "checksum_mismatch");
    flipByte (file, size / 2);
    CHECK (code() == "ok");
    flipByte (file, 4);                                             // the version
    CHECK (code() == "bad_format");
    flipByte (file, 4);
    flipByte (file, 0);                                             // the magic
    CHECK (code() == "bad_format");
    flipByte (file, 0);
    flipByte (file, 8);                                             // the dimension: sizes no longer match
    CHECK (code() == "bad_format");
    flipByte (file, 8);
    std::filesystem::resize_file (file, size - 1);
    CHECK (code() == "bad_format");
    std::filesystem::remove (file);
    CHECK (code() == "io_error");

    ix->add (5000, X.data());                                       // unmerged delta: refused
    auto pending = ix->save (file);
    REQUIRE_FALSE (pending.ok());
    CHECK (pending.error().code == "delta_not_merged");
    IvfPqIndex untrained (dim, { 12, 8, 6, 6, 3 });
    CHECK (untrained.save (file).error().code == "not_built");
    IvfPqIndex unfinished (dim, { 12, 8, 6, 6, 3 });
    unfinished.train (X.data(), 400);
    std::vector<ItemId> ids (400);
    for (int i = 0; i < 400; ++i)
        ids[(std::size_t) i] = i;
    unfinished.encodeBatch (X.data(), ids.data(), 400);
    CHECK (unfinished.save (file).error().code == "not_built");
    CHECK_FALSE (std::filesystem::exists (file));
}

// ---- IVF-Flat index files: the same rules ------------------------------------------------------------

TEST_CASE ("IVF-Flat file: own vectors round-trip exactly, tombstones and merges included", "[similarity][indexfile][ivfflat]")
{
    svtest::TempDir tmp;                                        // destroyed last: after every reader is closed
    const auto X = vectors();
    auto ix = buildFlat (X, 1200);
    for (int i = 1200; i < n; ++i)
        ix->add (i, X.data() + (std::size_t) i * dim);
    REQUIRE (ix->remove (5));
    ix->mergeDelta();
    REQUIRE (ix->remove (1300));
    const auto file = tmp.path ("flat-own.svif");
    const auto written = ix->save (file);
    REQUIRE (written.ok());
    CHECK (*written == std::filesystem::file_size (file));
    auto loaded = IvfFlatIndex::load (file);
    REQUIRE (loaded.ok());
    requireSameAnswers (*ix, **loaded, X);
    CHECK ((*loaded)->stats().removed == ix->stats().removed);
    CHECK_FALSE ((*loaded)->remove (1300));
    REQUIRE ((*loaded)->remove (6));
    REQUIRE (ix->remove (6));
    (*loaded)->add (6, X.data() + 6 * dim);
    ix->add (6, X.data() + 6 * dim);
    (*loaded)->mergeDelta();
    ix->mergeDelta();
    requireSameAnswers (*ix, **loaded, X);
    // Each loader refuses the other's files.
    const auto pqFile = tmp.path ("flat-vs-pq.svip");
    REQUIRE (build (X, 300)->save (pqFile).ok());
    CHECK (IvfFlatIndex::load (pqFile).error().code == "bad_format");
    CHECK (IvfPqIndex::load (file).error().code == "bad_format");
}

TEST_CASE ("IVF-Flat file: vectors from a vector file are read back, and other vectors refused", "[similarity][indexfile][ivfflat]")
{
    svtest::TempDir tmp;                                        // destroyed last: after every reader is closed
    const auto X = vectors();
    const auto rowsFile = tmp.path ("flat-rows.f16");
    writeRows (rowsFile, X);
    auto ix = buildFlat (X, 1400, std::make_shared<VectorFile> (rowsFile, dim));
    ix->add (99999, X.data() + 3 * dim);
    ix->mergeDelta();
    REQUIRE (ix->remove (700));
    const auto file = tmp.path ("flat-ext.svif");
    REQUIRE (ix->save (file).ok());
    CHECK (std::filesystem::file_size (file) < X.size() * 2 / 4);   // the vector file's rows are not copied
    auto same = IvfFlatIndex::load (file, std::make_shared<VectorFile> (rowsFile, dim));
    REQUIRE (same.ok());
    requireSameAnswers (*ix, **same, X);
    CHECK (IvfFlatIndex::load (file).error().code == "missing_row_source");
    const auto changed = tmp.path ("flat-rows-changed.f16");
    std::filesystem::copy_file (rowsFile, changed, std::filesystem::copy_options::overwrite_existing);
    flipByte (changed, 2 * dim * 900 + 2);
    CHECK (IvfFlatIndex::load (file, std::make_shared<VectorFile> (changed, dim)).error().code == "different_vectors");
    std::filesystem::copy_file (rowsFile, changed, std::filesystem::copy_options::overwrite_existing);
    std::filesystem::resize_file (changed, (std::uintmax_t) (n - 1) * dim * 2);
    CHECK (IvfFlatIndex::load (file, std::make_shared<VectorFile> (changed, dim)).error().code == "different_vectors");
    CHECK (IvfFlatIndex::load (file, std::make_shared<VectorFile> (rowsFile, dim / 2)).error().code == "different_vectors");
    const auto ownFile = tmp.path ("flat-own2.svif");
    REQUIRE (buildFlat (X, 300)->save (ownFile).ok());
    CHECK (IvfFlatIndex::load (ownFile, std::make_shared<VectorFile> (rowsFile, dim)).error().code == "unexpected_row_source");
}

TEST_CASE ("IVF-Flat file: damaged files and other versions are refused; nothing is saved half-built", "[similarity][indexfile][ivfflat]")
{
    svtest::TempDir tmp;                                        // destroyed last: after every reader is closed
    const auto X = vectors();
    auto ix = buildFlat (X, 800);
    const auto file = tmp.path ("flat-damaged.svif");
    REQUIRE (ix->save (file).ok());
    const auto size = std::filesystem::file_size (file);
    auto code = [&] { auto r = IvfFlatIndex::load (file); return r.ok() ? std::string ("ok") : r.error().code; };
    CHECK (code() == "ok");
    flipByte (file, size / 2);
    CHECK (code() == "checksum_mismatch");
    flipByte (file, size / 2);
    flipByte (file, 4);
    CHECK (code() == "bad_format");
    flipByte (file, 4);
    flipByte (file, 8);
    CHECK (code() == "bad_format");
    flipByte (file, 8);
    CHECK (code() == "ok");
    std::filesystem::resize_file (file, size - 1);
    CHECK (code() == "bad_format");
    std::filesystem::remove (file);
    CHECK (code() == "io_error");
    ix->add (5000, X.data());
    CHECK (ix->save (file).error().code == "delta_not_merged");
    IvfFlatIndex untrained (dim, { 12, 6, 3 });
    CHECK (untrained.save (file).error().code == "not_built");
    IvfFlatIndex unfinished (dim, { 12, 6, 3 });
    unfinished.train (X.data(), 400);
    std::vector<ItemId> ids (400);
    for (int i = 0; i < 400; ++i)
        ids[(std::size_t) i] = i;
    unfinished.encodeBatch (X.data(), ids.data(), 400);
    CHECK (unfinished.save (file).error().code == "not_built");
    CHECK_FALSE (std::filesystem::exists (file));
}
