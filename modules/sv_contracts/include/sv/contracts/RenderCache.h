#pragma once
// Contract C6, render-cache/1.0: the store for rendered audio. Provider: Stream F (sv_export). Consumers:
// Stream C (preview renders of processed samples), Stream F (export, packs), drag-out (D-10).
// Design: Stream F's architecture §4.2 (two areas of one content-addressed store).
//
// Two areas, separate budgets and separate cleanup, so clearing the disposable cache can never remove a
// render a DAW project depends on:
// - cache: disposable renders (export, previews). Bounded by a byte budget; least recently used entries
//   are evicted first; an entry pinned by any owner is never evicted. Clearing it is always safe.
// - kept:  drag-out renders (D-10), in a user-visible folder. Never evicted and never cleared with the
//   cache; removed only through planKeptCleanup() + removeKept(), after the user has seen the list.
//
// Guarantees:
// - Keys. An entry is found by its C4 RenderKey; its id and file name stem are renderKeyDigest(key)
//   (sv-render-key/1), so a render made with another source, recipe, settings or renderer version can
//   never be found under the new key.
// - Pins are per owner: two owners pinning one entry never release each other's pin. A pin in the kept
//   area is recorded but has no effect on eviction (kept entries are never evicted).
// - Rendering happens once per key even when requested concurrently. The cache hands `render` a fresh,
//   empty staging directory inside its own area; the RenderResult's key must equal the requested key
//   and its file must lie in that directory (otherwise render_mismatch, and the staged file is removed).
//   The file is then hashed, checked against outputSha256 and moved into place atomically.
// - Deleting. The cache deletes only regular files inside its own area folders, entry by entry, after
//   checking each path. Sources, exports and anything else are never touched; no recursive delete of a
//   configurable folder.
// - The area folders never lie inside a registered library (refused at open).
// - Thread-safe. Never called on the audio thread.
// - Errors (sv::Error::code): the render function's own error, returned unchanged (cancelled,
//   source_changed, ...); render_mismatch; io_error; not_found (release of a pin that does not exist);
//   inside_library.
//
// Header-only; depends on C4 and sv_core's Result.
#include "sv/contracts/Render.h"
#include "sv/core/Result.h"
#include <compare>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace sv::contracts {

inline constexpr const char* renderCacheContractVersion = "render-cache/1.0";

enum class CacheArea { cache, kept };

/** Who holds a pin. */
struct PinOwner
{
    enum class Kind { exportJob, packProject };
    Kind kind = Kind::exportJob;
    std::string ref;                     // export job UUID, or the pack project's node UUID
    auto operator<=> (const PinOwner&) const = default;
};

struct CacheEntry
{
    std::string id;                      // renderKeyDigest(key)
    RenderKey key;
    CacheArea area = CacheArea::cache;
    std::filesystem::path file;          // absolute, inside the area's folder
    std::uint64_t bytes = 0;
    std::string outputSha256;
    std::vector<PinOwner> pins;          // sorted, no duplicates
};

struct EvictionReport
{
    std::size_t evicted = 0;
    std::uint64_t bytesFreed = 0;
    std::uint64_t cacheBytesAfter = 0;   // the cache area only
    std::uint64_t pinnedBytes = 0;
    bool overBudget = false;             // still over the budget because the rest is pinned
};

/** Kept renders the user chose to remove: listed first, removed only after confirmation (D-10). */
struct KeptCleanupPlan
{
    struct Item { std::string id; std::filesystem::path file; std::uint64_t bytes = 0; };
    std::vector<Item> items;
    std::uint64_t bytes = 0;
};

class RenderCache
{
public:
    /** Renders into `stagingDirectory` (typically a C4 Renderer::render or convert call). */
    using RenderInto = std::function<Result<RenderResult> (const std::filesystem::path& stagingDirectory)>;

    virtual ~RenderCache() = default;

    /** The entry for `key`, without pinning it. Refreshes its position in the LRU order. */
    virtual std::optional<CacheEntry> find (const RenderKey& key) = 0;
    /** The entry for `key` in `area`, pinned for `owner`. An existing entry is reused (a kept request
        copies a cache entry into the kept area); otherwise `render` is called once and its file moved
        into place, and the cache area's budget is enforced. */
    virtual Result<CacheEntry> acquire (const RenderKey& key, CacheArea area, const PinOwner& owner, const RenderInto& render) = 0;
    /** Releases one owner's pin on one entry. */
    virtual Result<void> release (const RenderKey& key, const PinOwner& owner) = 0;
    /** Releases every pin of `owner` (an export job that ended); returns how many. */
    virtual std::size_t releaseOwner (const PinOwner& owner) = 0;
    /** Evicts unpinned cache-area entries, least recently used first, until the budget holds. */
    virtual EvictionReport enforceBudget() = 0;
    /** Removes every unpinned cache-area entry. Never touches the kept area. */
    virtual EvictionReport clearCacheArea() = 0;
    /** The kept entries with these ids, as a list to show the user. Changes nothing. */
    virtual KeptCleanupPlan planKeptCleanup (const std::vector<std::string>& ids) const = 0;
    /** Removes exactly the files in `plan` (each still at its recorded size); returns how many. */
    virtual Result<std::size_t> removeKept (const KeptCleanupPlan& plan) = 0;
};

} // namespace sv::contracts
