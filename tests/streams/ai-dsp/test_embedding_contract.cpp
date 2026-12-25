// Contract C2 (embedding/1.2, sv_contracts): sv_ml's aliases and helpers and the deterministic reference
// provider. Stream D.
// Synthetic signals only, generated here. These tests check the contract (shape, determinism,
// provenance fields, errors) and coarse sanity of the reference provider; they make no accuracy claim.
#include "sv/ml/Embedding.h"
#include "sv/ml/testing/BandEnergyProvider.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

using namespace sv::ml;
using sv::ml::testing::BandEnergyProvider;

namespace {

constexpr double pi = 3.14159265358979323846;
// C1 hash texts: pcmHash of the canonical PCM, contentHash of the file's bytes.
const std::string hashA = "xxh3-128:0123456789abcdef0123456789abcdef";
const std::string hashB = "xxh3-128:fedcba9876543210fedcba9876543210";
const std::string fileA = "xxh3-128:00112233445566778899aabbccddeeff";
const std::string fileB = "xxh3-128:ffeeddccbbaa99887766554433221100";

PcmInfo info (int channels, double rate, std::int64_t frames, const std::string& pcmHash, const std::string& contentHash = fileA)
{
    return PcmInfo { .channels = channels, .sampleRate = rate, .frames = frames, .contentHash = contentHash, .pcmHash = pcmHash, .decoder = {} };
}

std::vector<float> sine (double hz, double seconds, double rate, double amp = 0.5)
{
    std::vector<float> x ((std::size_t) std::llround (seconds * rate));
    for (std::size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin (2.0 * pi * hz * (double) i / rate));
    return x;
}

std::vector<float> noise (double seconds, double rate, std::uint32_t seed, double amp = 0.3)
{
    std::vector<float> x ((std::size_t) std::llround (seconds * rate));
    for (auto& v : x)
    {
        seed = seed * 1664525u + 1013904223u;
        v = (float) (amp * ((double) (seed >> 8) / 8388608.0 - 1.0));
    }
    return x;
}

// Kick: sine sweeping from f1 to f0 with an exponential amplitude decay.
std::vector<float> kick (double f1, double f0, double decay, double rate)
{
    std::vector<float> x ((std::size_t) std::llround (0.4 * rate));
    double phase = 0;
    for (std::size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / rate;
        const double f = f0 + (f1 - f0) * std::exp (-t / 0.03);
        phase += 2.0 * pi * f / rate;
        x[i] = (float) (0.9 * std::exp (-t / decay) * std::sin (phase));
    }
    return x;
}

// One-pole high-pass of noise: a closed hat stand-in.
std::vector<float> hat (double rate, std::uint32_t seed)
{
    auto n = noise (0.15, rate, seed, 0.8);
    std::vector<float> x (n.size());
    double prevIn = 0, prevOut = 0;
    const double a = 0.95;
    for (std::size_t i = 0; i < n.size(); ++i)
    {
        const double t = (double) i / rate;
        const double y = a * (prevOut + n[i] - prevIn);
        prevIn = n[i]; prevOut = y;
        x[i] = (float) (y * std::exp (-t / 0.03));
    }
    return x;
}

Result<Embedding> embedMono (EmbeddingProvider& p, const std::vector<float>& x, double rate, const std::string& pcmHash = hashA,
                             const std::string& contentHash = fileA)
{
    const float* ch[1] = { x.data() };
    return p.embed (info (1, rate, (std::int64_t) x.size(), pcmHash, contentHash), ch, (std::int64_t) x.size());
}

} // namespace

