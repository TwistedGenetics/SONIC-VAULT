// Spectral building blocks for Stream D's DSP methods. Stream D, phase-4/ai-dsp.
// Each function states the NumPy or SciPy operation of the Python reference it reproduces (parity: see
// docs/research/ai-dsp/PORT-VALIDATION.md). All arithmetic in double precision.
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <stdexcept>
#include <utility>

namespace sv::analysis::ml {

namespace {
constexpr double pi = 3.14159265358979323846;
}

std::size_t nextPowerOfTwo (std::size_t n)
{
    std::size_t p = 1;
    while (p < n) p <<= 1;
    return p;
}

double rfftBinHz (std::size_t nfft, double sampleRate)
{
    return 1.0 / ((double) nfft * (1.0 / sampleRate));
}

double pyMod (double a, double b)
{
    double m = std::fmod (a, b);
    if (m != 0 && ((m < 0) != (b < 0))) m += b;
    return m;
}

namespace {
/** The twiddles of one FFT stage: cos and sin of ang * k computed directly per index (no recurrence, so errors do not
    accumulate), exactly as each call used to compute them; kept per thread and per (stage length, direction), so later
    calls reuse the same values bit for bit instead of computing them again (D-51 cost item: no result changes). */
const std::vector<std::complex<double>>& stageTwiddles (std::size_t len, bool inverse)
{
    thread_local std::map<std::pair<std::size_t, bool>, std::vector<std::complex<double>>> cache;
    auto& w = cache[{ len, inverse }];
    if (w.empty())
    {
        const double ang = 2.0 * pi / (double) len * (inverse ? 1.0 : -1.0);
        const std::size_t half = len / 2;
        w.resize (half);
        for (std::size_t k = 0; k < half; ++k) w[k] = { std::cos (ang * (double) k), std::sin (ang * (double) k) };
    }
    return w;
}
} // namespace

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
        const std::size_t half = len / 2;
        const auto& w = stageTwiddles (len, inverse);
        for (std::size_t i = 0; i < n; i += len)
            for (std::size_t k = 0; k < half; ++k)
            {
                const std::complex<double> u = a[i + k], v = a[i + k + half] * w[k];
                a[i + k] = u + v;
                a[i + k + half] = u - v;
            }
    }
}

std::vector<double> rfftMagnitude (const std::vector<double>& x, std::size_t nfft)
{
    std::vector<std::complex<double>> a (nfft);
    for (std::size_t i = 0; i < x.size() && i < nfft; ++i) a[i] = x[i];
    fft (a);
    std::vector<double> m (nfft / 2 + 1);
    for (std::size_t k = 0; k < m.size(); ++k) m[k] = std::abs (a[k]);
    return m;
}

std::vector<double> hann (std::size_t n)
{
    std::vector<double> w (n, 1.0);
    if (n < 2) return w;
    for (std::size_t k = 0; k < n; ++k) w[k] = 0.5 - 0.5 * std::cos (2.0 * pi * (double) k / (double) (n - 1));
    return w;
}

Spectrogram stftMagnitude (const std::vector<double>& xIn, std::size_t n, std::size_t hop)
{
    // svproto.spectral.frames: pad to n, then to (count - 1) * hop + n with count = 1 + ceil((len - n) / hop).
    std::vector<double> x = xIn;
    if (x.size() < n) x.resize (n, 0.0);
    const std::size_t count = 1 + (std::size_t) std::ceil ((double) (x.size() - n) / (double) hop);
    x.resize ((count - 1) * hop + n, 0.0);
    const auto w = hann (n);
    Spectrogram s;
    s.frames = count;
    s.bins = n / 2 + 1;
    s.mag.resize (s.frames * s.bins);
    std::vector<std::complex<double>> a (n);
    for (std::size_t t = 0; t < count; ++t)
    {
        for (std::size_t i = 0; i < n; ++i) a[i] = x[t * hop + i] * w[i];
        fft (a);
        for (std::size_t k = 0; k < s.bins; ++k) s.at (t, k) = std::abs (a[k]);
    }
    return s;
}

std::vector<Peak> peaks (const double* m, std::size_t bins, double binHz, double floorDb, double fmin, double fmax)
{
    std::vector<Peak> out;
    if (bins < 3) return out;
    double top = 0;
    for (std::size_t k = 0; k < bins; ++k) top = std::max (top, m[k]);
    if (! (top > 0)) return out;
    const double thr = top * std::pow (10.0, floorDb / 20.0);
    for (std::size_t k = 1; k + 1 < bins; ++k)
    {
        if (! (m[k] > m[k - 1] && m[k] >= m[k + 1] && m[k] >= thr)) continue;
        const double a = std::log (std::max (m[k - 1], 1e-300)), b = std::log (m[k]), c = std::log (std::max (m[k + 1], 1e-300));
        const double den = a - 2 * b + c;
        double p = den != 0 ? 0.5 * (a - c) / den : 0.0;
        p = std::clamp (p, -0.5, 0.5);
        const double f = (double) k * binHz + p * binHz;
        if (f >= fmin && f <= fmax) out.push_back ({ f, std::exp (b - 0.25 * (a - c) * p) });
    }
    return out;
}

