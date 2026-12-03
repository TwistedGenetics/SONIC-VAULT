#pragma once
// Octave check: C++ port of the Python reference octave-check/0.2.0-proto (prototypes/ai-dsp/svproto/
// pitch.py). Stream D, phase-4/ai-dsp. Not yet a registered production method (writes nothing). Validation
// and parity: docs/research/ai-dsp/PORT-VALIDATION.md.
//
// Given a segment and an f0 from any source (a detector, a written note, sampler metadata), says whether f0
// is the fundamental or an octave off, from the segment's partials (Hann window, zero-padded FFT of at least
// 2^15 points, peaks above -40 dB re the strongest between 20 Hz and min(5 kHz, 0.45 fs)):
//   ambiguous         an octave stack: at least 3 strong partials (>= -30 dB), all at f_low 2^j, the lowest
//                     less than half the strongest; the pitch class is defined, the octave is not
//   suspect_high      energy at odd multiples of f0/2 >= 0.1 of that at multiples of f0, and f0/2 explains
//                     >= 90 % of the partial energy: f0 is probably an octave too high (shift -12)
//   inconsistent      f0's harmonics explain < 80 % of the partial energy
//   suspect_low       energy at odd multiples of f0 <= 0.05 of all its multiples, and 2 f0 explains >= 80 %:
//                     f0 is probably an octave too low (shift +12)
//   weak_fundamental  a partial one octave below f0 at -30 to -10 dB re f0's strongest harmonic, f0/2
//                     explaining >= 90 %: which octave is the root is undetermined (no shift)
//   consistent        otherwise; no_partials when the segment has none.
// Runs in the analysis worker (it allocates).
#include <cstdint>
#include <optional>
#include <string>

namespace sv::analysis::ml {

inline constexpr const char* octaveCheckVersion = "octave-check/0.2.0";   // port of octave-check/0.2.0-proto

struct OctaveCheckResult
{
    std::string method = octaveCheckVersion;
    std::string verdict;                   // see above
    std::optional<int> shiftSemitones;     // -12, 0, +12, or none
    double subRatio = 0;                   // energy at odd multiples of f0/2 re multiples of f0 (may be +inf)
    double oddRatio = 0;                   // energy at odd multiples of f0 re all multiples of f0
    double explained = 0, explainedHalf = 0, explainedDouble = 0;
    double subOctaveDb = 0;                // level of the partial at f0/2 re f0's strongest harmonic (-inf if none)
    bool octaveStack = false;
    int partials = 0;
};

OctaveCheckResult checkOctave (const float* segment, std::int64_t frames, double sampleRate, double f0);

} // namespace sv::analysis::ml
