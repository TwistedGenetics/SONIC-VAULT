#include "sv/analysis/Features.h"
#include <ebur128.h>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <shared_mutex>

namespace sv::analysis {

static std::optional<double> toDb (double linear)
{
    if (! (linear > 0)) return std::nullopt;
    return 20.0 * std::log10 (linear);
}

namespace {
/** SV-R31: libebur128 1.2.6 keeps gating and histogram tables in file-scope variables that
    ebur128_init rewrites on every call and that ebur128_add_frames_float, _loudness_momentary,
    _loudness_global and _loudness_range read. Every libebur128 call in SONIC-VAULT holds this lock:
    shared for those that may read the tables, exclusive for ebur128_init. Scan workers still measure
    in parallel; only starting a file waits for the calls already in progress. */
std::shared_mutex& ebur128Tables()
{
    static std::shared_mutex m;
    return m;
}
} // namespace

struct Analyser::Impl
{
    struct Chan
    {
        double sum = 0, sumSq = 0, peak = 0;
        // clipping
        int run = 0, runSign = 0;
        double runValue = 0, entry = 0, prev = 0;
        std::int64_t events = 0, clipSamples = 0, longest = 0, fullScale = 0;
        // DC
        double blockSum = 0, blockSumSq = 0;
        std::int64_t blockN = 0, quietBlocks = 0;
        double quietSum = 0, quietSumSq = 0;
        std::int64_t crossings = 0;
        int lastSign = 0;
    };
    int rate, channels;
    std::int64_t frames = 0;
    double peak = 0;
    std::vector<Chan> ch;
    SourceFormat format;
    double fsThreshold = Analyser::clipThreshold, abrupt = Analyser::abruptMargin, plateauTol = Analyser::floatPlateauTolerance;
    std::int64_t blockFrames = 1;
    double maxAbs = 0;
    std::int64_t firstLoud = -1, lastLoud = -1;
    ebur128_state* ebu = nullptr;
    std::vector<float> chunk;            // 100 ms blocks for momentary loudness
    std::int64_t chunkFrames = 0, chunkFill = 0;
    double maxMomentary = -HUGE_VAL;
    std::vector<float> mono;             // first pitchSeconds, for pitch

    Impl (int r, int c, SourceFormat fmt) : rate (std::max (1, r)), channels (std::max (1, c)), ch ((size_t) channels), format (fmt)
    {
        // Integer PCM: full scale is the largest code; within 1.5 LSB counts as full scale, and a
        // plateau holds one code (within 1.5 LSB).
        if (! fmt.isFloat && ! fmt.lossy && fmt.bitDepth >= 8 && fmt.bitDepth <= 32)
        {
            const double lsb = std::ldexp (1.0, -(fmt.bitDepth - 1));
            fsThreshold = 1.0 - 1.5 * lsb;
            abrupt = std::max (Analyser::abruptMargin, 2.0 * lsb);
            plateauTol = 1.5 * lsb;
        }
        blockFrames = std::max<std::int64_t> (1, (std::int64_t) std::lround (rate * Analyser::dcBlockSeconds));
        if (channels <= 64)
        {
            {
                // SV-R31: ebur128_init writes the library's file-scope tables; it runs exclusively.
                std::unique_lock<std::shared_mutex> lock (ebur128Tables());
                ebu = ebur128_init ((unsigned) channels, (unsigned long) rate,
                                    EBUR128_MODE_I | EBUR128_MODE_M | EBUR128_MODE_LRA | EBUR128_MODE_TRUE_PEAK);
            }
            // A mono file is heard on both speakers: weight it as dual mono so mono and stereo
            // versions of the same sound measure the same loudness.
            if (ebu && channels == 1) ebur128_set_channel (ebu, 0, EBUR128_DUAL_MONO);
        }
        chunkFrames = std::max<std::int64_t> (1, rate / 10);
        chunk.resize ((size_t) (chunkFrames * channels));
        mono.reserve ((size_t) std::min<double> (pitchSeconds * rate, 1 << 22));
    }
    ~Impl() { if (ebu) ebur128_destroy (&ebu); }

