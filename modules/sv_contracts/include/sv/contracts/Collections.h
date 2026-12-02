#pragma once
// Contract C3, collections/1.0: a read-only view of the organisation tree (groups, folders, collections,
// smart folders, song and pack projects). Provider: Stream B (sv_virtual: the database-backed store).
// Consumers: Stream F (pack projects, export), the GUI. Shape adopted from Stream B's header.
//
// Guarantees:
// - Read-only and non-destructive. Nothing in this interface changes anything; no operation on a node
//   (in this interface or in the provider's organiser) changes or moves an audio file, and deleting a
//   node never deletes audio.
// - children(parent) returns the child nodes in user order; no parent means the top level.
// - items(node) returns the node's own items in user order. A smart folder's items are its query's
//   current results, in the query's sort order. A group has no items (an empty list, not an error).
// - info(node) describes one node; `position` is its index among its siblings in user order.
// - Errors (sv::Error::code): not_found (no such node), database (the store could not be read).
// - Not thread-safe unless the provider says so (Stream B's store: one store per database connection).
//
// Header-only; depends only on sv_core's Result.
#include "sv/core/Result.h"
#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace sv::contracts {

inline constexpr const char* collectionsContractVersion = "collections/1.0";

enum class NodeKind { group, folder, collection, smartFolder, songProject, packProject };

struct NodeId
{
    std::int64_t value = 0;      // collection_nodes.id
    auto operator<=> (const NodeId&) const = default;
};

struct ItemRef
{
    enum class Kind { sample, virtualSample } kind = Kind::sample;
    std::int64_t id = 0;         // sample_files.id or virtual_samples.id
    auto operator<=> (const ItemRef&) const = default;
};

struct IconRef
{
    enum class Kind { builtin, custom } kind = Kind::builtin;
    std::int64_t id = 0;         // icons.id
    std::string key;             // built-in key ("genre.jungle") or the custom PNG's SHA-256 (64 hex digits)
    bool operator== (const IconRef&) const = default;
};

struct NodeInfo
{
    NodeId id;
    std::string uuid;                        // stable identity across backups and databases
    std::optional<NodeId> parent;            // none at the top level
    NodeKind kind = NodeKind::folder;
    std::string name;
    std::optional<std::string> description;
    std::optional<std::string> colour;       // "#RRGGBB"
    std::optional<IconRef> icon;
    bool collapsed = false;
    int position = 0;                        // index among its siblings, in user order
    std::string sortKey;                     // the stored order key (fractional, base 62)
    std::optional<double> tempoBpm;          // song projects
    std::optional<std::string> keyText;      // song projects
};

class CollectionStore
{
public:
    virtual ~CollectionStore() = default;
    virtual Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const = 0;
    virtual Result<std::vector<ItemRef>> items (NodeId node) const = 0;
    virtual Result<NodeInfo> info (NodeId node) const = 0;
};

} // namespace sv::contracts
