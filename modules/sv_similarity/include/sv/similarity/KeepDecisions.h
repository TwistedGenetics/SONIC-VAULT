#pragma once
// "Keep my earlier decisions" after a decoder update: owner decision D-46 (2 December 2026), rule
// keep-decisions/0.1-proto. docs/research/similarity/DECODER-CHANGE-CARRY-OVER.md (version 3) is the
// reference text; the storage is migration 11 section 6 (schema/proposed/E-near-duplicates.sql, a proposal
// through the lead). No interface exists for it yet: the engine and data model only, until a design is
// approved.
//
// Your pair decisions ("not a duplicate", "confirmed duplicate") are keyed by the two sides' decoded-audio
// hashes. A decoder update can give unchanged files new audio hashes, so a decision stops matching them.
// This is a confirmed action, in three pure steps; nothing happens without your confirmation:
//
// 1. preview(): every active decision touched by a succession (a file whose bytes are unchanged and whose
//    audio hash changed), with an outcome and its evidence:
//    - keep, only where the correspondence is proven for every changed side:
//      * identity: each succession's sample still has the same file bytes (content hash) and now has the
//        succession's new audio hash, and no old audio hash other than the decision's two sides leads to
//        the same new hash (the two sides converging is now_audio_identical, below);
//      * frames: evidence frames_identical (the old hash method over the new decode gives the old audio
//        hash: the decoded frames are bit-identical);
//      * one new hash per old hash (no decoder split), the two sides still different, and no active
//        decision for the new pair already;
//    - review, for everything else, with the first reason that applies, in this order: identity_unverified,
//      decoder_split, earlier_decoding (frames differ, or not checked), source_changed (an old hash no
//      sample has any more, with no succession: the bytes changed), now_audio_identical,
//      conflicting_decision (you already decided the new pair differently, or several decisions lead to the
//      same new pair), already_decided (the same decision exists for the new pair). Nothing is recorded for
//      a review item.
// 2. apply(): only with your confirmation, and only if the inputs are still those of the preview (its
//    digest); otherwise stale_preview, and you preview again. Returns the decision rows to record: the same
//    decision, suggestion, score and decision time, on the new pair, carried_from the old row. Nothing is
//    ended: the old decision keeps applying to any sample not yet re-decoded (an offline drive).
// 3. undo(): the rows a run recorded that are still active, to end with end_reason 'undone'. A row you have
//    since withdrawn or replaced is left as it is and listed.
//
// Never deletes, moves or merges samples or files, and reads no audio: the scanner produces the successions
// and their evidence (Stream A hook, DECODER-CHANGE-CARRY-OVER.md section 3.1). Only your decisions are
// considered: derived data (embeddings, fingerprints, groups) is recomputed, never carried.
#include "sv/core/Hash.h"
#include "sv/core/Result.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::similarity::keep {

inline constexpr const char* ruleVersion = "keep-decisions/0.1-proto";

enum class Evidence { framesIdentical, framesDiffer, notChecked };

/** An active pair decision (near_duplicate_decisions with ended_at NULL). lo < hi as bytes. */
struct Decision
{
    std::int64_t id = 0;
    Hash128 lo, hi;
    std::string decision;               // not_duplicate | confirmed_duplicate
    std::string suggestedBy;
    std::optional<double> score;
    std::string decidedAt;
    std::optional<std::int64_t> carriedFrom;        // set on a row an earlier run recorded
    bool operator== (const Decision&) const = default;
};

/** One file's audio-hash change with unchanged bytes, as the scanner recorded it. */
struct Succession
{
    std::int64_t id = 0;
    std::int64_t sampleId = 0;
    Hash128 contentHash;                // the file's bytes when the succession was recorded
    Hash128 oldAudio, newAudio;
    std::string oldHashMethod, newHashMethod, oldDecoder, newDecoder;
    Evidence evidence = Evidence::notChecked;
    bool operator== (const Succession&) const = default;
};

/** Every sample row now (online or offline: Phase 1 never deletes sample rows). */
struct SampleNow
{
    std::int64_t id = 0;
    Hash128 contentHash, audioHash;
    bool operator== (const SampleNow&) const = default;
};

enum class Outcome { keep, review };
enum class Reason { framesIdentical, identityUnverified, decoderSplit, earlierDecoding, sourceChanged, nowAudioIdentical, conflictingDecision, alreadyDecided };

struct Item
{
    std::int64_t decisionId = 0;
    Outcome outcome = Outcome::review;
    Reason reason = Reason::identityUnverified;
    std::optional<Hash128> newLo, newHi;            // keep only
    std::vector<std::int64_t> successions;          // the evidence used, by id
};

struct Preview
{
    std::string rule = ruleVersion;
    Hash128 inputDigest;                            // of the decisions, successions and samples it was made from
    std::vector<Item> items;                        // in decision id order; untouched decisions are not listed
    std::size_t kept() const;
    std::size_t toReview() const;
};

Preview preview (const std::vector<Decision>& active, const std::vector<Succession>& successions, const std::vector<SampleNow>& samples);

/** The digest a preview records: xxh3-128 of a canonical serialisation (order-independent). */
Hash128 inputDigest (const std::vector<Decision>& active, const std::vector<Succession>& successions, const std::vector<SampleNow>& samples);

struct NewDecision
{
    std::int64_t carriedFrom = 0;
    Hash128 lo, hi;
    std::string decision, suggestedBy, decidedAt;
    std::optional<double> score;
};

/** The rows to record for the preview's keep items. Errors: not_confirmed (confirmed is false),
    stale_preview (the inputs differ from the preview's, or its items are not what preview() gives for them:
    preview again). */
sv::Result<std::vector<NewDecision>> apply (const Preview& shown, bool confirmed, const std::vector<Decision>& active,
                                            const std::vector<Succession>& successions, const std::vector<SampleNow>& samples);

struct UndoPlan
{
    std::vector<std::int64_t> end;                  // end with end_reason 'undone'
    std::vector<std::int64_t> leftAsTheyAre;        // already ended (withdrawn, replaced) since the run
};
/** recorded: the decision ids the run recorded; activeIds: the decision ids active now. */
UndoPlan undo (const std::vector<std::int64_t>& recorded, const std::vector<std::int64_t>& activeIds);

/** Stored values (migration 11 section 6): "keep"/"review"; "frames_identical", "identity_unverified", ... */
const char* outcomeId (Outcome o) noexcept;
const char* reasonId (Reason r) noexcept;
/** Evidence of a succession as stored by the scanner: frames_identical, frames_differ, not_checked. */
std::optional<Evidence> evidenceFromId (std::string_view id) noexcept;

} // namespace sv::similarity::keep
