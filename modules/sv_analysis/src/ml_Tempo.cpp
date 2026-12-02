// Tempo estimation: port of tempo/0.2.0-proto and tempo/0.3.1-proto. Stream D, phase-4/ai-dsp. Each step names the Python line it
// reproduces (prototypes/ai-dsp/svproto/tempo.py).
#include "sv/analysis/ml_Tempo.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>

namespace sv::analysis::ml {

namespace {
constexpr int analysisRate = 22050;
constexpr std::size_t nFft = 1024, hop = 128;
constexpr double minSeconds = 2.0, silenceDb = -60.0, gridStep = 0.05, maxLagFraction = 0.7;
constexpr double minPeriodicity = 0.2, snapTolerance = 0.015, seamMinCorrelation = 0.7;
constexpr int kMultiples = 8, minOnsets = 4, familyMinOnsets = 8;
constexpr int loopBeats[] = { 8, 16, 32, 64 };
constexpr double fps = (double) analysisRate / (double) hop;   // 172.265625, exact

double timeFrame (double t) { return (t * analysisRate + (double) nFft / 2) / (double) hop; }

// _acf: mean-removed, biased (no division by the overlap count), normalised to lag 0.
std::vector<double> autocorrelation (const std::vector<double>& env)
{
    const std::size_t n = env.size();
    double mean = 0;
    for (double v : env) mean += v;
    mean /= (double) n;
    std::vector<double> e (n), r (n, 0.0);
    for (std::size_t i = 0; i < n; ++i) e[i] = env[i] - mean;
    for (std::size_t k = 0; k < n; ++k)
    {
        double s = 0;
        for (std::size_t t = 0; t + k < n; ++t) s += e[t] * e[t + k];
        r[k] = s;
    }
    if (r[0] > 0)
        for (std::size_t k = n; k-- > 0;) r[k] /= r[0];
    return r;
}

// salience: np.mean over the multiples (NumPy's pairwise sum).
double salience (const std::vector<double>& r, double bpm)
{
    const double L = 60.0 * fps / bpm;
    std::vector<double> v;
    for (int k = 1; k <= kMultiples; ++k)
        if ((double) k * L <= maxLagFraction * (double) (r.size() - 1)) v.push_back (interpolate (r, (double) k * L));
    return v.size() >= 2 ? npSum (v.data(), v.size()) / (double) v.size() : -INFINITY;
}

// salience_half (0.3.x): the same over 2 kMultiples half-beat multiples.
double salienceHalf (const std::vector<double>& r, double bpm)
{
    const double L = 30.0 * fps / bpm;
    std::vector<double> v;
    for (int k = 1; k <= 2 * kMultiples; ++k)
        if ((double) k * L <= maxLagFraction * (double) (r.size() - 1)) v.push_back (interpolate (r, (double) k * L));
    return v.size() >= 2 ? npSum (v.data(), v.size()) / (double) v.size() : -INFINITY;
}

// salience_short (0.3.x): the mean of the beat and half-beat saliences.
double salienceShort (const std::vector<double>& r, double bpm)
{
    const double a = salience (r, bpm), b = salienceHalf (r, bpm);
    return std::isfinite (a) && std::isfinite (b) ? 0.5 * (a + b) : -INFINITY;
}

// _grid_peak: the grid tempo of the largest finite salience (first on ties), parabolic refinement.
double gridPeak (const std::vector<double>& grid, const std::vector<double>& sal)
{
    std::size_t best = 0;
    bool found = false;
    for (std::size_t i = 0; i < sal.size(); ++i)
        if (std::isfinite (sal[i]) && (! found || sal[i] > sal[best])) { best = i; found = true; }
    double bpm = grid[best];
    if (best > 0 && best + 1 < grid.size() && std::isfinite (sal[best - 1]) && std::isfinite (sal[best]) && std::isfinite (sal[best + 1]))
    {
        const double y0 = sal[best - 1], y1 = sal[best], y2 = sal[best + 1];
        const double den = y0 - 2 * y1 + y2;
        if (den < 0) bpm += gridStep * 0.5 * (y0 - y2) / den;
    }
    return bpm;
}

double pearson (const std::vector<double>& a, const std::vector<double>& b)
{
    const std::size_t n = a.size();
    double ma = 0, mb = 0;
    for (std::size_t i = 0; i < n; ++i) { ma += a[i]; mb += b[i]; }
    ma /= (double) n; mb /= (double) n;
    double sab = 0, saa = 0, sbb = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        sab += (a[i] - ma) * (b[i] - mb);
        saa += (a[i] - ma) * (a[i] - ma);
        sbb += (b[i] - mb) * (b[i] - mb);
    }
    if (saa == 0 || sbb == 0) return 0.0;
    return std::clamp (sab / std::sqrt (saa * sbb), -1.0, 1.0);
}

// seam_correlation: onset strength of the file played twice, across the seam versus one bar earlier.
double seamCorrelation (const std::vector<double>& x, double sampleRate, double bpm, int nBeats)
{
    if (nBeats < 8) return NAN;
    const double duration = (double) x.size() / sampleRate;
    const double bar = 4 * 60.0 / bpm, beat = 60.0 / bpm;
    std::vector<double> twice (x);
    twice.insert (twice.end(), x.begin(), x.end());
    const auto env = onsetStrength (twice, sampleRate);
    const double a = timeFrame (duration - 0.5 * beat), b = timeFrame (duration + beat);
    const double shift = bar * analysisRate / (double) hop;
    // np.arange(a, b, 1.0): length ceil(b - a), values a + i * ((a + 1) - a).
    const auto count = (std::size_t) std::ceil (b - a);
    const double delta = (a + 1.0) - a;
    std::vector<double> seam (count), prev (count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const double j = a + (double) i * delta;
        seam[i] = interpolate (env, j);
        prev[i] = interpolate (env, j - shift);
    }
    return pearson (seam, prev);
}
} // namespace

