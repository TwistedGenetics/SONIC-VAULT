#pragma once
// The six classifications the owner approved as worded (D-43, 2 December 2026), each with its own definition,
// evidence and confidence thresholds, with D-44 (a repitched copy is not a near duplicate by default) and D-45
// ("Same sound, other note" is shown with its own filter, a confidence indicator, and the musical note only
// where reliable). Reference text: docs/research/similarity/CLASSIFICATIONS.md.
//
//   1 Identical file          the same bytes (content hash)                                  duplicate kind "exact"
//   2 Same audio              other bytes, the same decoded audio (C1 pcmHash)                duplicate kind "audio"
//   3 Near duplicate          the same source after gain, trim, conversion, encoding, noise or
//                             mild EQ: a verified fingerprint score                           duplicate kind "near"
//   4 Similar sound           not a duplicate: comparable C2 embeddings close enough          never a duplicate kind
//   5 Repitched copy          one recording at another speed: the pitch-variant check passes and
//                             the durations scale with the shift (mode varispeed)             never a duplicate kind
//   6 Same sound, other note  the check passes and the durations do not scale: a duration-kept
//                             shift of one recording or another note of one instrument         never a duplicate kind
//
// A pair gets at most one classification, the most specific its evidence supports, in the order 1, 2, then
// 5 or 6 (D-44: a pair that the shift explains better than no shift is not a near duplicate), then 3, then 4.
// None of them leads to any automatic action: nothing deletes, moves, merges or groups samples here. 5 and 6
// are never grouped. Confidence is "exact" for 1 and 2 (hash equality), "high" or "medium" from each
// classification's own thresholds for 3, 5 and 6, and "uncalibrated" for 4 until real embeddings are
// evaluated (missing data is never reported as a confidence).
#include "sv/similarity/Kinds.h"

#include <optional>
#include <string>

namespace sv::similarity {

enum class Classification { identicalFile, sameAudio, nearDuplicate, similarSound, repitchedCopy, sameSoundOtherNote };

/** The approved wording (D-43): "Identical file", "Same audio", "Near duplicate", "Similar sound",
    "Repitched copy", "Same sound, other note". */
const char* classificationLabel (Classification c) noexcept;
/** Stable identifiers: identical_file, same_audio, near_duplicate, similar_sound, repitched_copy,
    same_sound_other_note. */
const char* classificationId (Classification c) noexcept;
/** duplicate_groups.kind for 1-3 ("exact", "audio", "near"); nullptr for 4-6, which are never duplicates. */
const char* duplicateGroupKind (Classification c) noexcept;

enum class Confidence { exact, high, medium, uncalibrated };
const char* confidenceId (Confidence c) noexcept;

/** Provisional thresholds per classification, chosen on generated audio (DEV splits) and reported on TEST
    (RESULTS.md sections 1 and 4.4). Every value names its source; an absent value means the data gave no such
    operating point. Real material and the owner's judgement replace them before any release. */
struct ClassificationThresholds
{
    // 3 Near duplicate, fingerprint/0.1-proto (near-duplicate/0.1-proto): DEV seed 201, 1 % and 0.1 % FPR.
    double nearMedium = 0.8747609942638624;
    double nearHigh = 0.9726329876212781;
    // 4 Similar sound: a placeholder until a real model is evaluated; never a calibrated confidence.
    double similarPlaceholder = 0.8;
    // 5 Repitched copy, pitch-variant/0.2-proto, per classification (DEV seed 301): 0.1 % of all DEV negatives
    // named "Repitched copy". The 1 % point does not bind (fewer than 1 % are named it at any score), so there
    // is no "medium" band: below "high" the TEST recall does not rise (556/576 either way).
    std::optional<double> repitchedMedium;
    double repitchedHigh = 0.5963636363636364;
    // 6 Same sound, other note, pitch-variant/0.2-proto, per classification: the DEV 1 % point. There is no
    // 0.1 % point (same-family tonal sounds score 1.0: limitations L1 and L6), so never "high".
    double otherNoteMedium = 0.9043062200956938;
    std::optional<double> otherNoteHigh;
};

/** A verified pitch-variant match, as the classification needs it. */
struct PitchEvidence
{
    double effective = 0.0;                         // PitchVariantMatch::effective (v) of the version below
    std::string mode;                               // varispeed | keep_duration | unknown
    std::string method;                             // e.g. pitch-variant/0.2-proto
};

struct ClassificationEvidence
{
    PairEvidence pair;                              // hashes, fingerprint score, embedding cosine (Kinds.h)
    std::optional<PitchEvidence> pitch;
};

struct ClassifiedPair
{
    Classification kind = Classification::identicalFile;
    Confidence confidence = Confidence::exact;
    std::optional<double> score;                    // absent for 1 and 2
    static constexpr bool automaticAction = false;
};

/** The most specific classification the evidence supports, with its confidence, or nothing. The near-
    duplicate and similarity thresholds come from `t`, not from PairEvidence's fields. */
std::optional<ClassifiedPair> classify (const ClassificationEvidence& e, const ClassificationThresholds& t = {});

// ---- D-45: the musical note beside "Same sound, other note", only where reliable ---------------------------

/** One sample's root-note evidence: Stream D's root-note result (sv::analysis::ml::RootNoteResult) or a root
    note you confirmed or entered. */
struct RootNoteEvidence
{
    std::string method;                             // root-note/x (Stream D); empty for none
    std::string gate;                               // ok | too_short | silent | atonal | not_single_pitch | octave_ambiguous
    std::optional<int> rootMidi;                    // 69 = A4
    std::optional<double> cents;                    // the settled pitch relative to rootMidi
    bool userConfirmed = false;                     // your root note (user data wins: shown as it is)
};

/** Reliable on its own: your confirmed root note; or D's result with gate "ok" (so not octave-ambiguous), a
    root note and cents within +-35 (the range D's validation covers; nearer a quarter tone the note name is
    a coin toss), from a root-note method. */
bool rootNoteReliable (const RootNoteEvidence& n) noexcept;

struct NotesShown
{
    std::optional<std::string> a, b;               // e.g. "C4"; absent = no note shown for that sample
    bool conflict = false;                          // the two root notes disagree with the measured interval
};

/** The notes to show for a pair (semitones: b relative to a, from the pitch-variant check). Each reliable
    side's note is shown; when both sides are reliable, their notes must also agree with the measured interval
    within 0.5 semitone (two independent measurements), or no automatic note is shown (a confirmed one still
    is). No note is shown otherwise: never a guess, never a pitch class without its octave. */
NotesShown notesToShow (const RootNoteEvidence& a, const RootNoteEvidence& b, double semitones);

/** MIDI note name with sharps and octave, 60 = "C4", 69 = "A4". */
std::string noteName (int midi);

} // namespace sv::similarity
