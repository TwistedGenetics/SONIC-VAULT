// Float16 conversion, kernels and the vector store (Stream E). References are independent: exhaustive
// enumeration of halves, "nearest representable" checks, double-precision dot products, and NumPy's
// float16 bytes (SHA-256 in fixtures/index_parity.json).
#include <catch2/catch_test_macros.hpp>
#include "Support.h"
#include "sv/core/Hash.h"
#include "sv/similarity/MockEmbedding.h"
#include "sv/similarity/VectorStore.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>

using namespace sv::similarity;

namespace {
float bitsToFloat (std::uint32_t u) { float f; std::memcpy (&f, &u, 4); return f; }
} // namespace

TEST_CASE ("float16: every half converts to float and back unchanged", "[similarity][float16]")
{
    int checked = 0;
    for (std::uint32_t h = 0; h <= 0xffffu; ++h)
    {
        const float f = halfToFloat ((std::uint16_t) h);
        if ((h & 0x7c00u) == 0x7c00u && (h & 0x3ffu) != 0)
        {
            REQUIRE (std::isnan (f));                                   // NaN stays NaN
            continue;
        }
        REQUIRE (floatToHalf (f) == (std::uint16_t) h);
        ++checked;
    }
    CHECK (checked == 65536 - 2 * 1023);
    CHECK (halfToFloat (0x3c00) == 1.0f);
    CHECK (halfToFloat (0x0001) == std::ldexp (1.0f, -24));               // smallest subnormal
    CHECK (halfToFloat (0x7bff) == 65504.0f);
    CHECK (std::isinf (halfToFloat (0x7c00)));
}

TEST_CASE ("float16: float to half picks the nearest half, ties to even", "[similarity][float16]")
{
    SplitMix64 rng (99);
    for (int i = 0; i < 200000; ++i)
    {
        // random finite floats across the half range and beyond
        const float f = bitsToFloat ((std::uint32_t) (0x30000000u + rng.below (0x48000000u - 0x30000000u)) | (rng.next() & 1 ? 0x80000000u : 0u));
        const std::uint16_t h = floatToHalf (f);
        const double fd = f;
        const double chosen = halfToFloat (h);
        if (std::isinf (chosen))
        {
            REQUIRE (std::fabs (fd) >= 65520.0);
            continue;
        }
        const double err = std::fabs (fd - chosen);
        for (int step : { -1, 1 })
        {
            const std::uint16_t other = (std::uint16_t) (h + step);
            if (((other ^ h) & 0x8000u) != 0 || (other & 0x7c00u) == 0x7c00u)
                continue;
            const double alt = std::fabs (fd - (double) halfToFloat (other));
            REQUIRE (err <= alt);
            if (err == alt)
                REQUIRE ((h & 1u) == 0u);                                 // tie: even mantissa
        }
    }
    CHECK (floatToHalf (65520.0f) == 0x7c00);                            // halfway to infinity rounds up (even)
    CHECK (floatToHalf (65519.0f) == 0x7bff);
    CHECK (floatToHalf (std::ldexp (1.0f, -25)) == 0x0000);               // halfway to the smallest subnormal: even (0)
    CHECK (floatToHalf (std::nextafter (std::ldexp (1.0f, -25), 1.0f)) == 0x0001);
    CHECK (floatToHalf (-0.0f) == 0x8000);
}

TEST_CASE ("float16: the mock vectors' halves equal NumPy's astype(float16), byte for byte", "[similarity][float16][parity]")
{
    const auto fx = svtest::loadFixture ("index_parity.json");
    const int n = (int) fx["n"].asNumber(), dim = (int) fx["dim"].asNumber();
    mock::MockEmbeddingProvider p (dim);
    std::vector<float> all;
    std::vector<std::uint16_t> halves;
    for (int i = 0; i < n; ++i)
    {
        char h[33];
        std::snprintf (h, sizeof h, "%016llx%016llx", (unsigned long long) ((std::uint64_t) (i + 1) * 0x9E3779B97F4A7C15ull), (unsigned long long) i);
        mock::Plant pl;
        if (i % 8 == 7)
        {
            char b[33];
            std::snprintf (b, sizeof b, "%016llx%016llx", (unsigned long long) ((std::uint64_t) i * 0x9E3779B97F4A7C15ull), (unsigned long long) (i - 1));
            pl.base = b;
            pl.t = 0.15 + 0.05 * (i % 3);
        }
        else
        {
            pl.family = (i * 7) % (int) fx["families"].asNumber();
            pl.spread = 0.8 + 0.1 * (i % 7);
        }
        p.plant (h, pl);
    }
    for (int i = 0; i < n; ++i)
    {
        char h[33];
        std::snprintf (h, sizeof h, "%016llx%016llx", (unsigned long long) ((std::uint64_t) (i + 1) * 0x9E3779B97F4A7C15ull), (unsigned long long) i);
        auto v = p.vector (h);
        REQUIRE (v.ok());
        all.insert (all.end(), v.value().begin(), v.value().end());
    }
    halves.resize (all.size());
    floatToHalf (all.data(), halves.data(), all.size());
    sv::Sha256 s32, s16;
    s32.update (all.data(), all.size() * sizeof (float));
    s16.update (halves.data(), halves.size() * sizeof (std::uint16_t));
    const auto d32 = s32.digest();
    const auto d16 = s16.digest();
    CHECK (sv::toHex (d32.data(), d32.size()) == fx["sha256_float32"].asString());   // mock vectors bit-exact with Python
    CHECK (sv::toHex (d16.data(), d16.size()) == fx["sha256_float16"].asString());   // halves bit-exact with NumPy
}

