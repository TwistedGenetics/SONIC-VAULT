#pragma once
// Synthetic fixtures for the C++ DSP port tests and report (Stream D). Written independently of the Python
// generators (own noise source and envelopes): the ground truth of every fixture is its parameters.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace sv::test::aidsp {

inline constexpr double pi = 3.14159265358979323846;

inline double midiHz (double midi) { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0); }

struct Lcg
{
    std::uint32_t s;
    explicit Lcg (std::uint32_t seed) : s (seed * 2654435761u + 1u) {}
    double next() { s = s * 1664525u + 1013904223u; return (double) (s >> 8) / 8388608.0 - 1.0; }   // [-1, 1)
};

inline void normalise (std::vector<float>& x, double peak = 0.8)
{
    double m = 0;
    for (float v : x) m = std::max (m, (double) std::abs (v));
    if (m > 0) for (auto& v : x) v = (float) (v * (peak / m));
}

/** Sum of harmonics k * f0 with amplitudes amps[k - 1], partials at or above 0.45 rate omitted; 5 ms attack
    and 50 ms release (linear). */
inline std::vector<float> additive (double f0, double seconds, double rate, const std::vector<double>& amps, bool envelope = true)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<double> y (n, 0.0);
    for (std::size_t k = 1; k <= amps.size(); ++k)
    {
        if (amps[k - 1] == 0 || (double) k * f0 >= 0.45 * rate) continue;
        const double w = 2.0 * pi * (double) k * f0 / rate;
        for (std::size_t i = 0; i < n; ++i) y[i] += amps[k - 1] * std::sin (w * (double) i);
    }
    std::vector<float> x (n);
    const double a = 0.005 * rate, r = 0.05 * rate;
    for (std::size_t i = 0; i < n; ++i)
    {
        double e = 1.0;
        if (envelope) e = std::min ({ 1.0, (double) i / a, (double) (n - i) / r });
        x[i] = (float) (y[i] * e);
    }
    normalise (x);
    return x;
}

inline std::vector<double> sawAmps (int n) { std::vector<double> a; for (int k = 1; k <= n; ++k) a.push_back (1.0 / k); return a; }
inline std::vector<double> squareAmps (int n) { std::vector<double> a; for (int k = 1; k <= n; ++k) a.push_back (k % 2 ? 1.0 / k : 0.0); return a; }

/** I-IV-V-I (major) or i-iv-V-i (minor), triads around middle C with a bass note; 0.7 s per chord. */
inline std::vector<float> progression (int tonic, bool minor, double rate, bool square, double chordSeconds = 0.7)
{
    const int degrees[4] = { 0, 5, 7, 0 };
    std::vector<float> out;
    for (int d = 0; d < 4; ++d)
    {
        const int root = (tonic + degrees[d]) % 12;
        const bool chordMinor = minor && degrees[d] != 7;
        const int base = 60 - (root >= 6 ? 12 : 0) + root;
        const int notes[4] = { base, base + (chordMinor ? 3 : 4), base + 7, 36 + root };
        const auto n = (std::size_t) std::llround (chordSeconds * rate);
        std::vector<float> chord (n, 0.0f);
        for (int m : notes)
        {
            const auto t = additive (midiHz (m), chordSeconds, rate, square ? squareAmps (14) : sawAmps (14));
            for (std::size_t i = 0; i < n; ++i) chord[i] += t[i];
        }
        out.insert (out.end(), chord.begin(), chord.end());
    }
    normalise (out);
    return out;
}

/** Any chord loop: chords = (root pitch class, minor?) in order, voiced as progression() (triads around middle
    C, bass note 36 + root), chordSeconds each. */
