#pragma once
// Synthetic drum breaks with annotated hit positions, and onset scoring (Stream C slicing).
// Header-only and dependency-free so the same breaks and the same scoring can be used by the stream
// tests and by the out-of-tree harness that runs Paula's Revenge's detector for comparison.
// Every value comes from integer arithmetic, a fixed PRNG and std::sin/std::exp; the breaks are test
// material, not hashed output.
//
// Ground truth: each hit starts at an exact frame (its attack begins there). Hits closer than
// mergeMs to an earlier hit (flams, a hat on a kick) are one onset, at the earlier frame.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace svtest::breaks {

struct Rng
{
    std::uint64_t s;
    explicit Rng (std::uint64_t seed) : s (seed * 0x9E3779B97F4A7C15ull + 1) {}
    std::uint64_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
    double uniform() { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); }   // [0, 1)
    double symmetric() { return 2.0 * uniform() - 1.0; }                                    // [-1, 1)
};

enum class Kind { kick, snare, ghost, hat, openHat };

struct Hit { std::int64_t frame; Kind kind; double gain; };

struct Options
{
    int rate = 44100;
    int channels = 2;
    double bpm = 170;
    int bars = 2;
    std::uint64_t seed = 1;
    double humaniseMs = 0;      // random timing offset, +/-
    bool flams = false;         // some snares get a second hit 8-20 ms later
    bool room = false;          // diffuse "room" tail (velvet noise, 1-80 ms)
    bool sampled = false;       // 8 kHz one-pole low-pass and 12-bit quantisation
    double noiseDb = -80;       // white noise floor
    int pattern = 0;            // 0..3
};

struct Break
{
    std::string name;
    int rate = 0;
    std::vector<std::vector<float>> pcm;     // planar
    std::vector<Hit> hits;
    std::vector<std::int64_t> onsets;        // ground truth after merging
};

inline constexpr double mergeMs = 30.0;

inline void addHit (std::vector<double>& l, std::vector<double>& r, const Hit& h, int rate, Rng& rng)
{
    const double pi = 3.14159265358979323846;
    const double seconds = h.kind == Kind::kick ? 0.45 : h.kind == Kind::openHat ? 0.40 : h.kind == Kind::hat ? 0.09 : 0.30;
    const auto n = (std::int64_t) (seconds * rate);
    const double attack = (h.kind == Kind::kick ? 0.0008 : 0.0003) * rate;
    const double pan = h.kind == Kind::hat || h.kind == Kind::openHat ? 0.3 : h.kind == Kind::kick ? 0.0 : -0.1;
    double phase = 0, prevNoise = 0, prevHp = 0;
    for (std::int64_t i = 0; i < n && h.frame + i < (std::int64_t) l.size(); ++i)
    {
        const double t = (double) i / rate;
        const double env = std::min (1.0, (i + 1) / attack);
        const double noise = rng.symmetric();
        const double hp = noise - prevNoise;                 // first difference: bright noise
        const double hp2 = hp - prevHp;                      // second difference: brighter
        prevNoise = noise; prevHp = hp;
        double v = 0;
        switch (h.kind)
        {
            case Kind::kick:
            {
                const double f = 45.0 + 80.0 * std::exp (-t / 0.03);
                phase += 2 * pi * f / rate;
                v = 0.9 * std::sin (phase) * std::exp (-t / 0.18) + 0.25 * noise * std::exp (-t / 0.002);
                break;
            }
            case Kind::snare:
            case Kind::ghost:
                phase += 2 * pi * 185.0 / rate;
                v = 0.45 * std::sin (phase) * std::exp (-t / 0.07) + 0.35 * hp * std::exp (-t / 0.11);
                break;
            case Kind::hat: v = 0.18 * hp2 * std::exp (-t / 0.022); break;
            case Kind::openHat: v = 0.16 * hp2 * std::exp (-t / 0.17); break;
        }
        v *= env * h.gain;
        l[(std::size_t) (h.frame + i)] += v * (1 - pan);
        r[(std::size_t) (h.frame + i)] += v * (1 + pan);
    }
}

