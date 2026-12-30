#pragma once
// Slice markers and slices of a virtual sample (Stream B; owner decision D-40, ADR-0031, migration 13's
// virtual_slices). "Breakbeat slices become independent, non-destructive virtual samples."
//
// Who does what: Stream C's editor detects and places markers and makes the recipes; it never writes the
// database itself. Every write is one of the commands below, in one transaction and one organisation undo
// step (the Organiser's journal, command "organisation.change"), so Edit > Undo reaches it when it runs
// through UndoSession::organisation (AppModel::organise in the app).
//
// The model:
//  * A marker is a source frame (C1) of the sliced virtual sample, with where it came from: "user", or an
//    automatic detector ("beat_grid", "equal", or a versioned method id such as "tg.onset.flux/1") with its
//    sensitivity and strength (0..1). Markers are stored in source order, seq 0, 1, 2, ...
//  * One slice per marker: slice i runs from marker i to marker i+1 (the last to the region's end), so the
//    editor stores a marker at the region start too. Markers are not render input: saving them never
//    changes the sliced sample's recipe or its hash (ADR proposal P-7).
//  * makeSlices turns each marker that has no slice yet into a virtual sample of its own (D-40): the recipe
//    the editor supplies, stored in the content-addressed recipe store, the same source sample, and
//    variation_of_id = the sliced sample. The marker then points at it (slice_virtual_id).
//  * Rule 4 (user data wins): replacing the automatic markers keeps every "user" marker and every marker
//    that has a slice. A marker that has a slice is never moved or removed by these commands, except by
//    saveSliceVersions, which saves a new version of that slice (a new recipe and a virtual_recipe_history
//    row), never a rewrite.
//  * Deleting a slice keeps its marker and clears the link; deleting the sliced sample deletes its markers
//    and keeps the slices (migration 13's ON DELETE rules).
//
// SV-R26 (Stream A's write guard, AppModel::writesBlocked): every write takes a WriteGuard and is refused,
// changing nothing, while it gives a reason (an organisation job is running on the worker).
//
// Nothing here reads or writes an audio file (rule 1). Not thread-safe: the Organiser's connection, from one
// thread at a time (the interface's).
#include "sv/virtual/Organiser.h"
#include "sv/virtual/Result.h"
#include "sv/recipe/Recipe.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::db { class Database; }

