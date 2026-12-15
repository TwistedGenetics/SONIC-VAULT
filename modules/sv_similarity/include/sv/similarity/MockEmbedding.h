#pragma once
// Mock C2 embedding provider (embedding/1.2) for Stream E's tests (docs/research/similarity/
// MOCK-EMBEDDING-PROVIDER.md). Reproduces the Python reference (prototypes/similarity/mock_embedding.py)
// bit for bit: integer arithmetic, IEEE double additions, multiplications, divisions and square roots in
// a fixed order, no libm functions. The source file is compiled with floating-point contraction off.
//
// Identity (C2 1.1): the vector depends on the PCM hash (C1 pcmHash, hash text "xxh3-128:<32 hex>"),
// seeded from its first 16 hex digits. Hashes may be given as hash text or as bare hex; both name the
// same item and give the same vector (plants and failures are keyed by the hex digits).
#include "sv/similarity/C2.h"

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace sv::similarity::mock {

inline constexpr const char* modelName = "sv-mock-embedding";
inline constexpr const char* preprocessing = "mock-preproc-1";   // C2 1.1 splits inputHash at the first "/"

std::uint64_t fnv1a64 (std::string_view text) noexcept;
/** First 16 hex digits of a hash (hash text "xxh3-128:<hex>" or bare hex; the prefix is skipped) as an
    unsigned 64-bit integer; nullopt unless what follows the prefix is at least 16 hexadecimal digits. */
std::optional<std::uint64_t> hashSeed (std::string_view hash) noexcept;
/** Unit vector (doubles) from a SplitMix64 seed: Irwin-Hall(4) components minus 2, normalised. */
std::vector<double> rawDirection (std::uint64_t seed, int dimension);

struct Plant
{
    std::optional<std::string> base;      // PCM hash (text or hex) this item is a near neighbour of
    double t = 0.0;
    std::optional<std::int64_t> family;
    double spread = 1.0;
};

class MockEmbeddingProvider final : public c2::EmbeddingProvider
{
public:
    explicit MockEmbeddingProvider (int dimension = 512, std::string version = "1.0");

    void plant (std::string_view pcmHash, Plant p) { plants[key (pcmHash)] = std::move (p); }
    void failFor (std::string_view pcmHash) { failing.insert (key (pcmHash)); }

    int dimension() const override { return dim; }
    c2::ModelId model() const override;
    std::string preprocessingVersion() const override { return preprocessing; }
    /** Uses only info.pcmHash (C2: inputHash = pcmHash + "/" + preprocessing); the PCM is not read. C2 1.2:
        copies info.decoder into Embedding::decoder; the whole source is embedded (no region). */
    c2::Result<c2::Embedding> embed (const c2::PcmInfo& info, const float* const* channels, std::int64_t frames) override;

    /** The vector for a PCM hash, as hash text or bare hex (float32, unit). */
    c2::Result<std::vector<float>> vector (std::string_view pcmHash) const;

    /** The hex digits of a hash: hash text without its "xxh3-128:" prefix, or the string itself. */
    static std::string key (std::string_view hash);

private:
    std::vector<double> baseUnit (std::string_view hexKey) const;

    int dim;
    std::string ver;
    std::uint64_t versionKey;
    std::unordered_map<std::string, Plant> plants;
    std::set<std::string, std::less<>> failing;
};

} // namespace sv::similarity::mock