TEST_CASE ("C2 helpers: input hash, normalisation, cosine and comparability", "[ai-dsp][embedding]")
{
    // sv_ml uses the shared contract and result types themselves, not copies.
    STATIC_CHECK (std::is_same_v<sv::ml::Result<int>, sv::Result<int>>);
    STATIC_CHECK (std::is_same_v<sv::ml::Error, sv::Error>);
    STATIC_CHECK (std::is_same_v<sv::ml::PcmInfo, sv::contracts::PcmInfo>);
    STATIC_CHECK (std::is_same_v<sv::ml::Embedding, sv::contracts::Embedding>);
    STATIC_CHECK (std::is_same_v<sv::ml::EmbeddingProvider, sv::contracts::EmbeddingProvider>);
    CHECK (std::string (embeddingContractVersion) == "embedding/1.2");   // the lead moved C2 to 1.2 (PR #13)

    // inputHash = "<pcmHash>/<preprocessing>", split at the FIRST '/': the preprocessing may contain '/'.
    const std::string prep = "clap-48k-mono-10s/1+ort-coreml-fp16";
    CHECK (makeInputHash (hashA, prep) == hashA + "/" + prep);
    CHECK (preprocessingOf (hashA + "/" + prep) == prep);
    CHECK (inputHashSource (hashA + "/" + prep) == hashA);
    CHECK (preprocessingOf ("no-slash").empty());
    CHECK (inputHashSource ("no-slash").empty());

    std::vector<float> v { 3.0f, 4.0f };
    REQUIRE (l2Normalise (v));
    CHECK (std::abs (v[0] - 0.6f) < 1e-7f);
    CHECK (std::abs (v[1] - 0.8f) < 1e-7f);
    std::vector<float> zero { 0.0f, 0.0f }, empty, nan { 1.0f, std::numeric_limits<float>::quiet_NaN() };
    CHECK_FALSE (l2Normalise (zero));
    CHECK_FALSE (l2Normalise (empty));
    CHECK_FALSE (l2Normalise (nan));

    CHECK (cosine ({ 1, 0 }, { 0, 1 }) == 0.0);
    CHECK (std::abs (cosine ({ 1, 2, 3 }, { 1, 2, 3 }) - 1.0) < 1e-12);
    CHECK (std::isnan (cosine ({ 1, 2 }, { 1, 2, 3 })));
    CHECK (std::isnan (cosine ({ 0, 0 }, { 1, 2 })));

    const ModelId m { "m", "1", std::string (64, 'a') };
    Embedding a { m, { 1, 0 }, hashA + "/p/1", {}, std::nullopt }, b { m, { 0, 1 }, hashB + "/p/1", {}, std::nullopt };
    CHECK (comparable (a, b));                           // other audio, same model and preprocessing
    b.inputHash = hashB + "/p/2";
    CHECK_FALSE (comparable (a, b));                     // other preprocessing
    b.inputHash = hashB + "/p/1";
    b.model.weightsSha256 = std::string (64, 'b');
    CHECK_FALSE (comparable (a, b));                     // other weights
    b.model = m; b.model.version = "2";
    CHECK_FALSE (comparable (a, b));                     // other version
}

TEST_CASE ("C2 contract violations are detected", "[ai-dsp][embedding]")
{
    const ModelId m { "m", "1", std::string (64, 'a') };
    Embedding e { m, { 0.6f, 0.8f }, hashA + "/prep/1", {}, std::nullopt };
    CHECK (contractViolation (e, 2).empty());
    CHECK_FALSE (contractViolation (e, 3).empty());                                   // dimension
    { auto x = e; x.values = { 0.6f, 0.9f };            CHECK_FALSE (contractViolation (x, 2).empty()); }   // norm
    { auto x = e; x.values[1] = std::numeric_limits<float>::infinity(); CHECK_FALSE (contractViolation (x, 2).empty()); }
    { auto x = e; x.model.name.clear();                  CHECK_FALSE (contractViolation (x, 2).empty()); }
    { auto x = e; x.model.version.clear();               CHECK_FALSE (contractViolation (x, 2).empty()); }
    { auto x = e; x.model.weightsSha256 = "ABC";         CHECK_FALSE (contractViolation (x, 2).empty()); }
    { auto x = e; x.model.weightsSha256 = std::string (64, 'A'); CHECK_FALSE (contractViolation (x, 2).empty()); }   // upper case
    { auto x = e; x.inputHash = hashA;                   CHECK_FALSE (contractViolation (x, 2).empty()); }   // no preprocessing
    { auto x = e; x.inputHash = "/prep";                 CHECK_FALSE (contractViolation (x, 2).empty()); }
    { auto x = e; x.inputHash = hashA + "/";             CHECK_FALSE (contractViolation (x, 2).empty()); }
    { auto x = e; x.inputHash = "hash/prep";             CHECK_FALSE (contractViolation (x, 2).empty()); }   // not a hash text
    { auto x = e; x.inputHash = "0123456789abcdef0123456789abcdef/prep"; CHECK_FALSE (contractViolation (x, 2).empty()); }   // bare hex (1.0 form)
    { auto x = e; x.inputHash = "xxh3-128:0123456789ABCDEF0123456789ABCDEF/prep"; CHECK_FALSE (contractViolation (x, 2).empty()); }   // upper case
    { auto x = e; x.inputHash = "xxh3-128:0123/prep";    CHECK_FALSE (contractViolation (x, 2).empty()); }   // short
}

