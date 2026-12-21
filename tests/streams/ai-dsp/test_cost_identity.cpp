// D-51 cost item: the faster implementations in ml_Spectral.cpp (FFT twiddles kept per thread, the resampling filter
// designed once per rate pair and thread, sliding-window medians in HPSS) must give the results of the direct
// computations bit for bit. The direct computations below are verbatim copies of ml_Spectral.cpp at 35b4055b (before
// the change), kept here as the reference.
#include "Synth.h"
#include "sv/analysis/ml_Partials.h"
#include "sv/analysis/ml_Spectral.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>
#include <numeric>
#include <stdexcept>
#include <vector>

using namespace sv::analysis::ml;
namespace syn = sv::test::aidsp;

namespace direct {
constexpr double pi = 3.14159265358979323846;

void fft (std::vector<std::complex<double>>& a, bool inverse)
{
    const std::size_t n = a.size();
    if (n == 0 || (n & (n - 1)) != 0) throw std::invalid_argument ("fft size must be a power of two");
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * pi / (double) len * (inverse ? 1.0 : -1.0);
        const std::size_t half = len / 2;
        // Twiddles computed directly per index (no recurrence), so errors do not accumulate.
        std::vector<std::complex<double>> w (half);
        for (std::size_t k = 0; k < half; ++k) w[k] = { std::cos (ang * (double) k), std::sin (ang * (double) k) };
        for (std::size_t i = 0; i < n; i += len)
            for (std::size_t k = 0; k < half; ++k)
            {
                const std::complex<double> u = a[i + k], v = a[i + k + half] * w[k];
                a[i + k] = u + v;
                a[i + k + half] = u - v;
            }
    }
}

double besselI0 (double x)
{
    double sum = 1.0, term = 1.0;
    const double q = x * x / 4.0;
    for (int k = 1; k < 200; ++k)
    {
        term *= q / ((double) k * (double) k);
        sum += term;
        if (term < sum * 1e-17) break;
    }
    return sum;
}

double sinc (double x)
{
    if (x == 0) return 1.0;
    const double y = pi * x;
    return std::sin (y) / y;
}

std::int64_t upfirdnOutputLength (std::int64_t lenH, std::int64_t inLen, std::int64_t up, std::int64_t down)
{
    const std::int64_t inLenCopy = inLen + (lenH + ((up - lenH % up) % up)) / up - 1;
    const std::int64_t nt = inLenCopy * up;
    std::int64_t need = nt / down;
    if (nt % down > 0) ++need;
    return need;
}
std::vector<double> resamplePoly (const std::vector<double>& x, int upIn, int downIn)
{
    if (upIn <= 0 || downIn <= 0) throw std::invalid_argument ("resamplePoly: rates must be positive");
    const int g = std::gcd (upIn, downIn);
    const std::int64_t up = upIn / g, down = downIn / g;
    if (up == 1 && down == 1) return x;
    const std::int64_t nIn = (std::int64_t) x.size();
    std::int64_t nOut = nIn * up;
    nOut = nOut / down + (nOut % down ? 1 : 0);

    // firwin(2 * half_len + 1, 1 / max_rate, window = ('kaiser', 5.0)), scaled to unit DC gain, times up.
    const std::int64_t maxRate = std::max (up, down);
    const double fc = 1.0 / (double) maxRate;
    const std::int64_t halfLen = 10 * maxRate;
    const std::int64_t numTaps = 2 * halfLen + 1;
    std::vector<double> h ((std::size_t) numTaps);
    const double alpha = 0.5 * (double) (numTaps - 1);
    const double beta = 5.0, i0b = besselI0 (beta);
    double sum = 0;
    for (std::int64_t n = 0; n < numTaps; ++n)
    {
        const double m = (double) n - alpha;
        const double r = m / alpha;
        const double win = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
        h[(std::size_t) n] = fc * sinc (fc * m) * win;
        sum += h[(std::size_t) n];
    }
    for (auto& v : h) v = v / sum * (double) up;

    // Padding and alignment as in scipy.signal.resample_poly.
    const std::int64_t nPrePad = down - halfLen % down;
    std::int64_t nPostPad = 0;
    const std::int64_t nPreRemove = (halfLen + nPrePad) / down;
    while (upfirdnOutputLength (numTaps + nPrePad + nPostPad, nIn, up, down) < nOut + nPreRemove) ++nPostPad;
    std::vector<double> hp ((std::size_t) (nPrePad + numTaps + nPostPad), 0.0);
    std::copy (h.begin(), h.end(), hp.begin() + nPrePad);
    const std::int64_t lenH = (std::int64_t) hp.size();

    // upfirdn: y[k] = sum_j hp[j] * xu[k * down - j], xu[m * up] = x[m]; keep y[nPreRemove, nPreRemove + nOut).
    std::vector<double> y ((std::size_t) nOut);
    for (std::int64_t i = 0; i < nOut; ++i)
    {
        const std::int64_t t = (i + nPreRemove) * down;
        double acc = 0;
        for (std::int64_t j = t % up; j < lenH; j += up)
        {
            const std::int64_t m = (t - j) / up;
            if (m < 0) break;
            if (m < nIn) acc += hp[(std::size_t) j] * x[(std::size_t) m];
        }
        y[(std::size_t) i] = acc;
    }
    return y;
}

