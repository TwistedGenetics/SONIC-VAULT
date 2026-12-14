#pragma once
// Contract C2, embedding/1.2, in sv_ml. The contract itself is the lead-owned header
// sv/contracts/Embedding.h (docs/architecture/INTEGRATION-CONTRACTS.md, C2); sv_ml aliases its types and
// helpers so providers and tests in sv::ml use exactly the contract's definitions. Provider: Stream D.
// Consumers: Stream E (similarity, ANN), the search engine.
//
// Rules carried by the contract (see its header for the full text):
// - An embedding is L2-normalised, finite and has exactly dimension() values.
// - ModelId names the model, its version and the SHA-256 of its weights file(s).
// - inputHash = "<pcmHash>/<preprocessing version>", where pcmHash is C1's hash text of the source's
//   canonical PCM ("xxh3-128:<32 lower-case hex>", method sv-pcm-f32le/1), never the file's bytes: a
//   change of metadata alone keeps every embedding, a change of decoded audio makes it stale. The split
//   is at the FIRST '/', so a preprocessing version may contain '/'.
// - Vectors are compared only when comparable(): the same ModelId and the same preprocessing version.
// - 1.2: decoder copies C1's PcmInfo::decoder (provenance, recorded, not compared); region (absent for the whole
//   source) is the embedded part [start, start + frames) in source frames, outside inputHash; the identity of an
//   embedded input is (inputHash, region), compared by sameInput().
// - Providers run in the analysis worker (ADR-0006), never on the audio thread or the message thread.
//   They read PCM through contract C1 and never the waveform overview cache.
#include "sv/contracts/Embedding.h"
#include "sv/ml/Result.h"
#include <string>
#include <vector>

namespace sv::ml {

inline constexpr const char* embeddingContractVersion = sv::contracts::embeddingContractVersion;

using PcmInfo = sv::contracts::PcmInfo;
using ModelId = sv::contracts::ModelId;
using Embedding = sv::contracts::Embedding;
using EmbeddingRegion = sv::contracts::EmbeddingRegion;
using EmbeddingProvider = sv::contracts::EmbeddingProvider;

// The contract's helpers (the same functions, so calls are never ambiguous).
using sv::contracts::comparable;
using sv::contracts::inputHashSource;
using sv::contracts::makeInputHash;
using sv::contracts::preprocessingOf;
using sv::contracts::sameInput;

// ---- helpers of sv_ml, beyond the contract ----------------------------------------------------------

/** Scales v to unit L2 norm in double precision. False (v unchanged) if v is empty, not finite or zero. */
bool l2Normalise (std::vector<float>& v);
/** Cosine similarity of two equal-length vectors; NaN if lengths differ or either norm is zero. */
double cosine (const std::vector<float>& a, const std::vector<float>& b);

/** Checks an embedding against the contract: model fields present (weightsSha256 is 64 lower-case hex
    digits), `dimension` values, all finite, |norm - 1| <= normTolerance, and inputHash of the form
    "<C1 hash text>/<non-empty preprocessing version>"; a region, when present, has start >= 0 and frames > 0
    (1.2). Returns an empty string when valid, otherwise the first violation. */
std::string contractViolation (const Embedding& e, int dimension, double normTolerance = 1e-5);

} // namespace sv::ml