inline Break generate (const Options& o)
{
    // 16 steps per bar: K kick, S snare, G ghost, h hat, o open hat
    static const char* patterns[4][2] = {
        { "K.h.S.hGh.K.S.hG", "K.h.S.h.hKK.S.o." },   // two-step roller
        { "K.hhS.h.hhK.S.hh", "K.hhS.hKh.K.SGhh" },   // busy hats
        { "K..GS..GK.K.S..G", "K..GS.K..KK.S.oG" },   // ghosts
        { "KhShKhShKhShKKSh", "K.S.K.SSK.S.KSSS" },   // fills and rolls
    };
    Break b;
    b.rate = o.rate;
    Rng rng (o.seed);
    const double step = 60.0 / o.bpm / 4.0;
    const auto total = (std::int64_t) ((o.bars * 16 * step + 0.6) * o.rate);
    std::vector<double> l ((std::size_t) total, 0.0), r ((std::size_t) total, 0.0);
    const std::int64_t start = (std::int64_t) (0.05 * o.rate);
    for (int bar = 0; bar < o.bars; ++bar)
        for (int s = 0; s < 16; ++s)
        {
            const char c = patterns[o.pattern % 4][bar % 2][s];
            if (c == '.') continue;
            const Kind k = c == 'K' ? Kind::kick : c == 'S' ? Kind::snare : c == 'G' ? Kind::ghost : c == 'h' ? Kind::hat : Kind::openHat;
            const double jitter = o.humaniseMs * rng.symmetric() / 1000.0;
            const auto at = start + (std::int64_t) std::llround (((bar * 16 + s) * step + jitter) * o.rate);
            const double gain = (k == Kind::ghost ? 0.2 : 1.0) * (0.8 + 0.2 * rng.uniform());
            b.hits.push_back ({ std::max<std::int64_t> (0, at), k, gain });
            if (o.flams && (k == Kind::snare) && rng.uniform() < 0.5)
                b.hits.push_back ({ std::max<std::int64_t> (0, at) + (std::int64_t) ((0.008 + 0.012 * rng.uniform()) * o.rate), Kind::snare, 0.7 * gain });
        }
    std::sort (b.hits.begin(), b.hits.end(), [] (const Hit& a, const Hit& c) { return a.frame < c.frame; });
    for (const auto& h : b.hits) addHit (l, r, h, o.rate, rng);
    if (o.room)
    {
        // diffuse "room": a velvet-noise impulse response (sparse random +/- taps, 1-80 ms, decaying),
        // so the tail smears rather than repeating hits as distinct echoes
        std::vector<std::pair<std::size_t, double>> taps;
        for (double t = 0.001; t < 0.08; t += 1.0 / 1500.0)
        {
            const double at = t + rng.uniform() / 1500.0;
            taps.push_back ({ (std::size_t) (at * o.rate), (rng.uniform() < 0.5 ? -1.0 : 1.0) * 0.09 * std::exp (-at / 0.035) });
        }
        for (auto* ch : { &l, &r })
        {
            const std::vector<double> dry = *ch;
            for (const auto& [d, g] : taps)
                for (std::size_t i = d; i < ch->size(); ++i) (*ch)[i] += g * dry[i - d];
        }
    }
    const double noise = std::pow (10.0, o.noiseDb / 20.0);
    const double a = std::exp (-2 * 3.14159265358979323846 * 8000.0 / o.rate);
    double peak = 1e-9;
    for (std::size_t i = 0; i < l.size(); ++i) { l[i] += noise * rng.symmetric(); r[i] += noise * rng.symmetric(); }
    if (o.sampled)
        for (auto* ch : { &l, &r })
        {
            double y = 0;
            for (auto& x : *ch) { y = (1 - a) * x + a * y; x = y; }
        }
    for (std::size_t i = 0; i < l.size(); ++i) peak = std::max ({ peak, std::abs (l[i]), std::abs (r[i]) });
    b.pcm.assign ((std::size_t) o.channels, std::vector<float> (l.size()));
    for (std::size_t i = 0; i < l.size(); ++i)
    {
        double vl = 0.9 * l[i] / peak, vr = 0.9 * r[i] / peak;
        if (o.sampled) { vl = std::round (vl * 2048) / 2048; vr = std::round (vr * 2048) / 2048; }
        if (o.channels == 1) b.pcm[0][i] = (float) (0.5 * (vl + vr));
        else { b.pcm[0][i] = (float) vl; b.pcm[1][i] = (float) vr; }
    }
    const auto merge = (std::int64_t) (mergeMs / 1000.0 * o.rate);
    for (const auto& h : b.hits)
        if (b.onsets.empty() || h.frame - b.onsets.back() >= merge) b.onsets.push_back (h.frame);
    b.name = "pattern " + std::to_string (o.pattern) + ", " + std::to_string ((int) o.bpm) + " BPM, seed " + std::to_string (o.seed)
             + (o.humaniseMs > 0 ? ", humanised" : "") + (o.flams ? ", flams" : "") + (o.room ? ", room" : "") + (o.sampled ? ", 12-bit" : "")
             + (o.channels == 1 ? ", mono" : "") + ", " + std::to_string (o.rate) + " Hz";
    return b;
}

