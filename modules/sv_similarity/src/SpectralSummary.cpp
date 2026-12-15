#include "sv/similarity/SpectralSummary.h"

#include "Fft.h"
#include "sv/similarity/Fingerprint.h"   // limitDenominator, resamplePoly (the same design as scipy)

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sv::similarity {

namespace {

using S = SpectralSummary;

double mel (double f) { return 2595.0 * std::log10 (1.0 + f / 700.0); }
double imel (double m) { return 700.0 * (std::pow (10.0, m / 2595.0) - 1.0); }

std::vector<double> analysisSignal (const double* mono, std::int64_t n, int sampleRate)
{
    const auto limit = (std::int64_t) std::llround (S::maxSeconds * (double) sampleRate);
    std::vector<double> y (mono, mono + std::max<std::int64_t> (0, std::min (n, limit)));
    if (sampleRate != S::analysisRate)
    {
        const auto [up, down] = limitDenominator (S::analysisRate, sampleRate, 4000);
        y = resamplePoly (y, up, down);
    }
    return y;
}

} // namespace

namespace spectral {

std::vector<double> melBank()
{
    constexpr int bins = S::nFft / 2 + 1;
    // numpy.fft.rfftfreq(n, d): arange(0, n // 2 + 1) * (1.0 / (n * d)), d = 1.0 / sr
    const double d = 1.0 / (double) S::analysisRate;
    const double val = 1.0 / ((double) S::nFft * d);
    std::vector<double> freqs ((std::size_t) bins);
    for (int k = 0; k < bins; ++k)
        freqs[(std::size_t) k] = (double) k * val;
    // numpy.linspace(mel(fmin), mel(fmax), bands + 2): i * step + start, the last point exactly stop
    const double start = mel (S::fmin), stop = mel (S::fmax);
    const int num = S::bands + 2;
    const double step = (stop - start) / (double) (num - 1);
    std::vector<double> edges ((std::size_t) num);
    for (int i = 0; i < num; ++i)
        edges[(std::size_t) i] = imel (i == num - 1 ? stop : (double) i * step + start);
    std::vector<double> fb ((std::size_t) S::bands * bins, 0.0);
    for (int b = 0; b < S::bands; ++b)
    {
        const double lo = edges[(std::size_t) b], mid = edges[(std::size_t) b + 1], hi = edges[(std::size_t) b + 2];
        double sum = 0.0;
        for (int k = 0; k < bins; ++k)
        {
            const double f = freqs[(std::size_t) k];
            const double v = std::max (0.0, std::min ((f - lo) / std::max (mid - lo, 1e-9), (hi - f) / std::max (hi - mid, 1e-9)));
            fb[(std::size_t) b * bins + (std::size_t) k] = v;
            sum += v;
        }
        if (sum == 0.0)
        {
            int best = 0;
            for (int k = 1; k < bins; ++k)   // numpy.argmin: the first of equal minima
                if (std::abs (freqs[(std::size_t) k] - mid) < std::abs (freqs[(std::size_t) best] - mid))
                    best = k;
            fb[(std::size_t) b * bins + (std::size_t) best] = 1.0;
        }
    }
    return fb;
}

std::vector<double> bandPowers (const std::vector<double>& y, int& frames)
{
    constexpr int bins = S::nFft / 2 + 1;
    const std::size_t half = (std::size_t) S::nFft / 2;
    std::vector<double> padded (y.size() + 2 * half, 0.0);
    std::copy (y.begin(), y.end(), padded.begin() + (std::ptrdiff_t) half);
    if (padded.size() < (std::size_t) S::nFft)
        padded.resize ((std::size_t) S::nFft, 0.0);
    frames = (int) ((padded.size() - (std::size_t) S::nFft) / (std::size_t) S::hop) + 1;

    // numpy.hanning(M): 0.5 + 0.5 cos(pi n / (M - 1)), n = 1 - M, 3 - M, ..., M - 1.
    std::vector<double> window ((std::size_t) S::nFft);
    for (int k = 0; k < S::nFft; ++k)
        window[(std::size_t) k] = 0.5 + 0.5 * std::cos (std::numbers::pi * (double) (1 - S::nFft + 2 * k) / (double) (S::nFft - 1));
    std::vector<double> wr, wi;
    detail::twiddles ((std::size_t) S::nFft, wr, wi);
    const auto rev = detail::bitReversal ((std::size_t) S::nFft);
    const auto fb = melBank();

    std::vector<double> E ((std::size_t) frames * S::bands, 0.0);
    std::vector<double> re ((std::size_t) S::nFft), im ((std::size_t) S::nFft), power ((std::size_t) bins);
    for (int f = 0; f < frames; ++f)
    {
        const double* src = padded.data() + (std::size_t) f * (std::size_t) S::hop;
        for (int k = 0; k < S::nFft; ++k)
        {
            re[(std::size_t) k] = src[k] * window[(std::size_t) k];
            im[(std::size_t) k] = 0.0;
        }
        detail::fft (re.data(), im.data(), (std::size_t) S::nFft, wr.data(), wi.data(), rev);
        for (int k = 0; k < bins; ++k)
            power[(std::size_t) k] = re[(std::size_t) k] * re[(std::size_t) k] + im[(std::size_t) k] * im[(std::size_t) k];
        for (int b = 0; b < S::bands; ++b)
        {
            const double* w = fb.data() + (std::size_t) b * bins;
            double s = 0.0;
            for (int k = 0; k < bins; ++k)
                s += power[(std::size_t) k] * w[k];
            E[(std::size_t) f * S::bands + (std::size_t) b] = s;
        }
    }
    return E;
}

} // namespace spectral

std::vector<float> spectralSummaryMono (const double* mono, std::int64_t n, int sampleRate)
{
    if (mono == nullptr || n <= 0 || sampleRate <= 0)
        return {};
    const auto y = analysisSignal (mono, n, sampleRate);
    int frames = 0;
    const auto E = spectral::bandPowers (y, frames);
    if (E.empty())
        return {};
    const double peak = *std::max_element (E.begin(), E.end());
    if (! (peak > 0.0))
        return {};
    const double floor = peak * S::floorRatio;
    std::vector<double> total ((std::size_t) frames, 0.0);
    for (int f = 0; f < frames; ++f)
        for (int b = 0; b < S::bands; ++b)
            total[(std::size_t) f] += E[(std::size_t) f * S::bands + (std::size_t) b];
    const double loudest = *std::max_element (total.begin(), total.end());
    const double need = loudest * std::pow (10.0, -3.0);
    std::vector<double> mu ((std::size_t) S::bands, 0.0), sd ((std::size_t) S::bands, 0.0);
    std::vector<int> loud;
    for (int f = 0; f < frames; ++f)
        if (total[(std::size_t) f] >= need)
            loud.push_back (f);
    if (loud.empty())
        return {};
    auto level = [&] (int f, int b) { return 10.0 * std::log10 (std::max (E[(std::size_t) f * S::bands + (std::size_t) b], floor)); };
    for (int f : loud)
        for (int b = 0; b < S::bands; ++b)
            mu[(std::size_t) b] += level (f, b);
    for (auto& m : mu)
        m /= (double) loud.size();
    for (int f : loud)
        for (int b = 0; b < S::bands; ++b)
        {
            const double dlt = level (f, b) - mu[(std::size_t) b];
            sd[(std::size_t) b] += dlt * dlt;
        }
    for (auto& s : sd)
        s = std::sqrt (s / (double) loud.size());
    double meanMu = 0.0;
    for (double m : mu)
        meanMu += m;
    meanMu /= (double) S::bands;
    std::vector<double> v;
    v.reserve ((std::size_t) S::dimension);
    for (double m : mu)
        v.push_back (m - meanMu);
    v.insert (v.end(), sd.begin(), sd.end());
    double norm = 0.0;
    for (double x : v)
        norm += x * x;
    norm = std::sqrt (norm);
    if (! (norm > 0.0) || ! std::isfinite (norm))
        return {};
    std::vector<float> out (v.size());
    for (std::size_t i = 0; i < v.size(); ++i)
        out[i] = (float) (v[i] / norm);
    return out;
}

} // namespace sv::similarity
