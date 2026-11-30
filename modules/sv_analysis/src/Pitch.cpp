// Pitch detection: YIN (de Cheveigné & Kawahara 2002) with cumulative-mean-normalised difference,
// absolute threshold 0.15, deepest-dip fallback below 0.4 and parabolic lag interpolation.
//
// Ported from Twisted Genetics Paula's Revenge (read-only, not modified):
//   repository: TwistedGenetics/Paula-s-Revenge
//   path:       Source/engine/SampleTools.cpp, function prv::detectPitch
//   commit:     e9348ec2723df1138a1425829bb9d2944d6b3e27
// Changes from the original: float input instead of int16; returns a confidence (1 − d′(τ)) in
// addition to the frequency; no tracker or engine dependencies.
#include "sv/analysis/Features.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace sv::analysis {

PitchEstimate detectPitch (const float* d, std::int64_t a, std::int64_t b, double rate)
{
    PitchEstimate out;
    if (rate <= 0 || b <= a) return out;
    const int maxLag = (int) std::ceil (rate / 30.0), minLag = std::max (2, (int) std::floor (rate / 2000.0));
    const int W = (int) std::min<std::int64_t> (b - a, std::max (2048, maxLag * 3));
    if (W < maxLag * 2 + 16) return out;

    // The loudest stretch of W frames (past the attack, usually the clearest pitch).
    std::int64_t best = a; double bestE = -1;
    const int hop = std::max (1, W / 4);
    for (std::int64_t s = a; s + W <= b; s += hop)
    {
        double e = 0;
        for (std::int64_t i = s; i < s + W; i += 4) e += (double) d[i] * d[i];
        if (e > bestE) { bestE = e; best = s; }
    }
    if (bestE <= 0) return out;

    const int N = W - maxLag;
    std::vector<double> diff ((size_t) maxLag + 1, 0.0);
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double sum = 0;
        for (int i = 0; i < N; ++i) { const double x = (double) d[best + i] - d[best + i + tau]; sum += x * x; }
        diff[(size_t) tau] = sum;
    }
    std::vector<double> cm ((size_t) maxLag + 1, 1.0);
    double running = 0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        running += diff[(size_t) tau];
        cm[(size_t) tau] = running > 0 ? diff[(size_t) tau] * tau / running : 1.0;
    }
    int tau = -1;
    for (int t = minLag; t < maxLag; ++t)
        if (cm[(size_t) t] < 0.15)
        {
            while (t + 1 < maxLag && cm[(size_t) t + 1] < cm[(size_t) t]) ++t;
            tau = t; break;
        }
    if (tau < 0)
    {
        double m = 1e9;
        for (int t = minLag; t < maxLag; ++t) if (cm[(size_t) t] < m) { m = cm[(size_t) t]; tau = t; }
        if (m > 0.4) return out;
    }
    double t = tau;
    if (tau > 1 && tau < maxLag)
    {
        const double y0 = cm[(size_t) tau - 1], y1 = cm[(size_t) tau], y2 = cm[(size_t) tau + 1];
        const double den = y0 - 2 * y1 + y2;
        if (std::abs (den) > 1e-12) t += 0.5 * (y0 - y2) / den;
    }
    if (t <= 0) return out;
    out.hz = rate / t;
    out.confidence = std::clamp (1.0 - cm[(size_t) tau], 0.0, 1.0);
    return out;
}

} // namespace sv::analysis
