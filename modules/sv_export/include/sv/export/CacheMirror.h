#pragma once
// The render store's index mirrored into the library database (target sv_export_db): cache_entries and,
// where migration 12 is present, cache_pins. The store's own index (render-cache-index/2) stays the
// authority; the mirror makes the database say the same, so the library can show and account for the
// renders (ADR-0028: export and preview renders are `preview_render`, held by pins; kept drag-out renders
// are `dragout_render`).
//
// - Rows: one cache_entries row per entry the mirror can attribute to an original or a virtual sample:
//   the subject the store recorded (export and previews record it), otherwise one found from the key
//   (a conversion of an original by its PCM hash; a render by its recipe hash and source PCM hash).
//   Entries it cannot attribute are left out and listed in the report.
// - cache_key: the key digest's 32 bytes in the cache area; in the kept area, SHA-256 of
//   "sv-render-cache/kept\n" + digest, so one key kept and cached gives two distinct rows.
// - rel_path: relative to the cache root (cache area) or to the kept folder (kept area).
// - Pins: with cache_pins, its rows are made equal to the index's pins (its triggers keep the pinned flag);
//   without it (migration 12 not applied), only the pinned flag is written. Kept entries are always pinned.
// - Rows of kind preview_render or dragout_render that the index no longer holds are deleted (their pins
//   with them). No other kind of row is touched.
// - One transaction; the index is read before it starts, and no file is read or written inside it.
#include "sv/export/Ports.h"
#include "sv/export/RenderCache.h"

#include <cstddef>
#include <string>
#include <vector>

namespace sv::db { class Database; }

namespace sv::exp {

struct CacheMirrorReport
{
    bool pinsTable = false;                  // cache_pins was present (migration 12)
    std::size_t entries = 0;                 // rows written (inserted or updated)
    std::size_t pins = 0;                    // cache_pins rows present afterwards for mirrored entries
    std::size_t removed = 0;                 // rows deleted because the index no longer holds them
    std::vector<std::string> unattributed;   // entry ids left out: no original or virtual sample found
};

/** Makes cache_entries (and cache_pins, when present) match `store`'s index. `now` is the ISO 8601 time
 *  written as created_at for pins. Errors: io_error (the database refused; nothing is changed). */
Result<CacheMirrorReport> mirrorRenderCache (const RenderCache& store, db::Database&, const std::string& now);

} // namespace sv::exp
