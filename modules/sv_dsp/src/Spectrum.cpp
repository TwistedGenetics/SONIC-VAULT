#include "sv/dsp/Spectrum.h"
#include "sv/dsp/DetMath.h"
#include <algorithm>
#include <cmath>

namespace sv::dsp {

namespace {

// Radix-2 FFT on separate real/imaginary arrays, twiddles from deterministic sin.
struct DetFft
{
    int n;
    std::vector<int> rev;
    std::vector<double> c, s, win;
    double windowPower = 0;
    explicit DetFft (int size) : n (size), rev ((std::size_t) size), c ((std::size_t) size / 2), s ((std::size_t) size / 2), win ((std::size_t) size)
    {
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(std::size_t) i] = r;
        }
        for (int k = 0; k < n / 2; ++k)
        {
            const double a = 2.0 * det::pi * (double) k / (double) n;
            s[(std::size_t) k] = -det::sinQuarter (a);
            c[(std::size_t) k] = det::sinQuarter (det::halfPi - a);   // cos(a) = sin(pi/2 - a)
        }
        for (int i = 0; i < n; ++i)
        {
            const double h = det::sinQuarter (det::pi * (double) i / (double) n);   // Hann = sin^2(pi i / N)
            win[(std::size_t) i] = h * h;
            windowPower += win[(std::size_t) i] * win[(std::size_t) i];
        }
    }
    // in: n real samples; out: |X[k]|^2 for k = 0 .. n/2
    void power (const std::vector<double>& in, std::vector<double>& re, std::vector<double>& im, std::vector<double>& out) const
    {
        for (int i = 0; i < n; ++i) { re[(std::size_t) rev[(std::size_t) i]] = in[(std::size_t) i] * win[(std::size_t) i]; im[(std::size_t) rev[(std::size_t) i]] = 0; }
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const std::size_t p = (std::size_t) (i + k), q = (std::size_t) (i + k + half), t = (std::size_t) (k * step);
                    const double vr = re[q] * c[t] - im[q] * s[t], vi = re[q] * s[t] + im[q] * c[t];
                    re[q] = re[p] - vr; im[q] = im[p] - vi;
                    re[p] += vr; im[p] += vi;
                }
        }
        for (int k = 0; k <= n / 2; ++k) out[(std::size_t) k] = re[(std::size_t) k] * re[(std::size_t) k] + im[(std::size_t) k] * im[(std::size_t) k];
    }
};

// One analysis size: its FFT, buffers, calibration, and the bands it serves with their bin weights.
struct Resolution
{
    DetFft fft;
    std::vector<double> frame, re, im, pw;
    double scale;
    struct Weighted { int bin; double weight; };
    std::vector<std::pair<std::size_t, std::vector<Weighted>>> bands;   // (band index, bins and overlap fractions)
    explicit Resolution (int n)
        : fft (n), frame ((std::size_t) n), re ((std::size_t) n), im ((std::size_t) n), pw ((std::size_t) n / 2 + 1),
          scale (4.0 / ((double) n * fft.windowPower)) {}
};

struct Analyser
{
    const PlanarView& v;
    double rate;
    SpectrumSettings st;
    std::vector<double> edges;
    std::vector<Resolution> sizes;      // ascending FFT size
    std::int64_t ffts = 0;
    Analyser (const PlanarView& pv, double r, const SpectrumSettings& s) : v (pv), rate (r), st (s)
    {
        const int bands = std::max (1, st.bands);
        const int base = std::clamp (st.fftSize, 64, 32768), top = std::clamp (st.maxFftSize, base, 32768);
        const double nyq = rate / 2, lo = std::clamp (st.minHz, 1.0, nyq / 2);
        const double span = det::log (nyq / lo);
        edges.resize ((std::size_t) bands + 1);
        for (int b = 0; b <= bands; ++b) edges[(std::size_t) b] = lo * det::exp (span * (double) b / (double) bands);
        for (int b = 0; b < bands; ++b)
        {
            const double blo = edges[(std::size_t) b], bhi = edges[(std::size_t) b + 1];
            // the smallest size (>= base) at which the band spans minBinsPerBand bins, up to the cap
            int n = base;
            while (n < top && (bhi - blo) < st.minBinsPerBand * rate / n) n *= 2;
            auto it = std::find_if (sizes.begin(), sizes.end(), [&] (const Resolution& z) { return z.fft.n == n; });
            if (it == sizes.end())
            {
                sizes.emplace_back (n);
                std::sort (sizes.begin(), sizes.end(), [] (const Resolution& x, const Resolution& y) { return x.fft.n < y.fft.n; });
                it = std::find_if (sizes.begin(), sizes.end(), [&] (const Resolution& z) { return z.fft.n == n; });
            }
            // bin k covers [(k - 1/2), (k + 1/2)) * binHz; its power is shared by overlap, so nothing is counted twice
            const double binHz = rate / n;
            std::vector<Resolution::Weighted> w;
            const int k0 = std::max (0, (int) std::floor (blo / binHz - 0.5)), k1 = std::min (n / 2, (int) std::ceil (bhi / binHz + 0.5));
            for (int k = k0; k <= k1; ++k)
            {
                const double overlap = std::min (bhi, (k + 0.5) * binHz) - std::max (blo, (k - 0.5) * binHz);
                if (overlap > 0) w.push_back ({ k, overlap / binHz });
            }
            it->bands.emplace_back ((std::size_t) b, std::move (w));
        }
    }
    std::size_t bandCount() const { return edges.size() - 1; }
    // band powers (linear, calibrated) of the frames centred on `centre`, one FFT per size; a size takes
    // a frame only when `take` says so (so the slower sizes can be sampled less often)
    template <typename Take>
    void bandsAt (std::int64_t centre, std::vector<double>& out, Take take)
    {
        for (std::size_t z = 0; z < sizes.size(); ++z)
        {
            if (! take (sizes[z].fft.n)) continue;
            auto& R = sizes[z];
            const int N = R.fft.n;
            for (int i = 0; i < N; ++i)
            {
                const std::int64_t t = centre - N / 2 + i;
                double x = 0;
                if (t >= 0 && t < v.frames)
                {
                    if (st.channel >= 0 && st.channel < v.numChannels) x = (double) v.channels[st.channel][t];
                    else { for (int c = 0; c < v.numChannels; ++c) x += (double) v.channels[c][t]; x /= v.numChannels; }
                }
                R.frame[(std::size_t) i] = x;
            }
            R.fft.power (R.frame, R.re, R.im, R.pw);
            ++ffts;
            for (const auto& [band, weights] : R.bands)
            {
                double sum = 0;
                for (const auto& wk : weights) sum += R.pw[(std::size_t) wk.bin] * wk.weight;
                out[band] = sum * R.scale;
            }
        }
    }
    static float toDb (double p) { return (float) std::max (-200.0, p > 0 ? 10.0 * det::log (p) / det::log (10.0) : -200.0); }
};

} // namespace

