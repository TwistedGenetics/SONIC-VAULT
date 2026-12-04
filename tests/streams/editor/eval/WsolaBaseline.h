#pragma once
// EVALUATION BASELINE ONLY: not a product choice, not shipped, not a recipe algorithm.
// A plain WSOLA time stretcher (Verhelst and Roelands, 1993) written for the S-5 harness so the
// harness runs end to end before any candidate library is added (D-11, ADR-0004). Time only: a pitch
// ratio other than 1 is refused.
//
// Frames of N = 2 round(10 ms) samples, periodic Hann window, synthesis hop N/2 (the windows sum to
// one). Output frame m is read from the input near m * hop / ratio, moved by up to N/4 to the position
// whose first half best matches (normalised cross-correlation on the channel mean) the natural
// continuation of the previous frame, then overlap-added. All channels use the same positions.
#include "sv/dsp/Stretcher.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace svtest::eval {

class WsolaBaseline : public sv::dsp::OfflineStretcher
{
public:
    sv::dsp::StretchInfo info() const override
    {
        return { "tg.eval.wsola/1", "own code, evaluation baseline only (not a product choice)", true, false };
    }
    bool process (const sv::dsp::StretchRequest& r, const double* const* in, std::int64_t inFrames, double* const* out,
                  std::int64_t outFrames, const std::atomic<bool>* cancel) override
    {
        if (r.pitchRatio != 1.0 || inFrames <= 0 || outFrames <= 0 || r.channels <= 0) return false;
        alpha = (double) outFrames / (double) inFrames;
        const std::int64_t N = 2 * std::max<std::int64_t> (8, (std::int64_t) std::llround (0.01 * r.sampleRate)), hop = N / 2, tol = N / 4;
        const double pi = 3.14159265358979323846;
        std::vector<double> w ((std::size_t) N), probe ((std::size_t) inFrames, 0.0), wsum ((std::size_t) (outFrames + N), 0.0);
        for (std::int64_t i = 0; i < N; ++i) w[(std::size_t) i] = 0.5 - 0.5 * std::cos (2 * pi * (double) i / (double) N);
        for (int c = 0; c < r.channels; ++c)
            for (std::int64_t i = 0; i < inFrames; ++i) probe[(std::size_t) i] += in[c][i] / r.channels;
        std::vector<std::vector<double>> acc ((std::size_t) r.channels, std::vector<double> ((std::size_t) (outFrames + N), 0.0));
        auto at = [&] (std::int64_t i) { return i >= 0 && i < inFrames ? probe[(std::size_t) i] : 0.0; };
        std::int64_t prev = 0;
        for (std::int64_t m = 0; m * hop < outFrames; ++m)
        {
            if (cancel && cancel->load()) return false;
            const auto nominal = (std::int64_t) std::llround ((double) (m * hop) / alpha);
            std::int64_t pos = 0;
            if (m > 0)
            {
                const std::int64_t natural = prev + hop;
                double best = -2;
                for (std::int64_t d = -tol; d <= tol; ++d)
                {
                    const std::int64_t c = nominal + d;
                    double xy = 0, xx = 0, yy = 0;
                    for (std::int64_t k = 0; k < hop; ++k) { const double a = at (c + k), b = at (natural + k); xy += a * b; xx += a * a; yy += b * b; }
                    const double score = xx > 0 && yy > 0 ? xy / std::sqrt (xx * yy) : 0.0;
                    if (score > best + 1e-12 || (std::abs (score - best) <= 1e-12 && std::abs (d) < std::abs (pos - nominal))) { best = score; pos = c; }
                }
            }
            for (std::int64_t k = 0; k < N; ++k)
            {
                const std::int64_t o = m * hop + k, s = pos + k;
                if (o >= outFrames + N) break;
                wsum[(std::size_t) o] += w[(std::size_t) k];
                if (s >= 0 && s < inFrames)
                    for (int c = 0; c < r.channels; ++c) acc[(std::size_t) c][(std::size_t) o] += w[(std::size_t) k] * in[c][s];
            }
            prev = pos;
        }
        for (int c = 0; c < r.channels; ++c)
            for (std::int64_t i = 0; i < outFrames; ++i)
                out[c][i] = wsum[(std::size_t) i] > 1e-9 ? acc[(std::size_t) c][(std::size_t) i] / wsum[(std::size_t) i] : 0.0;
        return true;
    }
    double mapPosition (double inputFrame) const override { return inputFrame * alpha; }
private:
    double alpha = 1;
};

/** Harness sanity reference: nearest-frame repetition (exact at ratio 1). */
class NearestFrame : public sv::dsp::OfflineStretcher
{
public:
    sv::dsp::StretchInfo info() const override { return { "test.nearest/1", "test only", true, false }; }
    bool process (const sv::dsp::StretchRequest& r, const double* const* in, std::int64_t inFrames, double* const* out,
                  std::int64_t outFrames, const std::atomic<bool>*) override
    {
        if (r.pitchRatio != 1.0) return false;
        alpha = (double) outFrames / (double) inFrames;
        for (int c = 0; c < r.channels; ++c)
            for (std::int64_t i = 0; i < outFrames; ++i) out[c][i] = in[c][std::min<std::int64_t> (inFrames - 1, (std::int64_t) ((double) i / alpha))];
        return true;
    }
    double mapPosition (double x) const override { return x * alpha; }
private:
    double alpha = 1;
};

} // namespace svtest::eval
