#pragma once
// Comparison of a measured root note with a note written in a name: C++ port of compare_with_written in
// prototypes/ai-dsp/svproto/pitch.py, written-compare/0.1.0-proto and written-compare/0.2.0-proto (KI-64, SV-R41).
// Stream D, phase-4/ai-dsp. Not used by Resolve: adoption waits for this port's parity and the independent
// reviewer (E-116). Pure logic; no allocation beyond the result's strings.
//
// Relations (0.1.0): agree, pitch_class_agrees (no written octave), other_convention (the measurement equals the
// other convention's reading and the octave check found it consistent), measurement_octave_error (the octave
// check's shift moves the measurement onto the written note), octave_undetermined (an octave difference while
// the check is ambiguous, weak_fundamental, inconsistent or absent), octave_conflict, pitch_class_conflict.
// 0.2.0 (used when candidates are given, root-note/0.4.0's octave candidates): where 0.1.0 says
// octave_undetermined because the check is ambiguous or weak_fundamental, a written note (user's convention) that is
// a candidate with a partial at least -30 dB re the strongest is written_octave_supported; otherwise unchanged.
// The other convention's reading is never chosen this way.
#include "sv/analysis/ml_OctaveCheck.h"
#include "sv/analysis/ml_RootNote.h"
#include <optional>
#include <string>
#include <vector>

namespace sv::analysis::ml {

inline constexpr const char* writtenCompareVersion010 = "written-compare/0.1.0";
inline constexpr const char* writtenCompareVersion020 = "written-compare/0.2.0";

struct WrittenComparison
{
    std::string method;
    std::string relation;
    int measured = 0;                       // the measurement rounded to a MIDI number (half to even)
    std::optional<int> writtenMine, writtenOther;
    std::optional<double> evidenceDb;       // 0.2.0: the supporting partial's level
};

/** MIDI number of a written note: C3 = 60 (default, D-12) or C4 = 60. */
int writtenNoteMidi (int pitchClass, int octave, bool c3IsMiddleC = true);

/** octave: the octave check of the measurement, or nullptr. candidates: nullptr for 0.1.0. */
WrittenComparison compareWithWritten (double measuredMidi, const OctaveCheckResult* octave, int writtenPc,
                                      std::optional<int> writtenOctave, bool c3IsMiddleC = true,
                                      const std::vector<OctaveCandidate>* candidates = nullptr);

} // namespace sv::analysis::ml
