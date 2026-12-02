#pragma once
// Rendered-audio cache, contract C6 `render-cache/1.0` (architecture §4.2). Two areas of one component:
//  - cache: disposable renders (export, preview), bounded by a byte budget, evicted least recently used,
//    never while pinned; clearing it is always safe;
//  - kept:  drag-out renders (D-10), user-visible, never evicted; removed only by an explicit cleanup the
//    user confirmed.
// Every file the cache deletes is checked to be a regular file inside its own area folder: sources and
// exports are never touched. Thread-safe. Renders run outside the lock; concurrent requests for one key
// render once.
//
// The index is persisted through a journal (prototype): a snapshot written atomically plus an append-only
// journal of checksummed, sequence-numbered operations; at integration it maps onto cache_entries and
// cache_pins (migration 12). On open the index is reconciled with the disk.
#include "sv/export/Errors.h"

#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace sv::exp {

inline constexpr const char* renderCacheVersion = "render-cache/1.0";

/** Mirror of C4's RenderKey (render/1.0) until sv_contracts is on develop. */
struct RenderKey
{
    std::string sourceContentHash, recipeHash, settingsHash, rendererVersion;
};

/** SHA-256 (hex) of the key's canonical JSON: the cache id and file name. */
std::string renderKeyId (const RenderKey&);

enum class CacheArea { cache, kept };
const char* cacheAreaName (CacheArea);

struct PinOwner
{
    enum class Kind { exportJob, packProject };
    Kind kind = Kind::exportJob;
    std::string ref;   // export job uuid, or the pack project's node id
    bool operator< (const PinOwner& o) const { return kind != o.kind ? kind < o.kind : ref < o.ref; }
    bool operator== (const PinOwner& o) const = default;
};

struct CacheEntry
{
    std::string id;
    RenderKey key;
    CacheArea area = CacheArea::cache;
    std::filesystem::path file;        // absolute
    std::string relPath;               // relative to the area's root ('/'-separated)
    std::uint64_t bytes = 0;
    std::string outputSha256;
    std::string displayName;           // kept area: the name shown to the user
    std::string createdAt;
    std::uint64_t lastUse = 0;         // logical clock (LRU order)
    std::set<PinOwner> pins;
};

struct RenderCacheConfig
{
    std::filesystem::path cacheRoot;   // app cache folder; renders go under cacheRoot/Renders
    std::filesystem::path keptRoot;    // user-visible Rendered folder (D-10)
    std::filesystem::path indexDir;    // where the index lives (app data, not the disposable cache)
    std::uint64_t budgetBytes = 2ull << 30;
    std::size_t compactAfterOps = 1000;
    bool dropExportJobPinsOnOpen = true;   // at start-up no export job is running
    bool compactOnClose = true;            // false in tests: closing then behaves like a crash
    std::vector<std::filesystem::path> libraryRoots;   // the cache folders must lie outside every library
};

struct OpenReport
{
    std::size_t entriesLoaded = 0;
    std::size_t journalOpsReplayed = 0;
    bool journalDamaged = false;                 // a torn or corrupt line: replay stopped there
    std::size_t missingFilesDropped = 0;         // index entries whose file was gone
    std::size_t orphanFilesRemoved = 0;          // cache-area files without an entry (crash before indexing)
    std::size_t stagingFilesRemoved = 0;
    std::size_t staleJobPinsDropped = 0;
    std::vector<std::filesystem::path> unindexedKeptFiles;   // reported, never deleted (D-10)
    std::vector<std::filesystem::path> ignored;              // unexpected entries left alone (links, foreign files)
};

struct EvictionReport
{
    std::size_t evicted = 0;
    std::uint64_t bytesFreed = 0;
    std::uint64_t cacheBytesAfter = 0;
    std::uint64_t pinnedBytes = 0;
    bool overBudget = false;   // still over the budget because the rest is pinned
};

struct CacheStats
{
    std::size_t cacheEntries = 0, keptEntries = 0, pinnedEntries = 0;
    std::uint64_t cacheBytes = 0, keptBytes = 0, pinnedBytes = 0;
};

/** Kept renders the user chose to remove (D-10: listed first, removed only after confirmation). */
struct KeptCleanupPlan
{
    struct Item { std::string id; std::filesystem::path file; std::uint64_t bytes = 0; std::string displayName; std::string createdAt; };
    std::vector<Item> items;
    std::uint64_t bytes = 0;
};

class RenderCache
{
public:
    /** Writes the render into `stagingFile` (a new file in the cache's staging folder). */
    using RenderFn = std::function<Result<void> (const std::filesystem::path& stagingFile)>;

    static Result<std::unique_ptr<RenderCache>> open (RenderCacheConfig, OpenReport* report = nullptr);
    ~RenderCache();
    RenderCache (const RenderCache&) = delete;
    RenderCache& operator= (const RenderCache&) = delete;

    /** The entry for `key`, pinned for `owner`. Cache requests use a cache or kept entry; kept requests copy
     *  a cache entry into the kept area. Otherwise `render` is called once (outside the lock), the file is
     *  hashed and moved into place, and the budget is enforced. */
    Result<CacheEntry> acquire (const RenderKey&, CacheArea, const PinOwner&, const RenderFn&,
                                const std::string& container = "wav", const std::string& displayName = {});
    /** Lookup without pinning; refreshes the LRU position. */
    std::optional<CacheEntry> find (const RenderKey&);
    Result<void> release (const RenderKey&, const PinOwner&);
    /** Releases every pin of `owner` (an export job that finished); returns how many. */
    std::size_t releaseOwner (const PinOwner&);

    EvictionReport enforceBudget();
    /** Removes every unpinned cache-area entry. Never touches the kept area. */
    EvictionReport clearCacheArea();

    KeptCleanupPlan planKeptCleanup (const std::vector<std::string>& ids) const;
    /** Removes exactly the files in `plan` (still matching their recorded size). */
    Result<std::size_t> removeKept (const KeptCleanupPlan&);

    CacheStats stats() const;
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