TEST_CASE ("kernels: dot products match double precision", "[similarity][kernel]")
{
    SplitMix64 rng (5);
    for (int dim : { 1, 7, 16, 33, 64, 512, 1000 })
    {
        std::vector<float> a ((std::size_t) dim), b ((std::size_t) dim);
        std::vector<std::uint16_t> bh ((std::size_t) dim);
        for (int d = 0; d < dim; ++d)
        {
            a[(std::size_t) d] = (float) ((double) (rng.next() >> 11) * 0x1p-53 - 0.5);
            b[(std::size_t) d] = (float) ((double) (rng.next() >> 11) * 0x1p-53 - 0.5);
        }
        floatToHalf (b.data(), bh.data(), b.size());
        double ref = 0, refH = 0, refD = 0;
        for (int d = 0; d < dim; ++d)
        {
            ref += (double) a[(std::size_t) d] * b[(std::size_t) d];
            refH += (double) a[(std::size_t) d] * halfToFloat (bh[(std::size_t) d]);
            const double t = (double) a[(std::size_t) d] - b[(std::size_t) d];
            refD += t * t;
        }
        const double tol = 1e-6 * std::sqrt ((double) dim) + 1e-7;
        CHECK (std::fabs (dot (a.data(), b.data(), dim) - ref) <= tol);
        CHECK (std::fabs (dotHalf (a.data(), bh.data(), dim) - refH) <= tol);
        CHECK (std::fabs (squaredDistance (a.data(), b.data(), dim) - refD) <= tol * 4);
    }
}

TEST_CASE ("kernels: the F16C path returns the portable kernels' bits, and dot over converted rows equals dotHalf", "[similarity][kernel]")
{
    // HNSW's neighbour selection relies on dot (q, halfToFloat (row)) == dotHalf (q, row), bit for bit, and
    // the run-time F16C path on returning what the portable kernels return. Every half value converts the same.
    INFO ("F16C path in use: " << (dotHalfUsesF16c() ? "yes" : "no"));
    std::vector<std::uint16_t> all (65536);
    for (std::size_t i = 0; i < all.size(); ++i)
        all[i] = (std::uint16_t) i;
    std::vector<float> a (all.size()), b (all.size());
    halfToFloat (all.data(), a.data(), all.size());
    halfToFloatPortable (all.data(), b.data(), all.size());
    std::size_t differ = 0;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const bool nan = std::isnan (b[i]);
        if (nan ? ! std::isnan (a[i]) : std::memcmp (&a[i], &b[i], 4) != 0)
            ++differ;                                  // a NaN may come back quiet: only NaN-ness is compared for NaNs
    }
    CHECK (differ == 0);
    std::uint64_t state = 12345;
    auto next = [&] { state = state * 6364136223846793005ull + 1442695040888963407ull; return (float) ((double) (state >> 11) * 0x1p-53 * 2.0 - 1.0); };
    for (int dim : { 1, 7, 15, 16, 17, 31, 63, 64, 65, 100, 160, 511, 512, 513, 1024 })
    {
        for (int rep = 0; rep < 20; ++rep)
        {
            std::vector<float> q ((std::size_t) dim), v ((std::size_t) dim), vf ((std::size_t) dim);
            std::vector<std::uint16_t> h ((std::size_t) dim);
            for (int i = 0; i < dim; ++i)
            {
                q[(std::size_t) i] = next();
                v[(std::size_t) i] = next();
            }
            floatToHalf (v.data(), h.data(), h.size());
            halfToFloat (h.data(), vf.data(), h.size());
            const float x = dotHalf (q.data(), h.data(), dim), y = dotHalfPortable (q.data(), h.data(), dim);
            const float z = dot (q.data(), vf.data(), dim), w = dot (vf.data(), q.data(), dim);
            INFO ("dim " << dim);
            CHECK (std::memcmp (&x, &y, 4) == 0);
            CHECK (std::memcmp (&x, &z, 4) == 0);
            CHECK (std::memcmp (&z, &w, 4) == 0);      // symmetric: the same products in the same order
        }
    }
}

