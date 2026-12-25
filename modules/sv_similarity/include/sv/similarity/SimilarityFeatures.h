#pragma once
// Everything the integrated app's similarity indexing computes for one piece of decoded audio, from one read
// of a contract C1 source (Stream E, session of 15 December 2026):
// - the near-duplicate fingerprint `fingerprint/0.1-proto` (Fingerprint.h), which verifies candidates;
// - the spectral summary `fp-summary/0.1-proto` (SpectralSummary.h): the near-duplicate candidate source and
//   "Compare by: Spectral";
// - the pitch-invariant summary `pitch-invariant-summary/0.1-proto` (PitchInvariant.h): "Compare by:
//   Pitch-independent".
// Each is exactly what its own function gives for the same source (tested): the first 11 s of the mono mix
// are read once, in blocks, and each method takes its own prefix of it (10 s, 10 s, 11 s).
//
// These are DSP feature vectors, not embeddings from a model (no model is chosen: D-13). Nothing here is
// validated on real libraries; the figures in RESULTS.md are on generated audio only.
//
// Also the fingerprint's storage format `SVFP` version 1, for the app's rebuildable cache: the mask bit of
// every cell and the sign bit of the cells within the mask only (the sign of a cell outside the mask is never
// compared), and an xxh3-128 checksum. decode(encode(f)) compares exactly like f (tested).
#include "sv/contracts/PcmAccess.h"
#include "sv/core/Result.h"
#include "sv/similarity/Fingerprint.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace sv::similarity {

struct SimilarityFeatures
{
    Fingerprint fingerprint;
    std::vector<float> spectral;           // SpectralSummary::dimension values, unit length; empty for silence
    std::vector<float> pitchInvariant;     // PitchInvariantSummary::dimension values, unit length; empty for silence
    int sampleRate = 0;
    int channels = 0;
    std::int64_t frames = 0;               // the whole source's (info().frames)
    static constexpr double readSeconds = 11.0;
};

/** Reads the first 11 s of `source` once and computes the three. Errors: the source's own (read_range,
    read_error, source_changed), invalid_pcm and too_short (as pitchInvariantSummary). Allocates; never call
    it on the audio thread. */
Result<SimilarityFeatures> computeSimilarityFeatures (const contracts::PcmSource& source);

/** The cache form of a fingerprint (format SVFP 1). */
std::vector<std::uint8_t> encodeFingerprint (const Fingerprint& f);
/** Errors: bad_fingerprint (wrong magic, version, size, parameters or checksum). */
Result<Fingerprint> decodeFingerprint (const std::uint8_t* data, std::size_t size);

} // namespace sv::similarity
