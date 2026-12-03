// Partials shared by Stream D's pitch methods (port of pitch.partials, _near, explained). Stream D.
#include "sv/analysis/ml_Partials.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>

namespace sv::analysis::ml {

Partials partialsOf (const std::vector<double>& seg, double sr)
{
    Partials P;
    const std::size_t n = seg.size();
    P.resolutionHz = sr / (double) n;
    const std::size_t nfft = std::max<std::size_t> (std::size_t (1) << 15, std::size_t (1) << (std::size_t) std::ceil (std::log2 ((double) n * 4)));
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

double centsFactor30()
{
    static const double f = std::pow (2.0, 30.0 / 1200.0) - 1.0;
    return f;
}

double nearMagnitude (const Partials& P, double target)
{
    if (target <= 0 || P.f.empty()) return 0.0;
    const double tol = std::max (target * centsFactor30(), 0.75 * P.resolutionHz);
    double m = 0;
    bool any = false;
    for (std::size_t i = 0; i < P.f.size(); ++i)
        if (std::abs (P.f[i] - target) <= tol) { m = any ? std::max (m, P.a[i]) : P.a[i]; any = true; }
    return any ? m : 0.0;
}

double explainedBy (const Partials& P, double f0)
{
    if (P.f.empty() || f0 <= 0) return 0.0;
    std::vector<double> e (P.f.size()), eOk;
    for (std::size_t i = 0; i < P.f.size(); ++i)
    {
        const double h = std::max (std::nearbyint (P.f[i] / f0), 1.0);
        const double tol = std::max (h * f0 * centsFactor30(), 0.75 * P.resolutionHz);
        e[i] = P.a[i] * P.a[i];
        if (std::abs (P.f[i] - h * f0) <= tol) eOk.push_back (e[i]);
    }
    return npSum (eOk.data(), eOk.size()) / npSum (e.data(), e.size());
}

} // namespace sv::analysis::ml
