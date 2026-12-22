#pragma once
// Near-duplicate grouping (Stream E; docs/research/similarity/ARCHITECTURE.md section 4.6, ADR draft E1).
// Near duplicates are kind 3 of the four kinds in Kinds.h: never exact or audio-identical duplicates
// (those come from hashes) and never "musically similar" (embeddings).
//
// Input: the samples, the verified candidate pairs (fingerprint scores) and your pair decisions.
// Output: star groups. Rules:
// - Pairs of samples with the same decoded audio (audio_hash) are audio duplicates, never near duplicates:
//   they are skipped here (the caller collapses each exact/audio group to one sample first).
// - Your decisions win (CLAUDE.md rule 4). "Not a duplicate" removes a pair whatever its score;
//   "Confirmed duplicate" keeps it whatever its score, even when the candidate search did not find it.
//   Decisions are keyed by the pair of audio hashes, so they follow the audio through moves and relinks.
// - Star groups, no chaining: each group has one representative; every member was verified directly
//   against it. The representative is preferred in this order: lossless, higher sample rate, higher bit
//   depth, seen first, lower id. A sample is in at most one group.
// - Invariant (Review 01): suggestions only. groupNearDuplicates is a pure function of its inputs: it
//   deletes, moves or merges nothing (no sample, file or group), changes no file name, and never merges a near group
//   into an exact or audio group. Tested in test_kinds.cpp.
#include "sv/core/Hash.h"
#include "sv/similarity/VectorStore.h"   // ItemId

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::similarity {

/** duplicate_members.relation (schema 1); unknown is stored as NULL. */
enum class Relation { unknown, gain, trim, resample, encoding, processed };
const char* relationName (Relation r);   // nullptr for unknown

struct NearSample
{
    ItemId id = -1;
    Hash128 audioHash;
    bool lossless = true;
    int sampleRate = 0;
    int bitDepth = 0;                      // 0 when not applicable (lossy)
    std::int64_t firstSeen = 0;            // ordering key (e.g. first_seen_at as a timestamp)
};

struct ScoredPair
{
    ItemId a = -1, b = -1;
    double score = 0.0;                    // fingerprint score of the pair
    Relation relation = Relation::unknown;
};

enum class PairDecision { notDuplicate, confirmedDuplicate };

struct DecisionRecord
{
    Hash128 audioA, audioB;                // order does not matter
    PairDecision decision = PairDecision::notDuplicate;
};

struct NearMember
{
    ItemId id = -1;
    std::optional<double> score;           // against the representative; empty for a confirmed pair never scored
    Relation relation = Relation::unknown;
    bool confirmedByUser = false;
};

struct NearGroup
{
    ItemId representative = -1;
    std::vector<NearMember> members;       // excludes the representative, ordered by id
};

struct GroupingOptions
{
    double threshold = 0.875;              // near-duplicate/0.1-proto: the DEV 1 % FPR point (RESULTS.md)
    std::string methodVersion = "near-duplicate/0.1-proto";
};

std::vector<NearGroup> groupNearDuplicates (const std::vector<NearSample>& samples, const std::vector<ScoredPair>& pairs,
                                            const std::vector<DecisionRecord>& decisions, const GroupingOptions& options);

/** near-duplicate/0.2-proto's duration-consistency gate (docs/research/similarity/NEAR-DUPLICATE-0.2-PROTOCOL.md):
    0.2 suggests a pair if and only if 0.1 does and |a - b| <= max(slack, (1 - minRatio) * max(a, b)), a and b the
    whole decoded durations in seconds. EVALUATION ONLY: the app uses near-duplicate/0.1-proto; whether 0.2 replaces
    it is the lead's decision after the fresh-set result. The parameters are chosen on DEV data by the protocol's rule. */
struct DurationGate
{
    static constexpr const char* method = "near-duplicate/0.2-proto";
    double minRatio = 0.0;
    double slackSeconds = 0.0;
    bool consistent (double durationA, double durationB) const;
};

/** The likely relation of a verified pair from what is known about both files and the match: resample
    (sample rates differ), encoding (one is lossy), trim (offset or durations differ by more than 10 ms),
    gain (integrated loudness differs by 0.5 dB or more), otherwise processed. */
Relation inferRelation (const NearSample& a, const NearSample& b, int offsetFrames, double durationA, double durationB,
                        double loudnessDifferenceDb = 0.0);

} // namespace sv::similarity
