#pragma once
// Your metadata edits (SV-R24): for each field, three operations with distinct provenance.
//  - set:   your value; automation never replaces it.
//  - clear: "no value, set by you"; automation never fills it in.
//  - reset: your value (or your "no value") is removed and the automatic result applies again.
// Each operation touches one field only: other fields, ratings, tags and notes stay as they are.
// UserFieldState captures one field so an edit can be undone exactly (session undo; the persistent
// undo journal is F-06, Phase 2). Warning acknowledgements (SV-R29) are here too.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sv::db { class Database; }

namespace sv::library {

/** Fields with reset semantics: "category", "content_type", "root_note", "bpm", "key"; and the user-only
    fields "rating", "favourite", "tags", "notes" (their "automatic" state is empty). */
struct UserFieldState
{
    enum class Mode { automatic, cleared, manual };
    std::string field;
    Mode mode = Mode::automatic;
    std::optional<double> number;               // root_note, bpm, rating, favourite
    std::optional<std::string> text;            // key, content_type, notes
    std::optional<std::int64_t> taxon;          // category
    std::vector<std::string> tags;
    bool locked = false;
    bool operator== (const UserFieldState&) const = default;
};

UserFieldState captureUserField (db::Database& db, std::int64_t sampleId, const std::string& field);
/** Puts a field back exactly as captured (re-resolving automatic values where the state is automatic). */
void restoreUserField (db::Database& db, std::int64_t sampleId, const UserFieldState& state, bool c4IsMiddleC);
/** The same for several samples (Undo and Redo of one edit of them): the same result as restoreUserField on each in turn.
    Call it inside a db::Batch, which makes it one transaction. */
void restoreUserFields (db::Database& db, const std::vector<std::pair<std::int64_t, const UserFieldState*>>& states, bool c4IsMiddleC);

/** Removes your value or your "no value" for an attribute (root_note, bpm, key, ...) and resolves the
    automatic one again. */
void resetUserAttribute (db::Database& db, std::int64_t sampleId, const std::string& key, bool c4IsMiddleC);
/** "No value, set by you" for an attribute. */
void clearUserAttribute (db::Database& db, std::int64_t sampleId, const std::string& key);
/** Removes your category (or your "no category") and resolves the automatic one again. Labels you
    rejected stay rejected. */
void resetUserCategory (db::Database& db, std::int64_t sampleId, bool c4IsMiddleC);
/** "No category, set by you": no automatic category labels and no primary category while it stands. */
void clearUserCategory (db::Database& db, std::int64_t sampleId);
/** True when the category was cleared by you. */
bool categoryClearedByUser (db::Database& db, std::int64_t sampleId);

/** What automation gives a field without your value (for "Reset to automatic (...)"), or nothing. */
struct AutomaticValue { std::optional<double> number; std::optional<std::string> text; std::optional<std::int64_t> taxon; std::string source; };
std::optional<AutomaticValue> automaticAttribute (db::Database& db, std::int64_t sampleId, const std::string& key);

// ---- SV-R41: root note evidence and conflicts ---------------------------------------------------
/** ORDER BY terms for root note assertions: explicit octave evidence first (sampler metadata in the
    file, then an octave written in the name or folder), then the measured pitch. */
extern const char* rootNoteEvidenceOrder;
/** One piece of automatic root note evidence, as recorded. */
struct RootEvidence
{
    std::string source;                   // embedded | filename | folder | dsp
    int midi = 0;                         // what it gives as the root note
    bool explicitOctave = false;          // sampler metadata, or an octave written with the note
    std::optional<double> detectedMidi;   // measured pitch (fractional MIDI), for dsp
    std::optional<double> hz;             // measured fundamental, for dsp
};
/** The live automatic root note evidence of a sample, explicit first. */
std::vector<RootEvidence> rootNoteEvidence (db::Database& db, std::int64_t sampleId);
/** True when any evidence points away from `chosenMidi`: an explicit value that differs (octaves
    included), a measurement more than half a semitone away, or the name's pitch class. */
bool rootNoteConflicts (db::Database& db, std::int64_t sampleId, int chosenMidi);
/** A root note a file may state (D-59): set or accepted by the person, stored in the sample's own file, or written in its name with
    the octave. A measured one is not, nor one from a folder's name, nor a pitch class without an octave. */
struct EstablishedRoot { int midi = 0; std::string source; };      // source: user_override | user_confirmed | embedded | filename
bool isEstablishedRootSource (std::string_view source);
/** The library's root note of a sample when it is established; nothing otherwise, and nothing when the person set "no root". */
std::optional<EstablishedRoot> establishedRootNote (db::Database& db, std::int64_t sampleId);
/** For the inspector: a sentence naming each source that disagrees about the automatic root note,
    with its value, or nothing when they agree or the root note is yours. */
std::optional<std::string> rootNoteConflictText (db::Database& db, std::int64_t sampleId, bool c4IsMiddleC);
std::optional<AutomaticValue> automaticCategory (db::Database& db, std::int64_t sampleId);

// ---- SV-BETA-008: your answer to a suggestion ----------------------------------------------------
/** Rejecting records your answer (label_feedback) and changes no value. It is about this value of this method: a
    later method that measures something else is a new suggestion. `field` is root_note, bpm or key. Accepting is
    an ordinary edit (setUserAttribute) and ends the rejection. */
void answerSuggestion (db::Database& db, std::int64_t sampleId, const std::string& field, const std::string& method, const std::string& value, bool accepted);
bool suggestionRejected (db::Database& db, std::int64_t sampleId, const std::string& field, const std::string& method, const std::string& value);
/** A note in the file or folder name with no octave written: its pitch class (0 = C), or nothing. */
std::optional<int> nameNoteWithoutOctave (db::Database& db, std::int64_t sampleId, const std::string& source);

// ---- SV-R29: audio-quality warning acknowledgements --------------------------------------------
/** warning: clipping | float_over | dc_offset | truncated; verdict: acceptable | intentional.
    The measurements are not changed. Records the method version (measuredWith), the current finding
    and the source fingerprint (D-27). An earlier active acknowledgement of the same warning is ended
    as "replaced", not deleted. */
void acknowledgeWarning (db::Database& db, std::int64_t sampleId, const std::string& warning, const std::string& verdict, const std::string& measuredWith);
/** Ends the active acknowledgement as "withdrawn"; it stays in the history. */
void removeAcknowledgement (db::Database& db, std::int64_t sampleId, const std::string& warning);
struct Acknowledgement
{
    std::string verdict, measuredWith, finding, acknowledgedAt;
    std::string reviewReason;          // empty = current; source_changed | finding_changed = needs your review
    bool needsReview() const { return ! reviewReason.empty(); }
};
/** The active acknowledgement of a warning, with its derived state. */
std::optional<Acknowledgement> acknowledgement (db::Database& db, std::int64_t sampleId, const std::string& warning);
struct AcknowledgementRecord { std::string warning, verdict, measuredWith, finding, acknowledgedAt, endedAt, endReason; };
/** Every acknowledgement of a sample, oldest first, including withdrawn and replaced ones. */
std::vector<AcknowledgementRecord> acknowledgementHistory (db::Database& db, std::int64_t sampleId);

} // namespace sv::library
