#include "sv/similarity/Classification.h"

#include <cmath>

namespace sv::similarity {

const char* classificationLabel (Classification c) noexcept
{
    switch (c)
    {
        case Classification::identicalFile: return "Identical file";
        case Classification::sameAudio: return "Same audio";
        case Classification::nearDuplicate: return "Near duplicate";
        case Classification::similarSound: return "Similar sound";
        case Classification::repitchedCopy: return "Repitched copy";
        case Classification::sameSoundOtherNote: return "Same sound, other note";
    }
    return "";
}

const char* classificationId (Classification c) noexcept
{
    switch (c)
    {
        case Classification::identicalFile: return "identical_file";
        case Classification::sameAudio: return "same_audio";
        case Classification::nearDuplicate: return "near_duplicate";
        case Classification::similarSound: return "similar_sound";
        case Classification::repitchedCopy: return "repitched_copy";
        case Classification::sameSoundOtherNote: return "same_sound_other_note";
    }
    return "";
}

const char* duplicateGroupKind (Classification c) noexcept
{
    switch (c)
    {
        case Classification::identicalFile: return "exact";
        case Classification::sameAudio: return "audio";
        case Classification::nearDuplicate: return "near";
        default: return nullptr;
    }
}

const char* confidenceId (Confidence c) noexcept
{
    switch (c)
    {
        case Confidence::exact: return "exact";
        case Confidence::high: return "high";
        case Confidence::medium: return "medium";
        case Confidence::uncalibrated: return "uncalibrated";
    }
    return "";
}

namespace {
std::optional<Confidence> band (double score, std::optional<double> medium, std::optional<double> high)
{
    if (high && score >= *high)
        return Confidence::high;
    if (medium && score >= *medium)
        return Confidence::medium;
    return std::nullopt;
}
} // namespace

std::optional<ClassifiedPair> classify (const ClassificationEvidence& e, const ClassificationThresholds& t)
{
    const auto& p = e.pair;
    if (p.contentA && p.contentB && *p.contentA == *p.contentB)
        return ClassifiedPair { Classification::identicalFile, Confidence::exact, std::nullopt };
    if (p.audioA && p.audioB && *p.audioA == *p.audioB)
        return ClassifiedPair { Classification::sameAudio, Confidence::exact, std::nullopt };
    // D-44: a pair that a shift of half a semitone or more explains better than no shift is a pitch
    // relationship, never a near duplicate, whatever its unshifted fingerprint score.
    if (e.pitch && e.pitch->effective > 0.0)
    {
        const bool varispeed = e.pitch->mode == "varispeed";
        const auto c = varispeed ? band (e.pitch->effective, t.repitchedMedium, t.repitchedHigh)
                                 : band (e.pitch->effective, t.otherNoteMedium, t.otherNoteHigh);
        if (c)
            return ClassifiedPair { varispeed ? Classification::repitchedCopy : Classification::sameSoundOtherNote, *c, e.pitch->effective };
        // Below its own thresholds: not shown as a pitch relationship; and not a near duplicate either,
        // because the shift explains the pair better than no shift.
        if (p.embeddingCosine && *p.embeddingCosine >= t.similarPlaceholder)
            return ClassifiedPair { Classification::similarSound, Confidence::uncalibrated, *p.embeddingCosine };
        return std::nullopt;
    }
    if (p.fingerprintScore)
        if (const auto c = band (*p.fingerprintScore, t.nearMedium, t.nearHigh))
            return ClassifiedPair { Classification::nearDuplicate, *c, *p.fingerprintScore };
    if (p.embeddingCosine && *p.embeddingCosine >= t.similarPlaceholder)
        return ClassifiedPair { Classification::similarSound, Confidence::uncalibrated, *p.embeddingCosine };
    return std::nullopt;
}

bool rootNoteReliable (const RootNoteEvidence& n) noexcept
{
    if (! n.rootMidi)
        return false;
    if (n.userConfirmed)
        return true;
    return n.gate == "ok" && n.cents && std::abs (*n.cents) <= 35.0 && n.method.rfind ("root-note/", 0) == 0;
}

NotesShown notesToShow (const RootNoteEvidence& a, const RootNoteEvidence& b, double semitones)
{
    NotesShown out;
    const bool ra = rootNoteReliable (a), rb = rootNoteReliable (b);
    if (ra)
        out.a = noteName (*a.rootMidi);
    if (rb)
        out.b = noteName (*b.rootMidi);
    if (ra && rb)
    {
        const double pa = *a.rootMidi + (a.cents ? *a.cents : 0.0) / 100.0;
        const double pb = *b.rootMidi + (b.cents ? *b.cents : 0.0) / 100.0;
        if (std::abs ((pb - pa) - semitones) > 0.5)
        {
            out.conflict = true;
            if (! a.userConfirmed)
                out.a.reset();
            if (! b.userConfirmed)
                out.b.reset();
        }
    }
    return out;
}

std::string noteName (int midi)
{
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int pc = ((midi % 12) + 12) % 12;
    const int octave = (midi - pc) / 12 - 1;
    return std::string (names[pc]) + std::to_string (octave);
}

} // namespace sv::similarity
