#pragma once
// The four relations between two samples that Stream E keeps apart (Independent Review 01; F-32, R-21,
// R-10). Each has one definition, its own evidence and its own storage. None is ever inferred from
// another's evidence. docs/research/similarity/ARCHITECTURE.md section 3 is the reference text.
//
// 1. exactFile        Same bytes: equal content hash (xxh3-128 of the file; sample_files.content_hash).
// 2. audioIdentical   Different bytes, same decoded audio: equal canonical PCM hash (sv-pcm-f32le/1,
//                     which includes the sample rate and channel count; sample_files.audio_hash).
// 3. nearDuplicate    Different decoded audio, same source after a transformation (gain, trim, sample-
//                     rate conversion, lossy re-encoding, moderate noise, mild EQ): a verified
//                     fingerprint score at or above the near-duplicate threshold. An embedding is only
//                     a candidate generator here; it never makes a pair a near duplicate.
// 4. musicallySimilar Not a duplicate at all: sounds alike (same kind of kick, similar pad). Comparable
//                     C2 embeddings (same model and preprocessing) with a cosine at or above the
//                     similarity threshold. Never stored as a duplicate (duplicate_groups has no such
//                     kind) and never shown with a duplicate label.
//
// classifyPair() gives each pair at most one kind, the most specific one the evidence supports, in that
// order. A pair that is exactFile is therefore never also listed as audioIdentical, nearDuplicate or
// musicallySimilar, and so on.
//
// Invariant (Review 01): nothing in sv_similarity deletes, moves or merges samples, files or
// duplicate groups, and changes no file name. Every result is a suggestion for you to review. Tested in
// test_kinds.cpp (including a scan of these sources).
#include "sv/core/Hash.h"

#include <optional>

namespace sv::similarity {

enum class SameSoundKind { exactFile, audioIdentical, nearDuplicate, musicallySimilar };

struct PairEvidence
{
    std::optional<Hash128> contentA, contentB;       // file bytes, when known
    std::optional<Hash128> audioA, audioB;           // canonical PCM, when decoded
    std::optional<double> fingerprintScore;          // verified fingerprint score of this pair, if computed
    double nearThreshold = 0.875;                    // near-duplicate/0.1-proto (RESULTS.md, DEV 1 % FPR)
    std::optional<double> embeddingCosine;           // only from comparable C2 embeddings
    double similarThreshold = 0.8;                   // placeholder until real embeddings are evaluated
};

/** The most specific kind the evidence supports, or nothing. */
std::optional<SameSoundKind> classifyPair (const PairEvidence& e);

/** duplicate_groups.kind for the three duplicate kinds ("exact", "audio", "near"); nullptr for
    musicallySimilar, which is never stored as a duplicate. */
const char* duplicateGroupKind (SameSoundKind k) noexcept;

/** Proposed interface labels, one per kind, none shared (owner decision; F-32's text says "similar"
    for near duplicates, which would collide with musically similar). */
const char* proposedLabel (SameSoundKind k) noexcept;

} // namespace sv::similarity
