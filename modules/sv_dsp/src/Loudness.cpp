#include "sv/dsp/Loudness.h"
#include "sv/dsp/DetMath.h"
#include <cmath>

namespace sv::dsp {

KWeighting kWeighting (double fs)
{
    KWeighting k;
    {   // stage 1: high shelf
        const double f0 = 1681.974450955533, gainDb = 3.999843853973347, q = 0.7071752369554196;
        const double K = det::tan (det::pi * f0 / fs), vh = det::dbToGain (gainDb), vb = det::exp (0.4996667741545416 * det::log (vh));
        const double a0 = 1.0 + K / q + K * K;
        k.shelf = { (vh + vb * K / q + K * K) / a0, 2.0 * (K * K - vh) / a0, (vh - vb * K / q + K * K) / a0,
                    2.0 * (K * K - 1.0) / a0, (1.0 - K / q + K * K) / a0 };
    }
    {   // stage 2: RLB high pass
        const double f0 = 38.13547087602444, q = 0.5003270373238773;
        const double K = det::tan (det::pi * f0 / fs), d = 1.0 + K / q + K * K;
        k.highPass = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / d, (1.0 - K / q + K * K) / d };
    }
    return k;
}

namespace {
std::int64_t roundHalfEvenDiv (std::int64_t num, std::int64_t den)   // num, den > 0
{
    const std::int64_t q = num / den, r = num % den;
    if (2 * r > den || (2 * r == den && (q & 1) != 0)) return q + 1;
    return q;
}

void filter (std::vector<double>& x, const Biquad& f)
{
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (auto& v : x)
    {
        const double y = f.b0 * v + f.b1 * x1 + f.b2 * x2 - f.a1 * y1 - f.a2 * y2;
        x2 = x1; x1 = v; y2 = y1; y1 = y;
        v = y;
    }
}

double lkfs (double sumOfMeanSquares) { return -0.691 + 10.0 * det::log (sumOfMeanSquares) / det::log (10.0); }
} // namespace

std::int64_t loudnessBlockFrames (int sampleRate) { return roundHalfEvenDiv (4LL * sampleRate, 10); }
std::int64_t loudnessHopFrames (int sampleRate) { return roundHalfEvenDiv (sampleRate, 10); }

std::optional<double> integratedLoudness (const std::vector<std::vector<double>>& channels, int sampleRate)
{
    if (channels.empty()) return std::nullopt;
    const std::int64_t n = (std::int64_t) channels[0].size(), block = loudnessBlockFrames (sampleRate), hop = loudnessHopFrames (sampleRate);
    if (n < block || block <= 0 || hop <= 0) return std::nullopt;
    const auto k = kWeighting ((double) sampleRate);
    std::vector<std::vector<double>> z;   // z[c][j]: mean square of block j
    for (const auto& c : channels)
    {
        std::vector<double> y = c;
        filter (y, k.shelf);
        filter (y, k.highPass);
        std::vector<double> zc;
        for (std::int64_t start = 0; start + block <= n; start += hop)
        {
            double sum = 0;
            for (std::int64_t i = start; i < start + block; ++i) sum += y[(std::size_t) i] * y[(std::size_t) i];
            zc.push_back (sum / (double) block);
        }
        z.push_back (std::move (zc));
    }
    const std::size_t blocks = z[0].size();
    std::vector<double> level (blocks);
    std::vector<bool> keep (blocks);
    for (std::size_t j = 0; j < blocks; ++j)
    {
        double s = 0;
        for (const auto& zc : z) s += zc[j];
        level[j] = s > 0 ? lkfs (s) : -HUGE_VAL;
        keep[j] = level[j] > -70.0;
    }
    auto gatedSum = [&] (const std::vector<bool>& use) -> std::optional<double>
    {
        double total = 0;
        std::size_t count = 0;
        for (std::size_t j = 0; j < blocks; ++j) count += use[j] ? 1 : 0;
        if (count == 0) return std::nullopt;
        for (const auto& zc : z)
        {
            double s = 0;
            for (std::size_t j = 0; j < blocks; ++j) if (use[j]) s += zc[j];
            total += s / (double) count;
        }
        return total;
    };
    const auto absolute = gatedSum (keep);
    if (! absolute) return std::nullopt;
    const double relative = lkfs (*absolute) - 10.0;
    std::vector<bool> gated (blocks);
    for (std::size_t j = 0; j < blocks; ++j) gated[j] = keep[j] && level[j] > relative;
    const auto gatedTotal = gatedSum (gated);
    if (! gatedTotal) return std::nullopt;
    return lkfs (*gatedTotal);
}

} // namespace sv::dsp
