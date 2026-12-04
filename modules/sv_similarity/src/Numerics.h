#pragma once
// Internal to sv_similarity: NumPy-equivalent helpers shared by the pitch-invariant summary
// (PitchInvariant.cpp) and the pitch-variant check (PitchVariant.cpp). Not a public header.
#include "Fft.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <vector>

namespace sv::similarity::detail {

/** numpy.interp for increasing xp (values outside the range take the end values). */
inline double interp (double x, const std::vector<double>& xp, const std::vector<double>& fp)
{
    const std::size_t n = xp.size();
    if (x >= xp[n - 1])
        return fp[n - 1];
    if (x <= xp[0])
        return fp[0];
    const std::size_t j = (std::size_t) (std::upper_bound (xp.begin(), xp.end(), x) - xp.begin()) - 1;   // xp[j] <= x < xp[j + 1]
    const double slope = (fp[j + 1] - fp[j]) / (xp[j + 1] - xp[j]);
    return slope * (x - xp[j]) + fp[j];
}

/** Whole-signal power spectrum averaged into log-frequency bands (stepsPerOctave from fmin, up to fmax), in
    dB relative to the loudest band, clamped at -clampDb: pitch_variants.log_spectrum and
    pitch_invariant.log_spectrum (Hann window, zero-padding to max(2^15, the next power of two),
    trapezoid integration of |X|^2 over frequency, linear interpolation at the band edges). */
inline std::vector<double> logBandSpectrum (const std::vector<float>& y, double rate, double fmin, double fmax, int stepsPerOctave, double clampDb)
{
    const std::size_t len = y.size();
    std::size_t n = 1;
    while (n < std::max<std::size_t> (len, 2))
        n <<= 1;
    n = std::max<std::size_t> (n, std::size_t { 1 } << 15);

    // np.hanning(M): 0.5 + 0.5 cos(pi k / (M - 1)), k = 1 - M, 3 - M, ..., M - 1; [1.0] for M = 1.
    std::vector<double> re (n, 0.0), im (n, 0.0);
    for (std::size_t k = 0; k < len; ++k)
    {
        const double w = len == 1 ? 1.0
                                  : 0.5 + 0.5 * std::cos (std::numbers::pi * (double) (2 * (std::int64_t) k + 1 - (std::int64_t) len) / (double) (len - 1));
        re[k] = (double) y[k] * w;
    }
    std::vector<double> wr, wi;
    twiddles (n, wr, wi);
    fft (re.data(), im.data(), n, wr.data(), wi.data(), bitReversal (n));

    const std::size_t bins = n / 2 + 1;
    const double val = 1.0 / ((double) n * (1.0 / rate));                         // np.fft.rfftfreq
    std::vector<double> f (bins), C (bins, 0.0), P (bins);
    for (std::size_t k = 0; k < bins; ++k)
    {
        f[k] = (double) k * val;
        const double a = std::hypot (re[k], im[k]);
        P[k] = a * a;
    }
    for (std::size_t k = 1; k < bins; ++k)                                       // cumulative trapezoids
        C[k] = C[k - 1] + (P[k] + P[k - 1]) * 0.5 * (f[k] - f[k - 1]);

    const int K = (int) std::floor (std::log2 (fmax / fmin) * stepsPerOctave) + 1;
    const double e = std::pow (2.0, 0.5 / stepsPerOctave);
    std::vector<double> band ((std::size_t) K);
    double peak = 0.0;
    for (int i = 0; i < K; ++i)
    {
        const double g = fmin * std::pow (2.0, (double) i / (double) stepsPerOctave);
        const double hi = g * e, lo = g / e;
        band[(std::size_t) i] = (interp (hi, f, C) - interp (lo, f, C)) / (hi - lo);
        peak = i == 0 ? band[0] : std::max (peak, band[(std::size_t) i]);
    }
    std::vector<double> L ((std::size_t) K, -clampDb);
    if (peak <= 0.0)
        return L;
    for (int i = 0; i < K; ++i)
        L[(std::size_t) i] = std::max (10.0 * std::log10 (std::max (band[(std::size_t) i], peak * 1e-12) / peak), -clampDb);
    return L;
}

} // namespace sv::similarity::detail