double npSum (const double* a, std::size_t n)
{
    if (n < 8)
    {
        double res = 0.;
        for (std::size_t i = 0; i < n; ++i) res += a[i];
        return res;
    }
    if (n <= 128)
    {
        double r[8];
        for (int j = 0; j < 8; ++j) r[j] = a[j];
        std::size_t i = 8;
        for (; i < n - (n % 8); i += 8)
            for (int j = 0; j < 8; ++j) r[j] += a[i + (std::size_t) j];
        double res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
        for (; i < n; ++i) res += a[i];
        return res;
    }
    std::size_t n2 = n / 2;
    n2 -= n2 % 8;
    return npSum (a, n2) + npSum (a + n2, n - n2);
}

double rmsDb (const std::vector<double>& x)
{
    if (x.empty()) return -INFINITY;
    double s = 0;
    for (double v : x) s += v * v;
    const double r = std::sqrt (s / (double) x.size());
    return r > 0 ? 20.0 * std::log10 (r) : -INFINITY;
}

namespace {
// Modified Bessel function of the first kind, order 0 (power series; converges quickly for |x| <= 20).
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

// scipy.signal._upfirdn._output_len
std::int64_t upfirdnOutputLength (std::int64_t lenH, std::int64_t inLen, std::int64_t up, std::int64_t down)
{
    const std::int64_t inLenCopy = inLen + (lenH + ((up - lenH % up) % up)) / up - 1;
    const std::int64_t nt = inLenCopy * up;
    std::int64_t need = nt / down;
    if (nt % down > 0) ++need;
    return need;
}
} // namespace