Spectrogram spectrogram (const PlanarView& v, double rate, std::int64_t start, std::int64_t end, int columns, const SpectrumSettings& s)
{
    Spectrogram out;
    start = std::clamp<std::int64_t> (start, 0, v.frames);
    end = std::clamp<std::int64_t> (end, start, v.frames);
    if (columns <= 0 || end <= start || v.numChannels <= 0 || rate <= 0) return out;
    Analyser an (v, rate, s);
    out.columns = columns;
    out.bands = (int) an.bandCount();
    out.bandEdgesHz = an.edges;
    out.db.assign ((std::size_t) columns * (std::size_t) out.bands, -200.0f);
    std::vector<double> p ((std::size_t) out.bands, 0.0), best ((std::size_t) out.bands);
    const std::int64_t len = end - start;
    const int perColumn = std::max (1, s.maxFramesPerColumn);
    const int smallest = an.sizes.front().fft.n;
    for (int c = 0; c < columns; ++c)
    {
        const std::int64_t a = start + (std::int64_t) c * len / columns, b = start + (std::int64_t) (c + 1) * len / columns;
        const std::int64_t width = std::max<std::int64_t> (1, b - a);
        // frames per column for a size: up to perColumn, about one per quarter window
        auto framesFor = [&] (int n) { return (int) std::min<std::int64_t> (perColumn, std::max<std::int64_t> (1, width / (n / 4))); };
        const int frames = framesFor (smallest);
        std::fill (best.begin(), best.end(), 0.0);
        for (int f = 0; f < frames; ++f)
        {
            // a larger size takes only every (frames / its own count)-th of these frame centres
            an.bandsAt (a + (2 * f + 1) * width / (2 * frames), p, [&] (int n) { const int k = framesFor (n); return f % std::max (1, frames / k) == 0 && f / std::max (1, frames / k) < k; });
            for (std::size_t k = 0; k < p.size(); ++k) best[k] = std::max (best[k], p[k]);
        }
        for (int k = 0; k < out.bands; ++k) out.db[(std::size_t) c * (std::size_t) out.bands + (std::size_t) k] = Analyser::toDb (best[(std::size_t) k]);
    }
    out.fftsComputed = an.ffts;
    out.fftSizesUsed = (int) an.sizes.size();
    return out;
}

std::vector<float> spectrum (const PlanarView& v, double rate, std::int64_t start, std::int64_t end, const SpectrumSettings& s,
                             std::vector<double>* edgesOut)
{
    start = std::clamp<std::int64_t> (start, 0, v.frames);
    end = std::clamp<std::int64_t> (end, start, v.frames);
    if (end <= start || v.numChannels <= 0 || rate <= 0) return {};
    Analyser an (v, rate, s);
    if (edgesOut) *edgesOut = an.edges;
    const std::int64_t len = end - start;
    const std::size_t nb = an.bandCount();
    std::vector<double> sum (nb, 0.0), p (nb, 0.0);
    std::vector<int> count (nb, 0);
    // each size averages over its own evenly spaced frames: up to maxFrames, about one per half window
    for (const auto& R : an.sizes)
    {
        const int n = R.fft.n;
        const int frames = (int) std::clamp<std::int64_t> (len / (n / 2), 1, std::max (1, s.maxFrames));
        for (int f = 0; f < frames; ++f)
        {
            an.bandsAt (start + (2 * f + 1) * len / (2 * frames), p, [&] (int m) { return m == n; });
            for (const auto& entry : R.bands) { sum[entry.first] += p[entry.first]; ++count[entry.first]; }
        }
    }
    std::vector<float> out (nb);
    for (std::size_t k = 0; k < nb; ++k) out[k] = Analyser::toDb (count[k] ? sum[k] / count[k] : 0.0);
    return out;
}

} // namespace sv::dsp