inline std::vector<float> chordLoop (const std::vector<std::pair<int, bool>>& chords, double rate, bool square, double chordSeconds = 0.8)
{
    std::vector<float> out;
    for (auto [root, minor] : chords)
    {
        const int base = 60 - (root >= 6 ? 12 : 0) + root;
        const int notes[4] = { base, base + (minor ? 3 : 4), base + 7, 36 + root };
        const auto n = (std::size_t) std::llround (chordSeconds * rate);
        std::vector<float> chord (n, 0.0f);
        for (int m : notes)
        {
            const auto t = additive (midiHz (m), chordSeconds, rate, square ? squareAmps (14) : sawAmps (14));
            for (std::size_t i = 0; i < n; ++i) chord[i] += t[i];
        }
        out.insert (out.end(), chord.begin(), chord.end());
    }
    normalise (out);
    return out;
}

inline std::vector<float> noise (double seconds, double rate, std::uint32_t seed)
{
    Lcg g (seed);
    std::vector<float> x ((std::size_t) std::llround (seconds * rate));
    for (auto& v : x) v = (float) (0.5 * g.next());
    return x;
}

/** Drum loop of exactly `bars` bars (4/4, 16 steps per bar): kick (sine 150 -> 50 Hz), snare (190 Hz tone and
    differentiated noise), closed hat (three times differentiated noise). Patterns as the Python generator's. */
inline std::vector<float> drumLoop (double bpm, int bars, double rate, int pattern, std::uint32_t seed, double swing = 0.0)
{
    // Patterns 0-3 as the Python generator's; 4 and 5 are half-time patterns with off-beat kicks (C++ only); 6 and 7 are
    // sparse half-time patterns with kick and snare only (C++ only).
    static const std::vector<int> kick[8] = { { 0, 4, 8, 12 }, { 0, 10 }, { 0, 2, 10, 11 }, { 0, 7 }, { 0, 6, 11 }, { 0, 3, 10 }, { 0, 7 }, { 0, 3, 11 } };
    static const std::vector<int> snare[8] = { { 4, 12 }, { 4, 12 }, { 4, 7, 9, 12, 15 }, { 8 }, { 8 }, { 8 }, { 8 }, { 8 } };
    static const std::vector<int> hat[8] = { { 2, 6, 10, 14 }, { 0, 2, 4, 6, 8, 10, 12, 14 }, { 0, 2, 4, 6, 8, 10, 12, 14 }, { 0, 2, 4, 6, 8, 10, 12, 14 },
                                             { 0, 2, 4, 6, 8, 10, 12, 14 }, { 0, 2, 4, 6, 8, 10, 12, 14 }, {}, {} };
    Lcg g (seed);
    auto voice = [&] (int which)
    {
        const double sec = which == 0 ? 0.4 : which == 1 ? 0.25 : 0.08;
        std::vector<double> v ((std::size_t) (sec * rate));
        double phase = 0, d1 = 0, d2 = 0, d3 = 0;
        for (std::size_t i = 0; i < v.size(); ++i)
        {
            const double t = (double) i / rate, nz = g.next();
            if (which == 0)
            {
                const double f = 50.0 + 100.0 * std::exp (-t / 0.03);
                phase += 2 * pi * f / rate;
                v[i] = std::sin (phase) * std::exp (-t / 0.25) + 0.3 * nz * std::exp (-t / 0.002);
            }
            else if (which == 1)
            {
                const double diff = nz - d1; d1 = nz;
                v[i] = 0.5 * std::sin (2 * pi * 190.0 * t) * std::exp (-t / 0.05) + 0.6 * diff * std::exp (-t / 0.06);
            }
            else
            {
                const double a = nz - d1; d1 = nz;
                const double b = a - d2; d2 = a;
                const double c = b - d3; d3 = b;
                v[i] = 0.3 * c * std::exp (-t / 0.015);
            }
        }
        return v;
    };
    const auto k = voice (0), s = voice (1), h = voice (2);
    const double step = 60.0 / bpm / 4.0;
    const auto n = (std::size_t) std::llround (bars * 4 * 60.0 / bpm * rate);
    std::vector<double> y (n + (std::size_t) rate, 0.0);
    auto place = [&] (const std::vector<double>& v, double gain, double t0)
    {
        const auto i0 = (std::size_t) std::llround (t0 * rate);
        for (std::size_t i = 0; i < v.size() && i0 + i < y.size(); ++i) y[i0 + i] += gain * v[i];
    };
    for (int bar = 0; bar < bars; ++bar)
        for (int which = 0; which < 3; ++which)
            for (int st : (which == 0 ? kick : which == 1 ? snare : hat)[pattern])
            {
                double t0 = (bar * 16 + st) * step;
                if (st % 2 == 1) t0 += swing * step;
                place (which == 0 ? k : which == 1 ? s : h, which == 0 ? 1.0 : which == 1 ? 0.8 : 0.35, t0);
            }
    std::vector<float> x (n);
    for (std::size_t i = 0; i < n; ++i) x[i] = (float) y[i];
    normalise (x, 0.9);
    return x;
}

