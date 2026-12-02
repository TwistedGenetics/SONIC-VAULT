// Compiled with -ffp-contract=off (module.cmake): a fused multiply-add would change the last bit and
// break the golden values shared with the Python reference.
#include "sv/similarity/MockEmbedding.h"
#include "sv/similarity/VectorIndex.h"   // SplitMix64

#include <cmath>

namespace sv::similarity::mock {

namespace {
constexpr std::uint64_t golden = 0x9E3779B97F4A7C15ull;
constexpr std::uint64_t domainBase = 0x53564D4F434B0001ull;
constexpr std::uint64_t domainNoise = 0x53564D4F434B0002ull;
constexpr std::uint64_t domainFamily = 0x53564D4F434B0003ull;

std::vector<double> unit (std::vector<double> v)
{
    double ss = 0.0;
    for (double c : v)
        ss += c * c;
    const double n = std::sqrt (ss);
    for (double& c : v)
        c = c / n;
    return v;
}
} // namespace

std::uint64_t fnv1a64 (std::string_view text) noexcept
{
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (unsigned char c : text)
        h = (h ^ c) * 0x100000001B3ull;
    return h;
}

std::optional<std::uint64_t> hashSeed (std::string_view hex) noexcept
{
    if (hex.size() < 16)
        return std::nullopt;
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < hex.size(); ++i)
    {
        const char c = hex[i];
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        if (d < 0)
            return std::nullopt;                       // every digit must be hexadecimal
        if (i < 16)
            v = (v << 4) | (std::uint64_t) d;
    }
    return v;
}

std::vector<double> rawDirection (std::uint64_t seed, int dimension)
{
    SplitMix64 g (seed);
    std::vector<double> comps ((std::size_t) dimension);
    for (double& c : comps)
    {
        double s = 0.0;
        for (int k = 0; k < 4; ++k)
            s += (double) (g.next() >> 11) * (1.0 / 9007199254740992.0);
        c = s - 2.0;
    }
    return unit (std::move (comps));
}

MockEmbeddingProvider::MockEmbeddingProvider (int dimension, std::string version)
    : dim (dimension), ver (std::move (version)), versionKey (fnv1a64 ("sv-mock-embedding/" + ver))
{
}

c2::ModelId MockEmbeddingProvider::model() const
{
    return { modelName, ver, std::string (64, '0') };
}

std::vector<double> MockEmbeddingProvider::baseUnit (std::string_view contentHash) const
{
    const auto it = plants.find (std::string (contentHash));
    const Plant p = it == plants.end() ? Plant {} : it->second;
    auto own = rawDirection (*hashSeed (contentHash) ^ domainBase ^ versionKey, dim);
    if (! p.family)
        return own;
    const auto centre = rawDirection (((std::uint64_t) *p.family * golden) ^ domainFamily ^ versionKey, dim);
    std::vector<double> v ((std::size_t) dim);
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = centre[i] + p.spread * own[i];
    return unit (std::move (v));
}

c2::Result<std::vector<float>> MockEmbeddingProvider::vector (std::string_view contentHash) const
{
    if (failing.find (contentHash) != failing.end())
        return c2::Result<std::vector<float>>::failure ("model_error", "mock embedding failure (requested by the fixture)");
    if (! hashSeed (contentHash))
        return c2::Result<std::vector<float>>::failure ("invalid_input", "content hash must be hexadecimal, at least 16 digits");
    const auto it = plants.find (std::string (contentHash));
    std::vector<double> v;
    if (it == plants.end() || ! it->second.base)
        v = baseUnit (contentHash);
    else
    {
        if (! hashSeed (*it->second.base))
            return c2::Result<std::vector<float>>::failure ("invalid_input", "planted base hash is not hexadecimal");
        const auto b = baseUnit (*it->second.base);
        const auto noise = rawDirection (*hashSeed (contentHash) ^ domainNoise ^ versionKey, dim);
        v.resize ((std::size_t) dim);
        for (std::size_t i = 0; i < v.size(); ++i)
            v[i] = b[i] + it->second.t * noise[i];
        v = unit (std::move (v));
    }
    std::vector<float> out (v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
        out[i] = (float) v[i];
    return out;
}

c2::Result<c2::Embedding> MockEmbeddingProvider::embed (const c2::PcmInfo& info, const float* const*, std::int64_t)
{
    auto v = vector (info.contentHash);
    if (! v)
        return v.error();
    return c2::Embedding { model(), std::move (v.value()), c2::makeInputHash (info.contentHash, preprocessing) };
}

} // namespace sv::similarity::mock