TEST_CASE ("The reference provider meets contract C2 and is deterministic", "[ai-dsp][embedding]")
{
    BandEnergyProvider p;
    CHECK (p.dimension() == 32);
    const ModelId m = p.model();
    CHECK (m.name == "sv-test-band-energy");
    CHECK (m.weightsSha256.size() == 64);
    CHECK (p.model() == m);

    const auto x = kick (160, 50, 0.2, 44100);
    auto a = embedMono (p, x, 44100), b = embedMono (p, x, 44100);
    REQUIRE (a.ok());
    REQUIRE (b.ok());
    CHECK (contractViolation (a.value(), p.dimension()).empty());
    CHECK (a.value().model == m);
    CHECK (a.value().inputHash == hashA + "/" + p.preprocessingVersion());
    CHECK (inputHashSource (a.value().inputHash) == hashA);
    CHECK (preprocessingOf (a.value().inputHash) == p.preprocessingVersion());
    // Bit-identical on the same build and platform.
    REQUIRE (a.value().values.size() == b.value().values.size());
    CHECK (std::memcmp (a.value().values.data(), b.value().values.data(), a.value().values.size() * sizeof (float)) == 0);

    // The identity is the PCM's: a file whose metadata alone changed (other contentHash, same pcmHash)
    // keeps the same inputHash and vector; a source with no file (empty contentHash) is accepted.
    auto meta = embedMono (p, x, 44100, hashA, fileB);
    REQUIRE (meta.ok());
    CHECK (meta.value().inputHash == a.value().inputHash);
    CHECK (meta.value().values == a.value().values);
    auto inMemory = embedMono (p, x, 44100, hashA, "");
    REQUIRE (inMemory.ok());
    CHECK (inMemory.value().inputHash == a.value().inputHash);

    // A different pcmHash changes only the provenance, not the vector.
    auto c = embedMono (p, x, 44100, hashB);
    REQUIRE (c.ok());
    CHECK (c.value().inputHash != a.value().inputHash);
    CHECK (c.value().values == a.value().values);
    CHECK (comparable (a.value(), c.value()));

    // Identical stereo channels give the mono result exactly (the downmix is the mean).
    const float* st[2] = { x.data(), x.data() };
    auto s = p.embed (info (2, 44100, (std::int64_t) x.size(), hashA), st, (std::int64_t) x.size());
    REQUIRE (s.ok());
    CHECK (s.value().values == a.value().values);

    // Level invariance (log energies are centred): the same sound 20 dB quieter.
    auto quiet = x;
    for (auto& v : quiet) v *= 0.1f;
    auto q = embedMono (p, quiet, 44100);
    REQUIRE (q.ok());
    CHECK (cosine (q.value().values, a.value().values) > 0.9999);
}

TEST_CASE ("The reference provider separates coarse sound types (sanity, not an accuracy claim)", "[ai-dsp][embedding]")
{
    BandEnergyProvider p;
    const double r = 44100;
    auto e = [&] (const std::vector<float>& x, double rate = 44100) { auto res = embedMono (p, x, rate); REQUIRE (res.ok()); return res.value().values; };
    const auto k1 = e (kick (160, 50, 0.20, r)), k2 = e (kick (150, 55, 0.25, r));
    const auto h1 = e (hat (r, 7)), h2 = e (hat (r, 99));
    CHECK (cosine (k1, k2) > cosine (k1, h1));
    CHECK (cosine (h1, h2) > cosine (h1, k2));

    // The same tone at two sample rates stays close (band centres are in hertz).
    const auto t441 = e (sine (1000, 0.5, 44100), 44100), t48 = e (sine (1000, 0.5, 48000), 48000);
    CHECK (cosine (t441, t48) > 0.99);
    // A semitone apart is closer than a tone and noise.
    const auto a220 = e (sine (220, 0.5, r)), a233 = e (sine (233.08, 0.5, r)), wn = e (noise (0.5, r, 3));
    CHECK (cosine (a220, a233) > cosine (a220, wn));
}