    /** Ends the current plateau on one channel. A plateau of at least hardClipMinRun samples that
        was entered or left abruptly (the neighbouring sample at least `abrupt` below full scale) is
        a flat top; a smooth crest that touches full scale is not. */
    void closeRun (Chan& c, double next)
    {
        if (c.run == 0) return;
        const bool abruptEdge = std::abs (c.entry) < fsThreshold - abrupt || std::abs (next) < fsThreshold - abrupt
                                || (c.entry != 0 && (c.entry > 0) != (c.runSign > 0)) || (next != 0 && (next > 0) != (c.runSign > 0));
        if (c.run >= Analyser::hardClipMinRun && abruptEdge) { ++c.events; c.clipSamples += c.run; }
        c.longest = std::max<std::int64_t> (c.longest, c.run);
        c.run = 0;
    }

    void flushChunk()
    {
        if (chunkFill == 0 || ! ebu) { chunkFill = 0; return; }
        { std::shared_lock<std::shared_mutex> lock (ebur128Tables()); ebur128_add_frames_float (ebu, chunk.data(), (size_t) chunkFill); }
        double m;
        if (frames >= rate * 4 / 10)
        {
            std::shared_lock<std::shared_mutex> lock (ebur128Tables());
            if (ebur128_loudness_momentary (ebu, &m) == EBUR128_SUCCESS && m > maxMomentary) maxMomentary = m;
        }
        chunkFill = 0;
    }
};

Analyser::Analyser (int r, int c, SourceFormat fmt) : impl (std::make_unique<Impl> (r, c, fmt)) {}
Analyser::~Analyser() = default;

void Analyser::add (const float* x, std::int64_t n)
{
    auto& s = *impl;
    const int C = s.channels;
    const std::size_t monoLimit = (std::size_t) (pitchSeconds * s.rate);
    for (std::int64_t f = 0; f < n; ++f)
    {
        bool loud = false;
        double m = 0;
        for (int c = 0; c < C; ++c)
        {
            auto& k = s.ch[(size_t) c];
            const double v = x[f * C + c];
            const double a = std::abs (v);
            s.peak = std::max (s.peak, a);
            k.peak = std::max (k.peak, a);
            k.sumSq += v * v;
            k.sum += v;
            loud = loud || a > silenceThreshold;
            s.maxAbs = std::max (s.maxAbs, a);

            // Clipping: same-polarity plateaus of one value at full scale (round 4, Q1).
            if (a >= s.fsThreshold)
            {
                ++k.fullScale;
                const int sign = v > 0 ? 1 : -1;
                if (k.run > 0 && sign == k.runSign && std::abs (v - k.runValue) <= s.plateauTol) ++k.run;
                else
                {
                    s.closeRun (k, v);
                    k.run = 1; k.runSign = sign; k.runValue = v; k.entry = k.prev;
                }
            }
            else if (k.run > 0) s.closeRun (k, v);

            // DC: 10 ms blocks; near-silent blocks estimate a persistent offset. Zero crossings
            // (with hysteresis) count the cycles a whole-file mean averages over.
            k.blockSum += v; k.blockSumSq += v * v;
            if (++k.blockN == s.blockFrames)
            {
                const double bm = k.blockSum / (double) k.blockN;
                const double var = std::max (0.0, k.blockSumSq / (double) k.blockN - bm * bm);
                if (std::sqrt (var) < Analyser::dcQuietStd) { ++k.quietBlocks; k.quietSum += bm; k.quietSumSq += bm * bm; }
                k.blockSum = k.blockSumSq = 0; k.blockN = 0;
            }
            const int sgn = v > 1e-4 ? 1 : v < -1e-4 ? -1 : 0;
            if (sgn != 0) { if (k.lastSign != 0 && sgn != k.lastSign) ++k.crossings; k.lastSign = sgn; }

            k.prev = v;
            m += v;
        }
        if (loud) { if (s.firstLoud < 0) s.firstLoud = s.frames; s.lastLoud = s.frames; }
        if (s.mono.size() < monoLimit) s.mono.push_back ((float) (m / C));
        std::copy (x + f * C, x + (f + 1) * C, s.chunk.begin() + s.chunkFill * C);
        ++s.frames;
        if (++s.chunkFill == s.chunkFrames) s.flushChunk();
    }
}

Features Analyser::finish()
{
    auto& s = *impl;
    s.flushChunk();
    Features f;
    const double rate = s.rate;
    f.durationMs = 1000.0 * (double) s.frames / rate;
    if (s.frames == 0) { f.pitchGate = "too_short"; return f; }

    f.peakDbfs = toDb (s.peak);
    double totalSq = 0;
    for (auto& k : s.ch) totalSq += k.sumSq;
    f.rmsDbfs = toDb (std::sqrt (totalSq / ((double) s.frames * s.channels)));
    if (f.peakDbfs && f.rmsDbfs) f.crestFactorDb = *f.peakDbfs - *f.rmsDbfs;

    double worstLower = -1;
    f.channels.resize (s.ch.size());
    for (std::size_t c = 0; c < s.ch.size(); ++c)
    {
        auto& k = s.ch[c];
        auto& out = f.channels[c];
        s.closeRun (k, k.runValue);             // a plateau lasting to the end of the file: only its entry can make it a flat top
        out.peak = k.peak;
        out.clipEvents = k.events; out.clipSamples = k.clipSamples; out.longestPlateau = k.longest; out.fullScaleSamples = k.fullScale;
        f.hardClipEvents += k.events; f.clippedSamples += k.clipSamples; f.fullScaleSamples += k.fullScale;
        f.maxFullScaleRun = std::max (f.maxFullScaleRun, k.longest);
        // DC estimate and its uncertainty.
        if (k.quietBlocks >= Analyser::dcMinQuietBlocks)
        {
            const double q = k.quietSum / (double) k.quietBlocks;
            const double var = std::max (0.0, k.quietSumSq / (double) k.quietBlocks - q * q);
            out.dc = q;
            out.dcUncertainty = std::sqrt (var / (double) k.quietBlocks) + (s.plateauTol < 1e-5 ? 1e-6 : s.plateauTol);
            out.dcMethod = "quiet_passages";
        }
        else
        {
            // Cycles observed, counting the fraction: c zero crossings span (c + 1) half-cycles. For a
            // pure tone, the mean of A sin over T periods is biased by at most A / (pi * T) by the
            // incomplete part. For other waveforms this is an estimate of the uncertainty, not a
            // guaranteed bound (round 6): an asymmetric waveform can have a mean offset larger than it.
            const double cycles = std::max (0.5, ((double) k.crossings + 1.0) / 2.0);
            out.dc = k.sum / (double) s.frames;
            out.dcUncertainty = k.peak / (3.14159265358979323846 * cycles);
            out.dcMethod = "whole_file";
        }
        const double lower = std::abs (out.dc) - out.dcUncertainty;
        if (lower > worstLower) { worstLower = lower; f.dcOffset = out.dc; f.dcUncertainty = out.dcUncertainty; f.dcMethod = out.dcMethod; }
    }
    const double seconds = (double) s.frames / rate;
    f.clipEventDensity = seconds > 0 ? (double) f.hardClipEvents / seconds : 0;
    f.clipAffectedPercent = 100.0 * (double) f.clippedSamples / ((double) s.frames * s.channels);
    f.clipLongestMs = 1000.0 * (double) f.maxFullScaleRun / rate;

    if (s.firstLoud < 0) { f.leadSilenceMs = f.durationMs; f.tailSilenceMs = 0; }
    else
    {
        f.leadSilenceMs = 1000.0 * (double) s.firstLoud / rate;
        f.tailSilenceMs = 1000.0 * (double) (s.frames - 1 - s.lastLoud) / rate;
    }

    if (s.ebu)
    {
        double v;
        std::shared_lock<std::shared_mutex> lock (ebur128Tables());   // SV-R31: the tables are read below
        if (ebur128_loudness_global (s.ebu, &v) == EBUR128_SUCCESS && std::isfinite (v) && v > -70.0) f.loudnessLufs = v;
        if (std::isfinite (s.maxMomentary) && s.maxMomentary > -70.0) f.loudnessMaxMomentary = s.maxMomentary;
        if (f.durationMs >= 3000.0 && ebur128_loudness_range (s.ebu, &v) == EBUR128_SUCCESS && std::isfinite (v)) f.loudnessRangeLu = v;
        double tp = 0;
        for (int c = 0; c < s.channels; ++c)
            if (ebur128_true_peak (s.ebu, (unsigned) c, &v) == EBUR128_SUCCESS) { tp = std::max (tp, v); f.channels[(size_t) c].truePeakDbtp = toDb (v); }
        f.truePeakDbtp = toDb (tp);
    }

    // Clipping status, most specific first (SV-R16).
    if (s.format.isFloat && s.maxAbs > 1.0 + 1e-6) f.clipStatus = "over_full_scale_float";      // not clipped in the file; would clip in fixed point
    else if (s.format.lossy) f.clipStatus = s.maxAbs >= Analyser::clipThreshold ? "inconclusive"
                                          : (f.truePeakDbtp && *f.truePeakDbtp > 0.0 ? "true_peak_over" : "none");
    else if (f.hardClipEvents >= Analyser::suspectedEvents) f.clipStatus = "suspected_hard_clipping";
    else if (f.fullScaleSamples > 0) f.clipStatus = "full_scale_peak";
    else if (f.truePeakDbtp && *f.truePeakDbtp > 0.0) f.clipStatus = "true_peak_over";
    else f.clipStatus = "none";

    // Pitch: the active (non-silent) part of the first pitchSeconds.
    if (s.firstLoud < 0) { f.pitchGate = "silent"; return f; }
    const std::int64_t a = std::min<std::int64_t> (s.firstLoud, (std::int64_t) s.mono.size());
    const std::int64_t b = std::min<std::int64_t> (s.lastLoud + 1, (std::int64_t) s.mono.size());
    const PitchEstimate main = detectPitch (s.mono.data(), a, b, rate);
    const int minWindow = (int) std::ceil (rate / 30.0) * 2 + 16;
    if (b - a < minWindow) { f.pitchGate = "too_short"; return f; }
    if (main.hz <= 0 || main.confidence < 0.75) { f.pitchGate = "atonal"; if (main.hz > 0) { f.f0Hz = main.hz; f.f0Confidence = main.confidence; } return f; }

    f.f0Hz = main.hz;
    f.f0Confidence = main.confidence;
    f.detectedMidi = 69.0 + 12.0 * std::log2 (main.hz / 440.0);

    // Stability: estimates from up to six windows spread over the active region, in cents around
    // the main estimate (standard deviation). Windows that find no pitch count as unstable.
    const std::int64_t W = std::max<std::int64_t> (minWindow + 1, (std::int64_t) (rate * 0.1));
    std::vector<double> cents;
    int found = 0, tried = 0;
    for (int k = 0; k < 6; ++k)
    {
        const std::int64_t start = a + (b - a - W) * k / 5;
        if (start < a || start + W > b) continue;
        ++tried;
        const PitchEstimate e = detectPitch (s.mono.data(), start, start + W, rate);
        if (e.hz > 0 && e.confidence >= 0.6) { ++found; cents.push_back (1200.0 * std::log2 (e.hz / main.hz)); }
    }
    if (! cents.empty())
    {
        double mean = 0; for (double c : cents) mean += c; mean /= (double) cents.size();
        double var = 0;  for (double c : cents) var += (c - mean) * (c - mean);
        f.pitchStabilityCents = std::sqrt (var / (double) cents.size()) + std::abs (mean);
    }
    const bool unstable = (tried > 0 && found * 2 < tried) || (f.pitchStabilityCents && *f.pitchStabilityCents > 50.0);
    f.pitchGate = unstable ? "unstable" : "ok";
    if (unstable) f.detectedMidi.reset();
    return f;
}

DcLevel dcLevel (double dc, double uncertainty, const DcThresholds& t)
{
    const double lower = std::abs (dc) - std::max (0.0, uncertainty);
    if (lower >= t.significant) return DcLevel::significant;
    if (lower >= t.warning) return DcLevel::warning;
    if (lower >= t.potential) return DcLevel::potential;
    if (lower >= t.info) return DcLevel::info;
    return DcLevel::none;
}

const char* dcLevelName (DcLevel l)
{
    switch (l)
    {
        case DcLevel::none: return "none";
        case DcLevel::info: return "informational";
        case DcLevel::potential: return "potential offset";
        case DcLevel::warning: return "warning";
        case DcLevel::significant: return "significant";
    }
    return "";
}

} // namespace sv::analysis