/** Sine partials at every octave of a pitch class under a Gaussian in log frequency: octave-ambiguous. */
inline std::vector<float> shepard (int pitchClass, double seconds, double rate)
{
    std::vector<double> amps;
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> x (n, 0.0f);
    for (int oct = 0; oct < 10; ++oct)
    {
        const double m = 12 * oct + pitchClass, f = midiHz (m);
        if (f < 20 || f >= 0.45 * rate) continue;
        const double w = std::exp (-0.5 * std::pow ((m - 60.0) / 18.0, 2.0));
        for (std::size_t i = 0; i < n; ++i) x[i] += (float) (w * std::sin (2 * pi * f * (double) i / rate));
    }
    normalise (x);
    return x;
}

/** n saws spread evenly over +/- cents around f0 (the pitch is f0), 5 ms attack, 50 ms release. */
inline std::vector<float> detunedSaws (double f0, double seconds, double rate, double cents, int nSaws, int harmonics = 40)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> x (n, 0.0f);
    for (int v = 0; v < nSaws; ++v)
    {
        const double c = nSaws > 1 ? -cents + 2.0 * cents * v / (nSaws - 1) : 0.0;
        const double f = f0 * std::pow (2.0, c / 1200.0);
        for (int k = 1; k <= harmonics && k * f < 0.45 * rate; ++k)
        {
            const double w = 2.0 * pi * k * f / rate, ph = 0.7 * v * k;
            for (std::size_t i = 0; i < n; ++i) x[i] += (float) (std::sin (w * (double) i + ph) / k);
        }
    }
    const double a = 0.005 * rate, r = 0.05 * rate;
    for (std::size_t i = 0; i < n; ++i) x[i] = (float) (x[i] * std::min ({ 1.0, (double) i / a, (double) (n - i) / r }));
    normalise (x);
    return x;
}

/** Two cascaded one-pole low-passes at fc. */
inline std::vector<float> lowpass2 (std::vector<float> x, double rate, double fc)
{
    const double a = std::exp (-2.0 * pi * fc / rate);
    for (int pass = 0; pass < 2; ++pass)
    {
        double y = 0;
        for (auto& v : x) { y = (1.0 - a) * v + a * y; v = (float) y; }
    }
    normalise (x);
    return x;
}

/** 808-style sine (plus 8 % 2nd harmonic) whose pitch falls exponentially from fStart to fEnd (time constant
    tau); amplitude decays over the note. The held pitch is fEnd. */
inline std::vector<float> glide808 (double fStart, double fEnd, double seconds, double rate, double tau)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> x (n);
    double phase = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        const double f = fEnd + (fStart - fEnd) * std::exp (-t / tau);
        phase += 2.0 * pi * f / rate;
        x[i] = (float) ((std::sin (phase) + 0.08 * std::sin (2.0 * phase)) * std::exp (-t / (0.6 * seconds)) * std::min (1.0, t / 0.002));
    }
    normalise (x);
    return x;
}

/** A saw whose pitch starts `semitones` above f0 and settles to f0 with time constant tau. */
inline std::vector<float> settlingSaw (double f0, double seconds, double rate, double semitones, double tau)
{
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> x (n);
    double phase = 0;
    for (std::size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / rate;
        phase += 2.0 * pi * f0 * std::pow (2.0, semitones * std::exp (-t / tau) / 12.0) / rate;
        double v = 0;
        for (int k = 1; k <= 20; ++k) v += std::sin (k * phase) / k;
        x[i] = (float) (v * std::min ({ 1.0, t / 0.005, (seconds - t) / 0.05 }));
    }
    normalise (x);
    return x;
}

