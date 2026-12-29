#pragma once
// HELD-OUT DATA for criterion B5 of tg.slicefit/1 (docs/research/editor/SLICEFIT-SPEC.md section 7). Committed before the
// DSP code. Not to be used in development and to be run once, at the end, by sv_slicefit_heldout run-once.
// Development uses the same generators with other seeds: developmentDense(), developmentSeparated().
#include "BreakGenerator.h"
#include "eval/OnsetInstrument.h"
#include <cstdint>
#include <string>
#include <vector>

namespace svtest::slicefit {

using breaks::Break;

/** Dense: the break generator of the slicing evaluation (every pattern, humanised, flams, room, 12 bit, mono, 48 and 96 kHz). */
inline std::vector<Break> dense (std::uint64_t firstSeed, double tempoOffset)
{
    std::vector<Break> out;
    const double tempos[] = { 128, 134, 139, 145, 152, 158, 163, 168 };
    for (int i = 0; i < 24; ++i)
    {
        breaks::Options o;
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
        out.push_back (breaks::generate (o));
    }
    return out;
}

/** Separated: decaying hits (tuned drum with a pitch drop, noise, or both; 1/e time 6 to 14 ms) on a 1/8 grid with accents and
    timing offsets, so each has rung out by more than 10 dB before the next one. */
inline std::vector<Break> separated (std::uint64_t firstSeed, double tempoOffset)
{
    std::vector<Break> out;
    const double tempos[] = { 126, 132, 138, 144, 150, 157, 165, 172 };
    const double pi = 3.14159265358979323846;
    for (int i = 0; i < 24; ++i)
    {
        breaks::Rng rng (firstSeed + (std::uint64_t) i);
        Break b;
        b.rate = i % 6 == 2 ? 48000 : i % 6 == 5 ? 96000 : 44100;
        const double bpm = tempos[(i * 3 + 1) % 8] + tempoOffset, step = 30.0 / bpm;
        const int channels = i % 7 == 3 ? 1 : 2;
        const auto total = (std::int64_t) ((16 * step + 0.3) * b.rate);
        b.pcm.assign ((std::size_t) channels, std::vector<float> ((std::size_t) total, 0.0f));
        for (int s = 0; s < 16; ++s)
        {
            if (s > 0 && rng.uniform() < 0.15) continue;                       // a rest
            const auto at = (std::int64_t) ((0.05 + s * step + 0.004 * rng.symmetric()) * b.rate);
            const double level = 0.35 + 0.5 * rng.uniform(), tau = 0.006 + 0.008 * rng.uniform(), f0 = 90 + 500 * rng.uniform();
            const double noisy = rng.uniform(), pan = 0.4 * rng.symmetric();
            double phase = pi / 2;
            for (std::int64_t k = 0; k < (std::int64_t) (0.2 * b.rate) && at + k < total; ++k)
            {
                const double t = (double) k / b.rate;
                phase += 2 * pi * f0 * (1 + std::exp (-t / 0.01)) / b.rate;
                const double v = level * std::exp (-t / tau) * ((1 - noisy) * std::sin (phase) + noisy * rng.symmetric());
                for (int c = 0; c < channels; ++c)
                    b.pcm[(std::size_t) c][(std::size_t) (at + k)] += (float) (v * (channels == 1 ? 1.0 : c == 0 ? 1 - pan : 1 + pan) / 1.4);
            }
            b.onsets.push_back (at);
        }
        for (auto& c : b.pcm) for (auto& x : c) x += (float) (1e-4 * rng.symmetric());   // -80 dB floor
        b.name = "separated, " + std::to_string (bpm) + " BPM, seed " + std::to_string (firstSeed + (std::uint64_t) i) + ", " + std::to_string (b.rate) + " Hz, "
                 + std::to_string (channels) + " ch";
        out.push_back (std::move (b));
    }
    return out;
}

inline std::vector<Break> developmentDense()     { return dense (510000, 0.0); }
inline std::vector<Break> developmentSeparated() { return separated (520000, 0.0); }

// The held-out sets: do not call these from development code.
inline std::vector<Break> heldOutDense()         { return dense (671229001, 1.7); }
inline std::vector<Break> heldOutSeparated()     { return separated (671229101, 1.3); }

} // namespace svtest::slicefit
