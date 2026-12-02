#include "sv/similarity/Fingerprint.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace sv::similarity {

namespace {

double besselI0 (double x)
{
    // Power series sum_k ((x/2)^k / k!)^2; converges quickly for the window's 0 <= x <= 5.
    double sum = 1.0, term = 1.0;
    const double q = x * x / 4.0;
    for (int k = 1; k < 200; ++k)
    {
        term *= q / ((double) k * (double) k);
        sum += term;
        if (term < sum * 1e-18)
            break;
    }
    return sum;
}

double sincPi (double x)
{
    // As NumPy/array-api-extra: y = pi * (x == 0 ? 1e-20 : x); sin(y) / y.
    const double y = std::numbers::pi * (x == 0.0 ? 1e-20 : x);
    return std::sin (y) / y;
}

/** scipy.signal.firwin(numtaps, cutoff, window=('kaiser', beta)), low-pass, scaled to unit DC gain. */
std::vector<double> firwinKaiser (std::int64_t numtaps, double cutoff, double beta)
{
    std::vector<double> h ((std::size_t) numtaps);
    const double alpha = 0.5 * (double) (numtaps - 1);
    const double i0beta = besselI0 (beta);
    for (std::int64_t n = 0; n < numtaps; ++n)
    {
        const double m = (double) n - alpha;
        double v = cutoff * sincPi (cutoff * m);
        const double r = (m) / alpha;                          // kaiser(M, beta, sym=True)
        v *= besselI0 (beta * std::sqrt (1.0 - r * r)) / i0beta;
        h[(std::size_t) n] = v;
    }
    double s = 0.0;
    for (double v : h)
        s += v;
    for (double& v : h)
        v /= s;
    return h;
}

std::vector<std::uint32_t> bitReversal (std::size_t n)
{
    std::vector<std::uint32_t> rev (n, 0);
    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        rev[i] = (std::uint32_t) j;
    }
    return rev;
}

/** In-place iterative radix-2 FFT (size a power of two) on separate real and imaginary arrays, with
    explicit complex arithmetic (std::complex's NaN-checked multiply blocks vectorisation). */
void fft (double* re, double* im, std::size_t n, const double* wr, const double* wi, const std::vector<std::uint32_t>& rev)
{
    for (std::size_t i = 1; i < n; ++i)
        if (i < rev[i])
        {
            std::swap (re[i], re[rev[i]]);
            std::swap (im[i], im[rev[i]]);
        }
    for (std::size_t len = 2; len <= n; len <<= 1)
    {
        const std::size_t half = len / 2, step = n / len;
        for (std::size_t i = 0; i < n; i += len)
            for (std::size_t k = 0; k < half; ++k)
            {
                const double cr = wr[k * step], ci = wi[k * step];
                const double xr = re[i + k + half], xi = im[i + k + half];
                const double vr = xr * cr - xi * ci, vi = xr * ci + xi * cr;
                const double ur = re[i + k], ui = im[i + k];
                re[i + k] = ur + vr;
                im[i + k] = ui + vi;
                re[i + k + half] = ur - vr;
                im[i + k + half] = ui - vi;
            }
    }
}

