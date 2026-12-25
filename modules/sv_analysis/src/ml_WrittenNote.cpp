// Port of compare_with_written (written-compare/0.1.0-proto and 0.2.0-proto), prototypes/ai-dsp/svproto/pitch.py.
// Stream D, phase-4/ai-dsp.
#include "sv/analysis/ml_WrittenNote.h"
#include <cmath>

namespace sv::analysis::ml {

namespace {
constexpr double writtenSupportDb = -30.0;
int pyModInt (int a, int b) { const int r = a % b; return r < 0 ? r + b : r; }
}

int writtenNoteMidi (int pitchClass, int octave, bool c3IsMiddleC) { return pitchClass + 12 * (octave + (c3IsMiddleC ? 2 : 1)); }

WrittenComparison compareWithWritten (double measuredMidi, const OctaveCheckResult* octave, int writtenPc,
                                      std::optional<int> writtenOctave, bool c3IsMiddleC, const std::vector<OctaveCandidate>* candidates)
{
    WrittenComparison out;
    out.method = candidates != nullptr ? writtenCompareVersion020 : writtenCompareVersion010;
    const int r = (int) std::nearbyint (measuredMidi);
    out.measured = r;
    if (pyModInt (r - writtenPc, 12) != 0) { out.relation = "pitch_class_conflict"; return out; }
    if (! writtenOctave) { out.relation = "pitch_class_agrees"; return out; }
    const int mine = writtenNoteMidi (writtenPc, *writtenOctave, c3IsMiddleC);
    const int other = writtenNoteMidi (writtenPc, *writtenOctave, ! c3IsMiddleC);
    out.writtenMine = mine;
    out.writtenOther = other;
    const std::string verdict = octave != nullptr ? octave->verdict : std::string();
    const std::optional<int> shift = octave != nullptr ? octave->shiftSemitones : std::nullopt;
    const bool hasShift = shift.has_value() && *shift != 0;            // Python's truthiness of shift_semitones
    if (r == mine) out.relation = "agree";
    else if (hasShift && r + *shift == mine) out.relation = "measurement_octave_error";
    else if (verdict == "ambiguous" || verdict == "weak_fundamental" || verdict == "inconsistent" || verdict.empty()
             || verdict == "no_partials" || hasShift)
    {
        out.relation = "octave_undetermined";
        if (candidates != nullptr && (verdict == "ambiguous" || verdict == "weak_fundamental"))
            for (const auto& c : *candidates)
                if (c.midi == mine && c.partialDb && *c.partialDb >= writtenSupportDb)
                {
                    out.relation = "written_octave_supported";
                    out.evidenceDb = c.partialDb;
                }
    }
    else if (r == other) out.relation = "other_convention";
    else out.relation = "octave_conflict";
    return out;
}

} // namespace sv::analysis::ml
