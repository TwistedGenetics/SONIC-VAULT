#pragma once
// Whether an edit is in the library, read from the library at the moment of the question (D-63; Review 06, the blocker). A step number, a
// label or a list read earlier is never the answer: numbers and labels are given again, and what was saved can be undone, deleted or saved
// over from elsewhere. Every way out of an editor asks here. No GUI code; nothing is written.
//
// Not thread-safe: on the connection and the thread of the database passed. Three short reads by primary key.
#include "sv/editor/EditSession.h"
#include <cstdint>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::editor {

struct InLibrary
{
    enum class State
    {
        same,                            // there, not deleted, with exactly the recipe and the slice markers of the edit
        otherMarkers,                    // there with this recipe; its slice markers are others
        otherRecipe,                     // there with another recipe (its markers are not compared)
        gone,                            // undone, in Recently deleted, deleted for good, or another sample has the number
        unreadable                       // the library could not be read: never taken for saved
    };
    State state = State::unreadable;
    std::string recipeHash;              // of its current recipe; empty when gone or unreadable
    bool same() const { return state == State::same; }
    /** It is there, whatever recipe it has. */
    bool there() const { return state == State::same || state == State::otherMarkers || state == State::otherRecipe; }
};

/** The virtual sample `id` with the identity `uuid`, compared with the edit: its recipe by hash (recipe::recipeHash), its markers inside the
    region by frame and by what placed them (detector, sensitivity, strength). Markers outside the region are not shown, make no slice and are not
    compared; the marker at the region start follows the region and is not one of the session's. */
InLibrary inLibrary (db::Database& db, std::int64_t id, const std::string& uuid, const recipe::Recipe& recipe, const std::string& recipeHash,
                     const std::vector<SliceMarker>& markers);

} // namespace sv::editor
