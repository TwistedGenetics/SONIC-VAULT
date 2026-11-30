#include "sv/analysis/Features.h"
#include <ebur128.h>
#include <algorithm>
#include <cmath>

namespace sv::analysis {

static std::optional<double> toDb (double linear)
{
    if (! (linear > 0)) return std::nullopt;
    return 20.0 * std::log10 (linear);
}

struct Analyser::Impl
{
    int rate, channels;
    std::int64_t frames = 0;
    double peak = 0;
    std::vector<double> sumSq, sum;
    std::vector<int> clipRun;            // current run length at full scale, per channel
    std::int64_t clipped = 0;
    std::int64_t firstLoud = -1, lastLoud = -1;
    ebur128_state* ebu = nullptr;
    std::vector<float> chunk;            // 100 ms blocks for momentary loudness
    std::int64_t chunkFrames = 0, chunkFill = 0;
    double maxMomentary = -HUGE_VAL;
    std::vector<float> mono;             // first pitchSeconds, for pitch

    Impl (int r, int c) : rate (std::max (1, r)), channels (std::max (1, c)),
                          sumSq ((size_t) channels, 0.0), sum ((size_t) channels, 0.0), clipRun ((size_t) channels, 0)
    {
        if (channels <= 64)
        {
            ebu = ebur128_init ((unsigned) channels, (unsigned long) rate,
                                EBUR128_MODE_I | EBUR128_MODE_M | EBUR128_MODE_LRA | EBUR128_MODE_TRUE_PEAK);
            // A mono file is heard on both speakers: weight it as dual mono so mono and stereo
            // versions of the same sound measure the same loudness.
            if (ebu && channels == 1) ebur128_set_channel (ebu, 0, EBUR128_DUAL_MONO);
        }
        chunkFrames = std::max<std::int64_t> (1, rate / 10);
        chunk.resize ((size_t) (chunkFrames * channels));
        mono.reserve ((size_t) std::min<double> (pitchSeconds * rate, 1 << 22));
    }
    ~Impl() { if (ebu) ebur128_destroy (&ebu); }

    void flushChunk()
    {
        if (chunkFill == 0 || ! ebu) { chunkFill = 0; return; }
        ebur128_add_frames_float (ebu, chunk.data(), (size_t) chunkFill);
        double m;
        if (frames >= rate * 4 / 10 && ebur128_loudness_momentary (ebu, &m) == EBUR128_SUCCESS && m > maxMomentary) maxMomentary = m;
        chunkFill = 0;
    }
};

Analyser::Analyser (int r, int c) : impl (std::make_unique<Impl> (r, c)) {}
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
            const double v = x[f * C + c];
            const double a = std::abs (v);
            s.peak = std::max (s.peak, a);
            s.sumSq[(size_t) c] += v * v;
            s.sum[(size_t) c] += v;
            loud = loud || a > silenceThreshold;
            if (a >= clipThreshold)
            {
                int& run = s.clipRun[(size_t) c];
                ++run;
                if (run == 2) s.clipped += 2; else if (run > 2) ++s.clipped;
            }
            else s.clipRun[(size_t) c] = 0;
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
    for (double v : s.sumSq) totalSq += v;
    f.rmsDbfs = toDb (std::sqrt (totalSq / ((double) s.frames * s.channels)));
    if (f.peakDbfs && f.rmsDbfs) f.crestFactorDb = *f.peakDbfs - *f.rmsDbfs;
    for (double v : s.sum) f.dcOffset = std::max (f.dcOffset, std::abs (v / (double) s.frames));
    f.clippedSamples = s.clipped;

    if (s.firstLoud < 0) { f.leadSilenceMs = f.durationMs; f.tailSilenceMs = 0; }
    else
    {
        f.leadSilenceMs = 1000.0 * (double) s.firstLoud / rate;
        f.tailSilenceMs = 1000.0 * (double) (s.frames - 1 - s.lastLoud) / rate;
    }

    if (s.ebu)
    {
        double v;
        if (ebur128_loudness_global (s.ebu, &v) == EBUR128_SUCCESS && std::isfinite (v) && v > -70.0) f.loudnessLufs = v;
        if (std::isfinite (s.maxMomentary) && s.maxMomentary > -70.0) f.loudnessMaxMomentary = s.maxMomentary;
        if (f.durationMs >= 3000.0 && ebur128_loudness_range (s.ebu, &v) == EBUR128_SUCCESS && std::isfinite (v)) f.loudnessRangeLu = v;
        double tp = 0;
        for (int c = 0; c < s.channels; ++c)
            if (ebur128_true_peak (s.ebu, (unsigned) c, &v) == EBUR128_SUCCESS) tp = std::max (tp, v);
        f.truePeakDbtp = toDb (tp);
    }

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

} // namespace sv::analysis