TEST_CASE ("The reference provider refuses invalid input with a stable code", "[ai-dsp][embedding]")
{
    BandEnergyProvider p;
    const auto x = sine (440, 0.2, 44100);
    const float* ch[1] = { x.data() };
    const auto n = (std::int64_t) x.size();
    auto code = [] (const Result<Embedding>& r) { return r.ok() ? std::string ("ok") : r.error().code; };

    CHECK (code (p.embed (info (0, 44100, n, hashA), ch, n)) == "invalid_input");
    CHECK (code (p.embed (info (1, 44100, n, hashA), nullptr, n)) == "invalid_input");
    const float* nullCh[1] = { nullptr };
    CHECK (code (p.embed (info (1, 44100, n, hashA), nullCh, n)) == "invalid_input");
    CHECK (code (p.embed (info (1, 0, n, hashA), ch, n)) == "invalid_input");
    CHECK (code (p.embed (info (1, std::numeric_limits<double>::quiet_NaN(), n, hashA), ch, n)) == "invalid_input");
    CHECK (code (p.embed (info (1, 44100, n, hashA), ch, 0)) == "invalid_input");
    CHECK (code (p.embed (info (1, 44100, n, ""), ch, n)) == "invalid_input");                       // no pcmHash
    CHECK (code (p.embed (info (1, 44100, n, "0123456789abcdef0123456789abcdef"), ch, n)) == "invalid_input");   // bare hex, not a hash text
    CHECK (code (p.embed (info (1, 44100, n, fileA, hashA), ch, n)) == "ok");                    // any valid hash text is accepted
    CHECK (code (p.embed (info (1, 44100, n, hashA), ch, 100)) == "too_short");

    std::vector<float> silent (8820, 0.0f);
    const float* sc[1] = { silent.data() };
    CHECK (code (p.embed (info (1, 44100, 8820, hashA), sc, 8820)) == "silent_input");

    auto bad = x;
    bad[1000] = std::numeric_limits<float>::quiet_NaN();
    const float* bc[1] = { bad.data() };
    CHECK (code (p.embed (info (1, 44100, n, hashA), bc, n)) == "non_finite_input");
    bad[1000] = std::numeric_limits<float>::infinity();
    CHECK (code (p.embed (info (1, 44100, n, hashA), bc, n)) == "non_finite_input");
}

TEST_CASE ("C2 1.2: the reference provider records the decoder and identifies regions", "[ai-dsp][embedding]")
{
    STATIC_CHECK (std::is_same_v<sv::ml::EmbeddingRegion, sv::contracts::EmbeddingRegion>);
    CHECK (std::string (embeddingContractVersion) == "embedding/1.2");
    BandEnergyProvider p;
    const double rate = 44100;
    const auto x = sine (220.0, 1.0, rate);
    auto in = info (1, rate, (std::int64_t) x.size(), hashA);
    in.decoder = "dr_wav/0.14.7";
    const float* ch[1] = { x.data() };
    const auto whole = p.embed (in, ch, (std::int64_t) x.size());
    REQUIRE (whole.ok());
    CHECK (whole->decoder == "dr_wav/0.14.7");               // decoder provenance copied from C1
    CHECK_FALSE (whole->region.has_value());                 // the whole source
    CHECK (contractViolation (*whole, p.dimension()).empty());

    const float* firstHalf[1] = { x.data() };
    const float* secondHalf[1] = { x.data() + 22050 };
    const auto a = p.embedRegion (in, firstHalf, 0, 22050);
    const auto b = p.embedRegion (in, secondHalf, 22050, 22050);
    const auto a2 = p.embedRegion (in, firstHalf, 0, 22050);
    REQUIRE (a.ok());
    REQUIRE (b.ok());
    REQUIRE (a2.ok());
    CHECK (a->region == EmbeddingRegion { 0, 22050 });
    CHECK (b->region == EmbeddingRegion { 22050, 22050 });
    CHECK (a->decoder == "dr_wav/0.14.7");
    CHECK (a->inputHash == whole->inputHash);                // the region is not part of inputHash
    CHECK (sameInput (*a, *a2));
    CHECK_FALSE (sameInput (*a, *b));
    CHECK_FALSE (sameInput (*a, *whole));
    CHECK (comparable (*a, *b));                             // comparability is model and preprocessing only
    CHECK (contractViolation (*a, p.dimension()).empty());

    // Regions outside the source, or empty, are refused; a contract check catches a malformed region.
    auto code = [] (const Result<Embedding>& r) { return r.ok() ? std::string ("ok") : r.error().code; };
    CHECK (code (p.embedRegion (in, firstHalf, -1, 100)) == "invalid_input");
    CHECK (code (p.embedRegion (in, firstHalf, 0, 0)) == "invalid_input");
    CHECK (code (p.embedRegion (in, secondHalf, 22051, 22050)) == "invalid_input");
    auto bad = *a;
    bad.region = EmbeddingRegion { 0, 0 };
    CHECK_FALSE (contractViolation (bad, p.dimension()).empty());
    // A 1.1-style source with no decoder gives an empty decoder (additive change).
    const auto noDecoder = embedMono (p, x, rate);
    REQUIRE (noDecoder.ok());
    CHECK (noDecoder->decoder.empty());
}
