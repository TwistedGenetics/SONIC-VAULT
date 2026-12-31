#pragma once
// Similarity in the integrated application (Stream E, D-51; session of 15 December 2026): duplicate detection
// and Find Similar Sounds over the library database, with a background indexer.
//
// What it does, and what it does not claim:
// - Duplicates, as the six approved classifications (D-43) name them: "Identical file" (equal content hash),
//   "Same audio" (other bytes, equal decoded-audio hash) and "Near duplicate" (a fingerprint/0.1-proto score
//   at or above near-duplicate/0.1-proto's threshold, verified pair by pair). Near-duplicate candidates are each
//   new item's nearest neighbours by the spectral summary.
// - "Repitched copy" and "Same sound, other note" (D-44, D-45; session of 15 December, second item): computed on
//   request for one sample (pitchRelationsOf), as a star from it, never stored or grouped: its nearest neighbours by
//   the pitch-invariant summary, each verified with pitch-variant/0.2-proto (both decoded through C1) and classified
//   by D-43's rules (a pair the shift explains better than no shift is a pitch relationship, never a near
//   duplicate, D-44). The musical note beside "Same sound, other note" only where reliable (D-45: your own root
//   note; Stream D's root-note results are not in the app). Measured on generated audio only (RESULTS.md 4.4).
// - Find Similar Sounds compares DSP feature vectors, not embeddings from a model: no embedding model is
//   chosen (D-13), so migration 0011's `embeddings` table stays empty (it accepts only a verified model) and
//   the vectors go to `feature_vectors` (mode 'spectral': fp-summary/0.1-proto; mode 'pitch_invariant':
//   pitch-invariant-summary/0.1-proto), one row per distinct decoded audio, with the decoder that produced it
//   (contract C2's identity for derived data: the PCM hash, the method and preprocessing version, the region,
//   the decoder as provenance). Scores are exact cosines of the stored float16 vectors. Their relevance for
//   musical similarity has not been measured on real material: nothing here is presented as accurate.
// - Your pair decisions ("Not a duplicate", "Confirmed duplicate") are user data (CLAUDE.md rule 4): stored in
//   near_duplicate_decisions, keyed by the two decoded-audio hashes, never edited or deleted (withdrawn or
//   replaced only), and honoured by every regrouping. A decoder change that gives a file new audio leaves an
//   old decision in place, matching nothing, until D-46's "Keep my earlier decisions" carries it over (that
//   action needs the scanner's audio-hash successions, not recorded yet).
// - Nothing deletes, moves or merges a sample or a file or changes its name, and no library file is written: the audio is
//   read through contract C1 (sv::audio::PcmReader, read-only). The only rows replaced are derived ones:
//   duplicate_groups of kind 'near' (and their members), rebuilt from the verified pairs and your decisions.
//
// Threads (SV-R26, CLAUDE.md rule 3): one indexing thread (lowered priority) with its own connection to the
// library database and to the cache; it reads audio, computes, writes in short transactions that yield to the
// interface's writes, and keeps exact in-memory indexes (BruteForceIndex, one per mode) that queries search
// under a shared lock. Queries and decisions are called with the caller's own connection, on any thread except
// the audio thread; the interface calls them from a worker (AppModel::startBackgroundJob), never the message
// thread. The audio thread never calls anything here.
//
// The cache (Options::cache) is a separate, rebuildable SQLite file: per decoded audio the outcome and the
// fingerprint (SVFP 1), and the verified pairs at or above the threshold. Deleting it costs recomputation only.
#include "sv/core/Hash.h"
#include "sv/core/Result.h"
#include "sv/similarity/Classification.h"
#include "sv/similarity/NearDuplicates.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::similarity::service {

/** "Compare by" in Find Similar Sounds (screen similar.html). Only these two exist in this build. */
enum class CompareBy { spectral, pitchIndependent };

struct ModeInfo
{
    CompareBy mode;
    const char* storedMode;        // feature_vectors.mode
    const char* algoVersion;       // feature_vectors.algo_version
    int dimension;
    const char* label;             // the chip's text
    const char* explanation;       // one sentence for the interface
};
const ModeInfo& modeInfo (CompareBy m);

