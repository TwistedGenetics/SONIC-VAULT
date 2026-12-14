#pragma once
// EVALUATION INSTRUMENT for spike S-5: onset detection, method tg.eval.onset/1. Test tree only.
// It shares no code with the product (no sv_dsp; the product's detector is tg.onset.flux/1, a spectral
// flux): this one is a plain energy-rise detector, so a change to the product's slicing can never change
// the S-5 transient measures. Lead decision E-103: production DSP is never its own reference. Any change
// to the definition below makes tg.eval.onset/2, and results of different versions are not compared.
//
// Definition, for a mono signal x[0, N) at sample rate fs:
//  - Hop H = round(0.0015 fs) samples (66 at 44.1 kHz), window W = 4 H (about 6 ms), rectangular.
//    Frames j = 0 .. J-1 with j H + W <= N.
//  - Frame level L[j] = 10 log10(P[j] + 1e-12), P[j] = mean of x[n]^2 over n in [j H, j H + W).
//  - Rise D[j] = L[j] - L[j - 4] (the frame against the window just before it, no overlap), for j >= 4.
//  - Frame j is an onset candidate when all of these hold:
//      D[j] >= 10 dB;  L[j] >= Lmax - 50 dB (Lmax = the largest L);
//      D[j] > D[i] for j - 4 <= i < j, and D[j] >= D[i] for j < i <= j + 4 (a local maximum; on a tie
//      the earliest frame wins; only frames i >= 4 and i < J are compared).
//  - Candidates are taken in time order; one that starts less than round(0.030 fs) samples after the
//    last accepted onset's frame start is dropped (the first of two close rises is kept).
//  - Onset time: within the accepted frame [j H, j H + W), the first sample whose magnitude is at least
//    0.1 times the frame's largest magnitude. Times are whole samples.
// Checked against analytic signals (test_stretch_eval.cpp) and against an independent NumPy
// implementation of this definition (tools/check_onsets.py).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace svtest::eval::onset {

inline constexpr const char* method = "tg.eval.onset/1";
inline constexpr double riseDb = 10.0, floorRangeDb = 50.0, minIntervalSeconds = 0.030, refineFraction = 0.1;

inline std::int64_t hopOf (double sampleRate) { return std::max<std::int64_t> (1, std::llround (0.0015 * sampleRate)); }

/** Frame levels L[j] in dB (exposed for the instrument's own tests). */
inline std::vector<double> frameLevels (const std::vector<double>& x, double sampleRate)
{
    const std::int64_t h = hopOf (sampleRate), w = 4 * h, n = (std::int64_t) x.size();
    std::vector<double> levels;
    for (std::int64_t start = 0; start + w <= n; start += h)
    {
        double sum = 0;
        for (std::int64_t i = start; i < start + w; ++i) sum += x[(std::size_t) i] * x[(std::size_t) i];
        levels.push_back (10 * std::log10 (sum / (double) w + 1e-12));
    }
    return levels;
}

/** tg.eval.onset/1: onset times (samples), ascending. */
inline std::vector<std::int64_t> detect (const std::vector<double>& x, double sampleRate)
{
    const std::int64_t h = hopOf (sampleRate), w = 4 * h;
    const auto level = frameLevels (x, sampleRate);
    const auto frames = (std::int64_t) level.size();
    std::vector<std::int64_t> onsets;
    if (frames <= 4) return onsets;
    const double top = *std::max_element (level.begin(), level.end());
    std::vector<double> rise ((std::size_t) frames, 0.0);
    for (std::int64_t j = 4; j < frames; ++j) rise[(std::size_t) j] = level[(std::size_t) j] - level[(std::size_t) (j - 4)];
    const std::int64_t minInterval = std::llround (minIntervalSeconds * sampleRate);
    std::int64_t lastStart = -1;
    for (std::int64_t j = 4; j < frames; ++j)
    {
        const double d = rise[(std::size_t) j];
        if (d < riseDb || level[(std::size_t) j] < top - floorRangeDb) continue;
        bool peak = true;
        for (std::int64_t i = std::max<std::int64_t> (4, j - 4); i < j && peak; ++i) peak = d > rise[(std::size_t) i];
        for (std::int64_t i = j + 1; i <= std::min (frames - 1, j + 4) && peak; ++i) peak = d >= rise[(std::size_t) i];
        if (! peak) continue;
        if (lastStart >= 0 && j * h - lastStart < minInterval) continue;
        lastStart = j * h;
        double biggest = 0;
        for (std::int64_t i = j * h; i < j * h + w; ++i) biggest = std::max (biggest, std::abs (x[(std::size_t) i]));
        std::int64_t at = j * h;
        while (std::abs (x[(std::size_t) at]) < refineFraction * biggest) ++at;
        onsets.push_back (at);
    }
    return onsets;
}

} // namespace svtest::eval::onset
