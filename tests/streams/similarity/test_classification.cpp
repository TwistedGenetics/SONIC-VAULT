// The six classifications (owner decisions D-43 to D-45): approved wording, one classification per pair,
// repitched copies never near duplicates (D-44), confidence bands per classification, and the musical note
// beside "Same sound, other note" only where reliable. Generated values only.
#include <catch2/catch_test_macros.hpp>
#include "sv/similarity/Classification.h"
#include "sv/similarity/PitchVariant.h"

#include <set>
#include <string>

using namespace sv::similarity;

namespace {
sv::Hash128 h (int n)
{
    sv::Hash128 x;
    x.bytes.fill ((std::uint8_t) n);
    return x;
}
} // namespace

TEST_CASE ("classification: the six approved labels, distinct, and only three are duplicate kinds", "[similarity][classification]")
{
    const Classification all[] = { Classification::identicalFile, Classification::sameAudio, Classification::nearDuplicate,
                                   Classification::similarSound, Classification::repitchedCopy, Classification::sameSoundOtherNote };
    const char* wording[] = { "Identical file", "Same audio", "Near duplicate", "Similar sound", "Repitched copy", "Same sound, other note" };
    std::set<std::string> labels, ids;
    for (int i = 0; i < 6; ++i)
    {
        CHECK (std::string (classificationLabel (all[i])) == wording[i]);
        labels.insert (classificationLabel (all[i]));
        ids.insert (classificationId (all[i]));
    }
    CHECK (labels.size() == 6);
    CHECK (ids.size() == 6);
    CHECK (std::string (duplicateGroupKind (Classification::identicalFile)) == "exact");
    CHECK (std::string (duplicateGroupKind (Classification::sameAudio)) == "audio");
    CHECK (std::string (duplicateGroupKind (Classification::nearDuplicate)) == "near");
    for (auto c : { Classification::similarSound, Classification::repitchedCopy, Classification::sameSoundOtherNote })
        CHECK (duplicateGroupKind (c) == nullptr);                  // never stored as a duplicate
    CHECK_FALSE (ClassifiedPair::automaticAction);
}

TEST_CASE ("classification: the most specific kind; a repitched copy is never a near duplicate (D-44)", "[similarity][classification]")
{
    const ClassificationThresholds t;
    ClassificationEvidence e;
    e.pair.contentA = h (1); e.pair.contentB = h (1);
    e.pair.audioA = h (2); e.pair.audioB = h (2);
    e.pair.fingerprintScore = 0.99;
    e.pitch = PitchEvidence { 0.97, "varispeed", PitchVariantParamsV02::method };
    auto c = classify (e, t);
    REQUIRE (c);
    CHECK ((c->kind == Classification::identicalFile && c->confidence == Confidence::exact && ! c->score));
    e.pair.contentB = h (9);
    CHECK (classify (e, t)->kind == Classification::sameAudio);
    e.pair.audioB = h (8);
    // The near-duplicate fingerprint says 0.99, but the shift explains the pair better: a pitch relationship.
    c = classify (e, t);
    CHECK ((c->kind == Classification::repitchedCopy && c->confidence == Confidence::high && *c->score == 0.97));
    e.pitch->mode = "keep_duration";
    c = classify (e, t);
    CHECK ((c->kind == Classification::sameSoundOtherNote && c->confidence == Confidence::medium));
    e.pitch->mode = "unknown";
    CHECK (classify (e, t)->kind == Classification::sameSoundOtherNote);
    // Below "Same sound, other note"'s own threshold: not shown as a pitch relationship, and not a near duplicate.
    e.pitch->effective = 0.85;
    CHECK_FALSE (classify (e, t).has_value());
    e.pair.embeddingCosine = 0.9;
    c = classify (e, t);
    CHECK ((c->kind == Classification::similarSound && c->confidence == Confidence::uncalibrated));
    // No pitch relationship (the check failed, or no shift explains it better): the fingerprint decides.
    e.pitch->effective = 0.0;
    c = classify (e, t);
    CHECK ((c->kind == Classification::nearDuplicate && c->confidence == Confidence::high));
    e.pair.fingerprintScore = 0.9;
    CHECK (classify (e, t)->confidence == Confidence::medium);
    e.pair.fingerprintScore = 0.8;
    CHECK (classify (e, t)->kind == Classification::similarSound);
    e.pair.embeddingCosine.reset();
    CHECK_FALSE (classify (e, t).has_value());
}

