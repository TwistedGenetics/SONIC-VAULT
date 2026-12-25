#pragma once
// D-46 ("Keep my earlier decisions") over the library database (Stream E): the inputs of sv::similarity::keep::preview,
// read from migration 0011's pair decisions, migration 0014's audio-hash successions (recorded by the scanner, Stream
// A: library::audioHashSuccessions) and the samples as they are now; and the preview itself.
// READ-ONLY. Nothing is recorded and no run is started here: the action (apply, undo and its screen) stays unbuilt
// until the owner answers the open questions on it (owner package Q55 and Q57; E-Q6 and E-Q8).
#include "sv/library/Library.h"
#include "sv/similarity/KeepDecisions.h"

#include <cstdint>
#include <vector>

namespace sv::db { class Database; }

namespace sv::similarity::service {

/** The scanner's record as the rule reads it. Evidence other than frames_identical, frames_differ or not_checked is
    taken as not_checked (the rule then lists the decision for review). */
keep::Succession toKeepSuccession (const library::AudioHashSuccession& s);

struct KeepInputs
{
    bool recordsSuccessions = false;              // the database has migration 0014 (or A's proposal)
    std::vector<keep::Decision> active;           // near_duplicate_decisions with ended_at NULL
    std::vector<keep::Succession> successions;    // every recorded succession, oldest first
    std::vector<keep::SampleNow> samples;         // every sample row with both hashes (online or not)
};
KeepInputs readKeepInputs (db::Database& db);

/** keep::preview over readKeepInputs(db). Writes nothing. */
keep::Preview previewKeepDecisions (db::Database& db);

} // namespace sv::similarity::service
