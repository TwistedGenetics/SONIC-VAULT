#pragma once
// Stream D (D-51, item 1): tempo, key, root-note and octave-check results in the integrated app, as SUGGESTIONS.
// A Stream D file in sv_library (the ml_ prefix marks Stream D's files, as in sv_analysis); compiled through
// modules/sv_ml/module.cmake. Design: docs/research/ai-dsp/ARCHITECTURE.md sections 5, 7 and 9.
//
// What a suggestion is:
// - Evidence, never a value. Each result is one assertion with source 'dsp', producer = the method and its version
//   ("tempo/0.4.0"), confidence NULL (no calibrator exists, so a raw score is not a probability: ARCHITECTURE.md
//   section 5) and evidence_json with the gate, the raw score, "calibrated": false and "evidence_kind":
//   "dsp_measurement". It is stored under a subject of its own (bpm_suggestion, key_suggestion, root_note_suggestion,
//   octave_check), which resolution (resolveSample), a field's automatic value (Edits) and the inspector's evidence
//   boxes do not read. So a suggestion never changes sample_attributes or sample_labels: values you confirmed, set,
//   locked or cleared (rule 4) and every automatic value stay exactly as they were.
// - With its stage (analysis_stages: tempo, key, root_note, octave_check) at the method's version, so the inspector's
//   Analysis tab and Library Health show which method made it and whether it is current (SV-R22).
// - Re-measured only when needed: when its stage is missing, failed, or at another method version (the method
//   changed), or when the file was analysed again after it (its audio may have changed). Phase 1's decode pass is
//   unchanged: these stages are not decode stages, so adding them re-decodes nothing for Phase 1.
//
// Computed by the scanner's suggestion pass (ScanOptions::suggestions), after the decode pass, on the scanner's own
// workers (pause, cancel and the adaptive worker limit of SV-R26 apply). Each file is read again, read-only, through
// contract C1 (sv::audio::PcmReader); when its PCM hash differs from the one the scan recorded, nothing is written
// (the next scan measures the new audio first). Only the first ml::suggestionMaxSeconds are needed, and longer files
// are not read at all.
#include "sv/analysis/ml_SuggestionMethods.h"
#include <atomic>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace sv::db { class Database; }

namespace sv::library {

struct SuggestionStage
{
    const char* stage;     // analysis_stages.stage (migration 10's CHECK lists them)
    const char* subject;   // assertions.subject of its suggestion
    const char* version;   // the method version this build runs
    const char* label;     // for display
    const char* field;     // the attribute it suggests a value for ("" for the octave check, which judges root_note)
};
/** tempo, key, root_note, octave_check, in display order. */
const std::vector<SuggestionStage>& suggestionStages();
/** The version this build runs for a suggestion stage; empty for any other stage. */
std::string currentSuggestionVersion (std::string_view stage);

/** Files (analysed, in enabled libraries; 0 = every library) whose suggestions are missing or outdated. */
std::int64_t outdatedSuggestionCount (db::Database& db, std::int64_t libraryId = 0);

/** Those of `ids` whose suggestions are missing or outdated, whatever the state of their files. */
std::vector<std::int64_t> outdatedSuggestionSamples (db::Database& db, const std::vector<std::int64_t>& ids);

struct SuggestionControl
{
    std::int64_t libraryId = 0;                       // 0 = every enabled, online library
    std::size_t threads = 0;                          // 0 = the scanner's default
    const std::atomic<bool>* cancel = nullptr;
    const std::atomic<bool>* pause = nullptr;
    const std::atomic<int>* workerLimit = nullptr;    // the scanner's adaptive limit (SV-R26); null = no limit
    std::atomic<int>* activeWorkers = nullptr;        // shared with the scanner's decode workers
    std::atomic<std::int64_t>* total = nullptr;       // files to do
    std::atomic<std::int64_t>* done = nullptr;        // files done (written, skipped or unavailable)
    double maxSeconds = analysis::ml::suggestionMaxSeconds;
    /** Stream A hook (D-11 option b, 15 December 2026): when set, only these files are considered (the files the
        scan analysed as new or changed); the selection rule above is otherwise unchanged. Null: every file. */
    const std::unordered_set<std::int64_t>* onlySamples = nullptr;
};

/** The suggestion pass. Selects the files whose suggestions are outdated, reads and analyses them on a worker pool,
    and writes each file's results in short transactions (at most 16 files, no file access inside). Files that are
    offline, unavailable or changed since the scan are left for the next scan. Returns the files written. */
std::int64_t runSuggestionPass (db::Database& db, const SuggestionControl& control);

/** Writes one file's results: its four stages at this build's versions and an assertion for each result that has a
    value (earlier suggestions of this file are superseded, never deleted). Touches no other table. Call inside a
    transaction. `pcmHash` is the C1 hash text of the audio analysed; `decoder` its decoder. Exposed for tests. */
void recordSuggestions (db::Database& db, std::int64_t sampleId, const analysis::ml::SuggestionResults& results,
                        const std::string& pcmHash, const std::string& decoder, std::int64_t framesAnalysed, double sampleRate,
                        const std::string& measuredPitchProducer = {});
/** Records the four stages as unavailable with a reason (for example a file longer than the methods' limit). */
void recordSuggestionsUnavailable (db::Database& db, std::int64_t sampleId, const std::string& reason);

/** Whether a stage's suggestion is meant for a content type (ARCHITECTURE.md section 7): tempo and key for loops,
    breaks and music; root note and the octave check for one-shots and multisamples; every stage for "unknown" or
    an unclassified file. */
bool suggestionApplies (std::string_view stage, std::string_view contentType);

/** One suggestion as the inspector shows it. */
struct Suggestion
{
    std::string stage, label, field;
    std::string method;                      // the stage's recorded version ("tempo/0.4.0"); empty when not measured
    std::string state;                       // the stage's state: complete | unavailable | failed | "" (not measured)
    std::string gate;                        // "ok" or the method's refusal (not_rhythmic, static_harmony, ...)
    std::optional<double> number;            // BPM, MIDI note, or the octave check's shift in semitones
    std::optional<std::string> text;         // "F# minor", or the octave check's verdict
    std::optional<int> pitchClass;           // root note refused to an octave (octave_ambiguous)
    std::optional<double> rawScore;          // the method's raw score: uncalibrated, never a probability
    std::optional<double> checkedHz;         // octave check: the measured pitch it judged
    bool hasValue = false;
    bool current = false;                    // at this build's version and newer than the file's last analysis
    bool applies = false;                    // suggestionApplies() for the file's effective content type
    std::string fieldSource;                 // the field's resolved source ("" = no value), e.g. user_override
    bool fieldLocked = false;
    bool fieldCleared = false;               // "none, set by you"
};
/** The file's suggestions, one per stage, in suggestionStages() order. Reads only. */
std::vector<Suggestion> suggestionsFor (db::Database& db, std::int64_t sampleId);

} // namespace sv::library
