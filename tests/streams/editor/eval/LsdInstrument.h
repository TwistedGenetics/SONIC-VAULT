#pragma once
// EVALUATION INSTRUMENT for spike S-5: log-spectral distance, method tg.eval.lsd/1. Test tree only.
// It shares no code with the product (no sv_dsp: own FFT, window and band layout), so a change to the
// product's spectrum display can never change this metric. Lead decision E-103: production DSP is
// never its own reference. Any change to the definition below makes tg.eval.lsd/2, and results of
// different versions are not compared.
//
// Definition:
//  - Power spectrum (Welch): FFT size N = 16384; periodic Hann window w[n] = 0.5 - 0.5 cos(2 pi n / N);
//    hop N/2; every full frame starting at frame 0 (a frame that would run past the end is not used;
//    no padding); per frame |X[k]|^2, averaged over the frames; no detrending.
//  - Bands: one-third octave, base 10 (IEC 61260-1 centres fc = 1000 * 10^(m/10), m = -13 .. +12, that is
//    50.1 Hz .. 15.85 kHz), edges fc * 10^(-1/20) and fc * 10^(+1/20). A bin belongs to the band whose
//    [lower edge, upper edge) holds its centre frequency k fs / N, so no bin is counted twice.
//    Band level L = 10 log10(sum of the band's bin powers). Constant scale factors cancel in the
//    difference, so none is applied.
//  - Bands compared: those whose input level is within 60 dB of the input's loudest band.
//  - LSD = mean over the compared bands of |L_out - L_in|, in dB.
// The FFT is a textbook iterative radix-2 in double with std::cos/std::sin twiddles (an evaluation
// tool; its results are not hashed). Checked against SciPy's welch (tools/check_lsd.py).
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace svtest::eval::lsd {

inline constexpr const char* method = "tg.eval.lsd/1";
inline constexpr int fftSize = 16384;
inline constexpr double rangeDb = 60.0;

inline std::vector<double> welchPower (const std::vector<double>& x)
{
    const int n = fftSize;
    const double pi = 3.14159265358979323846;
    std::vector<double> power ((std::size_t) n / 2 + 1, 0.0);
    if ((int) x.size() < n) return power;
    std::vector<int> rev ((std::size_t) n);
    int bits = 0;
    while ((1 << bits) < n) ++bits;
    for (int i = 0; i < n; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
        rev[(std::size_t) i] = r;
    }
    std::vector<std::complex<double>> tw ((std::size_t) n / 2), a ((std::size_t) n);
    for (int k = 0; k < n / 2; ++k) tw[(std::size_t) k] = { std::cos (2 * pi * k / n), -std::sin (2 * pi * k / n) };
    int frames = 0;
    for (std::size_t start = 0; start + (std::size_t) n <= x.size(); start += (std::size_t) n / 2)
    {
        for (int i = 0; i < n; ++i)
            a[(std::size_t) rev[(std::size_t) i]] = { x[start + (std::size_t) i] * (0.5 - 0.5 * std::cos (2 * pi * i / n)), 0.0 };
        for (int len = 2; len <= n; len <<= 1)
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < len / 2; ++k)
                {
                    const auto t = a[(std::size_t) (i + k + len / 2)] * tw[(std::size_t) (k * (n / len))];
                    a[(std::size_t) (i + k + len / 2)] = a[(std::size_t) (i + k)] - t;
                    a[(std::size_t) (i + k)] += t;
                }
        for (int k = 0; k <= n / 2; ++k) power[(std::size_t) k] += std::norm (a[(std::size_t) k]);
        ++frames;
    }
    for (auto& p : power) p /= frames;
    return power;
}

/** Band levels (dB) of the one-third-octave bands m = -13 .. +12; -inf for an empty band. */
inline std::vector<double> bandLevels (const std::vector<double>& x, double sampleRate)
{
    const auto power = welchPower (x);
    std::vector<double> levels;
    for (int m = -13; m <= 12; ++m)
    {
        const double fc = 1000.0 * std::pow (10.0, m / 10.0), lo = fc * std::pow (10.0, -1.0 / 20.0), hi = fc * std::pow (10.0, 1.0 / 20.0);
        double sum = 0;
        for (std::size_t k = 0; k < power.size(); ++k)
        {
            const double f = (double) k * sampleRate / fftSize;
            if (f >= lo && f < hi) sum += power[k];
        }
        levels.push_back (sum > 0 ? 10 * std::log10 (sum) : -HUGE_VAL);
    }
    return levels;
}

/** tg.eval.lsd/1 of `out` against `in`. */
inline double distance (const std::vector<double>& in, const std::vector<double>& out, double sampleRate, int* bandsCompared = nullptr)
{
    const auto li = bandLevels (in, sampleRate), lo = bandLevels (out, sampleRate);
    const double top = *std::max_element (li.begin(), li.end());
    double sum = 0;
    int n = 0;
    for (std::size_t b = 0; b < li.size(); ++b)
        if (li[b] >= top - rangeDb) { sum += std::abs (lo[b] - li[b]); ++n; }
    if (bandsCompared) *bandsCompared = n;
    return n ? sum / n : 0.0;
}

} // namespace svtest::eval::lsd
