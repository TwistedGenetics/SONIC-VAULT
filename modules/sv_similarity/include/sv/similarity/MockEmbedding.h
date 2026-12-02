#pragma once
// Mock C2 embedding provider for Stream E's tests (docs/research/similarity/MOCK-EMBEDDING-PROVIDER.md).
// Reproduces the Python reference (prototypes/similarity/mock_embedding.py) bit for bit: integer
// arithmetic, IEEE double additions, multiplications, divisions and square roots in a fixed order, no
// libm functions. The source file is compiled with floating-point contraction off (module.cmake).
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
inline constexpr const char* preprocessing = "mock-preproc-1";   // no "/": C2 splits inputHash at the last "/"

std::uint64_t fnv1a64 (std::string_view text) noexcept;
/** First 16 hex digits of a content hash as an unsigned 64-bit integer; nullopt if not hexadecimal. */
std::optional<std::uint64_t> hashSeed (std::string_view contentHashHex) noexcept;
/** Unit vector (doubles) from a SplitMix64 seed: Irwin-Hall(4) components minus 2, normalised. */
std::vector<double> rawDirection (std::uint64_t seed, int dimension);

struct Plant
{
    std::optional<std::string> base;      // content hash this item is a near neighbour of
    double t = 0.0;
    std::optional<std::int64_t> family;
    double spread = 1.0;
};

class MockEmbeddingProvider final : public c2::EmbeddingProvider
{
public:
    explicit MockEmbeddingProvider (int dimension = 512, std::string version = "1.0");

    void plant (std::string contentHash, Plant p) { plants[std::move (contentHash)] = std::move (p); }
    void failFor (std::string contentHash) { failing.insert (std::move (contentHash)); }

    int dimension() const override { return dim; }
    c2::ModelId model() const override;
    std::string preprocessingVersion() const override { return preprocessing; }
    /** Uses only info.contentHash; the PCM is not read. */
    c2::Result<c2::Embedding> embed (const c2::PcmInfo& info, const float* const* channels, std::int64_t frames) override;

    /** The vector for a content hash (float32, unit). */
    c2::Result<std::vector<float>> vector (std::string_view contentHash) const;

private:
    std::vector<double> baseUnit (std::string_view contentHash) const;

    int dim;
    std::string ver;
    std::uint64_t versionKey;
    std::unordered_map<std::string, Plant> plants;
    std::set<std::string, std::less<>> failing;
};

} // namespace sv::similarity::mock
