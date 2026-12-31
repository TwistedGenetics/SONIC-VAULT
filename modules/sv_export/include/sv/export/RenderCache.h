#pragma once
// The rendered-audio store, Stream F's implementation of contract C6 render-cache/1.0
// (sv/contracts/RenderCache.h; architecture §4.2; ADR-0024). Two areas of one component:
//  - cache: disposable renders (export, preview), bounded by a byte budget, evicted least recently used,
//    never while pinned; clearing it is always safe;
//  - kept:  drag-out renders (D-10), user-visible, never evicted; removed only by an explicit cleanup the
//    user confirmed.
// Entry ids and file name stems are the C4 key digest (renderKeyDigest, sv-render-key/1), in both areas:
// cache files at Renders/<first 2 hex>/<digest>.<ext>, kept files at <kept folder>/<digest>.<ext>.
// Every file the store deletes is checked to be a regular file (or a link, never its target) inside its
// own area folder: sources and exports are never touched. Thread-safe. Renders run outside the lock, each
// in a fresh staging directory; concurrent requests for one key render once.
//
// The index is persisted through a snapshot written atomically plus an append-only journal of
// checksummed, sequence-numbered operations (render-cache-index/2); at integration it maps onto
// cache_entries and cache_pins (migration 12). On open the index is reconciled with the disk.
#include "sv/contracts/Collections.h"
#include "sv/contracts/RenderCache.h"
#include "sv/export/Errors.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace sv::exp {

inline constexpr const char* renderCacheVersion = contracts::renderCacheContractVersion;
/** Format of the store's own index files (snapshot and journal). 2: C4 RenderKey fields (unchanged in render/1.2),
 *  digest ids. */
inline constexpr const char* renderCacheIndexFormat = "render-cache-index/2";

using RenderKey = contracts::RenderKey;
using RenderResult = contracts::RenderResult;
using CacheArea = contracts::CacheArea;
using PinOwner = contracts::PinOwner;
using CacheEntry = contracts::CacheEntry;
using EvictionReport = contracts::EvictionReport;
using KeptCleanupPlan = contracts::KeptCleanupPlan;

const char* cacheAreaName (CacheArea);

struct RenderCacheConfig
{
    std::filesystem::path cacheRoot;   // app cache folder; renders go under cacheRoot/Renders
    std::filesystem::path keptRoot;    // user-visible Rendered folder (D-10)
    std::filesystem::path indexDir;    // where the index lives (app data, not the disposable cache)
    std::uint64_t budgetBytes = 2ull << 30;
    std::size_t compactAfterOps = 1000;
    bool dropExportJobPinsOnOpen = true;   // at start-up no export job is running
    bool compactOnClose = true;            // false in tests: closing then behaves like a crash
    std::vector<std::filesystem::path> libraryRoots;   // the store's folders must lie outside every library
};

struct OpenReport
{
    std::size_t entriesLoaded = 0;
    std::size_t journalOpsReplayed = 0;
    bool journalDamaged = false;                 // a torn or corrupt line, or an unknown index format
    std::size_t missingFilesDropped = 0;         // index entries whose file was gone
    std::size_t orphanFilesRemoved = 0;          // cache-area files without an entry (crash before indexing)
    std::size_t stagingFilesRemoved = 0;         // files left in staging directories by interrupted renders
    std::size_t staleJobPinsDropped = 0;
    std::vector<std::filesystem::path> unindexedKeptFiles;   // reported, never deleted (D-10)
    std::vector<std::filesystem::path> ignored;              // unexpected entries left alone (links, foreign files)
};

/** An entry as the index holds it: the C6 view, what the render belongs to in the library, and its
 *  times. Read by the database mirror (CacheMirror.h; cache_entries, cache_pins). */
struct IndexedEntry
{
    contracts::CacheEntry entry;
    /** The original (sample_files.id) or virtual sample (virtual_samples.id) the render was made for,
     *  as export and previews record it (setSubject); absent for renders made otherwise. */
    std::optional<contracts::ItemRef> subject;
    std::string createdAt, lastUsedAt;   // ISO 8601 UTC; lastUsedAt as last persisted or used since open
};

struct CacheStats
{
    std::size_t cacheEntries = 0, keptEntries = 0, pinnedEntries = 0;
    std::uint64_t cacheBytes = 0, keptBytes = 0, pinnedBytes = 0;
};

class RenderCache final : public contracts::RenderCache
{
public:
    using RenderInto = contracts::RenderCache::RenderInto;

    /** Errors: invalid_configuration (no folders, or the areas overlap), inside_library (a folder overlaps
     *  a registered library), io_error. Nothing is created when the configuration is refused. */
    static Result<std::unique_ptr<RenderCache>> open (RenderCacheConfig, OpenReport* report = nullptr);
    ~RenderCache() override;
    RenderCache (const RenderCache&) = delete;
    RenderCache& operator= (const RenderCache&) = delete;

    // ---- contract C6 ----
    std::optional<CacheEntry> find (const RenderKey&) override;
    Result<CacheEntry> acquire (const RenderKey&, CacheArea, const PinOwner&, const RenderInto&) override;
    Result<void> release (const RenderKey&, const PinOwner&) override;
    std::size_t releaseOwner (const PinOwner&) override;
    EvictionReport enforceBudget() override;
    EvictionReport clearCacheArea() override;
    KeptCleanupPlan planKeptCleanup (const std::vector<std::string>& ids) const override;
    Result<std::size_t> removeKept (const KeptCleanupPlan&) override;

    // ---- beyond the contract (Stream F) ----
    CacheStats stats() const;
    /** Records what the entry for `key` (in either area) was rendered for, in the journal. The first
     *  subject recorded is kept: one render can serve several items with the same source and recipe.
     *  Errors: not_found (no entry for the key), io_error. */
    Result<void> setSubject (const RenderKey&, const contracts::ItemRef& subject);
    /** ADR-0045: what other renderer versions made of the same source, recipe and settings, in both areas, by version and area. An older
     *  render stays where it is and is never served for `key`; this is how it is told from the new one. Changes nothing, the order of use
     *  included. */
    std::vector<CacheEntry> otherVersions (const RenderKey& key) const;
    /** Every entry of both areas, by area and id. */
    std::vector<IndexedEntry> indexed() const;
    /** Writes the snapshot (with LRU positions) and truncates the journal. */
    Result<void> compact();
    const RenderCacheConfig& config() const { return cfg_; }

private:
    explicit RenderCache (RenderCacheConfig);
    struct Impl;
    RenderCacheConfig cfg_;
    std::unique_ptr<Impl> d_;
};

} // namespace sv::exp
