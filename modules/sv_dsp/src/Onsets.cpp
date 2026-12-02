#include "sv/dsp/Onsets.h"
#include <algorithm>
#include <cmath>
#include <complex>

namespace sv::dsp {

namespace {
// Chosen on the tuning set (BreakGenerator.h set 1); see docs/research/editor/SLICING-EVALUATION.md.
constexpr double kMeanFactor = 0.8, kDeltaBase = 0.04, kDeltaSlope = 0.04, kMeanMs = 50, kMinNewEnergy = 1.3;

// In-place iterative radix-2 FFT (size a power of two). Tables made once per call of detectOnsets.
struct Fft
{
    int n = 0;
    std::vector<int> rev;
    std::vector<std::complex<double>> tw;
    explicit Fft (int size) : n (size), rev ((std::size_t) size), tw ((std::size_t) size / 2)
    {
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(std::size_t) i] = r;
        }
        const double pi = 3.14159265358979323846;
        for (int k = 0; k < n / 2; ++k) tw[(std::size_t) k] = std::polar (1.0, -2.0 * pi * k / n);
    }
    void run (std::vector<std::complex<double>>& a) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[(std::size_t) i]) std::swap (a[(std::size_t) i], a[(std::size_t) rev[(std::size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto t = a[(std::size_t) (i + k + half)] * tw[(std::size_t) (k * step)];
                    a[(std::size_t) (i + k + half)] = a[(std::size_t) (i + k)] - t;
                    a[(std::size_t) (i + k)] += t;
                }
        }
    }
};

} // namespace

