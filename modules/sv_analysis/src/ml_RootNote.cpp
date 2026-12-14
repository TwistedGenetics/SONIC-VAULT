// Root note: port of root-note/0.3.0-proto with pitch-track/0.2.0-proto and polyphony/0.2.0-proto. Stream D,
// phase-4/ai-dsp. Mirrors cmndf_frames, frame_candidates, track, polyphony, _fifth_dyad, _runs,
// _settled_index, refine_f0 and root_note in prototypes/ai-dsp/svproto/pitch.py, operation for operation
// (sums in NumPy's pairwise order, medians as np.median, rounding half to even as Python's round).
#include "sv/analysis/ml_RootNote.h"
#include "sv/analysis/ml_Partials.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>

namespace sv::analysis::ml {

namespace {
constexpr int analysisRate = 22050;
constexpr int W = 1024;                 // YIN integration window
constexpr int hop = 256;
constexpr double trackFmin = 25.0;      // pitch-track/0.2.0-proto
constexpr double trackFmax = 2000.0;
constexpr int nThresholds = 100;
constexpr double betaA = 2.0, betaB = 18.0;
constexpr double absoluteMinProb = 0.01, switchProb = 0.01;
constexpr double maxJumpCents = 500.0, jumpFloor = 1e-8;
constexpr double stableStepCents = 20.0, minRunSeconds = 0.05, activeDb = -40.0, maxSeconds = 4.0;
constexpr double harmonicLockCents = 30.0;
const double nan = std::numeric_limits<double>::quiet_NaN();

struct Candidate { double hz, prob; };

/** (s, p) of the threshold prior: s = 1/100 .. 1, p ~ Beta(2, 18), normalised. */
const std::pair<std::vector<double>, std::vector<double>>& thresholdPrior()
{
    static const auto prior = []
    {
        std::vector<double> s (nThresholds), p (nThresholds);
        for (int k = 0; k < nThresholds; ++k)
        {
            s[(std::size_t) k] = (double) (k + 1) / (double) nThresholds;
            p[(std::size_t) k] = std::pow (s[(std::size_t) k], betaA - 1) * std::pow (1 - s[(std::size_t) k] + 1e-12, betaB - 1);
        }
        const double total = npSum (p.data(), p.size());
        for (auto& v : p) v /= total;
        return std::pair { s, p };
    }();
    return prior;
}

/** np.sum(p[(s > lo) & (s <= hi)]) for the sorted thresholds s. */
double priorMass (double lo, double hi, bool loExclusive = true)
{
    const auto& [s, p] = thresholdPrior();
    std::vector<double> sel;
    for (std::size_t k = 0; k < s.size(); ++k)
        if ((loExclusive ? s[k] > lo : true) && s[k] <= hi) sel.push_back (p[k]);
    return npSum (sel.data(), sel.size());
}

std::vector<Candidate> frameCandidates (const std::vector<double>& v)
{
    const int minLag = std::max (2, (int) std::floor ((double) analysisRate / trackFmax));
    const int maxLag = (int) v.size() - 2;
    std::vector<int> trough;
    for (int i = minLag; i < maxLag; ++i)
        if (v[(std::size_t) i] < v[(std::size_t) i - 1] && v[(std::size_t) i] <= v[(std::size_t) i + 1]) trough.push_back (i);
    if (trough.empty()) return {};
    std::vector<double> vals (trough.size()), probs (trough.size(), 0.0);
    for (std::size_t k = 0; k < trough.size(); ++k) vals[k] = v[(std::size_t) trough[k]];
    double prevMin = std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < trough.size(); ++k)
    {
        if (vals[k] < prevMin) probs[k] += priorMass (vals[k], std::min (prevMin, 1.0));
        prevMin = std::min (prevMin, vals[k]);
    }
    const auto deepest = (std::size_t) (std::min_element (vals.begin(), vals.end()) - vals.begin());
    probs[deepest] += absoluteMinProb * priorMass (0.0, vals[deepest], false);
    std::vector<Candidate> out;
    for (std::size_t k = 0; k < trough.size(); ++k)
    {
        if (! (probs[k] > 1e-6)) continue;
        const auto t = (std::size_t) trough[k];
        const double y0 = v[t - 1], y1 = v[t], y2 = v[t + 1];
        const double den = y0 - 2 * y1 + y2;
        const double tt = (double) t + (std::abs (den) > 1e-12 ? 0.5 * (y0 - y2) / den : 0.0);
        out.push_back ({ (double) analysisRate / tt, probs[k] });
    }
    return out;
}

double rmsDbNp (const double* x, std::size_t n)
{
    if (n == 0) return -INFINITY;
    std::vector<double> sq (n);
    for (std::size_t i = 0; i < n; ++i) sq[i] = x[i] * x[i];
    const double r = std::sqrt (npSum (sq.data(), n) / (double) n);
    return r > 0 ? 20.0 * std::log10 (r) : -INFINITY;
}

double medianNp (std::vector<double> v)
{
    std::sort (v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 ? v[n / 2] : (0. + v[n / 2 - 1] + v[n / 2]) / 2.0;
}

double meanNp (const std::vector<double>& v) { return npSum (v.data(), v.size()) / (double) v.size(); }

int roundHalfEven (double v) { return (int) std::nearbyint (v); }

std::vector<double> toDouble (const float* x, std::size_t n)
{
    std::vector<double> y (n);
    for (std::size_t i = 0; i < n; ++i) y[i] = (double) x[i];
    return y;
}

bool fifthDyad (const Partials& P, double f0, const std::vector<int>& h, const std::vector<bool>& on)
{
    const double fmax = std::min (5000.0, *std::max_element (P.f.begin(), P.f.end()) * 1.05);
    if (7 * f0 > fmax) return false;                                          // harmonics 5 and 7 not observable
    if (nearMagnitude (P, f0) >= std::pow (10.0, -30.0 / 20.0)) return false;  // harmonic 1 present
    std::set<int> hs;
    const double floor40 = std::pow (10.0, -40.0 / 20.0);
    for (std::size_t i = 0; i < P.f.size(); ++i)
        if (on[i] && P.a[i] >= floor40) hs.insert (h[i]);
    if (hs.empty()) return false;
    for (int k : hs)
        if (k % 2 && k % 3) return false;                                   // a partial off the 2-or-3 lattice
    return ! hs.count (5) && ! hs.count (7);
}

PolyphonyResult polyphonyOf (const std::vector<double>& seg, double sr, double f0)
{
    PolyphonyResult r;
    const Partials P = partialsOf (seg, sr);
    if (P.f.empty()) { r.verdict = "no_partials"; return r; }
    r.explained = explainedBy (P, f0);
    std::vector<int> h (P.f.size());
    std::vector<bool> on (P.f.size());
    std::optional<int> lowest;
    for (std::size_t i = 0; i < P.f.size(); ++i)
    {
        h[i] = (int) std::max (std::nearbyint (P.f[i] / f0), 1.0);
        const double tol = std::max (h[i] * f0 * centsFactor30(), 0.75 * P.resolutionHz);
        on[i] = std::abs (P.f[i] - h[i] * f0) <= tol;
        if (on[i] && P.a[i] >= 0.1) lowest = lowest ? std::min (*lowest, h[i]) : h[i];
    }
    r.lowestStrongHarmonic = lowest;
    if (r.explained < 0.8) r.verdict = "inharmonic";
    else if (! lowest || *lowest >= 3) r.verdict = "chord_suspected";
    else if (fifthDyad (P, f0, h, on)) r.verdict = "chord_suspected";
    else r.verdict = "single_pitch";
    return r;
}

double refineF0 (const std::vector<double>& seg, double sr, double f0)
{
    const Partials P = partialsOf (seg, sr);
    if (P.f.empty()) return f0;
    const double floor30 = std::pow (10.0, -30.0 / 20.0);
    double num = 0, den = 0;
    const double top = std::min (5000.0, *std::max_element (P.f.begin(), P.f.end()) * 1.05);
    for (int h = 1; h <= 10; ++h)
    {
        const double target = h * f0;
        if (target > top) break;
        const double tol = std::max (target * centsFactor30(), 0.75 * P.resolutionHz);
        std::vector<double> e, ef;
        for (std::size_t i = 0; i < P.f.size(); ++i)
            if (std::abs (P.f[i] - target) <= tol && P.a[i] >= floor30)
            {
                e.push_back (P.a[i] * P.a[i]);
                ef.push_back (e.back() * P.f[i]);
            }
        if (e.empty()) continue;
        const double se = npSum (e.data(), e.size());
        const double fh = npSum (ef.data(), ef.size()) / se;
        num += se * h * fh;
        den += se * h * h;
    }
    if (den <= 0) return f0;
    const double fr = num / den;
    return std::abs (1200.0 * std::log2 (fr / f0)) <= 30.0 ? fr : f0;
}
} // namespace

PitchTrack trackPitch (const float* x, std::int64_t frames, double sampleRate)
{
    PitchTrack tr;
    if (x == nullptr || frames <= 0 || ! (sampleRate > 0)) return tr;
    auto y = resampleTo (toDouble (x, (std::size_t) frames), sampleRate, analysisRate);

    // Cumulative-mean-normalised difference for every frame (cmndf_frames).
    const int maxLag = (int) std::ceil ((double) analysisRate / trackFmin);
    const std::size_t n = (std::size_t) (W + maxLag);
    std::vector<double> xp = y;
    if (xp.size() < n) xp.resize (n, 0.0);
    std::vector<std::size_t> starts;
    for (std::size_t s = 0; s + n <= xp.size(); s += hop) starts.push_back (s);
    const std::size_t m = nextPowerOfTwo (n + W);
    std::vector<std::vector<Candidate>> cands;
    std::vector<double> sq (n + 1), d ((std::size_t) maxLag + 1), dn ((std::size_t) maxLag + 1);
    std::vector<std::complex<double>> A (m), B (m);
    for (std::size_t s : starts)
    {
        const double* F = xp.data() + s;
        std::fill (A.begin(), A.end(), std::complex<double> (0.0, 0.0));
        std::fill (B.begin(), B.end(), std::complex<double> (0.0, 0.0));
        for (std::size_t j = 0; j < (std::size_t) W; ++j) A[j] = F[j];
        for (std::size_t j = 0; j < n; ++j) B[j] = F[j];
        fft (A);
        fft (B);
        for (std::size_t k = 0; k < m; ++k) A[k] = std::conj (A[k]) * B[k];
        fft (A, true);
        sq[0] = 0.0;
        for (std::size_t j = 0; j < n; ++j) sq[j + 1] = sq[j] + F[j] * F[j];
        const double e0 = sq[(std::size_t) W];
        for (int lag = 0; lag <= maxLag; ++lag)
        {
            const double r = A[(std::size_t) lag].real() * (1.0 / (double) m);
            const double et = sq[(std::size_t) (lag + W)] - sq[(std::size_t) lag];
            d[(std::size_t) lag] = std::max (e0 + et - 2.0 * r, 0.0);
        }
        d[0] = 0.0;
        dn[0] = 1.0;
        double cs = 0;
        for (int lag = 1; lag <= maxLag; ++lag)
        {
            cs += d[(std::size_t) lag];
            dn[(std::size_t) lag] = cs > 0 ? d[(std::size_t) lag] * (double) lag / cs : 1.0;
        }
        cands.push_back (frameCandidates (dn));
        tr.times.push_back (((double) s + (double) n / 2.0) / analysisRate);
        tr.rmsDb.push_back (rmsDbNp (y.data() + std::min (s, y.size()), std::min (n, y.size() - std::min (s, y.size()))));
    }

    // Viterbi over the candidates and one unvoiced state.
    const std::size_t T = cands.size();
    const double logStay = std::log (1 - switchProb), logSwitch = std::log (switchProb);
    std::vector<double> prev;
    std::vector<std::vector<int>> back (T);
    for (std::size_t t = 0; t < T; ++t)
    {
        const auto& c = cands[t];
        double pv = 0;
        for (const auto& k : c) pv += k.prob;
        std::vector<double> emis;
        for (const auto& k : c) emis.push_back (std::log (std::max (k.prob, 1e-12)));
        emis.push_back (std::log (std::max (1.0 - pv, 1e-3)));
        std::vector<double> score (emis.size());
        back[t].assign (emis.size(), -1);
        if (t == 0) score = emis;
        else
        {
            const auto& pc = cands[t - 1];
            const std::size_t nprev = pc.size();
            for (std::size_t j = 0; j < emis.size(); ++j)
            {
                double best;
                std::size_t arg = nprev;
                if (j < c.size())
                {
                    best = prev[nprev] + logSwitch;
                    for (std::size_t i = 0; i < nprev; ++i)
                    {
                        const double dc = std::abs (1200.0 * std::log2 (c[j].hz / pc[i].hz));
                        const double w = std::max (1.0 - dc / maxJumpCents, jumpFloor);
                        const double sc = prev[i] + logStay + std::log (w);
                        if (sc > best) { best = sc; arg = i; }
                    }
                }
                else
                {
                    best = prev[nprev] + logStay;
                    for (std::size_t i = 0; i < nprev; ++i)
                    {
                        const double sc = prev[i] + logSwitch;
                        if (sc > best) { best = sc; arg = i; }
                    }
                }
                score[j] = best + emis[j];
                back[t][j] = (int) arg;
            }
        }
        prev = std::move (score);
        tr.voicedProb.push_back (pv);
    }
    tr.f0.assign (T, nan);
    if (T)
    {
        auto j = (int) (std::max_element (prev.begin(), prev.end()) - prev.begin());
        for (std::size_t t = T; t-- > 0;)
        {
            if (j < (int) cands[t].size()) tr.f0[t] = cands[t][(std::size_t) j].hz;
            j = back[t][(std::size_t) j];
        }
    }
    return tr;
}

PolyphonyResult checkPolyphony (const float* segment, std::int64_t frames, double sampleRate, double f0)
{
    if (segment == nullptr || frames <= 1 || ! (sampleRate > 0) || ! (f0 > 0)) { PolyphonyResult r; r.verdict = "no_partials"; return r; }
    return polyphonyOf (toDouble (segment, (std::size_t) frames), sampleRate, f0);
}

double pyRoundDigits (double x, int digits)
{
    // glibc's printf rounds the exact binary value with ties to even, as CPython's round() does.
    char b[64];
    std::snprintf (b, sizeof b, "%.*f", digits, x);
    return std::strtod (b, nullptr);
}

namespace {
// octave_candidates (0.4.0): the note of f and the notes an octave below and above, low to high, rounded as the reference.
std::vector<OctaveCandidate> candidatesFor (const Partials& P, double f)
{
    std::vector<OctaveCandidate> out;
    const int m0 = roundHalfEven (69.0 + 12.0 * std::log2 (f / 440.0));
    for (int k : { -1, 0, 1 })
    {
        const double fc = std::ldexp (f, k);
        const double lvl = nearMagnitude (P, fc);
        out.push_back ({ m0 + 12 * k, pyRoundDigits (explainedBy (P, fc), 4),
                         lvl > 0 ? std::optional<double> (pyRoundDigits (20.0 * std::log10 (lvl), 2)) : std::nullopt });
    }
    return out;
}

// _refused_candidates (0.5.0, F-D27): on a refused gate, the candidates of the detuned series' centre when the material is
// one detuned harmonic series (>= 0.95 of the partial energy within 60 cents of the centre's harmonics) and not noise-like
// (flatness < 0.05). Evidence only: the gate stays and no root is reported.
void refusedCandidates (RootNoteResult& res, const std::vector<double>& seg, double sr)
{
    const Partials P = partialsOf (seg, sr);
    const double fc = seriesCentre (P);
    if (! (fc > 0)) return;
    res.seriesHz = fc;
    res.seriesExplained = explainedBy (P, fc, 60.0);
    res.spectralFlatness = spectralFlatness (seg, sr);
    if (*res.seriesExplained >= 0.95 && *res.spectralFlatness < 0.05) res.octaveCandidates = candidatesFor (P, fc);
}

// _series_harmonic (0.6.0, F-D29): a measured pitch f that is harmonic h = 2..5 of the centre of one detuned harmonic series
// over the whole analysed sound, and explains at least 0.2 less than that centre, is not the root.
void seriesHarmonic (RootNoteResult& res, const std::vector<double>& whole, double sr, double f)
{
    if (res.gate != "ok" && res.gate != "octave_ambiguous") return;
    const Partials P = partialsOf (whole, sr);
    const double fc = seriesCentre (P);
    if (! (fc > 0)) return;
    const int h = roundHalfEven (f / fc);
    if (h < 2 || h > 5 || std::abs (1200.0 * std::log2 (f / (h * fc))) > 50.0) return;
    const double exC = explainedBy (P, fc, 60.0), exF = explainedBy (P, f, 60.0);
    const double flat = spectralFlatness (whole, sr);
    if (exC >= 0.95 && flat < 0.05 && exF <= exC - 0.2)
    {
        res.seriesHz = fc;
        res.seriesExplained = exC;
        res.spectralFlatness = flat;
        res.octaveCandidates = candidatesFor (P, fc);
        res.rootMidi.reset();
        res.cents.reset();
        if (h == 2 || h == 4) res.gate = "octave_ambiguous";     // an octave of the centre: the pitch class stands
        else { res.gate = "series_harmonic"; res.pitchClass.reset(); }
    }
}
} // namespace

RootNoteResult estimateRootNote (const float* input, std::int64_t frames, double sampleRate, bool correctOctave, RootNoteMethod method)
{
    RootNoteResult res;
    const bool v060 = method == RootNoteMethod::v060;
    const bool v050 = method == RootNoteMethod::v050 || v060;          // 0.6.0 includes every 0.5.0 rule
    res.method = v060 ? rootNoteVersion060 : v050 ? rootNoteVersion050 : method == RootNoteMethod::v040 ? rootNoteVersion040 : rootNoteVersion;
    const double frameSeconds = (W + std::ceil ((double) analysisRate / trackFmin)) / analysisRate;
    double peak = 0;
    for (std::int64_t i = 0; input != nullptr && i < frames; ++i) peak = std::max (peak, std::abs ((double) input[i]));
    if (input == nullptr || frames <= 0 || peak < 1e-4) { res.gate = "silent"; return res; }
    if (! (sampleRate > 0)) { res.gate = "too_short"; return res; }
    const std::int64_t n = std::min (frames, (std::int64_t) (maxSeconds * sampleRate));
    if ((double) n < frameSeconds * sampleRate) { res.gate = "too_short"; return res; }
    const PitchTrack tr = trackPitch (input, n, sampleRate);
    const std::size_t T = tr.f0.size();
    if (T == 0) { res.gate = "too_short"; return res; }

    // Stable runs among active voiced frames.
    const double loudest = *std::max_element (tr.rmsDb.begin(), tr.rmsDb.end());
    std::vector<bool> active (T);
    for (std::size_t t = 0; t < T; ++t) active[t] = tr.rmsDb[t] >= loudest + activeDb;
    std::vector<std::vector<std::size_t>> all;
    std::vector<std::size_t> cur;
    for (std::size_t t = 0; t < T; ++t)
    {
        const bool ok = active[t] && ! std::isnan (tr.f0[t]);
        if (ok && ! cur.empty() && std::abs (1200.0 * std::log2 (tr.f0[t] / tr.f0[cur.back()])) <= stableStepCents) cur.push_back (t);
        else
        {
            if (! cur.empty()) all.push_back (cur);
            cur.clear();
            if (ok) cur.push_back (t);
        }
    }
    if (! cur.empty()) all.push_back (cur);
    const double hopSeconds = (double) hop / analysisRate;
    std::vector<std::vector<std::size_t>> runs;
    for (auto& r : all)
        if ((double) r.size() * hopSeconds >= minRunSeconds) runs.push_back (std::move (r));
    if (runs.empty())
    {
        res.gate = "atonal";
        if (v050) refusedCandidates (res, toDouble (input, (std::size_t) n), sampleRate);   // F-D27
        return res;
    }

    std::vector<double> med, energy;
    for (const auto& r : runs)
    {
        std::vector<double> f, e;
        for (auto t : r) { f.push_back (tr.f0[t]); e.push_back (std::pow (10.0, tr.rmsDb[t] / 10.0)); }
        med.push_back (medianNp (f));
        energy.push_back (npSum (e.data(), e.size()));
    }
    // root-note/0.3.0: skip later runs that are harmonic locks of the dominant run.
    const auto d = (std::size_t) (std::max_element (energy.begin(), energy.end()) - energy.begin());
    std::size_t settledI = d;
    for (std::size_t i = runs.size() - 1; i > d; --i)
    {
        const double ratio = med[i] / med[d];
        const int k = roundHalfEven (ratio);
        if (k >= 2 && std::abs (1200.0 * std::log2 (ratio / k)) <= harmonicLockCents && energy[i] < energy[d])
        {
            res.harmonicLocks.push_back ((int) i);
            continue;
        }
        settledI = i;
        break;
    }
    std::size_t longest = 0;
    for (std::size_t i = 1; i < runs.size(); ++i)
        if (runs[i].size() > runs[longest].size()) longest = i;
    const double settled = med[settledI];
    double attack = nan;
    for (std::size_t t = 0; t < T; ++t)
        if (active[t] && ! std::isnan (tr.f0[t])) { attack = tr.f0[t]; break; }
    res.gate = "ok";
    res.settledHz = settled;
    res.mainHz = med[longest];
    res.attackHz = attack;
    res.glideCents = 1200.0 * std::log2 (attack / settled);
    {
        std::vector<double> vp;
        for (auto t : runs[settledI]) vp.push_back (tr.voicedProb[t]);
        res.score = meanNp (vp);
    }
    for (std::size_t i = 0; i < runs.size(); ++i)
        res.runs.push_back ({ tr.times[runs[i].front()], tr.times[runs[i].back()], med[i] });

    // Spectral checks on the settled run's audio, at the input rate.
    const double halfSpan = 0.5 * (W + hop) / analysisRate;
    const auto a = std::max<std::int64_t> (0, (std::int64_t) ((tr.times[runs[settledI].front()] - halfSpan) * sampleRate));
    const auto b = std::min<std::int64_t> (n, (std::int64_t) ((tr.times[runs[settledI].back()] + halfSpan) * sampleRate));
    const auto seg = toDouble (input + a, (std::size_t) std::max<std::int64_t> (0, b - a));
    res.poly = polyphonyOf (seg, sampleRate, settled);
    if (res.poly->verdict != "single_pitch")
    {
        res.gate = "not_single_pitch";
        if (v050) refusedCandidates (res, seg, sampleRate);                                   // F-D27
        return res;
    }
    res.octave = checkOctave (input + a, b - a, sampleRate, settled);
    double f = settled;
    if (res.octave->verdict == "ambiguous" || res.octave->verdict == "weak_fundamental") res.gate = "octave_ambiguous";
    else if (correctOctave && (res.octave->verdict == "suspect_high" || res.octave->verdict == "suspect_low"))
    {
        res.octaveCorrected = *res.octave->shiftSemitones;
        f = settled * std::pow (2.0, res.octaveCorrected / 12.0);
        res.settledHz = f;
    }
    f = refineF0 (seg, sampleRate, f);
    res.settledHz = f;
    const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
    const int rounded = roundHalfEven (midi);
    res.pitchClass = ((rounded % 12) + 12) % 12;
    if (res.gate == "ok")
    {
        res.rootMidi = rounded;
        res.cents = 100.0 * (midi - rounded);
    }
    if (method == RootNoteMethod::v040 || v050)
        res.octaveCandidates = candidatesFor (partialsOf (seg, sampleRate), f);
    if (v060) seriesHarmonic (res, toDouble (input, (std::size_t) n), sampleRate, f);   // F-D29
    return res;
}

} // namespace sv::analysis::ml
