#pragma once
// Stream D (D-51, item 1): the DSP methods the integrated app runs to make SUGGESTIONS, with their fixed versions.
// Pure computation on a mono buffer; the scanner's suggestion pass (sv_library ml_Suggestions.h) reads the audio
// and stores the results. Runs on the scanner's analysis workers only, never on the audio or message thread: every
// method here allocates.
//
// The versions are the last accepted C++ defaults, not the newest ports:
//   tempo/0.4.0          the default since E-112 (fresh6 run once: 72/8 -> 78/2, no regression);
//   key/0.3.0            the default kept by E-116 (key/0.4.0 to 0.6.0 are selectable; which one replaces it is the
//                        reviewer's open key/0.6.0 question, docs/parallel/owner-questions/D.md);
//   root-note/0.3.0      the default kept by E-116 (with pitch-track/0.2.0 and polyphony/0.2.0);
//   octave-check/0.2.0   the only version.
// Their recorded evidence is synthetic (docs/research/ai-dsp/PORT-VALIDATION.md, VALIDATION.md); no real-world accuracy
// is claimed for any of them, which is why the app shows them as suggestions and never applies them.
// Changing a version here changes the stage version the app records, so the next scan re-measures the files once.
#include "sv/analysis/ml_Key.h"
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_RootNote.h"
#include "sv/analysis/ml_Tempo.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis::ml {

/** SV-BETA-007: the one constant that decides whether loops under 2 s get a tempo. v080 does that and is v040 bit for bit
    from 2 s up; it stays v040 until the independent reviewer has decided (docs/parallel/review-04/stream-2.md). */
inline constexpr TempoMethod suggestionTempoMethod = TempoMethod::v040;
inline constexpr KeyMethod suggestionKeyMethod = KeyMethod::v030;
inline constexpr RootNoteMethod suggestionRootNoteMethod = RootNoteMethod::v030;
/** The method ids of the methods above, as their results name them (tests check that they agree). */
inline constexpr const char* suggestionTempoVersion = tempoVersionOf (suggestionTempoMethod);   // tempo/0.4.0
inline constexpr const char* suggestionKeyVersion = keyVersion;                   // key/0.3.0
inline constexpr const char* suggestionRootNoteVersion = rootNoteVersion;         // root-note/0.3.0
inline constexpr const char* suggestionOctaveCheckVersion = octaveCheckVersion;   // octave-check/0.2.0

/** The longest material analysed, in seconds. The methods were validated on loops and one-shots only; a longer file
    gets no suggestion (its stages say so), rather than an answer from material nobody measured them on. */
inline constexpr double suggestionMaxSeconds = 60.0;
/** The octave check of a measured pitch looks at the window root-note analyses: the first 4 s. */
inline constexpr double octaveCheckSeconds = 4.0;

struct SuggestionResults
{
    TempoResult tempo;
    KeyResult key;
    RootNoteResult rootNote;
    /** octave-check/0.2.0 of the pitch the app already measured (Phase 1, sample_features.f0_hz), when one was given:
        whether that pitch is the fundamental or probably an octave off. */
    std::optional<OctaveCheckResult> measuredPitchOctave;
    /** stage ("tempo", "key", "root_note", "octave_check") -> message, for a method that threw. None is expected; a
        failure is recorded as failed, never as a refusal or a value. */
    std::map<std::string, std::string> errors;
};

/** Appends the mean of the channels, frame by frame, to `mono`; a non-finite sample counts as 0 (the methods need
    finite input; the scanner reports such samples itself). */
void appendMonoMix (const float* const* channels, int numChannels, std::int64_t frames, std::vector<float>& mono);

/** Runs tempo, key and root-note on `mono` (at most suggestionMaxSeconds of it is expected), and the octave check of
    `measuredF0Hz` when it is given and positive. Deterministic for the same input. */
SuggestionResults computeSuggestions (const std::vector<float>& mono, double sampleRate, std::optional<double> measuredF0Hz);

} // namespace sv::analysis::ml