/** Drum hits (a kick, snare or hat like drumLoop's voices) at random times and levels: no rhythm. */
inline std::vector<float> randomHits (double seconds, double rate, int hits, std::uint32_t seed)
{
    Lcg g (seed);
    const auto n = (std::size_t) std::llround (seconds * rate);
    std::vector<float> x (n, 0.0f);
    for (int h = 0; h < hits; ++h)
    {
        const double t0 = (0.5 * (g.next() + 1.0)) * (seconds - 0.05);
        const int which = (int) (1.5 * (g.next() + 1.0)) % 3;
        const double gain = 0.3 + 0.35 * (g.next() + 1.0);
        const double dur = which == 0 ? 0.4 : which == 1 ? 0.25 : 0.08;
        Lcg v (seed * 7u + (std::uint32_t) h);
        double phase = 0, d1 = 0;
        for (std::size_t i = 0; i < (std::size_t) (dur * rate); ++i)
        {
            const auto at = (std::size_t) (t0 * rate) + i;
            if (at >= n) break;
            const double t = (double) i / rate, nz = v.next();
            double s = 0;
            if (which == 0) { phase += 2 * pi * (50.0 + 100.0 * std::exp (-t / 0.03)) / rate; s = std::sin (phase) * std::exp (-t / 0.25); }
            else if (which == 1) { const double dd = nz - d1; d1 = nz; s = 0.5 * std::sin (2 * pi * 190.0 * t) * std::exp (-t / 0.05) + 0.6 * dd * std::exp (-t / 0.06); }
            else { const double dd = nz - d1; d1 = nz; s = 0.3 * dd * std::exp (-t / 0.015); }
            x[at] += (float) (gain * s);
        }
    }
    normalise (x, 0.9);
    return x;
}

/** count equally spaced hits of one voice (0 kick 0.4 s, 1 snare 0.25 s, as drumLoop's), each cut or zero-padded to
    `spacing` seconds (an unfaded cut leaves an abrupt end), optionally faded out, then `tail` seconds of silence. */
inline std::vector<float> evenHits (int count, double spacing, double rate, int which, bool faded, std::uint32_t seed, double tail = 2.0)
{
    const auto len = (std::size_t) std::llround (spacing * rate);
    const auto dur = (std::size_t) ((which == 0 ? 0.4 : 0.25) * rate);
    std::vector<double> h (len, 0.0);
    Lcg g (seed);
    double phase = 0, d1 = 0;
    for (std::size_t i = 0; i < std::min (len, dur); ++i)
    {
        const double t = (double) i / rate, nz = g.next();
        if (which == 0) { phase += 2 * pi * (50.0 + 100.0 * std::exp (-t / 0.03)) / rate; h[i] = std::sin (phase) * std::exp (-t / 0.25) + 0.3 * nz * std::exp (-t / 0.002); }
        else { const double dd = nz - d1; d1 = nz; h[i] = 0.5 * std::sin (2 * pi * 190.0 * t) * std::exp (-t / 0.05) + 0.6 * dd * std::exp (-t / 0.06); }
        if (faded) { const double r = 1.0 - (double) i / (double) len; h[i] *= r * r; }
    }
    std::vector<float> x;
    for (int c = 0; c < count; ++c)
        for (double v : h) x.push_back ((float) v);
    x.resize (x.size() + (std::size_t) std::llround (tail * rate), 0.0f);
    normalise (x, 0.9);
    return x;
}

/** Sum of several fixtures of equal length, normalised. */
inline std::vector<float> mix (const std::vector<std::vector<float>>& parts)
{
    std::vector<float> x (parts.front().size(), 0.0f);
    for (const auto& p : parts)
        for (std::size_t i = 0; i < x.size() && i < p.size(); ++i) x[i] += p[i];
    normalise (x);
    return x;
}

} // namespace sv::test::aidsp
