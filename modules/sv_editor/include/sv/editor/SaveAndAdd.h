#pragma once
// Save & Add (D-59; docs/architecture/GROUPS-SAVE-ADD-CONTRACT.md section 4): the edit in the editor becomes a new, independent
// virtual sample in a folder, collection or project of the organisation, in one step. Also what a row of such a folder shows.
// No GUI code.
//
// - One transaction and one undo step (Organiser::batch): the folder if one is made, the virtual sample, the reference. An error at
//   any point changes nothing. Undo takes the reference and the new folder away and puts the virtual sample in Recently deleted;
//   Redo brings the same ones back, also after a restart (command_journal).
// - No audio is written and none is read: a virtual sample is a recipe applied to an original (rule 1).
// - Not thread-safe: on the connection and the thread of the Organiser passed.
#include "sv/core/Result.h"
#include "sv/editor/RecipeStore.h"
#include "sv/recipe/Recipe.h"
#include "sv/virtual/Destinations.h"
#include "sv/virtual/Organiser.h"
#include "sv/virtual/Slices.h"
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::editor {

/** A name that is taken in the destination (saveAndAdd): the plan has a free one. */
inline constexpr const char* nameTaken = "name_taken";

struct SaveAndAddRequest
{
    recipe::Recipe recipe;
    std::int64_t sourceSampleId = 0;
    std::string name;
    virt::Destination destination;
    /** The slice markers as they are in the editor: the new virtual sample gets them, without links to slices made from another one. */
    std::vector<virt::SliceMarker> markers;
};

/** What saveAndAdd would do, for the sheet to show before anything is written. */
struct SaveAndAddPlan
{
    std::string name;                        // the request's, with a number added when the destination has one of that name
    bool numberAdded = false;
    /** The recipe changes nothing: the original itself is added, no virtual sample is made. */
    bool addsOriginal = false;
    bool alreadyThere = false;               // the original is in that folder already: nothing would be added
    std::string destinationText;             // "Next Track › Breaks", a new folder included
    /** New folders: how many of their names, from the first, are there already one inside the other, and the last of those nodes.
        The person may mean them; saveAndAdd makes new ones beside them all the same when it is asked to. */
    std::size_t existingNames = 0;
    std::optional<virt::NodeId> existing;
};

struct SavedAndAdded
{
    std::optional<VirtualSampleRecord> variation;   // nothing when the original itself was added
    std::int64_t itemId = 0;                 // collection_items.id; 0 when the original was there already
    virt::NodeId node;
    bool createdFolder = false;
};

/** The recipe renders the original as it is. */
bool changesNothing (const recipe::Recipe& recipe);

/** Checks the request and says what would happen; writes nothing. Refused with a reason: a stage that cannot be rendered
    (the renderer's code and words), a sample that is not, or no longer, the one the recipe was made from (not_found), a
    destination that holds no samples or does not exist, a name that is empty or too long. */
Result<SaveAndAddPlan> planSaveAndAdd (virt::Organiser& organiser, const SaveAndAddRequest& request);

/** Does it. A name that is taken in the destination is refused (nameTaken), never changed silently: pass the plan's.
    Refused under the guard as every organisation write (not_allowed). */
Result<SavedAndAdded> saveAndAdd (virt::Organiser& organiser, const virt::WriteGuard& guard, const SaveAndAddRequest& request);

// ---- what a row in a folder shows (section 5.5 of the owner's instructions) -------------------------------------------------
struct FolderRow
{
    enum class Availability { available, offline, missing };
    std::int64_t itemId = 0;
    virt::ItemRef ref;
    std::string name;                        // the item's own name in this folder, else the variation's, else the file's
    bool edited = false;                     // a virtual sample (a recipe), not the original
    std::optional<double> seconds;           // of what is heard: the processed length for a virtual sample
    /** Only where established: the library's known value, or that value carried through the recipe (bpmDerived, rootDerived). */
    std::optional<double> bpm;
    std::optional<int> rootMidi;
    bool bpmDerived = false, rootDerived = false;
    /** Where the root comes from: "set by you", "in the file", "in the name", "in the recipe", "folder name" or "measured". For a
        variation only an established root of the source is shown, the one an exported file states. */
    std::string rootFrom;
    std::int64_t sourceSampleId = 0;
    std::string sourceName;                  // the original's file name
    Availability availability = Availability::available;
    std::string recipeText;                  // "Cropped to 2.79 s, repitched +3 st"; empty for an original
    std::string problem;                     // why it cannot be rendered; empty when it can
    int places = 1;                          // how many folder and collection items use this virtual sample (more than 1: linked)
};
/** Every row of a folder in its order, with one query. Virtual samples in Recently deleted are left out. */
Result<std::vector<FolderRow>> folderRows (db::Database& database, virt::NodeId node);
/** A recipe in a few words, in the order it is processed; "No changes" for one that changes nothing. */
std::string recipeSummary (const recipe::Recipe& recipe);

} // namespace sv::editor
