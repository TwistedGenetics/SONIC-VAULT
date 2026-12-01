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
std::optional<AutomaticValue> automaticCategory (db::Database& db, std::int64_t sampleId);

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
