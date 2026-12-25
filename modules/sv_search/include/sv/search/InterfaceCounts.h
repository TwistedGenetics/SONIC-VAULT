#pragma once
// SV-R26 (Stream A, 14 December 2026): the counts the Phase 1 interface shows, the Review badge and the
// sidebar's numbers, made by one function on any connection. The app makes them on a worker with its own
// read-only connection, and shows the last counts until new ones arrive; a test checks them. The counts
// are the ones AppModel::tree and AppModel::updateReviewCount made on the message thread before (214,388
// rows: 184-250 ms for the Review count, 395-407 ms for the sidebar, Stream B's measurement).
#include <cstdint>
#include <functional>
#include <map>

namespace sv::db { class Database; }

namespace sv::search {

struct InterfaceCounts
{
    bool reviewCounted = false, sidebarCounted = false;     // which parts are made (a stopped part is not)
    std::int64_t review = -1;                                 // the Review badge: what the Review list shows (SV-R28)
    std::int64_t all = -1;                                    // All Samples: enabled libraries, not trashed (SV-R43)
    std::map<std::int64_t, std::int64_t> collections;         // collection, folder or project node -> its items, with everything inside it
    std::map<std::int64_t, std::int64_t> smartFolders;        // smart folder node -> the results of its words
    std::map<std::int64_t, std::int64_t> libraries;           // library -> its samples not trashed (absent: 0)
    std::map<std::int64_t, std::int64_t> folders;             // folder of a library not folded in the sidebar -> samples in it and below
};

/** Makes the parts asked for. `stop` is checked between queries: once it returns true nothing more is
    queried, and the unfinished part is left not counted. */
InterfaceCounts countForInterface (db::Database& db, bool sidebar, bool review, const std::function<bool()>& stop = {});

} // namespace sv::search
