#pragma once
// Virtual samples in the organisation (D-09). Virtual samples and recipes belong to Stream C; the
// organisation only references them (collection_items.virtual_id) and never edits a recipe. D-09's
// three operations, as the organisation performs them:
//  * Move: the reference moves; the virtual sample keeps its identity.
//  * Copy (the default): a new, independent virtual sample with a new identity, made by Stream C's
//    recipe store through VirtualSampleCopier; the original is not changed.
//  * Create linked reference: a second reference to the same virtual sample; both are shown as
//    linked (ItemInfo::links > 1) until one is converted to independent (Stream C's editor).
// Deleting a reference, a folder or a group never deletes a virtual sample or an original file.
#include "sv/virtual/Result.h"
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::virt {

class Organiser;

/** SV-R26 (Stream A's write guard, AppModel::writesBlocked): a reason why interface writes are refused now
    (an organisation job is running on the worker), or nothing. Every write that takes one is refused with
    errc::notAllowed and that reason, changing nothing. An empty guard never refuses (tests, worker connections). */
using WriteGuard = std::function<std::optional<std::string>()>;

enum class VirtualCopy
{
    independent,   // D-09 default: a new virtual sample (needs a VirtualSampleCopier)
    linked,        // a second reference to the same virtual sample
};

/** Stream C's narrow interface for D-09's Copy. independentCopy runs inside the caller's transaction,
    creates exactly one virtual_samples row with a new identity from virtualId (same source sample, same
    immutable recipe), changes nothing else (in particular not the original), and returns the new id.
    The organisation records that row in its undo step, with its first saved version and any recipe row the
    store had to add (editor::RecipeStore::create writes both); undoing the step deletes them again, and is
    refused if anything has been attached since. RecipeStoreAdapters.h has the app's implementation. */
class VirtualSampleCopier
{
public:
    virtual ~VirtualSampleCopier() = default;
    virtual Result<std::int64_t> independentCopy (db::Database& db, std::int64_t virtualId) = 0;
};

/** A virtual sample as the inspector shows it (Stream C's row, read here; AV-7). */
struct VirtualSampleInfo
{
    std::int64_t id = 0;
    std::string uuid, name;
    std::int64_t sourceSampleId = 0;
    std::string sourceFilename;                 // the original it is made from
    std::optional<std::int64_t> variationOf;    // lineage: the virtual sample it was made from (a slice: the sliced one)
    std::string variationOfName;
    std::optional<int> rating;                  // 1 to 5 stars; nothing = not rated (a stored 0 reads as nothing)
    bool favourite = false;
    std::optional<std::string> colour;          // "#RRGGBB"
    std::optional<std::string> notes;
    int versions = 0;                           // saved versions (virtual_recipe_history)
    int references = 0;                         // folder and collection items that point at it (more than 1: linked, D-09)
    bool trashed = false;
    std::string createdAt, updatedAt;
};
/** not_found when there is no such virtual sample. */
Result<VirtualSampleInfo> virtualSampleInfo (db::Database& db, std::int64_t virtualId);

/** A change of a virtual sample's own metadata (doc 10: name, rating, notes; the schema's favourite and
    colour). Members left empty are not changed; an inner nothing clears the value. The recipe, the source and
    the lineage are never changed here (the editor saves versions). Linked references share one virtual
    sample, so a change shows in every place that uses it. */
struct VirtualSampleEdit
{
    std::optional<std::string> name;                       // 1 to 200 characters of UTF-8, not only spaces
    std::optional<std::optional<int>> rating;              // 1 to 5; 0 or nothing clears it
    std::optional<bool> favourite;
    std::optional<std::optional<std::string>> colour;      // "#rrggbb" or "#RRGGBB" (stored upper case)
    std::optional<std::optional<std::string>> notes;       // up to 4,000 characters; empty clears
    bool empty() const { return ! name && ! rating && ! favourite && ! colour && ! notes; }
};
/** One undo step in the organisation journal (Edit > Undo through UndoSession, as every organisation step),
    named after what changed ("Rename “Amen S01”", "Rate “Amen S01”", ...). Nothing is recorded when nothing
    changes. Refused, changing nothing: the guard's reason (not_allowed), no such virtual sample (not_found), one
    in Recently deleted (not_allowed), an invalid value (invalid_argument). updated_at is not changed: it orders
    "the newest virtual sample of this original" for the editor, which metadata does not change. */
Result<void> editVirtualSample (Organiser& organiser, const WriteGuard& guard, std::int64_t virtualId, const VirtualSampleEdit& edit);

// ---- Recently deleted (doc 10 §2; owner question B-4, answer (b), provisional) ---------------------------------
// A deleted virtual sample is only marked (trashed_at): its recipe, its saved versions, its references in folders
// and collections (hidden meanwhile) and everything else stay, so Put Back restores it exactly. Nothing is deleted
// automatically; only Delete Now removes one for good, after the app has asked.

/** One virtual sample in Recently deleted. */
struct DeletedVirtualSample
{
    std::int64_t id = 0;
    std::string name, sourceFilename, deletedAt;
    int references = 0;                         // hidden references in folders and collections
};
/** Recently deleted, the newest deletion first. */
Result<std::vector<DeletedVirtualSample>> recentlyDeletedVirtualSamples (db::Database& db);

/** "Move to Recently Deleted": one undo step. Ones already there are skipped; not_found when one does not exist;
    refused under the guard. */
Result<void> moveVirtualSamplesToRecentlyDeleted (Organiser& organiser, const WriteGuard& guard, const std::vector<std::int64_t>& virtualIds);
/** "Put Back": one undo step. Ones not in Recently deleted are skipped. */
Result<void> putBackVirtualSamples (Organiser& organiser, const WriteGuard& guard, const std::vector<std::int64_t>& virtualIds);
/** "Delete Now": removes virtual samples in Recently deleted for good. Not an undo step (the app asks first). Their
    hidden references, saved versions, labels, tags, play history and slice markers go with them; slices made from
    them stay (lineage cleared), and markers that made them lose their link. Recipes stay (content-addressed,
    shared); audio is never touched. Organisation undo steps that touched them are refused afterwards (conflict).
    Refused, changing nothing: one not in Recently deleted (not_allowed), one an export recorded (not_allowed: the
    export's history keeps it). Returns how many were deleted. */
Result<int> deleteVirtualSamplesNow (Organiser& organiser, const WriteGuard& guard, const std::vector<std::int64_t>& virtualIds);

} // namespace sv::virt