/** The method versions of one indexing pass; an item computed with others is computed again. */
std::string featuresVersion();
inline constexpr const char* nearMethod = "near-duplicate/0.1-proto";

/** THE default of the one "experimental suggestions" switch: OFF (owner item 3 = b, D-58, 22 December 2026). It covers
    "Near duplicate" and, in the interface, "Repitched copy" and "Same sound, other note". The one place that sets it; a
    choice the user has saved wins over it. Off: none of the three is listed, labelled, looked for or offered for a
    decision; "Identical file", "Same audio" and Find Similar Sounds are untouched, and recorded decisions are kept.
    pitchRelationsOf() itself does not read the switch: the interface does not call it while the switch is off. */
inline constexpr bool experimentalNearDuplicatesDefault = false;

struct Options
{
    std::filesystem::path database;            // the library database (schema 13 or later)
    std::filesystem::path cache;               // the rebuildable cache file (created if missing)
    double maxDurationSeconds = 600.0;         // longer files are not indexed (reported, never hidden)
    int candidates = 20;                       // near-duplicate candidates verified per new item (RESULTS.md 1: k = 20)
    ClassificationThresholds thresholds;       // near-duplicate/0.1-proto: medium and high (DEV 1 % and 0.1 % FPR)
    int batch = 8;                             // items per write transaction
    bool lowerPriority = true;                 // the indexing thread runs below normal priority
    bool experimentalNearDuplicates = experimentalNearDuplicatesDefault;   // the switch's state at start
    /** Tests only: called on the indexing thread before each item is read. */
    std::function<void()> beforeItemForTests;
};

struct Status
{
    enum class State { starting, idle, indexing, grouping, paused, stopped, failed };
    State state = State::starting;
    std::int64_t indexed = 0;          // distinct decoded audio searchable now (spectral)
    std::int64_t pending = 0;          // left in the current pass
    std::int64_t done = 0;             // computed in this session
    std::int64_t notIndexed = 0;       // silent, or longer than the limit (each with its reason)
    std::int64_t unreadable = 0;       // could not be read in this session (offline, changed since the scan)
    std::int64_t comparisons = 0;      // fingerprint comparisons made in this session
    std::int64_t nearPairs = 0;        // verified pairs at or above the threshold (all known)
    std::int64_t nearGroups = 0;       // groups written at the last regrouping
    double secondsWorking = 0;         // this session, computing and writing
    std::uint64_t generation = 0;      // grows whenever results may have changed
    std::string lastError;
    const char* stateText() const;
};

/** One Find Similar Sounds result: the decoded audio's first sample (copies with the same audio are counted). */
struct Match
{
    std::int64_t sampleId = 0;
    std::string filename, folder, library;
    std::int64_t durationMs = -1;
    double score = 0.0;                // exact cosine of the stored vectors
    int copies = 0;                    // other samples with the same decoded audio
    std::optional<Classification> duplicate;   // when it is also a near duplicate of the reference (shown with that label)
};

struct SimilarResult
{
    enum class State { ok, notIndexedYet, notIndexable, unknownSample };
    State state = State::unknownSample;
    std::string reason;                // for the states other than ok, in plain words
    CompareBy mode = CompareBy::spectral;
    std::vector<Match> matches;        // best first
    std::int64_t searched = 0;         // items compared
    double milliseconds = 0;           // the search and the rows, on the calling thread
};

struct DuplicateEntry
{
    Classification kind = Classification::identicalFile;   // identicalFile, sameAudio or nearDuplicate
    Confidence confidence = Confidence::exact;
    std::int64_t sampleId = 0;
    std::string filename, folder, library;
    std::optional<double> score;       // near duplicates: the fingerprint score
    std::string relation;              // near duplicates: gain, trim, resample, encoding, processed ("" unknown)
    std::optional<PairDecision> yours; // your active decision about this pair
    bool scored = false;               // false: kept only because you confirmed it
};

