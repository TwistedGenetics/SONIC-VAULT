#pragma once
// Contract C2, features and embeddings: version embedding/1.0 (docs/architecture/INTEGRATION-CONTRACTS.md).
// Provider: Stream D. Consumers: Stream E (similarity, ANN), the search engine.
//
// Rules carried by this header (docs/research/ai-dsp/ARCHITECTURE.md section 6):
// - An embedding is L2-normalised, finite and has exactly dimension() values.
// - ModelId names the model, its version and the SHA-256 of its weights file(s). A change of model, weights
//   or preprocessing changes ModelId or inputHash, and vectors with different ModelId or preprocessing are
//   never compared (comparable() below).
// - inputHash = "<sample content hash>/<preprocessing version>".
// - Providers run in the analysis worker (ADR-0006), never on the audio thread or the message thread.
//   They read PCM through contract C1 and never the waveform overview cache.
#include "sv/ml/Result.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace sv::ml {

inline constexpr const char* embeddingContractVersion = "embedding/1.0";

/** The PCM description of contract C1 (pcm-access/1.0). sv_audio_io does not provide C1's PcmInfo yet;
    this mirror has the same fields. When the lead adds sv::audio::PcmInfo, this becomes an alias of it
    (no change for callers, same field names and types). */
struct PcmInfo
{
    int channels = 0;
    double sampleRate = 0;
    std::int64_t frames = 0;
    std::string contentHash;   // xxh3-128 of the file, 32 hex digits (C1)
};

struct ModelId
{
    std::string name;            // e.g. "laion-clap-htsat"
    std::string version;         // the model's own version or checkpoint name
    std::string weightsSha256;   // 64 lower-case hex digits; for a weightless method, the SHA-256 of its parameters
    bool operator== (const ModelId&) const = default;
};

struct Embedding
{
    ModelId model;
    std::vector<float> values;   // L2-normalised
    std::string inputHash;       // sample content hash + "/" + preprocessing version
};

class EmbeddingProvider
{
public:
    virtual ~EmbeddingProvider() = default;
    virtual int dimension() const = 0;
    virtual ModelId model() const = 0;
    /** The preprocessing version that goes into inputHash (resampling, windowing, pooling). */
    virtual std::string preprocessingVersion() const = 0;
    /** Embeds `frames` frames of de-interleaved float PCM, one pointer per channel (info.channels of them).
        Errors (Error::code): invalid_input, non_finite_input, silent_input, too_short, model_error. */
    virtual Result<Embedding> embed (const PcmInfo& info, const float* const* channels, std::int64_t frames) = 0;
};

// ---- helpers shared by providers and consumers --------------------------------------------------------

/** "<contentHash>/<preprocessingVersion>". */
std::string makeInputHash (std::string_view contentHash, std::string_view preprocessingVersion);
/** The preprocessing part of an inputHash (after the last '/'), or empty if there is none. */
std::string_view preprocessingOf (std::string_view inputHash);

/** Scales v to unit L2 norm in double precision. False (v unchanged) if v is empty, not finite or zero. */
bool l2Normalise (std::vector<float>& v);
/** Cosine similarity of two equal-length vectors; NaN if lengths differ or either norm is zero. */
double cosine (const std::vector<float>& a, const std::vector<float>& b);

/** True only when two embeddings may be compared: same ModelId and same preprocessing version. */
bool comparable (const Embedding& a, const Embedding& b);

/** Checks an embedding against the contract: model fields present (weightsSha256 is 64 hex digits),
    `dimension` values, all finite, |norm - 1| <= normTolerance, inputHash of the form hash/preprocessing.
    Returns an empty string when valid, otherwise the first violation. */
std::string contractViolation (const Embedding& e, int dimension, double normTolerance = 1e-5);

} // namespace sv::ml