std::vector<double> resamplePoly (const std::vector<double>& x, int upIn, int downIn)
{
    if (upIn <= 0 || downIn <= 0) throw std::invalid_argument ("resamplePoly: rates must be positive");
    const int g = std::gcd (upIn, downIn);
    const std::int64_t up = upIn / g, down = downIn / g;
    if (up == 1 && down == 1) return x;
    const std::int64_t nIn = (std::int64_t) x.size();
    std::int64_t nOut = nIn * up;
    nOut = nOut / down + (nOut % down ? 1 : 0);

    // firwin(2 * half_len + 1, 1 / max_rate, window = ('kaiser', 5.0)), scaled to unit DC gain, times up. The filter
    // depends only on (up, down): it is designed once per thread and pair and reused, the same values bit for bit
    // (D-51 cost item: no result changes).
    const std::int64_t maxRate = std::max (up, down);
    const std::int64_t halfLen = 10 * maxRate;
    const std::int64_t numTaps = 2 * halfLen + 1;
    thread_local std::map<std::pair<std::int64_t, std::int64_t>, std::vector<double>> designed;
    auto& h = designed[{ up, down }];
    if (h.empty())
    {
        const double fc = 1.0 / (double) maxRate;
        h.resize ((std::size_t) numTaps);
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
    }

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

std::vector<double> resampleTo (const std::vector<double>& x, double sampleRate, int targetRate)
{
    const int sr = (int) std::llround (sampleRate);
    if (sr == targetRate) return x;
    return resamplePoly (x, targetRate, sr);
}

namespace {
// The two median filters of median-filtering HPSS: H over timeKernel frames, P over freqKernel bins, 'nearest' edges.
void hpssMedians (const Spectrogram& s, int timeKernel, int freqKernel, std::vector<double>& H, std::vector<double>& P)
{
    const std::size_t T = s.frames, K = s.bins;
    H.assign (T * K, 0.0);
    P.assign (T * K, 0.0);
    std::vector<double> buf;
    const int ht = timeKernel / 2, hf = freqKernel / 2;
    buf.reserve ((std::size_t) std::max (timeKernel, freqKernel));
    auto clampIdx = [] (long i, long n) { return (std::size_t) std::clamp (i, 0L, n - 1); };
    // Sliding-window medians (D-51 cost item). The window is kept sorted: moving one step removes the value that
    // leaves and inserts the value that enters. The window holds exactly the values the direct computation (copy the
    // window, nth_element) looked at, so the median, the h-th smallest of them, is the same value bit for bit.
    // Used when every magnitude is finite (a total order); otherwise the direct computation below.
    auto slide = [&] (std::size_t count, int h, auto&& valueAt, auto&& store)
    {
        if (count == 0) return;
        buf.clear();
        for (int d = -h; d <= h; ++d) buf.push_back (valueAt (clampIdx (d, (long) count)));
        std::sort (buf.begin(), buf.end());
        for (std::size_t i = 0; i < count; ++i)
        {
            store (i, buf[(std::size_t) h]);
            if (i + 1 == count) break;
            const double out = valueAt (clampIdx ((long) i - h, (long) count));
            const double in = valueAt (clampIdx ((long) i + 1 + h, (long) count));
            if (out == in) continue;
            buf.erase (std::lower_bound (buf.begin(), buf.end(), out));
            buf.insert (std::upper_bound (buf.begin(), buf.end(), in), in);
        }
    };
    if (! std::all_of (s.mag.begin(), s.mag.end(), [] (double v) { return std::isfinite (v); }))
    {
        // Not ordered totally: the direct computation, as before.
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
        return;
    }
    for (std::size_t k = 0; k < K; ++k)
        slide (T, ht, [&] (std::size_t t) { return s.at (t, k); }, [&] (std::size_t t, double v) { H[t * K + k] = v; });
    for (std::size_t t = 0; t < T; ++t)
        slide (K, hf, [&] (std::size_t k) { return s.at (t, k); }, [&] (std::size_t k, double v) { P[t * K + k] = v; });
}
} // namespace

std::vector<double> hpssHarmonicMask (const Spectrogram& s, int timeKernel, int freqKernel)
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

std::vector<double> hpssPercussiveMask (const Spectrogram& s, int timeKernel, int freqKernel)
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

double percentileLinear (std::vector<double> v, double q)
{
    if (v.empty()) return NAN;
    std::sort (v.begin(), v.end());
    // NumPy: virtual index = n * q + (alpha + q * (1 - alpha - beta)) - 1 with alpha = beta = 1.
    const double qq = q / 100.0, n = (double) v.size();
    const double idx = n * qq + (1.0 + qq * (1.0 - 1.0 - 1.0)) - 1.0;
    const double lo = std::floor (idx);
    const std::size_t i = (std::size_t) lo;
    if (i + 1 >= v.size()) return v.back();
    const double t = idx - lo, a = v[i], b = v[i + 1], d = b - a;
    return t >= 0.5 ? b - d * (1.0 - t) : a + d * t;   // NumPy's _lerp
}

std::vector<std::size_t> findPeaks (const std::vector<double>& x, double minHeight, std::size_t distance)
{
    // _local_maxima_1d: plateaus give their middle index.
    std::vector<std::size_t> pk;
    const std::size_t n = x.size();
    if (n < 3) return pk;
    std::size_t i = 1;
    const std::size_t iMax = n - 1;
    while (i < iMax)
    {
        if (x[i - 1] < x[i])
        {
            std::size_t ahead = i + 1;
            while (ahead < iMax && x[ahead] == x[i]) ++ahead;
            if (x[ahead] < x[i])
            {
                pk.push_back ((i + ahead - 1) / 2);
                i = ahead;
            }
        }
        ++i;
    }
    std::vector<std::size_t> kept;
    for (auto p : pk) if (x[p] >= minHeight) kept.push_back (p);
    if (distance <= 1 || kept.size() < 2) return kept;
    // _select_by_peak_distance: highest first; remove neighbours closer than distance.
    std::vector<std::size_t> order (kept.size());
    std::iota (order.begin(), order.end(), 0);
    std::stable_sort (order.begin(), order.end(), [&] (std::size_t a, std::size_t b) { return x[kept[a]] < x[kept[b]]; });
    std::vector<char> keep (kept.size(), 1);
    for (std::size_t r = kept.size(); r-- > 0;)
    {
        const std::size_t j = order[r];
        if (! keep[j]) continue;
        for (std::size_t k = j; k-- > 0 && kept[j] - kept[k] < distance;) keep[k] = 0;
        for (std::size_t k = j + 1; k < kept.size() && kept[k] - kept[j] < distance; ++k) keep[k] = 0;
    }
    std::vector<std::size_t> out;
    for (std::size_t k = 0; k < kept.size(); ++k) if (keep[k]) out.push_back (kept[k]);
    return out;
}

double interpolate (const std::vector<double>& r, double lag)
{
    if (lag < 0 || lag >= (double) r.size() - 1) return 0.0;
    const std::size_t i = (std::size_t) lag;
    const double f = lag - (double) i;
    return r[i] * (1 - f) + r[i + 1] * f;
}

} // namespace sv::analysis::ml
