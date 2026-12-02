#pragma once
// Contract C3, version collections/1.0 (docs/architecture/INTEGRATION-CONTRACTS.md). Provided by
// Stream B; consumed by Stream F (pack projects, export) and the GUI.
//
// A read-only view of the organisation tree: groups, folders, collections, smart folders, song and
// pack projects. No operation on a node changes or moves an audio file, and deleting a node never
// deletes audio (the Organiser in Organiser.h makes the changes; this interface only reads).
#include "sv/virtual/Result.h"
#include <compare>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sv::db { class Database; }
namespace sv::library { class Vocabulary; }

namespace sv::virt {

/** 1.1 (accepted by the lead, 2 December 2026): count() and paged items(), with defaults so 1.0
    implementations (mocks) keep compiling. To be carried into the lead's sv_contracts header. */
inline constexpr const char* collectionsContractVersion = "collections/1.1";

enum class NodeKind { group, folder, collection, smartFolder, songProject, packProject };

/** The value stored in collection_nodes.kind ('smart_folder', ...). */
std::string_view toString (NodeKind k);
std::optional<NodeKind> nodeKindFromString (std::string_view s);

struct NodeId
{
    std::int64_t value = 0;
    auto operator<=> (const NodeId&) const = default;
};

struct ItemRef
{
    enum class Kind { sample, virtualSample } kind = Kind::sample;
    std::int64_t id = 0;     // sample_files.id or virtual_samples.id
    auto operator<=> (const ItemRef&) const = default;
};

struct IconRef
{
    enum class Kind { builtin, custom } kind = Kind::builtin;
    std::int64_t id = 0;     // icons.id
    std::string key;         // built-in key ('genre.jungle') or the custom PNG's SHA-256 (64 hex digits)
    bool operator== (const IconRef&) const = default;
};

struct NodeInfo
{
    NodeId id;
    std::string uuid;
    std::optional<NodeId> parent;
    NodeKind kind = NodeKind::folder;
    std::string name;
    std::optional<std::string> description;
    std::optional<std::string> colour;       // "#RRGGBB"
    std::optional<IconRef> icon;
    bool collapsed = false;
    int position = 0;                        // index among its siblings, in user order
    std::string sortKey;
    std::optional<double> tempoBpm;          // song projects
    std::optional<std::string> keyText;
};

class CollectionStore
{
public:
    virtual ~CollectionStore() = default;
    /** Child nodes in user order; no parent = the top level. */
    virtual Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const = 0;
    /** The node's own items in user order. A smart folder's items are its query's current results
        (in the query's sort order); a group has none. */
    virtual Result<std::vector<ItemRef>> items (NodeId) const = 0;
    virtual Result<NodeInfo> info (NodeId) const = 0;

    // ---- 1.1 ----------------------------------------------------------------------------------------
    /** How many items items(node) returns (a smart folder's current result count). */
    virtual Result<std::int64_t> count (NodeId node) const
    {
        auto all = items (node);
        if (! all) return all.error();
        return (std::int64_t) all->size();
    }
    /** items(node) from offset, at most limit entries, in the same order. A negative offset or limit
        is refused; an offset past the end gives an empty list. */
    virtual Result<std::vector<ItemRef>> items (NodeId node, std::int64_t offset, std::int64_t limit) const
    {
        if (offset < 0 || limit < 0) return fail (ErrorCode::invalidArgument, "Paging needs a non-negative offset and limit.");
        auto all = items (node);
        if (! all) return all.error();
        std::vector<ItemRef> page;
        for (std::int64_t i = offset; i < (std::int64_t) all->size() && (std::int64_t) page.size() < limit; ++i) page.push_back ((*all)[(std::size_t) i]);
        return page;
    }
};

/** The database-backed store. Smart folders are evaluated with sv_search on the same database. The
    database and vocabulary must outlive the store. Not thread-safe; one store per connection. */
std::unique_ptr<CollectionStore> makeDatabaseStore (db::Database& db, const library::Vocabulary& vocabulary);

} // namespace sv::virt