void hpssMedians (const Spectrogram& s, int timeKernel, int freqKernel, std::vector<double>& H, std::vector<double>& P)
{
    const std::size_t T = s.frames, K = s.bins;
    H.assign (T * K, 0.0);
    P.assign (T * K, 0.0);
    std::vector<double> buf;
    const int ht = timeKernel / 2, hf = freqKernel / 2;
    buf.reserve ((std::size_t) std::max (timeKernel, freqKernel));
    auto clampIdx = [] (long i, long n) { return (std::size_t) std::clamp (i, 0L, n - 1); };
    for (std::size_t t = 0; t < T; ++t)
        for (std::size_t k = 0; k < K; ++k)
        {
            buf.clear();
            for (int d = -ht; d <= ht; ++d) buf.push_back (s.at (clampIdx ((long) t + d, (long) T), k));
            std::nth_element (buf.begin(), buf.begin() + ht, buf.end());
            H[t * K + k] = buf[(std::size_t) ht];
        }
    for (std::size_t t = 0; t < T; ++t)
        for (std::size_t k = 0; k < K; ++k)
        {
            buf.clear();
            for (int d = -hf; d <= hf; ++d) buf.push_back (s.at (t, clampIdx ((long) k + d, (long) K)));
            std::nth_element (buf.begin(), buf.begin() + hf, buf.end());
            P[t * K + k] = buf[(std::size_t) hf];
        }
}

std::vector<double> harmonicMask (const Spectrogram& s, int timeKernel, int freqKernel)
{
    std::vector<double> H, P;
    hpssMedians (s, timeKernel, freqKernel, H, P);
    std::vector<double> mask (H.size());
    for (std::size_t i = 0; i < H.size(); ++i)
    {
        const double h2 = H[i] * H[i], p2 = P[i] * P[i];
        mask[i] = h2 / (h2 + p2 + 1e-30);
    }
    return mask;
}
std::vector<double> percussiveMask (const Spectrogram& s, int timeKernel, int freqKernel)
{
    std::vector<double> H, P;
    hpssMedians (s, timeKernel, freqKernel, H, P);
    std::vector<double> mask (H.size());
    for (std::size_t i = 0; i < H.size(); ++i)
    {
        const double h2 = H[i] * H[i], p2 = P[i] * P[i];
        mask[i] = p2 / (h2 + p2 + 1e-30);
    }
    return mask;
}
} // namespace direct

namespace {
template <typename T> bool sameBits (const std::vector<T>& a, const std::vector<T>& b)
{
    return a.size() == b.size() && (a.empty() || std::memcmp (a.data(), b.data(), a.size() * sizeof (T)) == 0);
}
std::vector<double> signal (std::size_t n, std::uint32_t seed)
{
    syn::Lcg g (seed);
    std::vector<double> x (n);
    for (std::size_t i = 0; i < n; ++i) x[i] = 0.4 * std::sin (0.01 * (double) i * (1 + seed % 7)) + 0.3 * g.next();
    return x;
}
} // namespace

TEST_CASE ("D-51 cost item: cached FFT twiddles give the direct FFT bit for bit", "[ai-dsp][dsp-port][cost]")
{
    for (int round = 0; round < 2; ++round)          // the second round uses the twiddles kept by the first
        for (std::size_t n : { 1, 2, 4, 8, 64, 1024, 4096, 8192, 32768 })
            for (bool inverse : { false, true })
            {
                const auto x = signal (n, (std::uint32_t) (n + inverse));
                std::vector<std::complex<double>> a (n), b (n);
                for (std::size_t i = 0; i < n; ++i) a[i] = b[i] = { x[i], 0.5 * x[(i * 7) % n] };
                fft (a, inverse);
                direct::fft (b, inverse);
                INFO ("n " << n << " inverse " << inverse << " round " << round);
                CHECK (sameBits (a, b));
            }
}

