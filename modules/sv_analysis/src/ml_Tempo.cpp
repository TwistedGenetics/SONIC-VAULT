// Tempo estimation: port of tempo/0.2.0-proto, tempo/0.3.1-proto, tempo/0.4.0-proto and tempo/0.4.1-proto. Stream D, phase-4/ai-dsp. Each step names the Python line it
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
constexpr double pi = 3.14159265358979323846;

double timeFrame (double t) { return (t * analysisRate + (double) nFft / 2) / (double) hop; }
double frameTime (double j) { return (j * (double) hop - (double) nFft / 2) / analysisRate; }

// tempo/0.4.1: an onset is a hit (an attack) when, across its time, the mean square rises (30 ms before against
// 50 ms after) or the median absolute first difference more than doubles (count_hits).
constexpr double hitPreSeconds = 0.03, hitPostSeconds = 0.05, hitHfRatio = 2.0;

double medianNp (std::vector<double> v)
{
    std::sort (v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 ? v[n / 2] : (0. + v[n / 2 - 1] + v[n / 2]) / 2.0;
}

// hit_flags (0.4.1): for every onset, whether it is an attack.
std::vector<bool> hitFlags (const std::vector<double>& x, double sampleRate, const std::vector<std::size_t>& pk)
{
    const auto n = (std::ptrdiff_t) x.size();
    std::vector<double> d (x.size(), 0.0);
    for (std::ptrdiff_t i = 1; i < n; ++i) d[(std::size_t) i] = std::abs (x[(std::size_t) i] - x[(std::size_t) i - 1]);
    const auto preN = (std::ptrdiff_t) std::nearbyint (hitPreSeconds * sampleRate);
    const auto postN = (std::ptrdiff_t) std::nearbyint (hitPostSeconds * sampleRate);
    auto meanSquare = [&] (std::ptrdiff_t a, std::ptrdiff_t b)
    {
        std::vector<double> sq;
        for (std::ptrdiff_t k = a; k < b; ++k) sq.push_back (x[(std::size_t) k] * x[(std::size_t) k]);
        return sq.empty() ? 0.0 : npSum (sq.data(), sq.size()) / (double) sq.size();
    };
    auto median = [&] (std::ptrdiff_t a, std::ptrdiff_t b)
    {
        return b > a ? medianNp (std::vector<double> (d.begin() + a, d.begin() + b)) : 0.0;
    };
    std::vector<bool> flags;
    for (std::size_t p : pk)
    {
        const auto i = std::max<std::ptrdiff_t> (0, (std::ptrdiff_t) std::nearbyint (frameTime ((double) p) * sampleRate));
        const auto lo = std::max<std::ptrdiff_t> (0, i - preN);
        const auto preB = std::min (i, n), preA = std::min (lo, preB);         // x[lo:i], clipped as a slice
        const auto postA = std::min (i, n), postB = std::min (i + postN, n);   // x[i:i + postN]
        const double ePre = meanSquare (preA, preB), ePost = meanSquare (postA, postB);
        const double mPre = median (preA, preB), mPost = median (postA, postB);
        flags.push_back (ePost > ePre || mPost > hitHfRatio * mPre);
    }
    return flags;
}

// tempo/0.4.0 sparse-loop test.
constexpr double sparseMinAlignment = 0.75, sparseGridTolerance = 0.015, sparseMinBarRepeat = 0.17;
// tempo/0.5.0: a loop length whose alignment over at least 6 hits reaches 0.95 needs no bar repetition (F-D22); with
// fewer than 8 onsets, material whose percussive energy share is below 0.02 is not rhythmic (F-D8).
constexpr double sparseStrongAlignment = 0.95, minPercussive = 0.02;
constexpr int sparseStrongMinHits = 6;
// tempo/0.6.0: the phrase-level seam test (F-D22, loops whose two bars differ). A phrase is two bars; a loop of two
// phrases or more snaps when its seam correlates at least 0.98 with the boundary one phrase earlier.
constexpr int phraseBars = 2;
constexpr double phraseMinCorrelation = 0.98;
// tempo/0.7.0: the grid phase of the hits (F-D28)
constexpr double phaseReference = -0.015, phaseTolerance = 0.020, phaseSkipSeconds = 0.03;
constexpr std::size_t phaseMinHits = 4;

// hit_times (0.7.0): frame times of the hits, refined by parabolic interpolation of the onset envelope at each peak.
std::vector<double> hitTimes (const std::vector<double>& env, const std::vector<std::size_t>& pk, const std::vector<bool>& flags)
{
    std::vector<double> out;
    for (std::size_t i = 0; i < pk.size(); ++i)
    {
        if (! flags[i]) continue;
        const std::size_t p = pk[i];
        double j = (double) p;
        if (p > 0 && p + 1 < env.size())
        {
            const double a = env[p - 1], b = env[p], c = env[p + 1];
            const double d = a - 2.0 * b + c;
            if (d != 0.0) j += 0.5 * (a - c) / d;
        }
        out.push_back (frameTime (j));
    }
    return out;
}

// grid_phase (0.7.0): circular mean of the hit times after 30 ms, re the latency, modulo the 16th-note step of bpm (s).
std::optional<double> gridPhase (const std::vector<double>& times, double bpm)
{
    std::vector<double> t;
    for (double v : times)
        if (v > phaseSkipSeconds) t.push_back (v - phaseReference);
    if (t.size() < phaseMinHits) return std::nullopt;
    const double step = 15.0 / bpm;
    double re = 0, im = 0;
    for (double v : t)
    {
        const double a = 2.0 * pi * v / step;
        re += std::cos (a);
        im += std::sin (a);
    }
    re /= (double) t.size();
    im /= (double) t.size();
    return std::atan2 (im, re) / (2.0 * pi) * step;
}
constexpr std::size_t hpssFft = 2048, hpssHop = 512;

// _grid_alignment: the largest share of onset times within the tolerance of a grid of the period, over 48 phases.
double gridAlignment (const std::vector<double>& times, double period)
{
    double best = 0;
    for (int k = 0; k < 48; ++k)
    {
        const double ph = (double) k * (period / 48.0);
        std::size_t on = 0;
        for (double t : times)
            if (std::abs (pyMod (t - ph + period / 2.0, period) - period / 2.0) <= sparseGridTolerance) ++on;
        best = std::max (best, (double) on / (double) times.size());
    }
    return best;
}

struct LoopCandidate { double bpm; int n; double alignment, barRepeat; };

// _loop_candidates: every whole-beat loop length inside the preferred octave, with its two pieces of evidence. aligned
// (0.4.2): the onsets whose times enter the grid alignment (the hits); empty for every onset. The
// circular autocorrelation is needed at one (fractional) lag only, so its two neighbouring integer lags are summed
// directly: r[k] = sum_i e[i] e[(i + k) mod N] / sum_i e[i]^2, with r[N] = 1 appended as the reference does.
std::vector<LoopCandidate> loopCandidates (const std::vector<double>& env, const std::vector<std::size_t>& pk, double duration, double lo,
                                           const std::vector<bool>& aligned = {})
{
    std::vector<LoopCandidate> out;
    std::vector<double> times;
    for (std::size_t i = 0; i < pk.size(); ++i)
        if (aligned.empty() || aligned[i]) times.push_back (frameTime ((double) pk[i]));
    const auto j0 = (std::ptrdiff_t) std::nearbyint (timeFrame (0.0)), j1 = (std::ptrdiff_t) std::nearbyint (timeFrame (duration));
    const auto begin = std::clamp<std::ptrdiff_t> (j0, 0, (std::ptrdiff_t) env.size()), end = std::clamp<std::ptrdiff_t> (j1, begin, (std::ptrdiff_t) env.size());
    std::vector<double> e (env.begin() + begin, env.begin() + end);
    const std::size_t N = e.size();
    if (N < 16 || times.empty()) return out;
    const double mean = npSum (e.data(), N) / (double) N;
    for (auto& v : e) v -= mean;
    double r0 = 0;
    for (double v : e) r0 += v * v;
    auto circular = [&] (std::size_t k)
    {
        if (k >= N) return 1.0;
        double acc = 0;
        for (std::size_t i = 0; i < N; ++i) acc += e[i] * e[(i + k) % N];
        return r0 > 0 ? acc / r0 : acc;
    };
    for (int n : loopBeats)
    {
        const double b = 60.0 * n / duration;
        if (! (lo <= b && b < 2.0 * lo)) continue;
        const double lag = 4.0 * (double) N / (double) n;
        double rep = 0.0;
        if (lag >= 0 && lag < (double) N)                       // _interp over N + 1 values: 0 outside [0, N)
        {
            const auto i = (std::size_t) lag;
            const double f = lag - (double) i;
            rep = circular (i) * (1 - f) + circular (i + 1) * f;
        }
        out.push_back ({ b, n, gridAlignment (times, 15.0 / b), rep });
    }
    return out;
}

// percussive_share (0.5.0): energy of the percussive part of a median-filtering HPSS (2048-point Hann, hop 512, at
// 22.05 kHz; kernels 17 frames and 81 bins) over the total; 0 for no energy.
double percussiveShare (const std::vector<double>& x, double sampleRate)
{
    const auto y = resampleTo (x, sampleRate, analysisRate);
    const Spectrogram s = stftMagnitude (y, hpssFft, hpssHop);
    const auto mask = hpssPercussiveMask (s, 17, 81);
    std::vector<double> all (s.mag.size()), perc (s.mag.size());
    for (std::size_t i = 0; i < s.mag.size(); ++i)
    {
        all[i] = s.mag[i] * s.mag[i];
        const double v = s.mag[i] * mask[i];
        perc[i] = v * v;
    }
    const double total = npSum (all.data(), all.size());
    return total > 0 ? npSum (perc.data(), perc.size()) / total : 0.0;
}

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
double seamCorrelation (const std::vector<double>& x, double sampleRate, double bpm, int nBeats, int barsBack = 1)
{
    if (nBeats < 8) return NAN;
    const double duration = (double) x.size() / sampleRate;
    const double bar = 4 * 60.0 / bpm, beat = 60.0 / bpm;
    std::vector<double> twice (x);
    twice.insert (twice.end(), x.begin(), x.end());
    const auto env = onsetStrength (twice, sampleRate);
    const double a = timeFrame (duration - 0.5 * beat), b = timeFrame (duration + beat);
    const double shift = ((double) barsBack * bar) * analysisRate / (double) hop;   // barsBack = 1: bar * rate / hop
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

namespace {
// ---- tempo/0.8.0, files under 2 s (tempo_short.py): is this one 4/4 bar?
constexpr double shortBarLo = 118.0, shortBarHi = 200.0, shortMaxOffset = 0.025, shortMinAligned = 0.70, shortMinLead = 0.25;
constexpr double shortMinRepeat = 0.15, shortStrong = 0.36, shortPeakHeight = 0.12, shortPeakSpacing = 0.045, shortTail = 0.02;
constexpr double shortSwings[] = { 0.0, 0.08, 0.16, 0.24, 0.32 };
constexpr int shortMinHits = 6;

struct ShortGrid { double aligned = 0, swing = 0, offset = 0; };

// _aligned: the length of the hits' mean phase vector on the sixteenth grid of a file of `beats` beats, for the best swing.
ShortGrid shortGrid (const std::vector<double>& t, const std::vector<double>& a, double d, int beats)
{
    const double step = d / (4.0 * beats);
    std::vector<double> w (a.size());
    for (std::size_t i = 0; i < a.size(); ++i) w[i] = std::sqrt (a[i]);
    const double total = npSum (w.data(), w.size());
    ShortGrid best;
    for (double s : shortSwings)
    {
        double re = 0, im = 0;
        for (std::size_t i = 0; i < t.size(); ++i)
        {
            const double u = t[i] / step;
            const bool odd = pyMod (std::floor (u + 0.5 - 0.5 * s), 2.0) == 1.0;
            const double p = 2.0 * pi * (u - (odd ? s : 0.0));
            re += w[i] / total * std::cos (p);
            im += w[i] / total * std::sin (p);
        }
        const double length = std::hypot (re, im);
        if (length > best.aligned + 1e-9) best = { length, s, std::atan2 (im, re) / (2.0 * pi) * step };
    }
    return best;
}

void estimateShortLoop (const std::vector<double>& x, double sampleRate, TempoResult& res)
{
    const double d = (double) x.size() / sampleRate, bpm = 240.0 * sampleRate / (double) std::max<std::size_t> (1, x.size());
    res.gate = "too_short";
    if (! (bpm >= shortBarLo && bpm <= shortBarHi)) return;
    if (rmsDb (x) < silenceDb) { res.gate = "silent"; return; }
    res.gate = "undetermined";
    const auto env = onsetStrength (x, sampleRate);
    const double top = percentileLinear (env, 99.0);
    const auto pk = findPeaks (env, top > 0 ? shortPeakHeight * top : 1.0, (std::size_t) std::max (1, (int) (shortPeakSpacing * fps)));
    const auto flags = hitFlags (x, sampleRate, pk);
    const auto times = hitTimes (env, pk, flags);
    std::vector<double> t, a;
    for (std::size_t i = 0, k = 0; i < pk.size(); ++i)
    {
        if (! flags[i]) continue;
        const double at = times[k++] - phaseReference;
        if (at < d - shortTail) { t.push_back (at); a.push_back (env[pk[i]]); }
    }
    res.onsets = (int) t.size();
    if (t.size() < 2) return;
    const auto g = shortGrid (t, a, d, 4);
    double rival = 0;
    for (int b : { 3, 5, 7 }) rival = std::max (rival, shortGrid (t, a, d, b).aligned);
    bool hit[4] = {};
    for (double v : t) hit[(int) std::clamp (std::floor ((v - g.offset + d / 64.0) / (d / 4.0)), 0.0, 3.0)] = true;
    // the envelope wrapped round: the best repetition at a half bar, a beat or half a beat
    const auto j0 = (std::ptrdiff_t) std::nearbyint (timeFrame (0.0)), j1 = std::min ((std::ptrdiff_t) env.size(), (std::ptrdiff_t) std::nearbyint (timeFrame (d)));
    if (j1 <= j0) return;
    std::vector<double> e (env.begin() + j0, env.begin() + j1);
    const std::size_t N = e.size();
    const double mean = npSum (e.data(), N) / (double) N;
    for (auto& v : e) v -= mean;
    double r0 = 0;
    for (double v : e) r0 += v * v;
    auto circular = [&] (std::size_t k)
    {
        double acc = 0;
        for (std::size_t i = 0; i < N; ++i) acc += e[i] * e[(i + k) % N];
        return r0 > 0 ? acc / r0 : acc;
    };
    double repeat = -INFINITY;
    const double frames = std::nearbyint (timeFrame (d)) - (double) j0;
    for (double k : { 2.0, 4.0, 8.0 })
    {
        const double lag = frames / k;
        const auto i = (std::size_t) lag;
        const double f = lag - (double) i;
        repeat = std::max (repeat, circular (i) * (1 - f) + circular (i + 1) * f);
    }
    if ((int) t.size() < shortMinHits || ! (hit[0] && hit[1] && hit[2] && hit[3]) || g.aligned < shortMinAligned || std::abs (g.offset) > shortMaxOffset
        || g.aligned - rival < shortMinLead || repeat < shortMinRepeat) return;
    res.score = g.aligned;
    res.gridAlignment = g.aligned;
    res.barRepeat = repeat;
    res.loopBeats = 4;
    res.candidates = { { bpm / 2.0, std::nullopt }, { bpm, std::nullopt } };
    // which octave: a backbeat, or a hit on every beat
    const double step = d / 16.0, strongest = *std::max_element (a.begin(), a.end());
    auto strength = [&] (int k)
    {
        double m = 0;
        for (std::size_t i = 0; i < t.size(); ++i)
            if (std::abs (t[i] - g.offset - k * step) <= 0.35 * step) m = std::max (m, a[i]);
        return std::nearbyint (m / strongest * 1000.0) / 1000.0;       // the reference compares the value at three places
    };
    if (std::min (strength (4), strength (12)) >= shortStrong) { res.gate = "ok"; res.bpm = bpm; res.snapped = true; }
}
} // namespace

TempoResult estimateTempo (const float* mono, std::int64_t frames, double sampleRate, const TempoSettings& st)
{
    TempoResult res;
    if (st.method == TempoMethod::v080)
    {
        if (mono != nullptr && frames > 0 && sampleRate > 0 && (double) frames / sampleRate < minSeconds)
            estimateShortLoop (std::vector<double> (mono, mono + frames), sampleRate, res);
        else
        {
            auto same = st;                                       // 2 s or more: tempo/0.4.0, bit for bit
            same.method = TempoMethod::v040;
            res = estimateTempo (mono, frames, sampleRate, same);
        }
        res.method = tempoVersion080;
        return res;
    }
    const bool v070 = st.method == TempoMethod::v070;
    const bool v060 = st.method == TempoMethod::v060 || v070;       // 0.7.0 includes every 0.6.0 rule
    const bool v050 = st.method == TempoMethod::v050 || v060;       // 0.6.0 includes every 0.5.0 rule
    const bool v042 = st.method == TempoMethod::v042 || v050;       // 0.5.0 includes every 0.4.2 rule
    const bool v041 = st.method == TempoMethod::v041 || v042;       // 0.4.2 includes every 0.4.1 rule
    const bool v040 = st.method == TempoMethod::v040 || v041;       // 0.4.1 includes every 0.4.0 rule
    const bool v031 = st.method == TempoMethod::v031 || v040;       // 0.4.0 includes every 0.3.1 rule
    res.method = v070 ? tempoVersion070 : v060 ? tempoVersion060 : v050 ? tempoVersion050 : v042 ? tempoVersion042 : v041 ? tempoVersion041 : v040 ? tempoVersion
               : v031 ? tempoVersion031 : tempoVersion020;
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
    std::vector<bool> flags;
    if (v041)
    {
        flags = hitFlags (x, sampleRate, pk);
        res.hits = (int) std::count (flags.begin(), flags.end(), true);
        if (*res.hits < minOnsets) { res.gate = "not_rhythmic"; return res; }    // three hits (or fewer) are not a tempo
    }
    if (v050 && res.onsets < familyMinOnsets)
    {
        res.percussiveShare = percussiveShare (x, sampleRate);
        if (*res.percussiveShare < minPercussive) { res.gate = "not_rhythmic"; return res; }   // a pad's chord changes (F-D8)
    }

    const auto r = autocorrelation (env);
    // 0.7.0 (F-D28): a snap to b needs the hits on b's grid, counted from the file's start.
    const std::vector<double> times = v070 ? hitTimes (env, pk, flags) : std::vector<double> {};
    auto onGrid = [&] (double b)
    {
        if (! v070) return true;
        res.gridPhase = gridPhase (times, b);
        if (res.gridPhase && std::abs (*res.gridPhase) > phaseTolerance) { res.snapVetoed = true; return false; }
        return true;
    };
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
    const double lowOnsetScore = v040 ? salience (r, gateBpm) : score;     // F-D23 (0.4.0)
    if ((useFamily ? family : lowOnsetScore) < minPeriodicity)
    {
        res.gate = "not_rhythmic";
        res.bpm.reset();
        if (v040 && st.snap && res.onsets >= familyMinOnsets)
        {
            const auto cands = loopCandidates (env, pk, duration, lo, v042 ? flags : std::vector<bool> {});   // 0.4.2: over the hits
            for (const auto& c : cands)
                if ((c.alignment >= sparseMinAlignment && c.barRepeat >= sparseMinBarRepeat)
                    || (v050 && *res.hits >= sparseStrongMinHits && c.alignment >= sparseStrongAlignment))
                {
                    if (! onGrid (c.bpm)) break;            // 0.7.0: the first passing candidate is refused, no other is tried
                    res.gate = "ok";
                    res.bpm = c.bpm;
                    res.snapped = true;
                    res.loopBeats = c.n;
                    res.sparseLoop = true;
                    res.unsnappedBpm = bpm;
                    res.gridAlignment = c.alignment;
                    res.barRepeat = c.barRepeat;
                    res.score = salience (r, c.bpm);
                    res.candidates.clear();
                    for (double b : { c.bpm / 2.0, c.bpm, c.bpm * 2.0 })
                    {
                        const double sv = salience (r, b);
                        res.candidates.push_back ({ b, std::isfinite (sv) ? std::optional<double> (sv) : std::nullopt });
                    }
                    break;
                }
            if (! res.sparseLoop && ! cands.empty()) { res.gridAlignment = cands.front().alignment; res.barRepeat = cands.front().barRepeat; }
        }
        return res;
    }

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
            if (v060 && c < seamMinCorrelation && bestN >= 2 * 4 * phraseBars)   // F-D22: the phrase-level seam test
            {
                res.phraseSeam = seamCorrelation (x, sampleRate, bestBpm, bestN, phraseBars);
                if (*res.phraseSeam >= phraseMinCorrelation) res.phraseEvidence = "phrase_seam";
            }
            if ((c >= seamMinCorrelation || ! res.phraseEvidence.empty()) && ! onGrid (bestBpm))
                res.phraseEvidence.clear();
            else if (c >= seamMinCorrelation || ! res.phraseEvidence.empty())
            {
                res.unsnappedBpm = bpm;
                res.bpm = bestBpm;
                res.snapped = true;
                res.loopBeats = bestN;
                if (v041)        // the alternatives are those of the reported (snapped) tempo
                {
                    res.candidates.clear();
                    for (double b : { bestBpm / 2.0, bestBpm, bestBpm * 2.0 })
                    {
                        const double sv = salience (r, b);
                        res.candidates.push_back ({ b, std::isfinite (sv) ? std::optional<double> (sv) : std::nullopt });
                    }
                }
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
                std::optional<double> phraseSeam;          // 0.6.0: a loop of two phrases or more
                if (v060 && seam < seamMinCorrelation && n >= 2 * 4 * phraseBars)
                    phraseSeam = seamCorrelation (x, sampleRate, b, n, phraseBars);
                const bool phraseOk = phraseSeam && *phraseSeam >= phraseMinCorrelation;
                if ((seam >= seamMinCorrelation || phraseOk) && familyOf (b) >= familyOf (bpm) && onGrid (b))
                {
                    if (phraseOk) { res.phraseEvidence = "phrase_seam"; res.phraseSeam = phraseSeam; }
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
