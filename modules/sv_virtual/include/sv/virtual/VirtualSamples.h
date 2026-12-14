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

namespace sv::db { class Database; }

namespace sv::virt {

enum class VirtualCopy
{
    independent,   // D-09 default: a new virtual sample (needs a VirtualSampleCopier)
    linked,        // a second reference to the same virtual sample
};

/** Stream C's narrow interface for D-09's Copy. independentCopy runs inside the caller's transaction,
    creates exactly one virtual_samples row with a new identity from virtualId (same source sample, same
    immutable recipe), changes nothing else (in particular not the original), and returns the new id.
    The organisation records that row in its undo step; undoing the step deletes it again, and is
    refused if anything has been attached to it since. */
class VirtualSampleCopier
{
public:
    virtual ~VirtualSampleCopier() = default;
    virtual Result<std::int64_t> independentCopy (db::Database& db, std::int64_t virtualId) = 0;
};

} // namespace sv::virt
