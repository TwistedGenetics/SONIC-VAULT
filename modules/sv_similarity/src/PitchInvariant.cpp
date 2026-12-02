#include "sv/similarity/PitchInvariant.h"

#include "Fft.h"
#include "sv/similarity/Fingerprint.h"   // limitDenominator, resamplePoly (the same design as SciPy)

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace sv::similarity {

namespace {

using S = PitchInvariantSummary;

/** numpy.interp for increasing xp, x inside [xp[0], xp[last]] (the cases used here). */
double interp (double x, const std::vector<double>& xp, const std::vector<double>& fp)
{
    const std::size_t n = xp.size();
    if (x >= xp[n - 1])
        return fp[n - 1];
    if (x <= xp[0])
        return fp[0];
    // j with xp[j] <= x < xp[j + 1]
    const std::size_t j = (std::size_t) (std::upper_bound (xp.begin(), xp.end(), x) - xp.begin()) - 1;
    const double slope = (fp[j + 1] - fp[j]) / (xp[j + 1] - xp[j]);
    return slope * (x - xp[j]) + fp[j];
}

std::vector<double> unitLength (std::vector<double> v)
{
    double s = 0.0;
    for (double x : v)
        s += x * x;
    const double n = std::sqrt (s);
    if (n > 0.0)
        for (double& x : v)
            x /= n;
    return v;
}

} // namespace

namespace pitchinv {

std::vector<float> analysisSignal (const std::vector<double>& mono, int sampleRate)
{
    const auto limit = (std::size_t) std::llround (S::maxSeconds * (double) sampleRate);
    std::vector<double> y (mono.begin(), mono.begin() + (std::ptrdiff_t) std::min (limit, mono.size()));
    if (sampleRate != S::analysisRate)
    {
        const auto [up, down] = limitDenominator (S::analysisRate, sampleRate, 4000);
        if (up != down)
            y = resamplePoly (y, up, down);
    }
    return std::vector<float> (y.begin(), y.end());
}

std::vector<double> logSpectrum (const std::vector<float>& y)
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
    detail::twiddles (n, wr, wi);
    detail::fft (re.data(), im.data(), n, wr.data(), wi.data(), detail::bitReversal (n));

    const std::size_t bins = n / 2 + 1;
    const double val = 1.0 / ((double) n * (1.0 / (double) S::analysisRate));   // np.fft.rfftfreq
    std::vector<double> f (bins), C (bins, 0.0), P (bins);
    for (std::size_t k = 0; k < bins; ++k)
    {
        f[k] = (double) k * val;
        const double a = std::hypot (re[k], im[k]);
        P[k] = a * a;
    }
    for (std::size_t k = 1; k < bins; ++k)                                       // cumulative trapezoids
        C[k] = C[k - 1] + (P[k] + P[k - 1]) * 0.5 * (f[k] - f[k - 1]);

    const int K = (int) std::floor (std::log2 (S::fmax / S::fmin) * S::stepsPerOctave) + 1;
    const double e = std::pow (2.0, 0.5 / S::stepsPerOctave);
    std::vector<double> band ((std::size_t) K);
    double peak = 0.0;
    for (int i = 0; i < K; ++i)
    {
        const double g = S::fmin * std::pow (2.0, (double) i / (double) S::stepsPerOctave);
        const double hi = g * e, lo = g / e;
        band[(std::size_t) i] = (interp (hi, f, C) - interp (lo, f, C)) / (hi - lo);
        peak = i == 0 ? band[0] : std::max (peak, band[(std::size_t) i]);
    }
    std::vector<double> L ((std::size_t) K, -S::clampDb);
    if (peak <= 0.0)
        return L;
    for (int i = 0; i < K; ++i)
        L[(std::size_t) i] = std::max (10.0 * std::log10 (std::max (band[(std::size_t) i], peak * 1e-12) / peak), -S::clampDb);
    return L;
}

std::vector<double> shiftInvariant (const std::vector<double>& L)
{
    const std::size_t K = L.size();
    double mean = 0.0;
    for (double v : L)
        mean += v;
    mean /= (double) K;
    std::vector<double> out ((std::size_t) S::coefficients, 0.0);
    for (int m = 1; m <= S::coefficients; ++m)
    {
        double sr = 0.0, si = 0.0;
        for (std::size_t j = 0; j < K; ++j)
        {
            const double a = -2.0 * std::numbers::pi * (double) ((j * (std::size_t) m) % K) / (double) K;
            const double z = L[j] - mean;
            sr += z * std::cos (a);
            si += z * std::sin (a);
        }
        out[(std::size_t) (m - 1)] = std::hypot (sr, si);
    }
    return unitLength (std::move (out));
}

Envelope envelope (const std::vector<float>& y)
{
    const std::size_t half = S::envelopeFrame / 2;
    std::vector<double> x (y.size() + 2 * half, 0.0);
    for (std::size_t k = 0; k < y.size(); ++k)
        x[half + k] = (double) y[k];
    if (x.size() < (std::size_t) S::envelopeFrame)
        x.resize ((std::size_t) S::envelopeFrame, 0.0);
    const std::size_t frames = (x.size() - (std::size_t) S::envelopeFrame) / (std::size_t) S::envelopeHop + 1;
    std::vector<double> lev (frames);
    for (std::size_t f = 0; f < frames; ++f)
    {
        const double* p = x.data() + f * (std::size_t) S::envelopeHop;
        double s = 0.0;
        for (int k = 0; k < S::envelopeFrame; ++k)
            s += p[k] * p[k];
        lev[f] = 10.0 * std::log10 (std::max (s / (double) S::envelopeFrame, 1e-20));
    }
    const double top = *std::max_element (lev.begin(), lev.end());
    for (double& v : lev)
        v = std::max (v - top, S::floorDb);

    Envelope out;
    out.frames = (int) frames;
    out.onsetFrame = (int) (std::find_if (lev.begin(), lev.end(), [] (double v) { return v > S::onsetDb; }) - lev.begin());
    out.endFrame = (int) frames - 1;
    for (std::size_t f = frames; f-- > 0;)
        if (lev[f] > S::endDb)
        {
            out.endFrame = (int) f;
            break;
        }
    std::vector<double> seg;
    if (out.endFrame > out.onsetFrame)
        seg.assign (lev.begin() + out.onsetFrame, lev.begin() + out.endFrame + 1);
    else
        seg = lev;
    std::vector<double> xp (seg.size());
    for (std::size_t k = 0; k < seg.size(); ++k)
        xp[k] = (double) k;
    // np.linspace(0, len(seg) - 1, 32): i * step, the last point exactly len(seg) - 1.
    const double stop = (double) seg.size() - 1.0;
    const double step = stop / (double) (S::envelopePoints - 1);
    out.shape.resize ((std::size_t) S::envelopePoints);
    for (int i = 0; i < S::envelopePoints; ++i)
    {
        const double at = i == S::envelopePoints - 1 ? stop : (double) i * step;
        out.shape[(std::size_t) i] = interp (at, xp, seg) / -S::floorDb;
    }
    return out;
}

std::vector<float> summary (const std::vector<float>& y)
{
    std::vector<double> v = shiftInvariant (logSpectrum (y));
    const auto env = envelope (y);
    for (double s : env.shape)
        v.push_back (S::envelopeWeight * s);
    v = unitLength (std::move (v));
    return std::vector<float> (v.begin(), v.end());
}

} // namespace pitchinv

