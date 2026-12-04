#include "sv/similarity/PitchInvariant.h"

#include "Numerics.h"
#include "PcmRead.h"
#include "sv/similarity/Fingerprint.h"   // limitDenominator, resamplePoly (the same design as SciPy)

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace sv::similarity {

namespace {

using S = PitchInvariantSummary;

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
    return detail::logBandSpectrum (y, S::analysisRate, S::fmin, S::fmax, S::stepsPerOctave, S::clampDb);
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
        out.shape[(std::size_t) i] = detail::interp (at, xp, seg) / -S::floorDb;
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
    auto read = detail::readMonoPrefix (source, S::maxSeconds, S::readBlockFrames);
    if (! read)
        return read.error();
    return pitchinv::summary (pitchinv::analysisSignal (read->mono, read->sampleRate));
}

} // namespace sv::similarity
