#pragma once
// Contract C2, embedding/1.2: audio embeddings from a model (or a weightless method) for similarity
// search. Provider: Stream D (sv_ml). Consumers: Stream E (similarity, ANN), the search engine.
// Shape adopted from Stream D's header; see INTEGRATION-CONTRACTS.md (C2) for what changed from 1.0.
//
// Guarantees:
// - An Embedding has exactly dimension() values, all finite, L2-normalised (|norm - 1| <= 1e-5).
// - ModelId names the model, its version and the SHA-256 of its weights file(s) (64 lower-case hex
//   digits; for a weightless method, the SHA-256 of its parameters).
// - inputHash identifies the input exactly: "<pcmHash>/<preprocessing version>", where pcmHash is the C1
//   hash text of the source's canonical PCM ("xxh3-128:<32 hex>", which contains no '/') and the
//   preprocessing version is preprocessingVersion() (resampling, windowing, pooling, and the execution
//   provider and precision unless their equivalence is measured). The split is at the FIRST '/', so a
//   preprocessing version may itself contain '/' and '+' ("clap-48k-mono-10s/1+ort-coreml-fp16").
// - Comparability. Two embeddings are compared only when comparable(): the same ModelId and the same
//   preprocessing version. A change of model, weights or preprocessing therefore never mixes vectors.
//   A change of decoder output changes pcmHash, so a stored vector is recognisably stale.
// - Provenance and region identity (1.2, Review 02). `decoder` copies C1's PcmInfo::decoder (the decoder
//   and its version that produced the PCM), so a stored vector says which decoder made its input even
//   when the PCM hash is unchanged. `region` identifies the part of the source that was embedded (frames
//   [start, start + frames) of the source); it is absent for the whole source. The region is not part of
//   inputHash, which stays "<pcmHash>/<preprocessing>": the identity of an embedded input is
//   (inputHash, region), as sameInput() compares it.
// - Providers run in the analysis worker (ADR-0006), never on the audio thread or the message thread.
//   They read PCM through contract C1 and never the waveform overview cache.
// - Errors (sv::Error::code) of embed(): invalid_input, non_finite_input, silent_input, too_short,
//   model_error.
//
// Header-only; depends on C1 and sv_core's Result.
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Result.h"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::contracts {

inline constexpr const char* embeddingContractVersion = "embedding/1.2";

struct ModelId
{
    std::string name;            // e.g. "laion-clap-htsat"
    std::string version;         // the model's own version or checkpoint name
    std::string weightsSha256;   // 64 lower-case hex digits
    bool operator== (const ModelId&) const = default;
};

/** 1.2: a part of the source, in source frames: [start, start + frames). */
struct EmbeddingRegion
{
    std::int64_t start = 0;
    std::int64_t frames = 0;
    bool operator== (const EmbeddingRegion&) const = default;
};

struct Embedding
{
    ModelId model;
    std::vector<float> values;   // L2-normalised, dimension() values
    std::string inputHash;       // "<pcmHash>/<preprocessing version>"
    std::string decoder;         // 1.2: PcmInfo::decoder of the source; empty only for a source with no file decoder
    std::optional<EmbeddingRegion> region;   // 1.2: absent = the whole source; not part of inputHash
};

class EmbeddingProvider
{
public:
    virtual ~EmbeddingProvider() = default;
    virtual int dimension() const = 0;
    virtual ModelId model() const = 0;
    /** The preprocessing version written into inputHash. Never empty. */
    virtual std::string preprocessingVersion() const = 0;
    /** Embeds `frames` frames of de-interleaved float PCM, one pointer per channel (info.channels of
        them), taken from a C1 source described by `info` (info.pcmHash goes into inputHash). */
    virtual Result<Embedding> embed (const PcmInfo& info, const float* const* channels, std::int64_t frames) = 0;
};

/** "<pcmHash>/<preprocessingVersion>". */
inline std::string makeInputHash (std::string_view pcmHash, std::string_view preprocessingVersion)
{
    std::string s (pcmHash);
    s += '/';
    s += preprocessingVersion;
    return s;
}

/** The PCM hash part of an inputHash (before the first '/'), or empty if there is no '/'. */
constexpr std::string_view inputHashSource (std::string_view inputHash) noexcept
{
    const auto slash = inputHash.find ('/');
    return slash == std::string_view::npos ? std::string_view() : inputHash.substr (0, slash);
}

/** The preprocessing part of an inputHash (after the first '/'), or empty if there is none. */
constexpr std::string_view preprocessingOf (std::string_view inputHash) noexcept
{
    const auto slash = inputHash.find ('/');
    return slash == std::string_view::npos ? std::string_view() : inputHash.substr (slash + 1);
}

/** True only when two embeddings may be compared: the same ModelId and the same, non-empty
    preprocessing version. */
inline bool comparable (const Embedding& a, const Embedding& b)
{
    const auto pa = preprocessingOf (a.inputHash), pb = preprocessingOf (b.inputHash);
    return a.model == b.model && ! pa.empty() && pa == pb;
}

/** 1.2: true when two embeddings were made from the same input: the same inputHash and the same region
    (both whole-source, or the same frames). Decoder provenance is recorded, not compared: a decoder
    change that alters the PCM already changes pcmHash. */
inline bool sameInput (const Embedding& a, const Embedding& b)
{
    return a.inputHash == b.inputHash && a.region == b.region;
}

} // namespace sv::contracts