TEST_CASE ("D-51 cost item: the resampling filter designed once per rate pair gives the direct resampling bit for bit", "[ai-dsp][dsp-port][cost]")
{
    for (int round = 0; round < 2; ++round)
        for (auto [from, to] : { std::pair { 44100, 22050 }, std::pair { 48000, 22050 }, std::pair { 96000, 22050 }, std::pair { 8000, 22050 },
                                 std::pair { 11025, 22050 }, std::pair { 88200, 22050 } })
            for (std::size_t n : { 1, 100, 4410, 48000 })
            {
                const auto x = signal (n, (std::uint32_t) (from + n));
                INFO (from << " -> " << to << ", " << n << " samples, round " << round);
                CHECK (sameBits (resamplePoly (x, to, from), direct::resamplePoly (x, to, from)));
            }
}

TEST_CASE ("D-51 cost item: sliding-window HPSS medians give the direct medians bit for bit", "[ai-dsp][dsp-port][cost]")
{
    // Spectrograms of generated material as key and tempo make them (8192/1024 and 2048/512 at 22.05 kHz), noise, a
    // drum loop, silence (all equal values), and odd shapes (fewer frames or bins than a kernel).
    std::vector<std::vector<double>> inputs;
    for (auto v : { syn::progression (9, true, 22050, false), syn::drumLoop (174, 2, 22050, 1, 3u), syn::noise (2.0, 22050, 4u) })
        inputs.emplace_back (v.begin(), v.end());
    inputs.push_back (std::vector<double> (30000, 0.0));
    inputs.push_back (signal (9000, 5u));
    for (const auto& x : inputs)
        for (auto [n, hop] : { std::pair<std::size_t, std::size_t> { 8192, 1024 }, { 2048, 512 }, { 64, 32 } })
        {
            const auto s = stftMagnitude (x, n, hop);
            INFO (x.size() << " samples, " << n << "/" << hop << ": " << s.frames << " frames, " << s.bins << " bins");
            CHECK (sameBits (hpssHarmonicMask (s, 17, 81), direct::harmonicMask (s, 17, 81)));
            CHECK (sameBits (hpssPercussiveMask (s, 17, 81), direct::percussiveMask (s, 17, 81)));
            CHECK (sameBits (hpssHarmonicMask (s, 3, 5), direct::harmonicMask (s, 3, 5)));
        }
    // Repeated values in every window (a constant spectrogram with a few equal steps).
    Spectrogram flat;
    flat.frames = 40; flat.bins = 200;
    flat.mag.resize (flat.frames * flat.bins);
    for (std::size_t i = 0; i < flat.mag.size(); ++i) flat.mag[i] = (double) ((i / 37) % 3);
    CHECK (sameBits (hpssHarmonicMask (flat, 17, 81), direct::harmonicMask (flat, 17, 81)));
}

TEST_CASE ("D-51 cost item: the partials of the last segment, reused for an identical segment, are the direct partials bit for bit", "[ai-dsp][dsp-port][cost]")
{
    // The direct computation, verbatim from ml_Partials.cpp at 35b4055b.
    auto direct = [] (const std::vector<double>& seg, double sr)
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
    };
    auto same = [] (const Partials& a, const Partials& b)
    { return sameBits (a.f, b.f) && sameBits (a.a, b.a) && std::memcmp (&a.resolutionHz, &b.resolutionHz, sizeof (double)) == 0; };
    const auto t1 = syn::additive (syn::midiHz (45), 0.6, 44100, syn::sawAmps (40));
    const auto t2 = syn::additive (syn::midiHz (33), 1.0, 48000, syn::sawAmps (30));
    const std::vector<double> a (t1.begin(), t1.end()), b (t2.begin(), t2.end());
    std::vector<double> a2 = a;
    a2[100] = std::nextafter (a2[100], 1.0);                 // one sample one step away: a different input
    const std::vector<std::pair<const std::vector<double>*, double>> order { { &a, 44100 }, { &a, 44100 }, { &a, 48000 }, { &b, 48000 },
                                                                             { &a, 44100 }, { &a2, 44100 }, { &a, 44100 }, { &b, 48000 } };
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        INFO ("call " << i);
        CHECK (same (partialsOf (*order[i].first, order[i].second), direct (*order[i].first, order[i].second)));
    }
}
