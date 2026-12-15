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

std::optional<std::uint64_t> hashSeed (std::string_view hash) noexcept
{
    const std::string_view hex = hash.substr (0, sv::contracts::hashTextPrefix.size()) == sv::contracts::hashTextPrefix
                               ? hash.substr (sv::contracts::hashTextPrefix.size()) : hash;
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

std::string MockEmbeddingProvider::key (std::string_view hash)
{
    if (hash.substr (0, sv::contracts::hashTextPrefix.size()) == sv::contracts::hashTextPrefix)
        hash.remove_prefix (sv::contracts::hashTextPrefix.size());
    return std::string (hash);
}

std::vector<double> MockEmbeddingProvider::baseUnit (std::string_view hexKey) const
{
    const auto it = plants.find (std::string (hexKey));
    const Plant p = it == plants.end() ? Plant {} : it->second;
    auto own = rawDirection (*hashSeed (hexKey) ^ domainBase ^ versionKey, dim);
    if (! p.family)
        return own;
    const auto centre = rawDirection (((std::uint64_t) *p.family * golden) ^ domainFamily ^ versionKey, dim);
    std::vector<double> v ((std::size_t) dim);
    for (std::size_t i = 0; i < v.size(); ++i)
        v[i] = centre[i] + p.spread * own[i];
    return unit (std::move (v));
}

c2::Result<std::vector<float>> MockEmbeddingProvider::vector (std::string_view pcmHash) const
{
    const std::string k = key (pcmHash);
    if (failing.find (k) != failing.end())
        return c2::Result<std::vector<float>>::failure ("model_error", "mock embedding failure (requested by the fixture)");
    if (! hashSeed (k))
        return c2::Result<std::vector<float>>::failure ("invalid_input", "PCM hash must be hash text or at least 16 hexadecimal digits");
    const auto it = plants.find (k);
    std::vector<double> v;
    if (it == plants.end() || ! it->second.base)
        v = baseUnit (k);
    else
    {
        const std::string baseKey = key (*it->second.base);
        if (! hashSeed (baseKey))
            return c2::Result<std::vector<float>>::failure ("invalid_input", "planted base hash is not hexadecimal");
        const auto b = baseUnit (baseKey);
        const auto noise = rawDirection (*hashSeed (k) ^ domainNoise ^ versionKey, dim);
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
    if (info.pcmHash.empty())
        return c2::Result<c2::Embedding>::failure ("invalid_input", "C1 PcmInfo without a PCM hash");
    auto v = vector (info.pcmHash);
    if (! v)
        return v.error();
    // C2 1.2: the decoder that produced the input is recorded (C1 1.2 PcmInfo::decoder); the mock embeds
    // the whole source, so there is no region.
    return c2::Embedding { model(), std::move (v).value(), c2::makeInputHash (info.pcmHash, preprocessing), info.decoder, std::nullopt };
}

} // namespace sv::similarity::mock
