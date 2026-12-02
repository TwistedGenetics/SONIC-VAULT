// Mock C2 embedding provider (Stream E): golden float32 bit patterns shared with the Python reference
// (prototypes/similarity/test_mock_embedding.py and docs/research/similarity/MOCK-EMBEDDING-PROVIDER.md).
#include <catch2/catch_test_macros.hpp>
#include "sv/similarity/MockEmbedding.h"
#include "sv/similarity/VectorIndex.h"

#include <cmath>
#include <cstring>

using namespace sv::similarity;

namespace {
constexpr const char* A = "0123456789abcdef0123456789abcdef";
constexpr const char* B = "00112233445566778899aabbccddeeff";
constexpr const char* F = "aaaaaaaaaaaaaaaa0000000000000000";

mock::MockEmbeddingProvider provider (std::string version = "1.0")
{
    mock::MockEmbeddingProvider p (512, std::move (version));
    p.plant (B, { std::string (A), 0.2, std::nullopt, 1.0 });
    p.plant (F, { std::nullopt, 0.0, 3, 1.0 });
    return p;
}

std::uint32_t bits (float f) { std::uint32_t u; std::memcpy (&u, &f, 4); return u; }

double cosine (const std::vector<float>& a, const std::vector<float>& b)
{
    double s = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        s += (double) a[i] * b[i];
    return s;
}
} // namespace

TEST_CASE ("mock: published reference values of the primitives", "[similarity][mock]")
{
    CHECK (SplitMix64 (0).next() == 0xE220A8397B1DCDAFull);
    CHECK (mock::fnv1a64 ("") == 0xCBF29CE484222325ull);
    CHECK (mock::fnv1a64 ("a") == 0xAF63DC4C8601EC8Cull);
    CHECK (mock::hashSeed (A) == 0x0123456789ABCDEFull);
    CHECK_FALSE (mock::hashSeed ("not-hex-at-all-xx").has_value());
    CHECK_FALSE (mock::hashSeed ("0123").has_value());
}

TEST_CASE ("mock: golden float32 bit patterns equal the Python reference", "[similarity][mock][parity]")
{
    const auto p = provider();
    struct Golden { const char* hash; std::uint32_t c0, c1, c2, c511; };
    for (const auto& g : { Golden { A, 0x3CA7C94Du, 0x3CD8E668u, 0xB9994E7Du, 0xBC139A30u },
                           Golden { B, 0x3D0ED87Fu, 0x3CF3C935u, 0xBB35F3F1u, 0xBB67D5D8u },
                           Golden { F, 0xBD36C9F5u, 0x3CD15EADu, 0xBC78DF73u, 0x3BC03567u } })
    {
        const auto v = p.vector (g.hash);
        REQUIRE (v.ok());
        REQUIRE (v.value().size() == 512);
        CHECK (bits (v.value()[0]) == g.c0);
        CHECK (bits (v.value()[1]) == g.c1);
        CHECK (bits (v.value()[2]) == g.c2);
        CHECK (bits (v.value()[511]) == g.c511);
        double n = 0;
        for (float x : v.value())
            n += (double) x * x;
        CHECK (std::fabs (std::sqrt (n) - 1.0) < 1e-6);
    }
}

TEST_CASE ("mock: planted neighbours, families, versions and failures", "[similarity][mock]")
{
    auto p = provider();
    const auto a = p.vector (A).value(), b = p.vector (B).value();
    CHECK (std::fabs (cosine (a, b) - 1.0 / std::sqrt (1.04)) < 0.02);
    // C2 embed(): model, inputHash "<hash>/<preprocessing>", comparability.
    c2::PcmInfo info;
    info.contentHash = A;
    const float silence[4] = {};
    const float* ch[1] = { silence };
    auto e1 = p.embed (info, ch, 4);
    REQUIRE (e1.ok());
    CHECK (e1.value().inputHash == std::string (A) + "/" + p.preprocessingVersion());
    CHECK (c2::preprocessingOf (e1.value().inputHash) == "mock-preproc-1");
    CHECK (e1.value().model.weightsSha256 == std::string (64, '0'));
    info.contentHash = B;
    auto e2 = p.embed (info, ch, 4);
    CHECK (c2::comparable (e1.value(), e2.value()));
    auto p2 = provider ("2.0");
    info.contentHash = A;
    auto e3 = p2.embed (info, ch, 4);
    CHECK_FALSE (c2::comparable (e1.value(), e3.value()));             // another model version: never compared
    CHECK (std::fabs (cosine (e1.value().values, e3.value().values)) < 0.25);
    // Failures on request, invalid hashes.
    p.failFor (A);
    auto f = p.embed (info, ch, 4);
    REQUIRE_FALSE (f.ok());
    CHECK (f.error().code == "model_error");
    info.contentHash = "zz";
    CHECK (p.embed (info, ch, 4).error().code == "invalid_input");
}
