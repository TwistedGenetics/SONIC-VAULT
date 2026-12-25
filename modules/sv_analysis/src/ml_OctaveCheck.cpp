// Octave check: port of octave-check/0.2.0-proto. Stream D, phase-4/ai-dsp. Mirrors pitch.partials, _near,
// explained and octave_check in prototypes/ai-dsp/svproto/pitch.py.
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_Partials.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace sv::analysis::ml {

namespace {
constexpr double subRatioMin = 0.1, oddRatioMax = 0.05, weakFundamentalDb = -30.0, fminGuard = 30.0;

} // namespace

OctaveCheckResult checkOctave (const float* segment, std::int64_t frames, double sampleRate, double f0)
{
    OctaveCheckResult r;
    if (segment == nullptr || frames <= 1 || ! (sampleRate > 0) || ! (f0 > 0)) { r.verdict = "no_partials"; return r; }
    std::vector<double> seg ((std::size_t) frames);
    for (std::int64_t i = 0; i < frames; ++i) seg[(std::size_t) i] = (double) segment[i];
    const Partials P = partialsOf (seg, sampleRate);
    r.partials = (int) P.f.size();
    if (P.f.empty()) { r.verdict = "no_partials"; return r; }

    const double fmax = std::min (5000.0, 0.45 * sampleRate);
    const int K = std::max (1, std::min (16, (int) (fmax / f0)));
    std::vector<double> on ((std::size_t) K), half ((std::size_t) K);
    for (int k = 1; k <= K; ++k)
    {
        on[(std::size_t) k - 1] = nearMagnitude (P, k * f0);
        half[(std::size_t) k - 1] = nearMagnitude (P, (k - 0.5) * f0);
    }
    // Sums as NumPy forms them (pairwise), so the port agrees with the reference to the last bits.
    std::vector<double> on2, half2, odd2;
    double onMax = 0;
    for (int k = 0; k < K; ++k)
    {
        on2.push_back (on[(std::size_t) k] * on[(std::size_t) k]);
        half2.push_back (half[(std::size_t) k] * half[(std::size_t) k]);
        if (k % 2 == 0) odd2.push_back (on2.back());
        onMax = std::max (onMax, on[(std::size_t) k]);
    }
    const double eOn = npSum (on2.data(), on2.size()), eHalf = npSum (half2.data(), half2.size()), eOdd = npSum (odd2.data(), odd2.size());
    r.subRatio = eOn > 0 ? eHalf / eOn : INFINITY;
    r.oddRatio = eOn > 0 ? eOdd / eOn : 0.0;
    r.explained = explainedBy (P, f0);
    r.explainedHalf = explainedBy (P, f0 / 2.0);
    r.explainedDouble = explainedBy (P, 2.0 * f0);

    // Octave stack among strong partials (>= -30 dB).
    std::vector<double> fs, ms;
    const double strong = std::pow (10.0, -30.0 / 20.0);
    for (std::size_t i = 0; i < P.f.size(); ++i)
        if (P.a[i] >= strong) { fs.push_back (P.f[i]); ms.push_back (P.a[i]); }
    if (fs.size() >= 3)
    {
        const auto lowIt = std::min_element (fs.begin(), fs.end());
        const double flow = *lowIt;
        bool allOctaves = true;
        for (double f : fs)
        {
            const double j = std::log2 (f / flow);
            if (std::abs (j - std::nearbyint (j)) * 1200.0 > 30.0) { allOctaves = false; break; }
        }
        const double lowMag = ms[(std::size_t) (lowIt - fs.begin())];
        r.octaveStack = allOctaves && lowMag < *std::max_element (ms.begin(), ms.end()) * 0.5;
    }
    r.subOctaveDb = half[0] > 0 && onMax > 0 ? 20.0 * std::log10 (half[0] / onMax) : -INFINITY;

    r.verdict = "consistent";
    r.shiftSemitones = 0;
    if (r.octaveStack) { r.verdict = "ambiguous"; r.shiftSemitones.reset(); }
    else if (r.subRatio >= subRatioMin && r.explainedHalf >= 0.9 && f0 / 2.0 >= fminGuard * 0.5) { r.verdict = "suspect_high"; r.shiftSemitones = -12; }
    else if (r.explained < 0.8) { r.verdict = "inconsistent"; r.shiftSemitones.reset(); }
    else if (r.oddRatio <= oddRatioMax && r.explainedDouble >= 0.8) { r.verdict = "suspect_low"; r.shiftSemitones = 12; }
    else if (weakFundamentalDb <= r.subOctaveDb && r.explainedHalf >= 0.9) { r.verdict = "weak_fundamental"; r.shiftSemitones.reset(); }
    return r;
}

} // namespace sv::analysis::ml