TEST_CASE ("vector store: save and load round trip; damaged files are rejected", "[similarity][store]")
{
    svtest::TempDir tmp;
    VectorStore s (8);
    const float v1[8] = { 1, 0, 0, 0, 0, 0, 0, 0 };
    const float v2[8] = { 0.5f, 0.5f, 0.5f, 0.5f, 0, 0, 0, 0 };
    s.append (11, v1);
    s.append (-3, v2);
    const auto file = tmp.path ("store.svvs");
    std::string err;
    REQUIRE (s.save (file, &err));
    VectorStore t (1);
    REQUIRE (VectorStore::load (file, t, &err));
    REQUIRE (t.dimension() == 8);
    REQUIRE (t.rows() == 2);
    CHECK (t.id (0) == 11);
    CHECK (t.id (1) == -3);
    CHECK (std::memcmp (t.row (1), s.row (1), 16) == 0);
    {   // flip one byte of the vectors: checksum mismatch
        std::fstream f (file, std::ios::in | std::ios::out | std::ios::binary);
        f.seekp (40);
        char c = 0;
        f.read (&c, 1);
        f.seekp (40);
        c ^= 1;
        f.write (&c, 1);
    }
    CHECK_FALSE (VectorStore::load (file, t, &err));
    CHECK (err == "checksum mismatch");
    std::filesystem::resize_file (file, 10);
    CHECK_FALSE (VectorStore::load (file, t, &err));
    std::filesystem::remove (file);
    CHECK_FALSE (VectorStore::load (file, t, &err));
}

TEST_CASE ("vector file: rows read back from a raw float16 file", "[similarity][store]")
{
    svtest::TempDir tmp;                                        // destroyed last: after the reader is closed
    const int dim = 4;
    std::vector<std::uint16_t> raw;
    for (int r = 0; r < 5; ++r)
        for (int d = 0; d < dim; ++d)
            raw.push_back (floatToHalf ((float) (r * 10 + d)));
    const auto file = tmp.path ("rows.f16");
    {
        std::ofstream out (file, std::ios::binary | std::ios::trunc);
        out.write (reinterpret_cast<const char*> (raw.data()), (std::streamsize) (raw.size() * 2));
    }
    VectorFile vf (file, dim);
    REQUIRE (vf.ok());
    REQUIRE (vf.rows() == 5);
    std::vector<std::uint16_t> row ((std::size_t) dim), two ((std::size_t) dim * 2);
    vf.readRow (3, row.data());
    CHECK (halfToFloat (row[2]) == 32.0f);
    vf.readRows (1, 2, two.data());
    CHECK (halfToFloat (two[0]) == 10.0f);
    CHECK (halfToFloat (two[7]) == 23.0f);
}

TEST_CASE ("vector file: a file a reader holds can be deleted, and the reader keeps its rows", "[similarity][store]")
{
    // The replacement rule (VectorStore.h): files are immutable; a new version gets a new name, the record
    // is switched, then the old file is deleted, even while a reader still holds it (POSIX: unlinked;
    // Windows: opened with FILE_SHARE_DELETE). The reader keeps reading the old rows until it is closed.
    svtest::TempDir tmp;
    const int dim = 8;
    auto write = [&] (const std::filesystem::path& file, float base)
    {
        std::vector<std::uint16_t> raw;
        for (int r = 0; r < 4; ++r)
            for (int d = 0; d < dim; ++d)
                raw.push_back (floatToHalf (base + (float) (r * 10 + d)));
        std::ofstream out (file, std::ios::binary | std::ios::trunc);
        out.write (reinterpret_cast<const char*> (raw.data()), (std::streamsize) (raw.size() * 2));
    };
    const auto v1 = tmp.path ("vectors-v1.f16"), v2 = tmp.path ("vectors-v2.f16");
    write (v1, 0.0f);
    std::vector<std::uint16_t> row ((std::size_t) dim);
    {
        VectorFile old (v1, dim);
        REQUIRE (old.ok());
        old.readRow (2, row.data());
        CHECK (halfToFloat (row[3]) == 23.0f);
        write (v2, 100.0f);                                     // the new version, under a new name
        bool removed = false;
        CHECK_NOTHROW (removed = std::filesystem::remove (v1)); // the old file goes while `old` holds it
        CHECK (removed);
        std::fill (row.begin(), row.end(), 0);
        old.readRow (2, row.data());                            // and `old` still reads its own rows
        CHECK (halfToFloat (row[3]) == 23.0f);
        VectorFile fresh (v2, dim);
        REQUIRE (fresh.ok());
        fresh.readRow (2, row.data());
        CHECK (halfToFloat (row[3]) == 123.0f);
    }
    CHECK_FALSE (std::filesystem::exists (v1));                 // gone once the reader is closed, on every platform
    CHECK (std::filesystem::exists (v2));
}
