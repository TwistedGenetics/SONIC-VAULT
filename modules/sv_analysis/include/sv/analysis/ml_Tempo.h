#pragma once
// Tempo (BPM) estimation: C++ port of the Python references tempo/0.4.0-proto (the default), tempo/0.3.1-proto,
// tempo/0.2.0-proto, tempo/0.4.1-proto, tempo/0.4.2-proto, tempo/0.5.0-proto and tempo/0.6.0-proto (prototypes/ai-dsp/svproto/tempo.py). Stream D, phase-4/ai-dsp. Not yet a registered production method: it writes nothing and is
// not called by the scanner; its version names the reference it ports. Validation and parity:
// docs/research/ai-dsp/PORT-VALIDATION.md.
//
// Method (details in the reference): resample to 22.05 kHz; spectral-flux onset strength (1024-point Hann,
// hop 128); biased autocorrelation; salience = mean ACF over up to 8 multiples of the beat period within
// 0.7 of the envelope; the maximum over one preferred octave [lo, 2 lo) (default 88-176 BPM, an open owner
// question) with parabolic refinement; half and double kept as candidates; loop snapping to 60 n / duration
// (n = 8, 16, 32, 64 beats) when within 1.5 % and the loop seam correlates >= 0.7.
// Gates: too_short (< 2 s), silent (< -60 dBFS), not_rhythmic (< 4 onsets; or, with >= 8 onsets, the best
// salience over {T/2, T, 2T} < 0.2; with fewer, the salience at T < 0.2).
// tempo/0.3.1 adds (findings F-D7, F-D14, F-D20; lead decision E-108):
//   short material   when fewer than 4 beat multiples of the slowest preferred tempo fit in the lags, the tempo is
//                    chosen by the mean of the beat salience and the half-beat salience (mean ACF over k L / 2,
//                    k = 1 .. 16) (halfBeat);
//   loop length      when the estimate does not snap, a whole-beat loop length 60 n / duration inside the preferred
//                    octave is reported, snapped, when the file loops seamlessly at it and its metrical family
//                    salience (by the selection salience) is at least the estimate's (loopEvidence);
//   the gate         is evaluated on the full-beat family at the estimate made before those rules (gateBpm, which
//                    is 0.2.0's estimate), so the rules change which tempo is reported, never whether the material
//                    is called rhythmic. With fewer than 8 onsets the gate uses the salience at the reported tempo,
//                    as the reference does.
// tempo/0.4.0 adds (findings F-D22, F-D23):
//   sparse loops     when the salience gate refuses, material with at least 8 onsets whose duration is a whole
//                    number n of beats (8, 16, 32, 64) at a tempo b inside the preferred octave is called rhythmic
//                    and reported as b (snapped, sparseLoop) when at least 0.75 of its onsets lie within 15 ms of the
//                    16th-note grid of b (best of 48 phases) and the circular autocorrelation of its onset envelope
//                    at one bar is at least 0.17;
//   low-onset gate   with fewer than 8 onsets the gate uses the salience at gateBpm.
// tempo/0.4.1 (port of tempo/0.4.1-proto; selectable, not the default until the reviewer has seen it, E-116) adds
// the Review 02 policy "no stable BPM from three equally spaced hits": fewer than 4 hits (onsets across which the
// mean square rises, 30 ms before against 50 ms after, or the median absolute first difference more than doubles)
// is not rhythmic; and a tempo snapped to the loop length carries the candidates of the snapped tempo.
// tempo/0.4.2 (port of tempo/0.4.2-proto; selectable, not the default, E-116): the sparse-loop test's grid alignment is
// computed over the hits only (F-D22: onsets that are the ends of decaying samples sit off the grid).
// tempo/0.5.0 (port of tempo/0.5.0-proto; selectable, not the default, E-116; no untouched validation, since fresh9 was
// declared used on 14 December 2026) adds: with fewer than 8 onsets, material whose percussive energy share (median-
// filtering HPSS, 2048-point Hann, hop 512, at 22.05 kHz) is below 0.02 is not rhythmic (F-D8: a pad's chord changes are
// not a tempo); and the sparse-loop test also accepts a loop length whose alignment over at least 6 hits reaches 0.95,
// whatever its bar repetition (F-D22: two different bars).
// tempo/0.6.0 (port of tempo/0.6.0-proto; selectable, not the default, E-116) adds the phrase-level seam test (F-D22:
// loops whose two bars differ got a tempo but no snap): when the bar-level seam correlation is below 0.7, a loop of 16
// beats or more (two phrases of two bars) is still snapped when its seam correlates at least 0.98 with the boundary one
// phrase earlier ("phrase_seam"); the loop-length evidence rule accepts it too. A loop of exactly one phrase is as 0.5.0.
// tempo/0.7.0 (port of tempo/0.7.0-proto; selectable, not the default, E-116; judged once by fresh11) adds a grid-phase check
// on every snap (F-D28: excerpts cut near a whole number of beats were snapped to a wrong exact tempo): a tempo b is snapped
// (loop-length snap, loop-length evidence or sparse-loop test) only when the circular mean of the hits' sub-frame times
// (parabolic peaks of the onset envelope; hits after the first 30 ms) modulo the 16th-note step 15 / b, taken relative to
// the onset latency of -15 ms, lies within 20 ms (gridPhase); otherwise the snap is refused (snapVetoed). With fewer than
// 4 such hits there is no check. A loop trimmed to its grid passes; an excerpt cut at an arbitrary point mostly does not.
// tempo/0.8.0 (SV-BETA-007; port of tempo/0.8.0-proto, prototypes/ai-dsp/svproto/tempo_short.py; selectable, not the default
// until the independent reviewer has decided) is tempo/0.4.0 bit for bit for 2 s or more. A shorter file is tested as ONE 4/4
// bar at 240 / duration (118-200 BPM): its hits must lie on that bar's sixteenth grid, better than on the grids of 3, 5 and 7
// beats, reach every beat, and repeat. The length alone never gives a tempo. When beats 2 and 4 are strong the tempo is
// given (ok, snapped); otherwise the gate is "undetermined" with the tempo and its half as candidates and no single tempo;
// too little evidence is "undetermined" without candidates.
// Runs in the analysis worker, never on the audio or message thread (it allocates).
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis::ml {

inline constexpr const char* tempoVersion = "tempo/0.4.0";      // port of tempo/0.4.0-proto (the default)
inline constexpr const char* tempoVersion031 = "tempo/0.3.1";   // port of tempo/0.3.1-proto, kept selectable
inline constexpr const char* tempoVersion020 = "tempo/0.2.0";   // port of tempo/0.2.0-proto, kept selectable
inline constexpr const char* tempoVersion041 = "tempo/0.4.1";   // port of tempo/0.4.1-proto, selectable (not the default, E-116)
inline constexpr const char* tempoVersion042 = "tempo/0.4.2";   // port of tempo/0.4.2-proto, selectable (not the default, E-116)
inline constexpr const char* tempoVersion050 = "tempo/0.5.0";   // port of tempo/0.5.0-proto, selectable (not the default, E-116)
inline constexpr const char* tempoVersion060 = "tempo/0.6.0";   // port of tempo/0.6.0-proto, selectable (not the default, E-116)
inline constexpr const char* tempoVersion070 = "tempo/0.7.0";   // port of tempo/0.7.0-proto, selectable (not the default, E-116)
inline constexpr const char* tempoVersion080 = "tempo/0.8.0";   // port of tempo/0.8.0-proto, selectable (not the default, SV-BETA-007)

enum class TempoMethod { v020, v031, v040, v041, v042, v050, v060, v070, v080 };

constexpr const char* tempoVersionOf (TempoMethod m)
{
    switch (m)
    {
        case TempoMethod::v020: return tempoVersion020;
        case TempoMethod::v031: return tempoVersion031;
        case TempoMethod::v041: return tempoVersion041;
        case TempoMethod::v042: return tempoVersion042;
        case TempoMethod::v050: return tempoVersion050;
        case TempoMethod::v060: return tempoVersion060;
        case TempoMethod::v070: return tempoVersion070;
        case TempoMethod::v080: return tempoVersion080;
        case TempoMethod::v040: break;
    }
    return tempoVersion;
}

struct TempoCandidate { double bpm = 0; std::optional<double> salience; };

struct TempoResult
{
    std::string method = tempoVersion;
    std::string gate;                      // ok | too_short | silent | not_rhythmic | undetermined (0.8.0)
    std::optional<double> bpm;
    std::optional<double> score;           // salience at the chosen tempo (raw, uncalibrated)
    std::optional<double> familyScore;     // best salience over {T/2, T, 2T}
    std::optional<double> unsnappedBpm;
    bool snapped = false;
    int loopBeats = 0;
    std::optional<double> seamCorrelation;
    std::vector<TempoCandidate> candidates; // T/2, T, 2T
    int onsets = 0;
    bool halfBeat = false;                 // 0.3.1: short material, half-beat salience used for the choice
    bool loopEvidence = false;             // 0.3.1: the BPM comes from a seamless loop length
    std::optional<double> gateBpm;         // 0.3.1: the estimate the rhythm gate is evaluated at
    bool sparseLoop = false;               // 0.4.0: called rhythmic by the sparse-loop test
    std::optional<double> gridAlignment;   // 0.4.0: evidence of the sparse-loop test
    std::optional<double> barRepeat;       // 0.4.0: evidence of the sparse-loop test
    std::optional<int> hits;               // 0.4.1: onsets that are attacks; fewer than 4 is not rhythmic
    std::optional<double> percussiveShare; // 0.5.0: computed with fewer than 8 onsets; below 0.02 is not rhythmic
    std::string phraseEvidence;            // 0.6.0: "phrase_seam" when the snap rests on it
    std::optional<double> phraseSeam;      // 0.6.0: seam correlation one phrase earlier (16 beats or more)
    std::optional<double> gridPhase;       // 0.7.0: the hits' grid phase (s) re the onset latency, for the last snap tested
    bool snapVetoed = false;               // 0.7.0: a snap was refused because the hits are off its grid
};

struct TempoSettings
{
    double preferredLo = 88.0;
    bool snap = true;
    TempoMethod method = TempoMethod::v040;
};

/** mono: frames samples at sampleRate (integer rates). */
TempoResult estimateTempo (const float* mono, std::int64_t frames, double sampleRate, const TempoSettings& settings = {});

/** Onset strength at 22.05 kHz / 128 (172.27 frames per second), N_FFT zeros prepended. Exposed for tests. */
std::vector<double> onsetStrength (const std::vector<double>& x, double sampleRate);

} // namespace sv::analysis::ml
