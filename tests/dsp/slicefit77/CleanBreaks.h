#pragma once
// The clean counterpart of the stress set (ATTRIBUTION-RULES.md section 4): the dense breaks of ../slicefit/HeldOutBreaks.h, but no sound is cut off. Evaluation only.
// addHit and generate are copies of tests/streams/editor/BreakGenerator.h with one addition each (marked D-77). With cleanTails = false the result is the old break, bit for bit; stress77.cpp checks that.
#include "../slicefit/HeldOutBreaks.h"

namespace svtest::clean {
using namespace svtest::breaks;

inline void addHit (std::vector<double>& l, std::vector<double>& r, const Hit& h, int rate, Rng& rng, bool cleanTails, Rng tail)
{
    const double pi = 3.14159265358979323846;
    const double seconds = h.kind == Kind::kick ? 0.45 : h.kind == Kind::openHat ? 0.40 : h.kind == Kind::hat ? 0.09 : 0.30;
    const auto n = (std::int64_t) (seconds * rate);
    // D-77: the slowest part of each sound is 70 dB down after tau x 8.06 s; its last 30 ms go to zero softly
    const double tau = h.kind == Kind::kick ? 0.18 : h.kind == Kind::openHat ? 0.17 : h.kind == Kind::hat ? 0.022 : 0.11;
    const auto all = cleanTails ? (std::int64_t) ((tau * 8.06 + 0.03) * rate) : n;
    const double attack = (h.kind == Kind::kick ? 0.0008 : 0.0003) * rate;
    const double pan = h.kind == Kind::hat || h.kind == Kind::openHat ? 0.3 : h.kind == Kind::kick ? 0.0 : -0.1;
    double phase = 0, prevNoise = 0, prevHp = 0;
    for (std::int64_t i = 0; i < all && h.frame + i < (std::int64_t) l.size(); ++i)
    {
        const double t = (double) i / rate;
        const double env = std::min (1.0, (i + 1) / attack);
        const double noise = i < n ? rng.symmetric() : tail.symmetric();      // D-77: the shared generator is asked exactly as often as before
        const double hp = noise - prevNoise;
        const double hp2 = hp - prevHp;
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
        if (cleanTails) if (const double left = (double) (all - 1 - i) / (0.03 * rate); left < 1) v *= 0.5 - 0.5 * std::cos (pi * left);
        l[(std::size_t) (h.frame + i)] += v * (1 - pan);
        r[(std::size_t) (h.frame + i)] += v * (1 + pan);
    }
}

inline Break generate (const Options& o, bool cleanTails)
{
    static const char* patterns[4][2] = {
        { "K.h.S.hGh.K.S.hG", "K.h.S.h.hKK.S.o." },
        { "K.hhS.h.hhK.S.hh", "K.hhS.hKh.K.SGhh" },
        { "K..GS..GK.K.S..G", "K..GS.K..KK.S.oG" },
        { "KhShKhShKhShKKSh", "K.S.K.SSK.S.KSSS" },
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
    for (std::size_t i = 0; i < b.hits.size(); ++i) addHit (l, r, b.hits[i], o.rate, rng, cleanTails, Rng (o.seed * 1000003 + 77 + i));
    if (o.room)
    {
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
    if (cleanTails)      // D-77: what still rings at the end of the file goes out softly over 50 ms, as in natural.py
        for (auto* ch : { &l, &r })
            for (std::size_t i = 0, n = (std::size_t) (0.05 * o.rate); i < n; ++i) (*ch)[ch->size() - 1 - i] *= 0.5 - 0.5 * std::cos (3.14159265358979323846 * (double) i / (double) n);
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
    b.name = std::string (cleanTails ? "clean tails, " : "") + "pattern " + std::to_string (o.pattern) + ", " + std::to_string (o.bpm) + " BPM, seed " + std::to_string (o.seed) + ", " + std::to_string (o.rate) + " Hz";
    return b;
}

/** svtest::slicefit::dense with the tails left on, or (for the check) as it is. */
inline std::vector<Break> dense (std::uint64_t firstSeed, double tempoOffset, bool cleanTails)
{
    std::vector<Break> out;
    const double tempos[] = { 128, 134, 139, 145, 152, 158, 163, 168 };
    for (int i = 0; i < 24; ++i)
    {
        Options o;
        o.seed = firstSeed + (std::uint64_t) i;
        o.pattern = i % 4;
        o.bpm = tempos[(i * 5 + 2) % 8] + tempoOffset;
        o.humaniseMs = i % 3 == 1 ? 0.0 : 5.0;
        o.flams = i % 4 == 3;
        o.room = i % 5 == 1;
        o.sampled = i % 6 == 4;
        o.channels = i % 7 == 2 ? 1 : 2;
        o.rate = i % 8 == 6 ? 48000 : i % 8 == 3 ? 96000 : 44100;
        o.noiseDb = i % 9 == 5 ? -50.0 : -80.0;
        out.push_back (generate (o, cleanTails));
    }
    return out;
}
} // namespace svtest::clean