std::vector<double> onsetStrength (const std::vector<double>& xIn, double sampleRate)
{
    std::vector<double> y = resampleTo (xIn, sampleRate, analysisRate);
    std::vector<double> x (nFft, 0.0);
    x.insert (x.end(), y.begin(), y.end());
    const Spectrogram s = stftMagnitude (x, nFft, hop);
    std::vector<double> flux (s.frames, 0.0);
    for (std::size_t t = 1; t < s.frames; ++t)
    {
        double sum = 0;
        for (std::size_t k = 0; k < s.bins; ++k)
        {
            const double d = std::log1p (1000.0 * s.at (t, k)) - std::log1p (1000.0 * s.at (t - 1, k));
            if (d > 0) sum += d;
        }
        flux[t] = sum;
    }
    // np.convolve(flux, ones(w) / w, mode = 'same'), w = round(0.4 fps) = 69.
    const auto w = (std::size_t) std::max (1L, std::lround (0.4 * fps));
    const double inv = 1.0 / (double) w;
    const long half = ((long) w - 1) / 2, n = (long) flux.size();
    std::vector<double> env (flux.size());
    for (long i = 0; i < n; ++i)
    {
        double local = 0;
        for (long j = std::max (0L, i + half - (long) w + 1); j <= std::min (n - 1, i + half); ++j) local += flux[(std::size_t) j] * inv;
        env[(std::size_t) i] = std::max (0.0, flux[(std::size_t) i] - local);
    }
    return env;
}

