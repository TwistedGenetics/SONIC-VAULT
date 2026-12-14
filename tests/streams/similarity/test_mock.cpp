// Mock C2 embedding provider (Stream E, contract embedding/1.1): golden float32 bit patterns shared with
// the Python reference (prototypes/similarity/test_mock_embedding.py, MOCK-EMBEDDING-PROVIDER.md). The
// golden values are those of the first increment: adopting 1.1 (PCM-hash identity, hash text) must not
// change them.
#include <catch2/catch_test_macros.hpp>
#include "sv/similarity/EmbeddingCatalog.h"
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
    CHECK (mock::hashSeed (std::string ("xxh3-128:") + A) == 0x0123456789ABCDEFull);   // C1 hash text: prefix skipped
    CHECK_FALSE (mock::hashSeed ("not-hex-at-all-xx").has_value());
    CHECK_FALSE (mock::hashSeed ("0123").has_value());
    CHECK_FALSE (mock::hashSeed ("xxh3-128:0123").has_value());
    CHECK_FALSE (mock::hashSeed ("md5:0123456789abcdef0123456789abcdef").has_value());
}

TEST_CASE ("mock: golden float32 bit patterns equal the Python reference", "[similarity][mock][parity]")
{
    auto p = provider();
    const auto text = [] (const char* hex) { return std::string ("xxh3-128:") + hex; };
    struct Golden { const char* hash; std::uint32_t c0, c1, c2, c511; };
    for (const auto& g : { Golden { A, 0x3CA7C94Du, 0x3CD8E668u, 0xB9994E7Du, 0xBC139A30u },
                           Golden { B, 0x3D0ED87Fu, 0x3CF3C935u, 0xBB35F3F1u, 0xBB67D5D8u },
                           Golden { F, 0xBD36C9F5u, 0x3CD15EADu, 0xBC78DF73u, 0x3BC03567u } })
    {
        // The same golden bits whether the PCM hash is given as C1 hash text or as bare hex, and through
        // embed() with a C1 PcmInfo (embedding/1.1).
        const auto v = p.vector (g.hash);
        const auto vt = p.vector (text (g.hash));
        REQUIRE (v.ok());
        REQUIRE (vt.ok());
        REQUIRE (v.value().size() == 512);
        CHECK (vt.value() == v.value());
        c2::PcmInfo info;
        info.pcmHash = text (g.hash);
        const float silence[1] = {};
        const float* ch[1] = { silence };
        auto e = p.embed (info, ch, 1);
        REQUIRE (e.ok());
        for (const auto& vec : { v.value(), e.value().values })
        {
            CHECK (bits (vec[0]) == g.c0);
            CHECK (bits (vec[1]) == g.c1);
            CHECK (bits (vec[2]) == g.c2);
            CHECK (bits (vec[511]) == g.c511);
        }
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
    // C2 1.1 embed(): model, inputHash "<pcmHash>/<preprocessing>" split at the first '/', comparability.
    c2::PcmInfo info;
    info.contentHash = "xxh3-128:ffffffffffffffffffffffffffffffff";     // the file's bytes: not used by C2 1.1
    info.pcmHash = std::string ("xxh3-128:") + A;
    const float silence[4] = {};
    const float* ch[1] = { silence };
    auto e1 = p.embed (info, ch, 4);
    REQUIRE (e1.ok());
    CHECK (e1.value().inputHash == std::string ("xxh3-128:") + A + "/" + p.preprocessingVersion());
    CHECK (c2::preprocessingOf (e1.value().inputHash) == "mock-preproc-1");
    CHECK (c2::inputHashSource (e1.value().inputHash) == info.pcmHash);
    CHECK (c2::isHashText (c2::inputHashSource (e1.value().inputHash)));
    // A preprocessing version may itself contain '/' and '+': the split is at the first '/'.
    CHECK (c2::preprocessingOf ("xxh3-128:00/clap-48k-mono-10s/1+ort-coreml-fp16") == "clap-48k-mono-10s/1+ort-coreml-fp16");
    CHECK (e1.value().model.weightsSha256 == std::string (64, '0'));
    info.pcmHash = std::string ("xxh3-128:") + B;
    auto e2 = p.embed (info, ch, 4);
    CHECK (c2::comparable (e1.value(), e2.value()));
    auto p2 = provider ("2.0");
    info.pcmHash = std::string ("xxh3-128:") + A;
    auto e3 = p2.embed (info, ch, 4);
    CHECK_FALSE (c2::comparable (e1.value(), e3.value()));             // another model version: never compared
    CHECK (std::fabs (cosine (e1.value().values, e3.value().values)) < 0.25);
    // Failures on request, invalid hashes.
    p.failFor (A);
    auto f = p.embed (info, ch, 4);
    REQUIRE_FALSE (f.ok());
    CHECK (f.error().code == "model_error");
    info.pcmHash = "zz";
    CHECK (p.embed (info, ch, 4).error().code == "invalid_input");
    info.pcmHash.clear();
    CHECK (p.embed (info, ch, 4).error().code == "invalid_input");
}

TEST_CASE ("mock and catalogue: C2 1.2 decoder provenance and input identity by sameInput", "[similarity][mock][c2]")
{
    CHECK (std::string (c2::contractVersion) == "embedding/1.2");
    auto p = provider();
    c2::PcmInfo info;
    info.pcmHash = std::string ("xxh3-128:") + A;
    info.decoder = "dr_wav/0.14.7";
    const float silence[4] = {};
    const float* ch[1] = { silence };
    const auto e1 = p.embed (info, ch, 4).value();
    CHECK (e1.decoder == "dr_wav/0.14.7");                         // recorded beside the vector
    CHECK_FALSE (e1.region.has_value());                           // the mock embeds the whole source
    info.decoder = "dr_wav/0.14.8";                                  // a decoder update with the same PCM
    const auto e1b = p.embed (info, ch, 4).value();
    CHECK (c2::sameInput (e1, e1b));                                 // the decoder is recorded, not compared
    CHECK (e1.values == e1b.values);

    EmbeddingCatalog cat (p.model(), p.preprocessingVersion());
    const auto a1 = cat.admit (e1).value();
    CHECK (a1.added);
    const auto a2 = cat.admit (e1b).value();                         // the same input: one item, first decoder kept
    CHECK_FALSE (a2.added);
    CHECK (a2.id == a1.id);
    CHECK (a2.decoderDiffers);
    CHECK (cat.entry (a1.id)->decoder == "dr_wav/0.14.7");
    // A region of the same source is another input; the same region again is the same input.
    auto r = e1;
    r.region = c2::EmbeddingRegion { 44100, 22050 };
    const auto a3 = cat.admit (r).value();
    CHECK (a3.added);
    CHECK (a3.id != a1.id);
    CHECK (cat.find (r) == a3.id);
    CHECK (cat.find (e1) == a1.id);
    CHECK (cat.itemsOfPcm (info.pcmHash) == std::vector<ItemId> { a1.id, a3.id });
    // Another PCM hash: another item. Another model version: refused, never mixed into this catalogue.
    info.pcmHash = std::string ("xxh3-128:") + B;
    CHECK (cat.admit (p.embed (info, ch, 4).value()).value().added);
    CHECK (cat.size() == 3);
    auto p2 = provider ("2.0");
    CHECK (cat.admit (p2.embed (info, ch, 4).value()).error().code == "not_comparable");
    auto bad = e1;
    bad.region = c2::EmbeddingRegion { 0, 0 };
    CHECK (cat.admit (bad).error().code == "invalid_input");
    bad.region.reset();
    bad.inputHash = "nohash/" + std::string (mock::preprocessing);
    CHECK (cat.admit (bad).error().code == "invalid_input");
}
