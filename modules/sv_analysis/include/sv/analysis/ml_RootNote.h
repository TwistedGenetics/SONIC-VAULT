#pragma once
// Root note of a one-shot: C++ port of the Python reference root-note/0.3.0-proto with the methods it uses,
// pitch-track/0.2.0-proto and polyphony/0.2.0-proto (prototypes/ai-dsp/svproto/pitch.py), and the octave
// check (ml_OctaveCheck.h). Stream D, phase-4/ai-dsp. Not yet a registered production method (writes nothing);
// validation and parity: docs/research/ai-dsp/PORT-VALIDATION.md.
//
// pitch-track/0.2.0   pYIN-style tracker at 22.05 kHz (polyphase resampling as the reference): YIN
//                     cumulative-mean-normalised difference over a 1024-sample window, lags up to 22050 / 25 Hz,
//                     every 256 samples; candidates from the troughs under a Beta(2, 18) threshold prior; Viterbi
//                     over the candidates and one unvoiced state (voicing switch 0.01, pitch jumps weighted by a
//                     500-cent triangle).
// polyphony/0.2.0     single_pitch when f0's harmonics explain >= 80 % of the partial energy and a strong
//                     partial (>= -20 dB) is on harmonic 1 or 2; chord_suspected when the lowest strong harmonic
//                     is 3 or more, or for a fifth dyad (harmonic 1 below -30 dB, every partial on a multiple of
//                     2 or 3, none on 5 or 7 although they are in range); inharmonic below 80 %.
// root-note/0.3.0     stable runs (frames within 40 dB of the loudest, steps of at most 20 cents, at least 50 ms);
//                     the settled run is the last one that is not a harmonic lock (a later run within 30 cents
//                     of k x the dominant run's pitch, k >= 2, with less energy than the dominant run, which is
//                     the run with the most energy); polyphony and octave checks on the settled run's audio; an
//                     octave correction for suspect_high or suspect_low; no octave (octave_ambiguous) for an
//                     octave stack or a weak fundamental; the settled f0 refined from its harmonic partials at the
//                     input rate (used within 30 cents).
// Gates: ok, too_short (under 86.4 ms), silent (peak below 1e-4), atonal (no stable run), not_single_pitch,
// octave_ambiguous (pitch class only), series_harmonic (0.6.0: a harmonic of one detuned series; no pitch class). Only the first 4 s are analysed. Runs in the analysis worker (allocates).
#include "sv/analysis/ml_OctaveCheck.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis::ml {

inline constexpr const char* pitchTrackVersion = "pitch-track/0.2.0";   // port of pitch-track/0.2.0-proto
inline constexpr const char* polyphonyVersion = "polyphony/0.2.0";      // port of polyphony/0.2.0-proto
inline constexpr const char* rootNoteVersion = "root-note/0.3.0";       // port of root-note/0.3.0-proto (the default)
inline constexpr const char* rootNoteVersion040 = "root-note/0.4.0";    // port of root-note/0.4.0-proto, selectable (E-116)
inline constexpr const char* rootNoteVersion050 = "root-note/0.5.0";    // port of root-note/0.5.0-proto, selectable (E-116)
inline constexpr const char* rootNoteVersion060 = "root-note/0.6.0";    // port of root-note/0.6.0-proto, selectable (E-116)

/** root-note/0.4.0 adds the Review 02 policy "preserve alternative octave candidates": whenever a pitch is found
    (gate ok or octave_ambiguous), the reported note and the notes an octave below and above, each with the share
    of partial energy on its harmonics and the level of the partial at its frequency in dB re the strongest (none
    when absent). Both values are rounded as the reference rounds them (4 and 2 decimals, Python's round). Evidence
    only: every decision is root-note/0.3.0's.
    root-note/0.5.0 adds candidates when the note is refused (F-D27): on the gates atonal and not_single_pitch only, the
    candidates of the centre of the detuned cluster at the lowest strong partial, when the material is one detuned
    harmonic series (at least 0.95 of the partial energy within 60 cents of that centre's harmonics) and not noise-like
    (spectral flatness below 0.05). The gate stays and no root is reported.
    root-note/0.6.0 adds a harmonic-of-the-series check (F-D29): when a pitch f is measured (gate ok or octave_ambiguous)
    and the whole analysed sound (the first 4 s) is one detuned harmonic series as above, with centre fc, and f lies within
    50 cents of h x fc (h = 2 to 5, h = round(f / fc)) while f's harmonics explain at least 0.2 less of the partial energy
    than fc's, f is a harmonic of the series: the candidates become those of fc, the root is withdrawn, and the gate
    becomes octave_ambiguous for h = 2 or 4 (the pitch class stays) or series_harmonic for h = 3 or 5 (no pitch class). */
enum class RootNoteMethod { v030, v040, v050, v060 };
struct OctaveCandidate { int midi = 0; double explained = 0; std::optional<double> partialDb; };

struct PitchTrack
{
    std::string method = pitchTrackVersion;
    std::vector<double> times;        // frame centres (s)
    std::vector<double> f0;           // Hz; NaN when unvoiced
    std::vector<double> voicedProb;   // total candidate probability per frame
    std::vector<double> rmsDb;        // frame RMS (dBFS) at 22.05 kHz
};

PitchTrack trackPitch (const float* x, std::int64_t frames, double sampleRate);

struct PolyphonyResult
{
    std::string method = polyphonyVersion;
    std::string verdict;              // single_pitch | chord_suspected | inharmonic | no_partials
    double explained = 0;
    std::optional<int> lowestStrongHarmonic;
};

PolyphonyResult checkPolyphony (const float* segment, std::int64_t frames, double sampleRate, double f0);

struct PitchRun { double startSeconds = 0, endSeconds = 0, medianHz = 0; };

struct RootNoteResult
{
    std::string method = rootNoteVersion;
    std::string gate;                                  // see above
    std::optional<int> rootMidi;                       // MIDI number (69 = A4 = 440 Hz); only when gate is ok
    std::optional<double> cents;                       // settled pitch re rootMidi
    std::optional<double> settledHz, mainHz, attackHz, glideCents;
    std::optional<OctaveCheckResult> octave;
    int octaveCorrected = 0;                           // semitones applied from the octave check
    std::optional<PolyphonyResult> poly;
    std::optional<int> pitchClass;                     // also for octave_ambiguous
    std::optional<double> score;                       // mean voiced probability over the settled run (raw)
    std::vector<PitchRun> runs;
    std::vector<int> harmonicLocks;                    // indices of runs skipped as harmonic locks
    std::vector<OctaveCandidate> octaveCandidates;     // 0.4.0: low to high; empty without a pitch (0.5.0: see above)
    std::optional<double> seriesHz;                    // 0.5.0, refused gates (0.6.0: and series harmonics): centre of the detuned cluster
    std::optional<double> seriesExplained;             // 0.5.0, refused gates: energy within 60 cents of its harmonics
    std::optional<double> spectralFlatness;            // 0.5.0, refused gates: of the analysed segment
};

RootNoteResult estimateRootNote (const float* x, std::int64_t frames, double sampleRate, bool correctOctave = true,
                                 RootNoteMethod method = RootNoteMethod::v030);

/** Python's round(x, digits) for a finite double: the exact binary value rounded to `digits` decimals, ties to
    even (as CPython's float rounding). */
double pyRoundDigits (double x, int digits);

} // namespace sv::analysis::ml
