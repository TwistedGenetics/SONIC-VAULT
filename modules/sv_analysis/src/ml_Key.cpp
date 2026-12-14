// Key detection: port of key/0.2.0-proto and key/0.3.0-proto. Stream D, phase-4/ai-dsp. Each step names the Python it reproduces
// (prototypes/ai-dsp/svproto/key.py and spectral.py).
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>
#include <utility>

namespace sv::analysis::ml {

namespace {
constexpr int analysisRate = 22050;
constexpr std::size_t nFft = 8192, hop = 1024;
constexpr double minSeconds = 2.0, silenceDb = -60.0, minHarmonicRatio = 0.85, entropyAtonal = 0.985;
constexpr double minCorrelation = 0.5, staticDistance = 0.15, segmentSeconds = 0.5, ambiguousMargin = 0.02;
constexpr double fmin = 55.0, fmax = 5000.0;
constexpr std::size_t maxPeaks = 80;
constexpr double pi = 3.14159265358979323846;
// key/0.3.0-proto
constexpr double openingDb = -10.0, seriesFmin = 25.0, seriesFloorDb = -40.0, seriesStrongDb = -20.0;
constexpr double seriesTolCents = 30.0, seriesExplained = 0.9, seriesSameCents = 50.0;
// key/0.4.0
constexpr double bassFrameDb = -20.0, leadingToneMin = 0.15, pairBassRatio = 3.0;
// key/0.6.0: scale ambiguity (F-D24) and one chord (F-D12)
constexpr double scaleUsedLevel = 0.2, chordStayRatio = 0.2;
// key/0.5.0 scale fit (F-D24, F-D25): the major scale; the natural minor scale plus its raised 7th.
constexpr int majorScale[7] = { 0, 2, 4, 5, 7, 9, 11 };
constexpr int minorScale[8] = { 0, 2, 3, 5, 7, 8, 10, 11 };
const char* const pcNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

// Krumhansl & Kessler (1982) and Temperley (2007) profiles, tonic first (values as in the reference; to be
// checked against the original publications before production use, survey section 5).
constexpr double kkMajor[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
constexpr double kkMinor[12] = { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
constexpr double tMajor[12] = { 0.748, 0.060, 0.488, 0.082, 0.670, 0.460, 0.096, 0.715, 0.104, 0.366, 0.057, 0.400 };
constexpr double tMinor[12] = { 0.712, 0.084, 0.474, 0.618, 0.049, 0.460, 0.105, 0.747, 0.404, 0.067, 0.133, 0.330 };

double pearson12 (const double* a, const double* b)
{
    double ma = 0, mb = 0;
    for (int i = 0; i < 12; ++i) { ma += a[i]; mb += b[i]; }
    ma /= 12.0; mb /= 12.0;
    double ab = 0, aa = 0, bb = 0;
    for (int i = 0; i < 12; ++i)
    {
        const double x = a[i] - ma, y = b[i] - mb;
        ab += x * y; aa += x * x; bb += y * y;
    }
    const double den = std::sqrt (aa * bb);
    return den > 0 ? ab / den : 0.0;
}

// spectral.tuning_offset_from
double tuningOffset (const Spectrogram& s, double binHz)
{
    double re = 0, im = 0;
    for (std::size_t t = 0; t < s.frames; ++t)
        for (const auto& p : peaks (&s.mag[t * s.bins], s.bins, binHz, -40.0, fmin, fmax))
        {
            const double dev = pyMod (69.0 + 12.0 * std::log2 (p.hz / 440.0), 1.0);
            re += p.mag * std::cos (2 * pi * dev);
            im += p.mag * std::sin (2 * pi * dev);
        }
    if (re == 0 && im == 0) return 0.0;
    const double c = std::atan2 (im, re) / (2 * pi) * 100.0;
    return pyMod (c + 50.0, 100.0) - 50.0;
}

// spectral.chroma_frames with harmonic_weighting = True, octave_exempt = True (key/0.2.0-proto).
std::vector<std::array<double, 12>> chromaFrames (const Spectrogram& s, double binHz, double tuning)
{
    const double ref = 440.0 * std::pow (2.0, tuning / 1200.0);
    std::vector<std::array<double, 12>> out (s.frames);
    for (std::size_t t = 0; t < s.frames; ++t)
    {
        out[t].fill (0.0);
        auto pk = peaks (&s.mag[t * s.bins], s.bins, binHz, -60.0, fmin, fmax);
        if (pk.empty()) continue;
        if (pk.size() > maxPeaks)
        {
            std::vector<std::size_t> idx (pk.size());
            std::iota (idx.begin(), idx.end(), 0);
            std::stable_sort (idx.begin(), idx.end(), [&] (std::size_t a, std::size_t b) { return pk[a].mag > pk[b].mag; });
            idx.resize (maxPeaks);
            std::sort (idx.begin(), idx.end());
            std::vector<Peak> kept;
            for (auto i : idx) kept.push_back (pk[i]);
            pk.swap (kept);
        }
        std::vector<double> w (pk.size(), 1.0);
        for (std::size_t i = 1; i < pk.size(); ++i)
        {
            double minH = INFINITY;
            for (std::size_t j = 0; j < i; ++j)
            {
                if (! (pk[j].mag >= pk[i].mag)) continue;
                const double h = std::nearbyint (pk[i].hz / pk[j].hz);
                if (h < 2 || h > 8 || h == 2 || h == 4 || h == 8) continue;
                const double dev = std::abs (1200.0 * std::log2 (pk[i].hz / (std::max (h, 1.0) * pk[j].hz)));
                if (dev <= 15.0) minH = std::min (minH, h);
            }
            if (std::isfinite (minH)) w[i] = 1.0 / minH;
        }
        for (std::size_t i = 0; i < pk.size(); ++i)
        {
            const double midi = 69.0 + 12.0 * std::log2 (pk[i].hz / ref);
            const double nearest = std::nearbyint (midi);
            const double c = std::cos (pi * (midi - nearest));
            const int pc = (int) pyMod (nearest, 12.0);
            out[t][(std::size_t) pc] += pk[i].mag * w[i] * c * c;
        }
    }
    return out;
}
/** key._lowest_strong: the lowest partial within seriesStrongDb of the strongest, and the partials. */
std::optional<double> lowestStrong (const double* row, std::size_t bins, double binHz, std::vector<Peak>& pk)
{
    pk = peaks (row, bins, binHz, seriesFloorDb, seriesFmin, (double) (bins - 1) * binHz);
    if (pk.empty()) return std::nullopt;
    double top = pk.front().mag;
    for (const auto& p : pk) top = std::max (top, p.mag);
    const double thr = top * std::pow (10.0, seriesStrongDb / 20.0);
    std::optional<double> low;
    for (const auto& p : pk)
        if (p.mag >= thr) low = low ? std::min (*low, p.hz) : p.hz;
    return low;
}

/** key._one_series: (lowest strong partial, whether its harmonic series explains >= 90 % of the energy). */
std::pair<std::optional<double>, bool> oneSeries (const std::vector<double>& row, double binHz)
{
    std::vector<Peak> pk;
    const auto f = lowestStrong (row.data(), row.size(), binHz, pk);
    if (! f) return { std::nullopt, false };
    double tot = 0, on = 0;
    for (const auto& p : pk)
    {
        const double e = p.mag * p.mag;
        tot += e;
        const double k = std::max (1.0, std::nearbyint (p.hz / *f));
        if (p.hz >= 0.5 * *f && std::abs (1200.0 * std::log2 (p.hz / (k * *f))) <= seriesTolCents) on += e;
    }
    return { f, tot > 0 && on / tot >= seriesExplained };
}
} // namespace

std::string KeyResult::name() const
{
    if (! tonic || ! minor) return {};
    return std::string (pcNames[*tonic]) + (*minor ? " minor" : " major");
}

KeyResult detectKey (const float* mono, std::int64_t frames, double sampleRate, KeyProfile profile, KeyMethod method)
{
    KeyResult res;
    const bool v060 = method == KeyMethod::v060;
    const bool v050 = method == KeyMethod::v050 || v060;           // 0.6.0 includes every 0.5.0 rule
    const bool v04x = method == KeyMethod::v040 || v050;           // 0.5.0 includes every 0.4.0 rule
    res.method = method == KeyMethod::v030 ? keyVersion : method == KeyMethod::v040 ? keyVersion040
               : v060 ? keyVersion060 : v050 ? keyVersion050 : keyVersion020;
    if (mono == nullptr || frames <= 0 || ! (sampleRate > 0) || (double) frames < minSeconds * sampleRate) { res.gate = "too_short"; return res; }
    std::vector<double> x ((std::size_t) frames);
    for (std::int64_t i = 0; i < frames; ++i) x[(std::size_t) i] = (double) mono[i];
    if (rmsDb (x) < silenceDb) { res.gate = "silent"; return res; }
    x = resampleTo (x, sampleRate, analysisRate);

    Spectrogram s = stftMagnitude (x, nFft, hop);
    const double binHz = rfftBinHz (nFft, analysisRate);
    const auto mask = hpssHarmonicMask (s, 17, 81);
    double eS = 0, eH = 0;
    for (std::size_t i = 0; i < s.mag.size(); ++i)
    {
        eS += s.mag[i] * s.mag[i];
        s.mag[i] *= mask[i];
        eH += s.mag[i] * s.mag[i];
    }
    const double harmonicRatio = eH / std::max (eS, 1e-30);
    res.harmonicRatio = harmonicRatio;
    const double tuning = tuningOffset (s, binHz);
    res.tuningCents = tuning;
    const auto cf = chromaFrames (s, binHz, tuning);
    std::array<double, 12> c {};
    for (const auto& row : cf)
        for (int k = 0; k < 12; ++k) c[(std::size_t) k] += row[(std::size_t) k];
    double total = 0;
    for (double v : c) total += v;
    if (! (total > 0)) { res.gate = "atonal"; return res; }
    double entropy = 0;
    for (double v : c)
        if (v > 0) { const double p = v / total; entropy -= p * std::log (p); }
    entropy /= std::log (12.0);

    // Harmonic change between 0.5 s segments with at least 10 % of the loudest segment's chroma. 0.5.0 (F-D12): full
    // segments only; the file's partial last segment (its release) is left out, unless no segment is full.
    const auto per = (std::size_t) std::max (1L, std::lround (segmentSeconds * analysisRate / (double) hop));
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < cf.size(); i += per)
        if (! v050 || i + per <= cf.size()) starts.push_back (i);
    if (starts.empty()) starts.push_back (0);
    std::vector<std::array<double, 12>> segs;
    std::vector<double> mags;
    for (std::size_t i : starts)
    {
        std::array<double, 12> v {};
        for (std::size_t t = i; t < std::min (cf.size(), i + per); ++t)
            for (int k = 0; k < 12; ++k) v[(std::size_t) k] += cf[t][(std::size_t) k];
        double m = 0;
        for (double e : v) m += e * e;
        segs.push_back (v);
        mags.push_back (std::sqrt (m));
    }
    const double maxMag = mags.empty() ? 0.0 : *std::max_element (mags.begin(), mags.end());
    std::vector<std::array<double, 12>> unit;
    std::vector<std::size_t> loud;
    for (std::size_t i = 0; i < segs.size(); ++i)
        if (mags[i] >= 0.1 * maxMag && mags[i] > 0)
        {
            loud.push_back (i);
            auto v = segs[i];
            for (auto& e : v) e /= mags[i];
            unit.push_back (v);
        }
    double change = 0;
    for (std::size_t i = 0; i < unit.size(); ++i)
        for (std::size_t j = i + 1; j < unit.size(); ++j)
        {
            double d = 0;
            for (int k = 0; k < 12; ++k) d += unit[i][(std::size_t) k] * unit[j][(std::size_t) k];
            change = std::max (change, 1.0 - d);
        }
    res.harmonicChange = change;
    // 0.6.0: each loud segment relative to its strongest pitch class (raw chroma, not the unit vectors above).
    std::vector<std::array<double, 12>> relSegs;
    if (v060)
        for (std::size_t i : loud)
        {
            const double m = *std::max_element (segs[i].begin(), segs[i].end());
            if (! (m > 0)) continue;
            auto v = segs[i];
            for (auto& e : v) e /= m;
            relSegs.push_back (v);
        }

    // correlate_profiles: 24 rotations (np.roll), best first (stable sort).
    const double* major = profile == KeyProfile::krumhansl ? kkMajor : tMajor;
    const double* minorP = profile == KeyProfile::krumhansl ? kkMinor : tMinor;
    std::vector<KeyCandidate> cands;
    for (int tonic = 0; tonic < 12; ++tonic)
    {
        double rMaj[12], rMin[12];
        for (int i = 0; i < 12; ++i) { rMaj[i] = major[(i - tonic + 12) % 12]; rMin[i] = minorP[(i - tonic + 12) % 12]; }
        cands.push_back ({ tonic, false, pearson12 (c.data(), rMaj) });
        cands.push_back ({ tonic, true, pearson12 (c.data(), rMin) });
    }
    std::stable_sort (cands.begin(), cands.end(), [] (const KeyCandidate& a, const KeyCandidate& b) { return a.r > b.r; });
    const double cmax = *std::max_element (c.begin(), c.end());
    for (int k = 0; k < 12; ++k) res.chroma[(std::size_t) k] = c[(std::size_t) k] / cmax;
    res.candidates.assign (cands.begin(), cands.begin() + 5);
    // 0.5.0 scale fit (F-D24, F-D25): the keys whose scale leaves the least chroma energy outside it, with their
    // relative keys; the profile chooses among them. Sums run in pitch-class order, as the reference's sum().
    std::vector<KeyCandidate> pool = cands;
    if (v050)
    {
        auto outside = [&] (const KeyCandidate& k)
        {
            bool in[12] = {};
            if (k.minor) for (int d : minorScale) in[(k.tonic + d) % 12] = true;
            else for (int d : majorScale) in[(k.tonic + d) % 12] = true;
            double o = 0;
            for (int q = 0; q < 12; ++q)
                if (! in[q]) o += c[(std::size_t) q];
            return o / total;
        };
        double least = INFINITY;
        for (const auto& k : cands) least = std::min (least, outside (k));
        bool fit[12][2] = {};
        for (const auto& k : cands)
            if (outside (k) <= least)
            {
                fit[k.tonic][k.minor ? 1 : 0] = true;
                if (k.minor) fit[(k.tonic + 3) % 12][0] = true;    // the relative major
                else fit[(k.tonic + 9) % 12][1] = true;            // the relative minor
            }
        pool.clear();
        for (const auto& k : cands)
            if (fit[k.tonic][k.minor ? 1 : 0]) pool.push_back (k);
        if (v060 && ! relSegs.empty())
        {
            // F-D24, F-D12: the relative pairs whose scale holds every used pitch class (presence: the largest share of a
            // loud segment's strongest pitch class).
            std::array<double, 12> presence {};
            for (const auto& v : relSegs)
                for (int k = 0; k < 12; ++k) presence[(std::size_t) k] = std::max (presence[(std::size_t) k], v[(std::size_t) k]);
            for (int M = 0; M < 12; ++M)
            {
                const int m = (M + 9) % 12;
                bool in[12] = {};
                for (int d : minorScale) in[(m + d) % 12] = true;      // holds the relative major's scale
                double out = -INFINITY;
                for (int q = 0; q < 12; ++q)
                    if (! in[q]) out = std::max (out, presence[(std::size_t) q]);
                if (out < scaleUsedLevel) res.scalePairs.push_back ({ M, m, out });
            }
            std::stable_sort (res.scalePairs.begin(), res.scalePairs.end(),
                              [] (const ScalePair& a, const ScalePair& b) { return a.outside < b.outside; });
        }
    }
    const KeyCandidate best = pool[0];
    res.score = best.r;
    res.margin = best.r - (v050 ? (pool.size() > 1 ? pool[1].r : best.r - 1.0) : cands[1].r);
    res.tonic = best.tonic;
    res.minor = best.minor;
    bool isStatic = change < staticDistance;
    bool pairAmbiguous = false;
    if (method == KeyMethod::v030 || v04x)
    {
        res.tonicEvidence = "profile";
        // Single harmonic series in every loud segment, on one lowest partial (F-D12). Segment spectra are the
        // mean of the harmonic spectrogram's frames, summed frame by frame as NumPy's axis-0 mean.
        std::vector<double> lows;
        bool allSeries = true;
        for (std::size_t i : loud)
        {
            const std::size_t t0 = starts[i], t1 = std::min (s.frames, starts[i] + per);
            std::vector<double> row (s.bins, 0.0);
            for (std::size_t t = t0; t < t1; ++t)
                for (std::size_t k = 0; k < s.bins; ++k) row[k] += s.at (t, k);
            for (auto& v : row) v /= (double) (t1 - t0);
            const auto [f, one] = oneSeries (row, binHz);
            allSeries = allSeries && one;
            if (f) lows.push_back (*f);
        }
        res.singleSeries = ! lows.empty() && allSeries
                           && 1200.0 * std::log2 (*std::max_element (lows.begin(), lows.end()) / *std::min_element (lows.begin(), lows.end())) <= seriesSameCents;
        isStatic = isStatic || *res.singleSeries;
    }
    if (v060)
    {
        // F-D12: one chord, whose beating moves the chroma but none of its tones leaves: every used pitch class stays at
        // 0.2 of its own largest share in every loud full segment.
        bool one = relSegs.size() >= 2;
        for (int k = 0; k < 12 && one; ++k)
        {
            double hi = 0, lo = INFINITY;
            for (const auto& v : relSegs) { hi = std::max (hi, v[(std::size_t) k]); lo = std::min (lo, v[(std::size_t) k]); }
            if (hi >= scaleUsedLevel && lo < chordStayRatio * hi) one = false;
        }
        res.oneChord = one;
        isStatic = isStatic || one;
    }
    if (v04x)
    {
        // Bass histogram: the lowest strong note of every frame within 20 dB of the loudest frame.
        std::vector<double> e (s.frames), sq (s.bins);
        for (std::size_t t = 0; t < s.frames; ++t)
        {
            for (std::size_t k = 0; k < s.bins; ++k) sq[k] = s.at (t, k) * s.at (t, k);
            e[t] = npSum (sq.data(), sq.size());
        }
        const double eMax = e.empty() ? 0.0 : *std::max_element (e.begin(), e.end());
        const double ref = 440.0 * std::pow (2.0, tuning / 1200.0);
        std::array<double, 12> bass {};
        std::vector<Peak> pk;
        for (std::size_t t = 0; t < s.frames; ++t)
            if (e[t] >= eMax * std::pow (10.0, bassFrameDb / 10.0))
                if (const auto f = lowestStrong (&s.mag[t * s.bins], s.bins, binHz, pk))
                    bass[(std::size_t) pyMod (std::nearbyint (69.0 + 12.0 * std::log2 (*f / ref)), 12.0)] += 1.0;
        const double bassTotal = npSum (bass.data(), 12);
        if (bassTotal > 0)
            for (auto& v : bass) v /= bassTotal;
        res.bassChroma = bass;
        const int mTonic = best.minor ? best.tonic : (best.tonic + 9) % 12;
        const int majTonic = best.minor ? (best.tonic + 3) % 12 : best.tonic;
        const auto relIt = std::find_if (cands.begin(), cands.end(), [&] (const KeyCandidate& k)
                                         { return best.minor ? (k.tonic == majTonic && ! k.minor) : (k.tonic == mTonic && k.minor); });
        // 0.5.0: the relative key belongs to the scale-fit keys, so the pair is decided whatever its correlation.
        if (relIt->r >= minCorrelation || v050)
        {
            const KeyCandidate rel = *relIt;
            const KeyCandidate minorK = best.minor ? best : rel, majorK = best.minor ? rel : best;
            double others = -INFINITY;
            if (v050)       // the pair's lead over the best other scale-fit key (best - 1 when there is none)
            {
                bool any = false;
                for (const auto& k : pool)
                    if (! ((k.tonic == mTonic && k.minor) || (k.tonic == majTonic && ! k.minor))) { others = std::max (others, k.r); any = true; }
                if (! any) others = best.r - 1.0;
            }
            else
                for (auto it = cands.begin() + 1; it != cands.end(); ++it)
                    if (it != relIt) others = std::max (others, it->r);
            res.margin = best.r - others;
            std::optional<KeyCandidate> chosen;
            if (res.chroma[(std::size_t) ((mTonic + 11) % 12)] >= leadingToneMin) { chosen = minorK; res.tonicEvidence = "leading_tone"; }
            else if (bass[(std::size_t) mTonic] > 0 && bass[(std::size_t) mTonic] >= pairBassRatio * bass[(std::size_t) majTonic]) { chosen = minorK; res.tonicEvidence = "bass"; }
            else if (bass[(std::size_t) majTonic] > 0 && bass[(std::size_t) majTonic] >= pairBassRatio * bass[(std::size_t) mTonic]) { chosen = majorK; res.tonicEvidence = "bass"; }
            else { pairAmbiguous = true; res.relativePair = { majorK, minorK }; }
            if (chosen) { res.tonic = chosen->tonic; res.minor = chosen->minor; res.score = chosen->r; }
        }
    }
    if (method == KeyMethod::v030)
    {
        // Opening bass (F-D11): the lowest strong note of the first frame within 10 dB of the loudest.
        std::vector<double> e (s.frames), sq (s.bins);
        for (std::size_t t = 0; t < s.frames; ++t)
        {
            for (std::size_t k = 0; k < s.bins; ++k) sq[k] = s.at (t, k) * s.at (t, k);
            e[t] = npSum (sq.data(), sq.size());
        }
        const double eMax = *std::max_element (e.begin(), e.end());
        std::size_t first = 0;
        while (first < e.size() && ! (e[first] >= eMax * std::pow (10.0, openingDb / 10.0))) ++first;
        std::vector<Peak> pk;
        if (first < e.size())
            if (const auto f = lowestStrong (&s.mag[first * s.bins], s.bins, binHz, pk))
            {
                const double ref = 440.0 * std::pow (2.0, tuning / 1200.0);
                res.openingBass = (int) pyMod (std::nearbyint (69.0 + 12.0 * std::log2 (*f / ref)), 12.0);
            }
        const int relTonic = (cands[0].tonic + 9) % 12;
        if (! cands[0].minor && res.openingBass == relTonic)
        {
            const auto rel = std::find_if (cands.begin(), cands.end(), [&] (const KeyCandidate& k) { return k.tonic == relTonic && k.minor; });
            if (rel->r >= minCorrelation)
            {
                double others = -INFINITY;
                for (auto it = cands.begin() + 1; it != cands.end(); ++it)
                    if (it != rel) others = std::max (others, it->r);
                res.tonic = rel->tonic;
                res.minor = true;
                res.score = rel->r;
                res.margin = cands[0].r - others;
                res.tonicEvidence = "opening_bass";
            }
        }
    }
    if (harmonicRatio < minHarmonicRatio) res.gate = "percussive";
    else if (entropy >= entropyAtonal || best.r < minCorrelation) res.gate = "atonal";
    else if (isStatic) res.gate = "static_harmony";
    else if (res.scalePairs.size() > 1) res.gate = "scale_ambiguous";
    else if (*res.margin < ambiguousMargin) res.gate = "ambiguous";
    else if (pairAmbiguous) res.gate = "relative_ambiguous";
    else res.gate = "ok";
    if (res.gate != "relative_ambiguous") res.relativePair.clear();
    if (res.gate != "ok") { res.tonic.reset(); res.minor.reset(); }
    return res;
}

} // namespace sv::analysis::ml