Result<std::vector<float>> pitchInvariantSummary (const contracts::PcmSource& source)
{
    const auto& info = source.info();
    const double rate = info.sampleRate;
    if (info.channels < 1 || ! (rate > 0.0) || rate != std::floor (rate) || rate > 1.0e7)
        return Error { "invalid_pcm", "the source has no channels or a sample rate that is not a positive whole number" };
    if (info.frames <= 0)
        return Error { "too_short", "the source has no frames" };
    const int sr = (int) rate;
    const auto want = std::min<std::int64_t> (info.frames, std::llround (S::maxSeconds * rate));
    const auto channels = (std::size_t) info.channels;

    std::vector<double> mono ((std::size_t) want, 0.0);
    const auto block = (std::size_t) std::min<std::int64_t> (S::readBlockFrames, want);
    std::vector<std::vector<float>> planar (channels, std::vector<float> (block));
    std::vector<float*> ptrs (channels);
    for (std::size_t c = 0; c < channels; ++c)
        ptrs[c] = planar[c].data();
    std::int64_t done = 0;
    while (done < want)
    {
        const auto count = std::min<std::int64_t> ((std::int64_t) block, want - done);
        auto got = source.read (done, count, ptrs.data());
        if (! got)
            return got.error();
        const auto n = *got;
        if (n <= 0)
            return Error { contracts::pcmErrorRead, "the source returned fewer frames than its info() states" };
        for (std::int64_t k = 0; k < n; ++k)
        {
            double s = (double) planar[0][(std::size_t) k];
            for (std::size_t c = 1; c < channels; ++c)
                s += (double) planar[c][(std::size_t) k];
            mono[(std::size_t) (done + k)] = channels == 1 ? s : s / (double) channels;
        }
        done += n;
    }
    return pitchinv::summary (pitchinv::analysisSignal (mono, sr));
}

} // namespace sv::similarity
