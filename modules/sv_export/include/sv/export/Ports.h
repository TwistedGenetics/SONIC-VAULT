#pragma once
// Ports: what sv_export needs from other streams, owned here so the module builds and is tested before B
// and C deliver (architecture §2). Each mirrors an agreed contract; at integration a thin adapter maps the
// real interface onto the port. These are not forks of the contracts: the contract headers stay with
// their providers.
#include "sv/export/Result.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

// ---- Mirror of C3 collections/1.0 (provider: Stream B) ----
enum class NodeKind { group, folder, collection, smartFolder, songProject, packProject };

struct NodeId
{
    std::int64_t value = 0;
    bool operator== (const NodeId&) const = default;
};

struct ItemRef
{
    enum class Kind { sample, virtualSample };
    Kind kind = Kind::sample;
    std::int64_t id = 0;
    bool operator== (const ItemRef&) const = default;
};

struct NodeInfo
{
    std::string name;
    NodeKind kind = NodeKind::folder;
};

class CollectionView
{
public:
    virtual ~CollectionView() = default;
    virtual Result<std::vector<NodeId>> children (std::optional<NodeId> parent) const = 0;   // in user order
    virtual Result<std::vector<ItemRef>> items (NodeId) const = 0;                              // smart folders evaluated
    virtual Result<NodeInfo> info (NodeId) const = 0;
};

// ---- Item descriptions (catalogue rows from the lead, virtual samples from Stream C) ----
struct ItemInfo
{
    ItemRef ref;
    std::string name;                     // virtual sample name, or the original's file name without extension
    std::string originalFileName;         // the source file's name with extension
    std::filesystem::path sourcePath;     // absolute path of the source file (read-only)
    std::string sourceContentHash;        // xxh3-128 of the source file bytes, 32 hex digits (Phase 1)
    std::string recipeHash;               // virtual samples: SHA-256 hex of the canonical recipe
    std::optional<std::string> category;
    std::optional<double> tempo;
    std::optional<std::string> key;
    std::optional<int> rootMidi;
    std::optional<std::string> type;      // one-shot, loop, ...
    std::string container = "wav";       // source container, lower case
    double sampleRate = 44100;
    int bitDepth = 16;
    bool isFloat = false;
    int channels = 2;
    std::int64_t frames = 0;
    std::uint64_t bytes = 0;              // source file size
    bool online = true;
};

class ItemCatalogue
{
public:
    virtual ~ItemCatalogue() = default;
    virtual Result<ItemInfo> describe (const ItemRef&) const = 0;
};

} // namespace sv::exp