Fingerprint compute (const std::vector<double>& mono, double sampleRate, const FpParams& p, double durationSeconds)
{
    if (p.nFft <= 0 || (p.nFft & (p.nFft - 1)) != 0 || p.hop <= 0)
        throw std::invalid_argument ("fingerprint: nFft must be a power of two and hop positive");
    std::vector<double> y;
    if (sampleRate != (double) p.sampleRate)
    {
        const auto [up, down] = limitDenominator (p.sampleRate, (std::int64_t) sampleRate, 4000);
        y = resamplePoly (mono, up, down);
    }
    else
        y = mono;
    const std::size_t half = (std::size_t) p.nFft / 2;
    std::vector<double> padded (y.size() + 2 * half, 0.0);
    std::copy (y.begin(), y.end(), padded.begin() + (std::ptrdiff_t) half);
    if (padded.size() < (std::size_t) p.nFft)
        padded.resize ((std::size_t) p.nFft, 0.0);
    const int nFrames = (int) ((padded.size() - (std::size_t) p.nFft) / (std::size_t) p.hop) + 1;
    const int lo = (int) std::ceil (p.fmin * p.nFft / p.sampleRate);
    const int hi = (int) std::floor (p.fmax * p.nFft / p.sampleRate) + 1;
    const int rows = hi - lo;

    Fingerprint fp;
    fp.params = p;
    fp.rows = rows;
    fp.frames = nFrames;
    fp.wordsPerFrame = (rows + 63) / 64;
    fp.durationSeconds = durationSeconds;
    fp.sign.assign ((std::size_t) nFrames * (std::size_t) fp.wordsPerFrame, 0);
    fp.mask.assign (fp.sign.size(), 0);

    // np.hanning(M): 0.5 + 0.5 cos(pi n / (M - 1)), n = 1 - M, 3 - M, ..., M - 1.
    std::vector<double> window ((std::size_t) p.nFft);
    for (int k = 0; k < p.nFft; ++k)
        window[(std::size_t) k] = 0.5 + 0.5 * std::cos (std::numbers::pi * (double) (1 - p.nFft + 2 * k) / (double) (p.nFft - 1));
    std::vector<double> wr ((std::size_t) p.nFft / 2), wi ((std::size_t) p.nFft / 2);
    for (std::size_t k = 0; k < wr.size(); ++k)
    {
        const double a = -2.0 * std::numbers::pi * (double) k / (double) p.nFft;
        wr[k] = std::cos (a);
        wi[k] = std::sin (a);
    }

    const auto rev = bitReversal ((std::size_t) p.nFft);
    std::vector<double> P ((std::size_t) nFrames * (std::size_t) rows);
    std::vector<double> bre ((std::size_t) p.nFft), bim ((std::size_t) p.nFft);
    for (int f = 0; f < nFrames; ++f)
    {
        const double* src = padded.data() + (std::size_t) f * (std::size_t) p.hop;
        for (int k = 0; k < p.nFft; ++k)
        {
            bre[(std::size_t) k] = src[k] * window[(std::size_t) k];
            bim[(std::size_t) k] = 0.0;
        }
        fft (bre.data(), bim.data(), (std::size_t) p.nFft, wr.data(), wi.data(), rev);
        for (int r = 0; r < rows; ++r)
        {
            const double xr = bre[(std::size_t) (lo + r)], xi = bim[(std::size_t) (lo + r)];
            P[(std::size_t) f * rows + (std::size_t) r] = xr * xr + xi * xi;   // |X|^2
        }
    }
    const double peak = P.empty() ? 0.0 : *std::max_element (P.begin(), P.end());
    if (peak <= 0.0)
        return fp;

    const int size = 2 * p.smoothBins + 1;
    std::vector<double> E ((std::size_t) rows), ext ((std::size_t) (rows + size - 1));
    for (int f = 0; f < nFrames; ++f)
    {
        for (int r = 0; r < rows; ++r)
        {
            const double v = std::max (P[(std::size_t) f * rows + (std::size_t) r], peak * 1e-30) / peak;
            E[(std::size_t) r] = std::max (10.0 * std::log10 (v), -p.clampDb);
        }
        // scipy.ndimage.uniform_filter1d(size, mode='nearest'): running sum over the edge-extended line.
        for (int i = 0; i < (int) ext.size(); ++i)
            ext[(std::size_t) i] = E[(std::size_t) std::clamp (i - p.smoothBins, 0, rows - 1)];
        double tmp = 0.0;
        for (int l = 0; l < size; ++l)
            tmp += ext[(std::size_t) l];
        std::uint64_t* sw = fp.sign.data() + (std::size_t) f * fp.wordsPerFrame;
        std::uint64_t* mw = fp.mask.data() + (std::size_t) f * fp.wordsPerFrame;
        for (int r = 0; r < rows; ++r)
        {
            if (r > 0)
                tmp += ext[(std::size_t) (r + size - 1)] - ext[(std::size_t) (r - 1)];
            const double mean = tmp / size;
            if (E[(std::size_t) r] - mean > 0.0)
                sw[r >> 6] |= std::uint64_t { 1 } << (r & 63);
            if (E[(std::size_t) r] >= -p.maskDb)
                mw[r >> 6] |= std::uint64_t { 1 } << (r & 63);
        }
    }
    return fp;
}

} // namespace

