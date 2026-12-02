// Octave check: port of octave-check/0.2.0-proto. Stream D, phase-4/ai-dsp. Mirrors pitch.partials, _near,
// explained and octave_check in prototypes/ai-dsp/svproto/pitch.py.
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace sv::analysis::ml {

namespace {
constexpr double subRatioMin = 0.1, oddRatioMax = 0.05, weakFundamentalDb = -30.0, fminGuard = 30.0;

struct Partials { std::vector<double> f, a; double resolutionHz = 0; };

Partials partialsOf (const std::vector<double>& seg, double sr)
{
    Partials P;
    const std::size_t n = seg.size();
    P.resolutionHz = sr / (double) n;
    std::size_t nfft = std::max<std::size_t> (std::size_t (1) << 15, std::size_t (1) << (std::size_t) std::ceil (std::log2 ((double) n * 4)));
    const auto w = hann (n);
    std::vector<double> xw (n);
    for (std::size_t i = 0; i < n; ++i) xw[i] = seg[i] * w[i];
    const auto mag = rfftMagnitude (xw, nfft);
    const auto pk = peaks (mag.data(), mag.size(), rfftBinHz (nfft, sr), -40.0, 20.0, std::min (5000.0, 0.45 * sr));
    if (pk.empty()) return P;
    double top = 0;
    for (const auto& p : pk) top = std::max (top, p.mag);
    for (const auto& p : pk) { P.f.push_back (p.hz); P.a.push_back (p.mag / top); }
    P.resolutionHz = 2.0 * sr / (double) n;
    return P;
}

const double centsFactor = std::pow (2.0, 30.0 / 1200.0) - 1.0;

double nearMag (const Partials& P, double target)
{
    if (target <= 0 || P.f.empty()) return 0.0;
    const double tol = std::max (target * centsFactor, 0.75 * P.resolutionHz);
    double m = 0;
    bool any = false;
    for (std::size_t i = 0; i < P.f.size(); ++i)
        if (std::abs (P.f[i] - target) <= tol) { m = any ? std::max (m, P.a[i]) : P.a[i]; any = true; }
    return any ? m : 0.0;
}

double explainedBy (const Partials& P, double f0)
{
    if (P.f.empty() || f0 <= 0) return 0.0;
    double ok = 0, all = 0;
    for (std::size_t i = 0; i < P.f.size(); ++i)
    {
        const double h = std::max (std::nearbyint (P.f[i] / f0), 1.0);
        const double tol = std::max (h * f0 * centsFactor, 0.75 * P.resolutionHz);
        const double e = P.a[i] * P.a[i];
        all += e;
        if (std::abs (P.f[i] - h * f0) <= tol) ok += e;
    }
    return ok / all;
}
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
        on[(std::size_t) k - 1] = nearMag (P, k * f0);
        half[(std::size_t) k - 1] = nearMag (P, (k - 0.5) * f0);
    }
    double eOn = 0, eHalf = 0, eOdd = 0, onMax = 0;
    for (int k = 0; k < K; ++k)
    {
        eOn += on[(std::size_t) k] * on[(std::size_t) k];
        eHalf += half[(std::size_t) k] * half[(std::size_t) k];
        if (k % 2 == 0) eOdd += on[(std::size_t) k] * on[(std::size_t) k];
        onMax = std::max (onMax, on[(std::size_t) k]);
    }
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
