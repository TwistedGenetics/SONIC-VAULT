// Deterministic reference provider for contract C2 (tests only). Stream D, phase-4/ai-dsp.
#include "sv/ml/testing/BandEnergyProvider.h"
#include "sv/core/Hash.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace sv::ml::testing {

ModelId BandEnergyProvider::model() const
{
    const std::string description = std::string (name) + "\n" + version + "\n" + preprocessing;
    return { name, version, sv::sha256Hex (description) };
}

Result<Embedding> BandEnergyProvider::embed (const PcmInfo& info, const float* const* channels, std::int64_t frames)
{
    if (info.channels <= 0 || channels == nullptr) return Result<Embedding>::failure ("invalid_input", "no channels");
    if (! (info.sampleRate > 0) || ! std::isfinite (info.sampleRate)) return Result<Embedding>::failure ("invalid_input", "sample rate must be positive");
    if (frames <= 0) return Result<Embedding>::failure ("invalid_input", "no frames");
    if (! sv::contracts::isHashText (info.pcmHash))
        return Result<Embedding>::failure ("invalid_input", "info.pcmHash must be C1's hash text of the PCM (xxh3-128:<32 lower-case hex>)");
    for (int c = 0; c < info.channels; ++c)
        if (channels[c] == nullptr) return Result<Embedding>::failure ("invalid_input", "channel " + std::to_string (c) + " is null");
    if ((double) frames < minSeconds * info.sampleRate)
        return Result<Embedding>::failure ("too_short", "fewer than " + std::to_string (minSeconds * 1000.0) + " ms of audio");

    // Mono downmix; finite and silence checks.
    std::vector<double> mono ((std::size_t) frames);
    double peak = 0;
    for (std::int64_t i = 0; i < frames; ++i)
    {
        double s = 0;
        for (int c = 0; c < info.channels; ++c)
        {
            const float x = channels[c][i];
            if (! std::isfinite (x)) return Result<Embedding>::failure ("non_finite_input", "sample " + std::to_string (i) + " of channel " + std::to_string (c) + " is not finite");
            s += (double) x;
        }
        s /= (double) info.channels;
        mono[(std::size_t) i] = s;
        peak = std::max (peak, std::abs (s));
    }
    if (peak < silencePeak) return Result<Embedding>::failure ("silent_input", "peak below 1e-6");

    // Band-pass energies (RBJ cookbook band-pass, constant 0 dB peak gain).
    const double fs = info.sampleRate;
    const double lo = 40.0, hi = std::min (16000.0, 0.45 * fs);
    const double q = 5.3;
    const double pi = 3.14159265358979323846;
    std::vector<float> values ((std::size_t) bands);
    std::array<double, bands> logE {};
    double meanLog = 0;
    for (int k = 0; k < bands; ++k)
    {
        const double fc = lo * std::pow (hi / lo, (double) k / (double) (bands - 1));
        const double w0 = 2.0 * pi * fc / fs, alpha = std::sin (w0) / (2.0 * q), a0 = 1.0 + alpha;
        const double b0 = alpha / a0, b2 = -alpha / a0, a1 = -2.0 * std::cos (w0) / a0, a2 = (1.0 - alpha) / a0;
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0, energy = 0;
        for (double x : mono)
        {
            const double y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            energy += y * y;
        }
        logE[(std::size_t) k] = std::log10 (energy / (double) frames + 1e-20);
        meanLog += logE[(std::size_t) k];
    }
    meanLog /= (double) bands;
    for (int k = 0; k < bands; ++k) values[(std::size_t) k] = (float) (logE[(std::size_t) k] - meanLog);
    if (! l2Normalise (values))
        return Result<Embedding>::failure ("silent_input", "flat band energies cannot be normalised");

    Embedding e;
    e.model = model();
    e.values = std::move (values);
    e.inputHash = makeInputHash (info.pcmHash, preprocessing);   // the PCM's identity, never the file's bytes (C2 1.1)
    e.decoder = info.decoder;                                     // decoder provenance (C2 1.2)
    return e;
}

Result<Embedding> BandEnergyProvider::embedRegion (const PcmInfo& info, const float* const* channels, std::int64_t start, std::int64_t frames)
{
    if (start < 0 || frames <= 0) return Result<Embedding>::failure ("invalid_input", "region needs start >= 0 and frames > 0");
    if (info.frames > 0 && start > info.frames - frames)
        return Result<Embedding>::failure ("invalid_input", "region [" + std::to_string (start) + ", " + std::to_string (start + frames)
                                                            + ") is outside the source's " + std::to_string (info.frames) + " frames");
    auto r = embed (info, channels, frames);
    if (r.ok()) r.value().region = EmbeddingRegion { start, frames };
    return r;
}

} // namespace sv::ml::testing
