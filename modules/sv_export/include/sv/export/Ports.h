#pragma once
// What sv_export needs from other modules. The collection tree is contract C3 (collections/1.0, Stream B),
// used directly through sv_contracts; the item catalogue is a port owned here, filled at integration by
// the lead's adapter over sample_files and Stream C's virtual_samples.
#include "sv/contracts/Collections.h"
#include "sv/export/Errors.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

// ---- C3 collections/1.0 (provider: Stream B) ----
using NodeKind = contracts::NodeKind;
using NodeId = contracts::NodeId;
using ItemRef = contracts::ItemRef;
using NodeInfo = contracts::NodeInfo;
using CollectionStore = contracts::CollectionStore;

// ---- Item descriptions (catalogue rows from the lead, virtual samples from Stream C) ----
struct ItemInfo
{
    ItemRef ref;
    std::string name;                     // virtual sample name, or the original's file name without extension
    std::string originalFileName;         // the source file's name with extension
    std::filesystem::path sourcePath;     // absolute path of the source file (read-only)
    std::string sourceContentHash;        // C1 hash text "xxh3-128:<32 hex>" of the file's bytes (sample_files.content_hash)
    std::string sourcePcmHash;            // C1 hash text of the canonical PCM (sample_files.audio_hash, sv-pcm-f32le/1)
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