std::pair<std::int64_t, std::int64_t> limitDenominator (std::int64_t num, std::int64_t den, std::int64_t maxDen)
{
    if (den <= 0)
        throw std::invalid_argument ("limitDenominator: denominator must be positive");
    const std::int64_t g = std::gcd (num, den);
    num /= g;
    den /= g;
    if (den <= maxDen)
        return { num, den };
    std::int64_t p0 = 0, q0 = 1, p1 = 1, q1 = 0, n = num, d = den;
    for (;;)
    {
        const std::int64_t a = n / d;
        const std::int64_t q2 = q0 + a * q1;
        if (q2 > maxDen)
            break;
        const std::int64_t p2 = p0 + a * p1;
        p0 = p1; q0 = q1; p1 = p2; q1 = q2;
        const std::int64_t r = n - a * d;
        n = d; d = r;
    }
    const std::int64_t k = (maxDen - q0) / q1;
    if (2 * d * (q0 + k * q1) <= den)
        return { p1, q1 };
    return { p0 + k * p1, q0 + k * q1 };
}

std::vector<double> resamplePoly (const std::vector<double>& x, std::int64_t up, std::int64_t down)
{
    if (up < 1 || down < 1)
        throw std::invalid_argument ("resamplePoly: up and down must be >= 1");
    const std::int64_t g = std::gcd (up, down);
    up /= g;
    down /= g;
    if (up == 1 && down == 1)
        return x;
    const std::int64_t nIn = (std::int64_t) x.size();
    if (nIn == 0)
        return {};
    const std::int64_t nOut = (nIn * up) / down + (((nIn * up) % down) != 0 ? 1 : 0);
    const std::int64_t maxRate = std::max (up, down);
    const std::int64_t halfLen = 10 * maxRate;
    auto h = firwinKaiser (2 * halfLen + 1, 1.0 / (double) maxRate, 5.0);
    for (double& v : h)
        v *= (double) up;
    const std::int64_t prePad = down - halfLen % down;
    const std::int64_t preRemove = (halfLen + prePad) / down;
    auto outputLen = [&] (std::int64_t lenH) { return ((nIn - 1) * up + lenH - 1) / down + 1; };
    std::int64_t postPad = 0;
    while (outputLen ((std::int64_t) h.size() + prePad + postPad) < nOut + preRemove)
        ++postPad;
    std::vector<double> hp ((std::size_t) (prePad + (std::int64_t) h.size() + postPad), 0.0);
    std::copy (h.begin(), h.end(), hp.begin() + (std::ptrdiff_t) prePad);
    const std::int64_t L = (std::int64_t) hp.size();

    std::vector<double> y ((std::size_t) nOut);
    for (std::int64_t i = 0; i < nOut; ++i)
    {
        // y[o] = sum_k hp[k] * xu[o*down - k], xu = x upsampled by `up` (zeros between samples).
        // Valid taps k: k = t0 (mod up), 0 <= k <= min(L - 1, t0), and input index (t0 - k) / up < nIn.
        const std::int64_t t0 = (i + preRemove) * down;
        const std::int64_t kFirst = std::max (t0 % up, t0 - (nIn - 1) * up);   // the newest input sample
        const std::int64_t kMax = std::min (L - 1, t0);
        double acc = 0.0;
        if (kMax >= kFirst)
        {
            const std::int64_t kLast = kMax - (kMax - kFirst) % up;               // the oldest, same phase
            std::size_t xi = (std::size_t) ((t0 - kLast) / up);                // input index ascending
            for (std::int64_t k = kLast; k >= kFirst; k -= up, ++xi)
                acc += hp[(std::size_t) k] * x[xi];
        }
        y[(std::size_t) i] = acc;
    }
    return y;
}

