// Partials shared by Stream D's pitch methods (port of pitch.partials, _near, explained). Stream D.
#include "sv/analysis/ml_Partials.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace sv::analysis::ml {

namespace {
Partials computePartials (const std::vector<double>& seg, double sr);
}

Partials partialsOf (const std::vector<double>& seg, double sr)
{
    // root-note analyses the same settled-run audio three times (polyphony, octave check, refinement). The last
    // result is kept per thread and returned again for an input equal bit for bit (and the same rate), so it is the
    // same result; anything else is computed (D-51 cost item: no result changes).
    struct Last { std::vector<double> seg; double sr = 0; Partials P; bool valid = false; };
    thread_local Last last;
    const bool same = last.valid && last.seg.size() == seg.size() && std::memcmp (&last.sr, &sr, sizeof sr) == 0
                      && (seg.empty() || std::memcmp (last.seg.data(), seg.data(), seg.size() * sizeof (double)) == 0);
    if (same) return last.P;
    Partials P = computePartials (seg, sr);
    last.seg = seg;
    last.sr = sr;
    last.P = P;
    last.valid = true;
    return P;
}

namespace {
Partials computePartials (const std::vector<double>& seg, double sr)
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
} // namespace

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

namespace {
double explainedWith (const Partials& P, double f0, double factor)
{
    if (P.f.empty() || f0 <= 0) return 0.0;
    std::vector<double> e (P.f.size()), eOk;
    for (std::size_t i = 0; i < P.f.size(); ++i)
    {
        const double h = std::max (std::nearbyint (P.f[i] / f0), 1.0);
        const double tol = std::max (h * f0 * factor, 0.75 * P.resolutionHz);
        e[i] = P.a[i] * P.a[i];
        if (std::abs (P.f[i] - h * f0) <= tol) eOk.push_back (e[i]);
    }
    return npSum (eOk.data(), eOk.size()) / npSum (e.data(), e.size());
}
} // namespace

double explainedBy (const Partials& P, double f0) { return explainedWith (P, f0, centsFactor30()); }

double explainedBy (const Partials& P, double f0, double cents)
{
    return explainedWith (P, f0, std::pow (2.0, cents / 1200.0) - 1.0);
}

double spectralFlatness (const std::vector<double>& seg, double sr)
{
    const std::size_t n = seg.size();
    const std::size_t nfft = std::max<std::size_t> (std::size_t (1) << 15, std::size_t (1) << (std::size_t) std::ceil (std::log2 ((double) n * 4)));
    const auto w = hann (n);
    std::vector<double> xw (n);
    for (std::size_t i = 0; i < n; ++i) xw[i] = seg[i] * w[i];
    const auto mag = rfftMagnitude (xw, nfft);
    const double binHz = rfftBinHz (nfft, sr), hi = std::min (5000.0, 0.45 * sr);
    std::vector<double> p, lp;
    for (std::size_t k = 0; k < mag.size(); ++k)
    {
        const double f = (double) k * binHz;
        if (f >= 20.0 && f <= hi) { p.push_back (mag[k] * mag[k] + 1e-30); lp.push_back (std::log (p.back())); }
    }
    if (p.empty()) return 0.0;
    const double meanLog = npSum (lp.data(), lp.size()) / (double) lp.size();
    return std::exp (meanLog) / (npSum (p.data(), p.size()) / (double) p.size());
}

double seriesCentre (const Partials& P)
{
    if (P.f.empty()) return -1.0;
    double top = 0;
    for (double a : P.a) top = std::max (top, a);
    const double thr = top * std::pow (10.0, -20.0 / 20.0);
    double lo = -1.0;
    for (std::size_t i = 0; i < P.f.size(); ++i)
        if (P.f[i] >= 25.0 && P.a[i] >= thr && (lo < 0 || P.f[i] < lo)) lo = P.f[i];
    if (lo < 0) return -1.0;
    const double hi = lo * std::pow (2.0, 120.0 / 1200.0);
    std::vector<double> w, wl;
    for (std::size_t i = 0; i < P.f.size(); ++i)
        if (P.f[i] >= lo && P.f[i] <= hi)
        {
            w.push_back (P.a[i] * P.a[i]);
            wl.push_back (w.back() * std::log (P.f[i]));
        }
    return std::exp (npSum (wl.data(), wl.size()) / npSum (w.data(), w.size()));
}

} // namespace sv::analysis::ml