TempoResult estimateTempo (const float* mono, std::int64_t frames, double sampleRate, const TempoSettings& st)
{
    TempoResult res;
    const bool v031 = st.method == TempoMethod::v031;
    res.method = v031 ? tempoVersion : tempoVersion020;
    const double duration = frames > 0 && sampleRate > 0 ? (double) frames / sampleRate : 0.0;
    if (duration < minSeconds || mono == nullptr) { res.gate = "too_short"; return res; }
    std::vector<double> x ((std::size_t) frames);
    for (std::int64_t i = 0; i < frames; ++i) x[(std::size_t) i] = (double) mono[i];
    if (rmsDb (x) < silenceDb) { res.gate = "silent"; return res; }

    const auto env = onsetStrength (x, sampleRate);
    const double top = percentileLinear (env, 99.0);
    const auto pk = findPeaks (env, top > 0 ? 0.3 * top : 1.0, (std::size_t) std::max (1, (int) (0.05 * fps)));
    res.onsets = (int) pk.size();
    if (res.onsets < minOnsets) { res.gate = "not_rhythmic"; return res; }

    const auto r = autocorrelation (env);
    // np.arange(lo, 2 lo, 0.05): length ceil(lo / 0.05), values lo + i * ((lo + 0.05) - lo).
    const double lo = st.preferredLo, hi = 2.0 * st.preferredLo;
    const bool half = v031 && 4.0 * 60.0 * fps / lo > maxLagFraction * (double) (r.size() - 1);
    res.halfBeat = half;
    auto selection = [&] (double b) { return half ? salienceShort (r, b) : salience (r, b); };
    const auto count = (std::size_t) std::ceil ((hi - lo) / gridStep);
    const double delta = (lo + gridStep) - lo;
    std::vector<double> grid (count), sal (count);
    bool anyFinite = false;
    for (std::size_t i = 0; i < count; ++i)
    {
        grid[i] = i == 0 ? lo : lo + (double) i * delta;
        sal[i] = selection (grid[i]);
        anyFinite = anyFinite || std::isfinite (sal[i]);
    }
    if (! anyFinite) { res.gate = "too_short"; return res; }
    double bpm = gridPeak (grid, sal);
    double gateBpm = bpm;
    if (half)
    {
        std::vector<double> full (count);
        for (std::size_t i = 0; i < count; ++i) full[i] = salience (r, grid[i]);
        gateBpm = gridPeak (grid, full);
    }
    // Metrical family by the selection salience (0.3.x loop-length evidence).
    auto familyOf = [&] (double b)
    {
        double f = -INFINITY;
        for (double c : { selection (b), selection (b / 2.0), selection (b * 2.0) })
            if (std::isfinite (c)) f = std::max (f, c);
        return f;
    };
    const double score = salience (r, bpm);
    res.score = score;
    double family = score;
    for (double b : { bpm / 2.0, bpm, bpm * 2.0 })
    {
        const double sv = salience (r, b);
        res.candidates.push_back ({ b, std::isfinite (sv) ? std::optional<double> (sv) : std::nullopt });
        if (std::isfinite (sv)) family = std::max (family, sv);
    }
    if (v031)
    {
        res.gateBpm = gateBpm;
        family = -INFINITY;
        for (double c : { salience (r, gateBpm), salience (r, gateBpm / 2.0), salience (r, gateBpm * 2.0) })
            if (std::isfinite (c)) family = std::max (family, c);
    }
    res.familyScore = family;
    res.gate = "ok";
    res.bpm = bpm;
    const bool useFamily = res.onsets >= familyMinOnsets;
    if ((useFamily ? family : score) < minPeriodicity) { res.gate = "not_rhythmic"; res.bpm.reset(); return res; }

    if (st.snap)
    {
        double bestRel = INFINITY, bestBpm = 0;
        int bestN = 0;
        for (int n : loopBeats)
        {
            const double b = 60.0 * n / duration;
            const double rel = std::abs (bpm - b) / b;
            if (rel <= snapTolerance && rel < bestRel) { bestRel = rel; bestN = n; bestBpm = b; }
        }
        if (bestN > 0)
        {
            const double c = seamCorrelation (x, sampleRate, bestBpm, bestN);
            res.seamCorrelation = c;
            if (c >= seamMinCorrelation)
            {
                res.unsnappedBpm = bpm;
                res.bpm = bestBpm;
                res.snapped = true;
                res.loopBeats = bestN;
            }
        }
        if (v031 && ! res.snapped)
        {
            // Loop-length evidence: a seamless whole-beat loop length at least as salient (as a family).
            for (int n : loopBeats)
            {
                const double b = 60.0 * n / duration;
                if (! (lo <= b && b < hi)) continue;
                const double seam = seamCorrelation (x, sampleRate, b, n);
                if (seam >= seamMinCorrelation && familyOf (b) >= familyOf (bpm))
                {
                    res.unsnappedBpm = bpm;
                    res.seamCorrelation = seam;
                    res.bpm = b;
                    res.snapped = true;
                    res.loopBeats = n;
                    res.loopEvidence = true;
                    res.score = salience (r, b);
                    res.candidates.clear();
                    for (double c : { b / 2.0, b, b * 2.0 })
                    {
                        const double sv = salience (r, c);
                        res.candidates.push_back ({ c, std::isfinite (sv) ? std::optional<double> (sv) : std::nullopt });
                    }
                    break;
                }
            }
        }
    }
    return res;
}

} // namespace sv::analysis::ml
