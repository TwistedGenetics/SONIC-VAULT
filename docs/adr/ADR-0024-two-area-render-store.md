# ADR-0024 — One rendered-audio store with two areas: a disposable cache and the kept drag-out renders

Status: **Proposed** 2026-12-02 (Stream F). Awaiting the owner. Implemented on `phase-6/export` as
`sv::exp::RenderCache`, which implements contract C6 `render-cache/1.0` (`sv/contracts/RenderCache.h`).
The lead proposed that Stream F own the kept renders (D-10), pending the owner's decision.

## Context
Two approved requirements describe rendered audio with opposite lifetimes.
- **Contract C6** asks for a cache that is bounded, evicts least recently used entries unless they are
  pinned by an export or a pack project, and never deletes sources or exports when it is deleted.
- **D-10** (approved) says drag-out renders are kept until the user deletes them. They live in a
  configurable, user-visible folder with a cleanup that lists what will go, are never deleted
  automatically, and are separate from disposable caches. B-04 explains why: several DAWs reference a
  dropped file where it is until the project is collected, so deleting it breaks the user's project.

Both kinds are keyed the same way (the C4 render key) and produced by the same renderer. A drag-out of a
render the cache already holds should not render again.

## Decision
One component, one content-addressed index, two **areas**.

**Cache area: disposable.**
- **Where:** the app's cache folder, `Renders/<2 hex>/<digest>.<ext>`.
- **Holds:** export renders and preview renders.
- **Lifetime:** bounded by a byte budget and evicted least recently used.
- **Pins:** an entry pinned by any owner is never evicted. Pins are recorded per owner (export job,
  pack project), so owners never release each other's pin.
- **Clearing:** `clearCacheArea()` is always safe.

**Kept area: D-10.**
- **Where:** the user-visible Rendered folder, `<digest>.<ext>`. These are B-04's content-addressed
  names, and C6 makes the digest the file stem.
- **Holds:** drag-out renders.
- **Lifetime:** never evicted and never cleared with the cache. Removed only through
  `planKeptCleanup()`, which lists the files and changes nothing, then `removeKept(plan)` after the user
  confirms. A file that changed since it was listed is skipped.

**Shared rules.**
- **Keys and ids.** Entries are keyed by the C4 `RenderKey`; their id is `renderKeyDigest(key)`
  (`sv-render-key/1`). A drag-out of a render already in the cache copies it into the kept area instead
  of rendering again.
- **Deleting.** Every delete is entry by entry, of a regular file (or a link, never its target) inside
  the area's own folder, after checking the path. There is no recursive delete of a configurable folder.
  Unindexed files in the kept area are reported, never deleted.
- **Rendering.** It happens outside the lock, in a fresh staging directory per request, with a short
  name (`<first 8 of the digest>-<last 12 of a UUID>`) to keep paths within Windows' MAX_PATH. A result
  whose key, location or SHA-256 differs is refused (`render_mismatch`); a render function that throws
  is `render_failed`. Concurrent requests for one key render once.
- **Index.** A snapshot replaced atomically, plus a CRC-checked journal of sequence-numbered operations
  (`render-cache-index/2`). At start-up it is reconciled with the disk:
  - missing files are dropped;
  - orphans in the cache area are removed;
  - staging leftovers are removed file by file;
  - export-job pins are dropped, since no job runs at start-up.

  At integration the index maps onto `cache_entries` and the proposed `cache_pins` (migration 12).

## Consequences
- The rule that matters to the user holds by construction: clearing the disposable cache can never
  remove a render a DAW project depends on, because kept files are not in the cache area's folder or
  its eviction list.
- One renderer path and one key for preview, export and drag-out, so a render is made once and reused.
- The kept folder shows digest names, not readable ones. Readable names for the user belong in the
  Rendered Audio collection (D-10), from the database, not in file names.
- The kept area is not bounded. Its size is shown to the user (D-10: storage use), and cleanup is theirs.
- Tests: the store's own tests. They cover:
  - LRU order and pins per owner;
  - the kept area surviving eviction and cache clearing;
  - restarts, torn and corrupt journals, orphans and staging leftovers;
  - concurrency, also under ThreadSanitizer;
  - the C6 `render_mismatch` cases;
  - sources, exports and link targets never touched.

## Alternatives
- **Two separate components** (a cache, and a D-10 store owned elsewhere): two indexes, and two copies
  of every dragged render that is also exported. A render dragged after an export would be made again.
  Rejected for the duplication, not for safety.
- **One area with a "never evict" flag for drag-outs:** a cache cleanup or a budget bug could reach the
  user's DAW files. Rejected: the separation should be physical (another folder), not a flag.
- **Readable names in the kept folder** (the first prototype did this): C6 makes the digest the file
  stem in both areas, and B-04 asked for content-addressed names. Dropped when the contract was adopted.
