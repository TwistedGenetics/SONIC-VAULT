#pragma once
// Deterministic reference provider for contract C2 (embedding/1.2). FOR TESTS ONLY.
//
// It is not a production method and its vectors are never stored in a user's database: it exists so
// that the contract, its helpers and its consumers (Stream E, search) can be tested with an embedding
// that depends on the audio, is reproducible bit for bit on one build and platform, and needs no model.
//
// Method: mono downmix (mean of channels), 32 RBJ band-pass biquads (constant 0 dB peak gain, Q 5.3)
// with centres log-spaced from 40 Hz to min(16 kHz, 0.45 fs), mean-square output per band, log10, minus
// the mean over bands (level invariance), L2-normalised. Double precision throughout.
// inputHash = info.pcmHash + "/" + preprocessing; info.pcmHash must be a C1 hash text (invalid_input
// otherwise). info.contentHash is not used: the vector depends on the PCM only. 1.2: decoder = info.decoder
// (provenance); embed() has no region (the whole source), embedRegion() sets it. Stream D.
#include "sv/ml/Embedding.h"

namespace sv::ml::testing {

class BandEnergyProvider final : public EmbeddingProvider
{
public:
    static constexpr int bands = 32;
    static constexpr const char* name = "sv-test-band-energy";
    static constexpr const char* version = "1.0-test";
    static constexpr const char* preprocessing = "mono-mean+rbj-bp32-q5.3-40hz-16khz+log10-centred/1";
    static constexpr double silencePeak = 1.0e-6;      // below this peak the input is silent
    static constexpr double minSeconds = 0.010;        // shorter inputs are too short

    int dimension() const override { return bands; }
    /** weightsSha256: SHA-256 of the method description (name, version, preprocessing), since the
        method has no weights. */
    ModelId model() const override;
    std::string preprocessingVersion() const override { return preprocessing; }
    /** The whole source: decoder copied from info (1.2), no region. */
    Result<Embedding> embed (const PcmInfo& info, const float* const* channels, std::int64_t frames) override;
    /** A part of the source (1.2): `channels` point at source frame `start`; the embedding's region is
        {start, frames}. invalid_input when start < 0, frames <= 0, or (info.frames > 0) start + frames > info.frames. */
    Result<Embedding> embedRegion (const PcmInfo& info, const float* const* channels, std::int64_t start, std::int64_t frames);
};

} // namespace sv::ml::testing