TEST_CASE ("classification: each classification has its own thresholds", "[similarity][classification]")
{
    const ClassificationThresholds t;
    ClassificationEvidence e;
    e.pitch = PitchEvidence { 0.6, "varispeed", PitchVariantParamsV02::method };
    CHECK (classify (e, t)->confidence == Confidence::high);       // Repitched copy: DEV 0.1 % point 0.596
    e.pitch->effective = 0.59;
    CHECK_FALSE (classify (e, t).has_value());                     // no medium band for it (the 1 % point does not bind)
    e.pitch = PitchEvidence { 0.6, "keep_duration", PitchVariantParamsV02::method };
    CHECK_FALSE (classify (e, t).has_value());                     // Same sound, other note needs 0.904
    e.pitch->effective = 1.0;
    CHECK (classify (e, t)->confidence == Confidence::medium);     // and is never "high": no 0.1 % point
    CHECK_FALSE (t.otherNoteHigh.has_value());
    CHECK_FALSE (t.repitchedMedium.has_value());
}

TEST_CASE ("pitch-variant/0.2-proto: a tie is not a pitch variant; 0.1 is unchanged", "[similarity][classification][pitchvar]")
{
    PitchVariantMatch m;
    m.score = 1.0;
    m.unshifted = 0.9999999999999999;
    m.semitones = 2.0;
    m.mode = "varispeed";
    CHECK (m.effective() == 1.0);                                 // 0.1: rounding decides (E-113)
    CHECK (m.effectiveV02() == 0.0);
    CHECK (m.effective (PitchVariantVersion::v02) == 0.0);
    CHECK_FALSE (pitchVariantSuggestion (m, 0.9, PitchVariantVersion::v02).has_value());
    REQUIRE (pitchVariantSuggestion (m, 0.9).has_value());
    CHECK (std::string (pitchVariantSuggestion (m, 0.9)->methodVersion) == "pitch-variant/0.1-proto");
    m.unshifted = 0.6;
    m.score = 0.601;
    CHECK (m.effectiveV02() == 0.601);                            // 0.001 better, as Python computes it
    m.score = 0.97;
    const auto s = pitchVariantSuggestion (m, 0.9, PitchVariantVersion::v02);
    REQUIRE (s);
    CHECK (std::string (s->methodVersion) == "pitch-variant/0.2-proto");
    CHECK (s->relation == PitchRelation::repitchedCopy);
    CHECK_FALSE (PitchVariantSuggestion::automaticAction);
    m.semitones = 0.4;
    CHECK (m.effectiveV02() == 0.0);                              // under half a semitone: never
}

TEST_CASE ("D-45: the note beside Same sound, other note only where reliable", "[similarity][classification][note]")
{
    CHECK (noteName (60) == "C4");
    CHECK (noteName (69) == "A4");
    CHECK (noteName (21) == "A0");
    CHECK (noteName (61) == "C#4");
    CHECK (noteName (11) == "B-1");
    const RootNoteEvidence c4 { "root-note/0.3.0", "ok", 60, 3.0, false };
    const RootNoteEvidence d4 { "root-note/0.3.0", "ok", 62, -4.0, false };
    auto n = notesToShow (c4, d4, 1.93);                          // b is 1.93 semitones higher: consistent
    CHECK ((n.a == "C4" && n.b == "D4" && ! n.conflict));
    n = notesToShow (c4, d4, -10.0);                              // the notes disagree with the measured interval
    CHECK ((! n.a && ! n.b && n.conflict));
    // Not reliable on its own: octave-ambiguous (pitch class only), refused, near a quarter tone, no method.
    for (const auto& bad : { RootNoteEvidence { "root-note/0.3.0", "octave_ambiguous", std::nullopt, std::nullopt, false },
                             RootNoteEvidence { "root-note/0.3.0", "not_single_pitch", std::nullopt, std::nullopt, false },
                             RootNoteEvidence { "root-note/0.3.0", "ok", 62, 40.0, false },
                             RootNoteEvidence { "", "ok", 62, 0.0, false } })
    {
        CHECK_FALSE (rootNoteReliable (bad));
        n = notesToShow (c4, bad, 2.0);
        CHECK ((n.a == "C4" && ! n.b && ! n.conflict));           // the reliable side alone is still shown
    }
    // Your confirmed root note is shown as it is, even when it disagrees; the automatic one then is not.
    const RootNoteEvidence yours { "", "", 64, std::nullopt, true };
    n = notesToShow (c4, yours, 2.0);
    CHECK ((! n.a && n.b == "E4" && n.conflict));
    n = notesToShow (c4, yours, 4.0);
    CHECK ((n.a == "C4" && n.b == "E4" && ! n.conflict));
}
