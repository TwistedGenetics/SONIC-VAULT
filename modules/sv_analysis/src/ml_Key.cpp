// Key detection: port of key/0.2.0-proto. Stream D, phase-4/ai-dsp. Each step names the Python it reproduces
// (prototypes/ai-dsp/svproto/key.py and spectral.py).
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_Spectral.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace sv::analysis::ml {

namespace {
constexpr int analysisRate = 22050;
constexpr std::size_t nFft = 8192, hop = 1024;
constexpr double minSeconds = 2.0, silenceDb = -60.0, minHarmonicRatio = 0.85, entropyAtonal = 0.985;
constexpr double minCorrelation = 0.5, staticDistance = 0.15, segmentSeconds = 0.5, ambiguousMargin = 0.02;
constexpr double fmin = 55.0, fmax = 5000.0;
constexpr std::size_t maxPeaks = 80;
constexpr double pi = 3.14159265358979323846;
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
} // namespace

std::string KeyResult::name() const
{
    if (! tonic || ! minor) return {};
    return std::string (pcNames[*tonic]) + (*minor ? " minor" : " major");
}

KeyResult detectKey (const float* mono, std::int64_t frames, double sampleRate, KeyProfile profile)
{
    KeyResult res;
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

    // Harmonic change between 0.5 s segments with at least 10 % of the loudest segment's chroma.
    const auto per = (std::size_t) std::max (1L, std::lround (segmentSeconds * analysisRate / (double) hop));
    std::vector<std::array<double, 12>> segs;
    std::vector<double> mags;
    for (std::size_t i = 0; i < cf.size(); i += per)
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
    for (std::size_t i = 0; i < segs.size(); ++i)
        if (mags[i] >= 0.1 * maxMag && mags[i] > 0)
        {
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
    res.score = cands[0].r;
    res.margin = cands[0].r - cands[1].r;
    if (harmonicRatio < minHarmonicRatio) res.gate = "percussive";
    else if (entropy >= entropyAtonal || cands[0].r < minCorrelation) res.gate = "atonal";
    else if (change < staticDistance) res.gate = "static_harmony";
    else if (*res.margin < ambiguousMargin) res.gate = "ambiguous";
    else res.gate = "ok";
    if (res.gate == "ok") { res.tonic = cands[0].tonic; res.minor = cands[0].minor; }
    return res;
}

} // namespace sv::analysis::ml
