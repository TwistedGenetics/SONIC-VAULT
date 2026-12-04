#pragma once
// Contract C3 (collections/1.1) as Stream B provides it. The interface and its types are the lead's
// shared header (sv_contracts: sv/contracts/Collections.h), including 1.1's count() and paged items()
// with their default implementations; they are aliased into sv::virt here so the organisation code and
// its callers keep their names. Stream B adds the string forms of NodeKind (as stored in
// collection_nodes.kind) and the database-backed store.
//
// No operation on a node changes or moves an audio file, and deleting a node never deletes audio (the
// Organiser in Organiser.h makes the changes; this interface only reads).
#include "sv/contracts/Collections.h"
#include "sv/virtual/Result.h"
#include <memory>
#include <optional>
#include <string_view>

namespace sv::db { class Database; }
namespace sv::library { class Vocabulary; }

namespace sv::virt {

using contracts::collectionsContractVersion;
using contracts::NodeKind;
using contracts::NodeId;
using contracts::ItemRef;
using contracts::IconRef;
using contracts::NodeInfo;
using contracts::CollectionStore;

/** The value stored in collection_nodes.kind ('smart_folder', ...). */
std::string_view toString (NodeKind k);
std::optional<NodeKind> nodeKindFromString (std::string_view s);

/** The database-backed store. count() and paged items() are overridden: folders count and page with
    SQL, smart folders through the search engine, without building the whole list. The database and
    vocabulary must outlive the store. Not thread-safe; one store per connection. */
std::unique_ptr<CollectionStore> makeDatabaseStore (db::Database& db, const library::Vocabulary& vocabulary);

} // namespace sv::virt