/** 24 breaks: every pattern at 136-180 BPM, with and without humanising, flams, room, 12-bit, mono,
    48 kHz and a -50 dB noise floor. setSeed 1 is the tuning set; 2 is the held-out set (different
    seeds, tempos and timing), used only for reporting. */
inline std::vector<Break> evaluationSet (int setSeed)
{
    std::vector<Break> out;
    const double tempos[] = { 136, 150, 160, 165, 170, 174, 175, 180 };
    for (int i = 0; i < 24; ++i)
    {
        Options o;
        o.seed = (std::uint64_t) (setSeed * 1000 + i);
        o.pattern = i % 4;
        o.bpm = tempos[(i * 3 + setSeed) % 8] + (setSeed == 2 ? 1.5 : 0.0);
        o.humaniseMs = i % 3 == 0 ? 0.0 : 4.0;
        o.flams = i % 4 == 1;
        o.room = i % 5 == 2;
        o.sampled = i % 6 == 3;
        o.channels = i % 7 == 4 ? 1 : 2;
        o.rate = i % 8 == 5 ? 48000 : 44100;
        o.noiseDb = i % 9 == 6 ? -50.0 : -80.0;
        out.push_back (generate (o));
    }
    return out;
}

struct Score
{
    int truePositives = 0, falsePositives = 0, falseNegatives = 0;
    std::vector<double> errorsMs;          // detected - truth, for matched onsets
    double precision() const { return truePositives + falsePositives ? (double) truePositives / (truePositives + falsePositives) : 0; }
    double recall() const { return truePositives + falseNegatives ? (double) truePositives / (truePositives + falseNegatives) : 0; }
    double f() const { const double p = precision(), r = recall(); return p + r > 0 ? 2 * p * r / (p + r) : 0; }
    double absErrorPercentileMs (double q) const
    {
        if (errorsMs.empty()) return 0;
        std::vector<double> a;
        for (double e : errorsMs) a.push_back (std::abs (e));
        std::sort (a.begin(), a.end());
        return a[(std::size_t) std::min<double> ((double) a.size() - 1, std::floor (q * (double) (a.size() - 1) + 0.5))];
    }
    double fractionWithinMs (double ms) const
    {
        if (errorsMs.empty()) return 0;
        return (double) std::count_if (errorsMs.begin(), errorsMs.end(), [&] (double e) { return std::abs (e) <= ms; }) / (double) errorsMs.size();
    }
    void add (const Score& o)
    {
        truePositives += o.truePositives; falsePositives += o.falsePositives; falseNegatives += o.falseNegatives;
        errorsMs.insert (errorsMs.end(), o.errorsMs.begin(), o.errorsMs.end());
    }
};

/** One-to-one matching in time order: each true onset takes the nearest unused detection within
    +/- toleranceMs. */
inline Score score (std::vector<std::int64_t> detected, const std::vector<std::int64_t>& truth, int rate, double toleranceMs)
{
    std::sort (detected.begin(), detected.end());
    Score s;
    const double tol = toleranceMs / 1000.0 * rate;
    std::vector<bool> used (detected.size(), false);
    for (auto t : truth)
    {
        long best = -1;
        double bestD = tol + 1;
        for (std::size_t i = 0; i < detected.size(); ++i)
        {
            if (used[i]) continue;
            const double d = std::abs ((double) (detected[i] - t));
            if (d <= tol && d < bestD) { bestD = d; best = (long) i; }
        }
        if (best < 0) { ++s.falseNegatives; continue; }
        used[(std::size_t) best] = true;
        ++s.truePositives;
        s.errorsMs.push_back ((double) (detected[(std::size_t) best] - t) * 1000.0 / rate);
    }
    for (bool u : used) if (! u) ++s.falsePositives;
    return s;
}

} // namespace svtest::breaks