namespace sv::virt {

class OrganisationWorker;

/** One slice marker as stored (virtual_slices). */
struct SliceMarker
{
    std::int64_t startFrame = 0;                  // source frames (C1), >= 0, unique within the sliced sample
    std::string detector = "user";                // "user", "beat_grid", "equal" or a versioned method id ("tg.onset.flux/1")
    std::optional<double> sensitivity;            // 0..1, when detected
    std::optional<double> strength;               // 0..1, the onset's strength when detected
    // Read only (filled by sliceMarkers, ignored when saving):
    std::int64_t seq = 0;                         // 0-based position in source order
    std::optional<std::int64_t> sliceVirtualId;   // the virtual sample made from this marker
};

/** WriteGuard (SV-R26) is declared in VirtualSamples.h. This one refuses while `worker` runs a job
    (OrganisationWorker::running); the worker must outlive it. */
WriteGuard refuseWhileRunning (const OrganisationWorker& worker);

/** Stream C's recipe store (editor::RecipeStore), as makeSlices and saveSliceVersions use it. sv_virtual
    does not link sv_editor (the editor calls sv_virtual; a link back would be a cycle), so the caller passes
    this adapter. Both functions run inside the command's transaction (RecipeStore's own transaction nests
    as a savepoint) and must change nothing but what they say. The command checks what they wrote and
    refuses, rolling everything back, if it is not that. */
class SliceRecipeStore
{
public:
    virtual ~SliceRecipeStore() = default;
    /** editor::RecipeStore::create (sourceSampleId, name, recipe, variationOf = slicedId): the recipe row
        (inserted when its hash is new), one new virtual_samples row with the derived out_* columns, and its
        first virtual_recipe_history row (seq 1). Returns the new virtual sample's id. */
    virtual Result<std::int64_t> createSlice (db::Database& db, std::int64_t sourceSampleId, const std::string& name,
                                              const recipe::Recipe& recipe, std::int64_t slicedId) = 0;
    /** editor::RecipeStore::save (sliceId, recipe, note): a new saved version of an existing slice (the recipe
        row when new, virtual_samples.recipe_id, the out_* columns and updated_at, and the next history row).
        Writes nothing when the recipe is already the slice's current one. */
    virtual Result<void> saveVersion (db::Database& db, std::int64_t sliceId, const recipe::Recipe& recipe, const std::string& note) = 0;
};

/** At most this many markers per sliced sample (keeps one command's undo step far below the 16 MiB step
    bound, Organiser.h; a design bound, not a measurement). */
inline constexpr std::size_t maxSliceMarkers = 4096;

/** "user", "beat_grid", "equal", or a versioned method id ("tg.onset.flux/1": lower-case letters and digits
    in dot-separated words, at least two, then "/" and a version number), as migration 13 accepts. */
bool validSliceDetector (std::string_view detector);
/** Every valid detector but "user" (replaceDetectedMarkers removes these when they have no slice). */
bool automaticSliceDetector (std::string_view detector);
/** The provisional default name of the slice made from marker `seq`: "<sliced name> S01", "S02", ... (1-based,
    at least two digits). No approved design names slices; open for the owner (stream doc). */
std::string defaultSliceName (std::string_view slicedName, std::int64_t seq);

/** 1. The markers of a virtual sample in source order (seq 0, 1, ...). Empty when it has none.
    not_found: no such virtual sample. schema_unsupported: the database is older than migration 13. */
Result<std::vector<SliceMarker>> sliceMarkers (db::Database& db, std::int64_t virtualId);

/** 2. Saves the editor's whole marker set (seq renumbered in source order) as one undo step "Edit slice
    markers". A marker that already has a slice must be in the set at its frame (it keeps its link; its
    detector, sensitivity and strength may change). Moving or removing it here is refused (not_allowed):
    moving is saveSliceVersions; removing it means deleting its slice first. Nothing is recorded when the
    set is unchanged. invalid_argument: a negative or repeated frame, an invalid detector, sensitivity or
    strength outside 0..1, more than maxSliceMarkers markers. */
Result<void> saveSliceMarkers (Organiser& organiser, const WriteGuard& guard, std::int64_t virtualId,
                               const std::vector<SliceMarker>& markers);

struct ReplacedMarkers
{
    std::size_t removed = 0;    // automatic markers without a slice that were removed
    std::size_t added = 0;      // detected markers stored
    std::size_t kept = 0;       // markers kept: every "user" marker and every marker that has a slice
    std::size_t skipped = 0;    // detected markers not stored because a kept marker is at the same frame
};
/** 3. Replaces the automatic markers by `detected` (each with an automatic detector) as one undo step
    "Detect slice markers": removes every automatic marker that has no slice, keeps every "user" marker and
    every marker that has a slice (rule 4), adds the detected ones except where a kept marker already sits at
    that frame; seq renumbered in source order. */
Result<ReplacedMarkers> replaceDetectedMarkers (Organiser& organiser, const WriteGuard& guard, std::int64_t virtualId,
                                                const std::vector<SliceMarker>& detected);

struct MadeSlices
{
    std::vector<std::int64_t> created;   // the new virtual samples, in marker order
    std::size_t skipped = 0;             // markers that already had a slice
    std::size_t count() const { return created.size(); }
};
/** 4. "Slices → N virtual samples": one undo step that, for each marker without a slice, stores the recipe
    whose region starts at that marker (recipe.region.startFrame == the marker's frame; the editor passes
    EditSession::sliceRecipes()), creates the slice through `store` (same source sample, variation_of_id =
    the sliced sample, named defaultSliceName) and links the marker. Markers that already have a slice are
    skipped, as are recipes for them, so making slices twice makes no duplicates (count() == 0, nothing
    recorded). Refused, changing nothing: a marker without a slice and without a recipe, or a recipe whose
    start is not a marker (invalid_argument: save the markers first); a sliced sample in Recently deleted
    (not_allowed); anything the store refuses or writes beyond what it should (conflict). */
Result<MadeSlices> makeSlices (Organiser& organiser, const WriteGuard& guard, SliceRecipeStore& store, std::int64_t virtualId,
                               const std::vector<recipe::Recipe>& sliceRecipes);

/** A new version of the slice made from the marker at markerFrame. The marker moves to
    recipe.region.startFrame (it may stay where it is: for example the previous slice, whose end moved). */
struct SliceVersion
{
    std::int64_t markerFrame = 0;
    recipe::Recipe recipe;
};
/** What the undo step of saveSliceVersions() is called: "Save a new version of ..." or "Save new versions of N slices". */
std::string sliceVersionsLabel (db::Database& db, std::int64_t virtualId, const std::vector<SliceVersion>& versions);
/** Moving a marker that has a slice: one undo step that moves each marker to its recipe's start (seq
    renumbered) and saves each recipe as a new version of that marker's slice (a new recipe row when its
    hash is new, and a virtual_recipe_history row; the earlier versions stay). A marker that moves becomes a
    "user" marker (a person placed it there; its detection no longer describes that frame), without
    sensitivity or strength; one that stays keeps them. Refused, changing nothing: a
    marker that does not exist or has no slice, the same marker twice, two markers at one frame afterwards
    (invalid_argument or not_found), or anything the store refuses. */
Result<void> saveSliceVersions (Organiser& organiser, const WriteGuard& guard, SliceRecipeStore& store, std::int64_t virtualId,
                                const std::vector<SliceVersion>& versions, const std::string& note = {});

} // namespace sv::virt