std::vector<Onset> detectOnsets (const PlanarView& v, double rate, const OnsetParams& p)
{
    std::vector<Onset> out;
    const std::int64_t n = v.frames;
    if (n <= 0 || v.numChannels <= 0 || rate <= 0) return out;
    std::vector<double> x ((std::size_t) n, 0.0);
    for (int c = 0; c < v.numChannels; ++c)
        for (std::int64_t i = 0; i < n; ++i) x[(std::size_t) i] += (double) v.channels[c][i] / v.numChannels;

    // ---- 2-4: STFT, log magnitudes, flux
    const int N = rate > 64000 ? 2048 : 1024, H = N / 16, bins = N / 2, lag = 2;
    const double pi = 3.14159265358979323846, gamma = 4000.0 / N;
    std::vector<double> win ((std::size_t) N);
    for (int i = 0; i < N; ++i) win[(std::size_t) i] = 0.5 - 0.5 * std::cos (2 * pi * i / N);
    const Fft fft (N);
    const auto frames = (std::int64_t) (n / H + 1);
    // only the last lag + 1 spectra are kept (memory independent of length)
    std::vector<std::vector<double>> ring ((std::size_t) lag + 1, std::vector<double> ((std::size_t) bins + 2, 0.0));
    std::vector<std::complex<double>> buf ((std::size_t) N);
    // three bands (below 150 Hz, 150 Hz - 2 kHz, above 2 kHz), each normalised by its own maximum, so a
    // kick (a few low bins) counts as much as a snare or a hat (hundreds of bins)
    const double binHz = rate / N;
    const int lowTop = std::max (1, (int) (150.0 / binHz)), midTop = std::max (lowTop + 1, (int) (2000.0 / binHz));
    std::vector<double> band[3];
    for (auto& b : band) b.assign ((std::size_t) frames, 0.0);
    for (std::int64_t f = 0; f < frames; ++f)
    {
        const std::int64_t s0 = f * H - N / 2;
        for (int i = 0; i < N; ++i)
        {
            const std::int64_t s = s0 + i;
            buf[(std::size_t) i] = { s >= 0 && s < n ? x[(std::size_t) s] * win[(std::size_t) i] : 0.0, 0.0 };
        }
        fft.run (buf);
        auto& cur = ring[(std::size_t) (f % (lag + 1))];
        for (int k = 1; k <= bins; ++k) cur[(std::size_t) k] = std::log1p (gamma * std::abs (buf[(std::size_t) k]));
        if (f < lag) continue;
        const auto& ref = ring[(std::size_t) ((f - lag) % (lag + 1))];
        for (int k = 1; k <= bins; ++k)
        {
            const double r = std::max ({ ref[(std::size_t) k - 1], ref[(std::size_t) k], ref[(std::size_t) k + 1] });
            band[k <= lowTop ? 0 : k <= midTop ? 1 : 2][(std::size_t) f] += std::max (0.0, cur[(std::size_t) k] - r);
        }
    }
    std::vector<double> flux ((std::size_t) frames, 0.0);
    for (auto& b : band)
    {
        const double m = *std::max_element (b.begin(), b.end());
        if (m > 0) for (std::int64_t f = 0; f < frames; ++f) flux[(std::size_t) f] += b[(std::size_t) f] / m;
    }
    const double maxFlux = *std::max_element (flux.begin(), flux.end());
    if (maxFlux <= 0) return out;

    // ---- 5: peaks
    const auto halfGap = (std::int64_t) std::max (1.0, p.minGapMs / 2000.0 * rate / H);
    const auto meanSpan = (std::int64_t) std::max (1.0, kMeanMs / 1000.0 * rate / H);
    const double delta = std::clamp (kDeltaBase - kDeltaSlope * p.sensitivity, 0.005, 0.5);
    std::vector<double> prefix ((std::size_t) frames + 1, 0.0);
    for (std::int64_t f = 0; f < frames; ++f) prefix[(std::size_t) f + 1] = prefix[(std::size_t) f] + flux[(std::size_t) f];
    std::vector<std::int64_t> peaks;
    for (std::int64_t f = 0; f < frames; ++f)
    {
        const std::int64_t a = std::max<std::int64_t> (0, f - halfGap), b = std::min<std::int64_t> (frames - 1, f + halfGap);
        bool isMax = true;
        for (std::int64_t g = a; g <= b && isMax; ++g)
            if (flux[(std::size_t) g] > flux[(std::size_t) f] || (flux[(std::size_t) g] == flux[(std::size_t) f] && g < f)) isMax = g == f;
        if (! isMax) continue;
        const std::int64_t ma = std::max<std::int64_t> (0, f - meanSpan), mb = std::min<std::int64_t> (frames, f + meanSpan + 1);
        const double localMean = (prefix[(std::size_t) mb] - prefix[(std::size_t) ma]) / (double) (mb - ma);
        if (flux[(std::size_t) f] > kMeanFactor * localMean + delta * maxFlux) peaks.push_back (f);
    }

    // ---- 6: refine each peak to the frame where new energy starts
    // energy prefix sums in two bands: x^2 (dominated by lows: kicks) and (x[n] - x[n-1])^2 (highs: snares, hats)
    std::vector<double> lowSum ((std::size_t) n + 1, 0.0), highSum ((std::size_t) n + 1, 0.0);
    for (std::int64_t i = 0; i < n; ++i)
    {
        const double d = i > 0 ? x[(std::size_t) i] - x[(std::size_t) i - 1] : 0.0;
        lowSum[(std::size_t) i + 1] = lowSum[(std::size_t) i] + x[(std::size_t) i] * x[(std::size_t) i];
        highSum[(std::size_t) i + 1] = highSum[(std::size_t) i] + d * d;
    }
    const auto w = (std::int64_t) std::max (8.0, 0.001 * rate);
    auto energy = [&] (const std::vector<double>& ps, std::int64_t a, std::int64_t b)
    {
        a = std::clamp<std::int64_t> (a, 0, n); b = std::clamp<std::int64_t> (b, 0, n);
        return ps[(std::size_t) b] - ps[(std::size_t) a];
    };
    // new energy in one band: the next 1 ms against the loudest 0.5 ms in the 15 ms before (so the cycles
    // of a sounding kick or the tail of a hit never look new)
    auto newEnergy = [&] (const std::vector<double>& ps, std::int64_t i, std::int64_t lookBack, std::int64_t half)
    {
        double before = 0;
        for (std::int64_t j = i - lookBack; j < i; j += half) before = std::max (before, 2 * energy (ps, j, j + half));
        const double floor = 1e-10 * (double) w + 1e-6 * energy (ps, 0, n) / (double) n * (double) w;
        return energy (ps, i, i + w) / (before + floor);
    };
    const auto minGap = (std::int64_t) (p.minGapMs / 1000.0 * rate);
    const auto lookBack = (std::int64_t) (0.015 * rate), half = std::max<std::int64_t> (1, w / 2);
    for (auto f : peaks)
    {
        const std::int64_t c = f * H;
        const std::int64_t a = std::max<std::int64_t> (1, c - 3 * N / 4), b = std::min<std::int64_t> (n - 1, c + N);
        std::int64_t best = std::clamp<std::int64_t> (c, 0, n - 1);
        double bestScore = -1;
        for (std::int64_t i = a; i <= b; ++i)
        {
            const double score = std::max (newEnergy (lowSum, i, lookBack, half), newEnergy (highSum, i, lookBack, half));
            if (score > bestScore) { bestScore = score; best = i; }
        }
        if (bestScore < kMinNewEnergy) continue;                            // nothing new: a flux bump in a decay
        if (! out.empty() && best - out.back().frame < minGap) continue;   // one hit: keep the earlier
        out.push_back ({ best, flux[(std::size_t) f] / maxFlux });
    }
    return out;
}

std::int64_t snapBackToZeroCrossing (const PlanarView& v, std::int64_t frame, std::int64_t maxBack, Slope slope)
{
    for (std::int64_t d = 0; d <= maxBack; ++d)
        if (isZeroCrossing (v, frame - d, slope)) return frame - d;
    return frame;
}

} // namespace sv::dsp
