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

struct Analyser
{
    const PlanarView& v;
    double rate;
    SpectrumSettings st;
    DetFft fft;
    std::vector<double> frame, re, im, pw, edges;
    std::vector<int> bandLo, bandHi;   // bin ranges [lo, hi]
    double scale;
    Analyser (const PlanarView& pv, double r, const SpectrumSettings& s)
        : v (pv), rate (r), st (s), fft (std::clamp (s.fftSize, 64, 32768)),
          frame ((std::size_t) fft.n), re ((std::size_t) fft.n), im ((std::size_t) fft.n), pw ((std::size_t) fft.n / 2 + 1)
    {
        const int N = fft.n, bands = std::max (1, st.bands);
        const double nyq = rate / 2, lo = std::clamp (st.minHz, 1.0, nyq / 2);
        const double span = det::log (nyq / lo);
        edges.resize ((std::size_t) bands + 1);
        for (int b = 0; b <= bands; ++b) edges[(std::size_t) b] = lo * det::exp (span * (double) b / (double) bands);
        const double binHz = rate / N;
        for (int b = 0; b < bands; ++b)
        {
            int a = (int) std::ceil (edges[(std::size_t) b] / binHz), z = (int) std::ceil (edges[(std::size_t) b + 1] / binHz) - 1;
            a = std::clamp (a, 1, N / 2); z = std::clamp (z, 0, N / 2);
            if (z < a) { a = z = std::clamp ((int) std::nearbyint (std::sqrt (edges[(std::size_t) b] * edges[(std::size_t) b + 1]) / binHz), 1, N / 2); }
            bandLo.push_back (a); bandHi.push_back (z);
        }
        scale = 4.0 / ((double) N * fft.windowPower);
    }
    // band powers (linear, scaled) of the frame centred on `centre`
    void bandsAt (std::int64_t centre, std::vector<double>& out)
    {
        const int N = fft.n;
        for (int i = 0; i < N; ++i)
        {
            const std::int64_t t = centre - N / 2 + i;
            double x = 0;
            if (t >= 0 && t < v.frames)
            {
                if (st.channel >= 0 && st.channel < v.numChannels) x = (double) v.channels[st.channel][t];
                else { for (int c = 0; c < v.numChannels; ++c) x += (double) v.channels[c][t]; x /= v.numChannels; }
            }
            frame[(std::size_t) i] = x;
        }
        fft.power (frame, re, im, pw);
        for (std::size_t b = 0; b < bandLo.size(); ++b)
        {
            double sum = 0;
            for (int k = bandLo[b]; k <= bandHi[b]; ++k) sum += pw[(std::size_t) k];
            out[b] = sum * scale;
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
    out.bands = (int) an.bandLo.size();
    out.bandEdgesHz = an.edges;
    out.db.assign ((std::size_t) columns * (std::size_t) out.bands, -200.0f);
    std::vector<double> p ((std::size_t) out.bands), best ((std::size_t) out.bands);
    const std::int64_t len = end - start;
    const int perColumn = std::max (1, s.maxFramesPerColumn);
    for (int c = 0; c < columns; ++c)
    {
        const std::int64_t a = start + (std::int64_t) c * len / columns, b = start + (std::int64_t) (c + 1) * len / columns;
        const std::int64_t width = std::max<std::int64_t> (1, b - a);
        const int frames = (int) std::min<std::int64_t> (perColumn, std::max<std::int64_t> (1, width / (an.fft.n / 4)));
        std::fill (best.begin(), best.end(), 0.0);
        for (int f = 0; f < frames; ++f)
        {
            an.bandsAt (a + (2 * f + 1) * width / (2 * frames), p);   // evenly spaced frame centres
            ++out.fftsComputed;
            for (std::size_t k = 0; k < p.size(); ++k) best[k] = std::max (best[k], p[k]);
        }
        for (int k = 0; k < out.bands; ++k) out.db[(std::size_t) c * (std::size_t) out.bands + (std::size_t) k] = Analyser::toDb (best[(std::size_t) k]);
    }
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
    const int frames = (int) std::clamp<std::int64_t> (len / (an.fft.n / 2), 1, std::max (1, s.maxFrames));
    std::vector<double> p (an.bandLo.size()), sum (an.bandLo.size(), 0.0);
    for (int f = 0; f < frames; ++f)
    {
        an.bandsAt (start + (2 * f + 1) * len / (2 * frames), p);
        for (std::size_t k = 0; k < p.size(); ++k) sum[k] += p[k];
    }
    std::vector<float> out (sum.size());
    for (std::size_t k = 0; k < sum.size(); ++k) out[k] = Analyser::toDb (sum[k] / frames);
    return out;
}

} // namespace sv::dsp