/** One pitch relationship of the selected sample (D-44, D-45). */
struct PitchEntry
{
    Classification kind = Classification::repitchedCopy;   // repitchedCopy or sameSoundOtherNote
    Confidence confidence = Confidence::medium;
    std::int64_t sampleId = 0;
    std::string filename, folder, library;
    std::int64_t durationMs = -1;
    double score = 0.0;                // pitch-variant/0.2-proto's effective score
    double semitones = 0.0;            // the other relative to the selected sample (positive: higher)
    std::string mode;                  // varispeed, keep_duration or unknown
    std::optional<std::string> noteSelf, noteOther;   // D-45: only where reliable (your root note)
};

struct PitchResult
{
    enum class State { ok, notIndexedYet, notIndexable, unknownSample };
    State state = State::unknownSample;
    std::string reason;
    std::string method;                // pitch-variant/0.2-proto
    std::string resampling;            // provenance of the scores: similarity::r8brainArithmetic (ADR-0045)
    std::vector<PitchEntry> entries;   // best first
    int candidates = 0, verified = 0, unreadable = 0;
    double milliseconds = 0;
};

struct DuplicateResult
{
    bool nearSwitchedOff = false;      // the experimental near-duplicate suggestions are switched off: none is listed
    bool nearChecked = false;          // near duplicates were looked for (false: not indexed yet, or not indexable)
    std::string reason;                // why not, in plain words
    std::vector<DuplicateEntry> entries;
};

class LibrarySimilarity
{
public:
    explicit LibrarySimilarity (Options options);
    ~LibrarySimilarity();
    LibrarySimilarity (const LibrarySimilarity&) = delete;
    LibrarySimilarity& operator= (const LibrarySimilarity&) = delete;

    /** Asks for a pass: new or changed audio is indexed, near duplicates verified and regrouped. Any thread.
        `retryUnreadable`: files that could not be read earlier in this session are tried again (after a scan). */
    void requestUpdate (bool retryUnreadable = false);
    /** Pauses or resumes the indexing thread between items (scans, "Pause analysis"). Any thread. */
    void setPaused (bool paused);
    Status status() const;
    /** The "experimental near-duplicate suggestions" switch. Any thread; queries made afterwards follow it. Nothing
        stored changes: the verified pairs, the derived groups and your decisions stay as they are. */
    void setExperimentalNearDuplicates (bool on);
    bool experimentalNearDuplicates() const;
    /** Tests and self-tests: waits until no pass is running or asked for (or the timeout). */
    bool waitIdle (std::chrono::milliseconds timeout) const;

    /** Find Similar Sounds for one sample: its `k` nearest by `mode`, excluding its own decoded audio. */
    SimilarResult findSimilar (db::Database& conn, std::int64_t sampleId, CompareBy mode, int k) const;
    /** Identical files, Same audio and Near duplicates of one sample, with your decisions. */
    DuplicateResult duplicatesOf (db::Database& conn, std::int64_t sampleId) const;
    /** "Repitched copy" and "Same sound, other note" of one sample: its `candidates` nearest by the pitch-invariant
        summary, decoded through C1 and verified (pitch-variant/0.2-proto). Decodes files: a worker, never the
        message thread. Recently prepared items are kept in a small cache (16). */
    PitchResult pitchRelationsOf (db::Database& conn, std::int64_t sampleId, int candidates = 10) const;
    /** Records your decision about a pair (keyed by the two decoded-audio hashes; an earlier active decision
        about the pair is ended as 'replaced', never edited). `conn` is a writer (the interface's). Errors:
        unknown_sample, not_decoded, same_audio (two samples with one decoded audio are "Same audio"). */
    sv::Result<void> decide (db::Database& conn, std::int64_t sampleId, std::int64_t otherId, PairDecision decision,
                             std::optional<double> shownScore);
    /** Withdraws your active decision about a pair (ended as 'withdrawn'; the history stays). */
    sv::Result<void> withdraw (db::Database& conn, std::int64_t sampleId, std::int64_t otherId);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace sv::similarity::service