std::int64_t Fingerprint::maskedCells() const
{
    std::int64_t n = 0;
    for (auto w : mask)
        n += std::popcount (w);
    return n;
}

FingerprintBuilder::FingerprintBuilder (double sampleRate, int channelCount, FpParams params)
    : rate (sampleRate), channels (std::max (1, channelCount)), p (params),
      limit ((std::int64_t) std::nearbyint (params.maxSeconds * sampleRate))
{
    mono.reserve ((std::size_t) std::max<std::int64_t> (0, std::min<std::int64_t> (limit, 1 << 22)));
}

void FingerprintBuilder::add (const float* interleaved, std::int64_t frames)
{
    for (std::int64_t f = 0; f < frames; ++f, ++seen)
    {
        if (seen >= limit)
            continue;
        const float* s = interleaved + f * channels;
        if (channels == 1)
            mono.push_back ((double) s[0]);
        else
        {
            double sum = 0.0;
            for (int c = 0; c < channels; ++c)
                sum += (double) s[c];
            mono.push_back (sum / channels);
        }
    }
}

Fingerprint FingerprintBuilder::finish()
{
    const double duration = rate > 0 ? std::min ((double) seen / rate, p.maxSeconds) : 0.0;
    return compute (mono, rate, p, duration);
}

Fingerprint fingerprint (const float* interleaved, std::int64_t frames, int channels, double sampleRate, const FpParams& params)
{
    FingerprintBuilder b (sampleRate, channels, params);
    b.add (interleaved, frames);
    return b.finish();
}

FingerprintMatch compare (const Fingerprint& a, const Fingerprint& b, double minCoverSmall, double minCoverLarge, std::int64_t minCells)
{
    if (! (a.params == b.params) || a.rows != b.rows)
        throw std::invalid_argument ("fingerprints from different methods or parameters are never compared");
    FingerprintMatch best;
    const std::int64_t ta = a.maskedCells(), tb = b.maskedCells();
    if (ta == 0 || tb == 0)
        return best;
    const double need = std::max ((double) minCells, minCoverSmall * (double) std::min (ta, tb));
    const double needLarge = minCoverLarge * (double) std::max (ta, tb);
    const int words = a.wordsPerFrame;
    double bestScore = -1.0;
    std::int64_t maxOverlap = 0;
    for (int offset = -(b.frames - 1); offset <= a.frames - 1; ++offset)
    {
        const int j0 = std::max (0, offset), j1 = std::min (a.frames, b.frames + offset);
        if (j1 <= j0)
            continue;
        std::int64_t ov = 0, agree = 0;
        for (int j = j0; j < j1; ++j)
        {
            const std::uint64_t* sa = a.sign.data() + (std::size_t) j * words;
            const std::uint64_t* ma = a.mask.data() + (std::size_t) j * words;
            const std::uint64_t* sb = b.sign.data() + (std::size_t) (j - offset) * words;
            const std::uint64_t* mb = b.mask.data() + (std::size_t) (j - offset) * words;
            for (int w = 0; w < words; ++w)
            {
                const std::uint64_t both = ma[w] & mb[w];
                ov += std::popcount (both);
                agree += std::popcount (~(sa[w] ^ sb[w]) & both);
            }
        }
        maxOverlap = std::max (maxOverlap, ov);
        if ((double) ov < need || (double) ov < needLarge)
            continue;
        const double s = (double) agree / (double) ov;
        if (s > bestScore)
        {
            bestScore = s;
            best = { s, offset, ov, true };
        }
    }
    if (! best.comparable)
        best.overlapCells = maxOverlap;
    return best;
}

} // namespace sv::similarity
