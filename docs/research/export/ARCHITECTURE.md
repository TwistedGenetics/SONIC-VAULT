# Stream F — Sample-pack creation and export: architecture

Status: **proposed** (Stream F, first increment, 1 December 2026). For review by the lead and the
independent reviewer; for approval by the owner. Nothing here changes an approved requirement. Where this
document and the [shared architecture](../../architecture/SHARED-ARCHITECTURE.md) or Phase 0 disagree,
those win.

**Conventions.**
- **"To verify"** marks every fact about a device, a vendor format, a DAW or an operating-system behaviour
  that was written from the author's knowledge, without vendor documentation (this sandbox has no
  network). None of them may be relied on until checked against the vendor's documentation, and nothing is
  ever called **compatible** until the owner has loaded an export on the device or in the vendor's software
  (Phase 6 exit, F-20).
- **Prototype** means code that exists on `phase-6/export` with tests. **Design** means not built yet.
- Contract names (C1 to C7) are from [INTEGRATION-CONTRACTS.md](../../architecture/INTEGRATION-CONTRACTS.md).

## 1. Scope and sources

The owner's list for Stream F: sample-pack construction; batch renaming; folder hierarchy export; ZIP
export; uncompressed folder export; virtual sample rendering; hardware sampler export profiles;
MPC-compatible workflows; drag and drop into DAWs; rendered-audio cache management.

Requirements this design answers: R-18 (pack builder), R-19 (export engine, ZIP and folder; spec §19),
F-20 (kit builder and device profiles), F-21 (pack QA), F-22 (preview renders), F-05 and F-03 (usage
and lineage for packs and exports), SV-R09 (DAW drag matrix), D-09 (independent copies), D-10 (drag-out
renders kept until the user deletes them), B-04, doc 10 §3 to §5, doc 11 §2.3, §2.4 and §3.

## 2. Module boundaries

`sv_export` is a headless domain library (no JUCE, no GUI). In the prototype it links only `sv_core`.
Everything it needs from other streams comes through **ports**: small interfaces owned by `sv_export`
that mirror the agreed contracts, so the module builds and is tested before B and C deliver, and the
contracts themselves are not forked. At integration, thin adapters map each contract onto its port.

```mermaid
flowchart LR
  subgraph F["sv_export (Stream F)"]
    PL[Planner<br/>pure, deterministic] --> NM[Naming engine<br/>templates, sanitising, collisions]
    PL --> PLAN[(ExportPlan)]
    EX[Exporters<br/>folder, ZIP] --> MF[Manifest]
    EX --> FS[(ExportFs port)]
    RC[Render cache C6]
    PR[Device profiles]
  end
  C3["C3 CollectionStore (B)"] -. adapter .-> CV[CollectionView port] --> PL
  CAT["catalogue (lead) + virtual samples (C)"] -. adapter .-> IC[ItemCatalogue port] --> PL
  C4["C4 Renderer (C)"] -. adapter .-> IS[ItemSource port] --> EX
  RC --> IS
  PLAN --> EX
  PR --> PL
  LIB["registered library roots (sv_library)"] -. LibraryGuard .-> EX
  EX -. job and item rows (later) .-> DB[(sv_db: export_jobs, export_items, cache_entries)]
```

| Port (in `sv_export`) | Mirrors | Provided at integration by | Prototype |
|---|---|---|---|
| `CollectionView` (`children`, `items`, `info`) | C3 `collections/1.0` | adapter over Stream B's `sv::virt::CollectionStore` | in-memory mock tree in the tests |
| `ItemCatalogue::describe(ItemRef)` | catalogue rows (`sample_files`, features, attributes) and C's `virtual_samples` | adapter in the controller layer (lead) reading the database | in-memory mock |
| `ItemSource::open(PlannedItem)` | C4 `render/1.0` + C6 | copy: the library file, read-only; render: C6 lookup, else C4 render into the cache | copy path real; render path mocked |
| `ExportFs` | file system | `PosixExportFs` (real) | real, plus a fault-injecting decorator in the tests |
| `LibraryGuard` | registered library roots | `sv_library` (`libraries` table) | list of paths |

Rules kept from the shared architecture: `sv_export` never writes inside a registered library (it has no
code path to do so: every write goes through `ExportFs` under a destination that the guard has checked),
never modifies `sv_db` from a stream branch, and adds no dependency. Persistence of jobs and items
(`export_jobs`, `export_items`) is a later adapter; the prototype's report structures map one to one onto
those tables' columns and state values (section 11).

## 3. Pack construction (C3)

**Input.** Any collection node, or a pack project node (`pack_projects` row: pack name, manufacturer,
version, description, genre, artwork, naming template, numbering, export settings; doc 10 §4). A pack
project's sub-folders are its category folders ("sections").

**Planning is a pure function** (prototype: `planExport`):
`(CollectionView snapshot, ItemCatalogue snapshot, root node, ExportSettings) → ExportPlan`. No I/O, no
clock, no randomness: the same inputs give the same plan, byte for byte, which makes plans testable and
lets the preview in the GUI show exactly what will be written.

1. Walk the tree from the root in the user's order (C3 `children` is ordered). Smart folders are evaluated
   by C3 at plan time; the plan records the items it got, so an export is reproducible from its manifest
   even if the smart folder's results change later.
2. For each node, list its items (C3 `items`), and describe each (`ItemCatalogue`): name, original file
   name, source path (originals), source content hash (xxh3-128 of the file, as Phase 1 stores it),
   recipe hash (virtual samples), category, tempo, key, root note, type, rate, bit depth, channels,
   frames, bytes, online state.
3. **Folders** follow the hierarchy mode: `tree` (the node tree as folders), `flat` (everything in the
   root) or `sections` (one level: the root's direct children; deeper levels fold into their section).
   Group, folder, collection, smart folder, song project and pack project nodes all become folders. Empty
   folders are left out unless asked for.
4. **Names** come from the naming engine (section 5): template, sanitising for the target file system and
   device, length limits, and collisions resolved deterministically.
5. **Method per item**: `copy` when the item is an unedited original and the target accepts its format,
   rate, depth and channels as they are; otherwise `render` (virtual samples always; originals that need
   conversion through a conversion-only render, section 6).
6. The plan pins what it saw: source content hash and recipe hash per item (`export_items.recipe_hash`),
   so a changed source or a changed recipe between planning and writing is detected (section 7).

**Same item in two places.** An item referenced from two folders is written twice (two files), and
rendered once (the second is a render-cache hit). A virtual sample and its independent copy (D-09) are
different items with possibly equal recipe hashes; they are written as two files and rendered once.

**Pack metadata** (name, manufacturer, version, description, genre, artwork) goes into the manifest, and
optionally as `README.txt` and an artwork file at the pack root (design; the owner chooses the defaults).

**Batch pitched variations** (one recipe over a note range) are created by C and B as virtual samples
before export; the planner sees ordinary items. Their names use `{root}` or `{note}` tokens.

## 4. Virtual sample rendering, C4 and the rendered-audio cache (C6)

### 4.1 Rendering an item for export

```mermaid
flowchart LR
  I[Planned item, method render] --> V{"source online; opened through C1;<br/>PCM hash = the catalogue's?"}
  V -- no --> F[item failed: source missing / source changed]
  V -- yes --> K["C4 keyFor / conversionKeyFor (PcmInfo, recipe, settings):<br/>(PCM hash, recipe hash, settings hash, renderer version)"]
  K -- "unsupported_operation (1.1 renderer), or a key for another source or recipe" --> F2[item failed: nothing rendered, stored or served]
  K --> L{C6 lookup}
  L -- hit --> P[pin for this job] --> W[copy cached file into the export staging area]
  L -- miss --> R[C4 render into the cache's staging area] --> A["key and SHA-256 checked;<br/>atomic insert into C6"] --> P
  W --> U[unpin when the job ends]
```

- The render settings for an export are the target's conversion settings (rate, bit depth, float or
  integer, channels, dither mode), so conversion is part of the render and part of the key (C4
  `RenderSettings`). A changed target never reuses a render made for another target.
- **Prototype (contracts adopted; C4 `render/1.2` since the fifth increment).** `RenderingItemSource`
  takes C4's `Renderer` and C6's `RenderCache` interfaces (`sv_contracts`). It renders `render` items
  through C6 under a pin named after the export job; the exporter copies the pinned file, and the pins
  are released when the job ends.
  - **Entry points.** Virtual samples go through `Renderer::render` with their recipe (a lookup supplied
    at integration). Originals an explicit target requires converted go through `Renderer::convert`
    (recipe hash `sv-conversion-only/1`).
  - **Source first.** It is opened through C1 (an opener supplied at integration:
    `sv::audio::PcmReader`), and its PCM hash is checked against the catalogue's before any lookup
    (`source_changed`). C1 opens by decoding, so every rendered item's source is decoded once per export,
    also on a cache hit: a hit saves the render, and no render of a changed source is ever served.
  - **Key, from the renderer** (C4 `render/1.2`): `Renderer::keyFor (PcmInfo, recipe, settings)` for
    virtual samples, `conversionKeyFor (PcmInfo, settings)` for conversions. The key holds the source's
    PCM hash, the recipe hash or `sv-conversion-only/1`, the settings hash (`sv-render-settings/1`,
    Stream C's) and the renderer version. Export forms no key itself.
    - A renderer that cannot give a key (a 1.1 provider answers `unsupported_operation`) fails the item
      with that error. Nothing is rendered, stored or served, even when the store holds that render.
    - A key naming another source or recipe than the item's is refused before any lookup
      (`render_mismatch`).
    - A render whose key differs from the key looked up is refused by C6 (`render_mismatch`) and stored
      under neither key.
    - The stand-in settings hash of the third increment (`sv-export-settings-standin/0`) is withdrawn.
  - **Tests.** A C4 `render/1.2` mock (keyFor, conversionKeyFor, render and convert, with its own
    settings hash) reads its sources through the real C1 provider. A 1.1 provider (the contract's
    default keyFor and conversionKeyFor) is refused, never served; a faulty provider whose keys disagree
    with its renders is refused.
- **A virtual sample at another rate (ADR-0030, lead, 14 December 2026).**
  - When a virtual sample's output rate differs from its source's, it is rendered in two steps. Stream
    C's renderer keeps the source's rate in `render()` and converts rates only in `convert()`.
  - First, `render()` at the render's own rate (`sampleRate` 0, "as rendered") in 32-bit float, with no
    dither, no word-length reduction and no channel change.
  - Then that render is read back through C1 and passed through `convert()` for rate, word length,
    channels and dither (dither last).
  - Both are C6 entries under their own keys (the second keyed on the first render's PCM hash), both
    pinned for the job or pack project.
  - Everything else is still one `render()` or `convert()` call.
  - Found by the integration test of 14 December (INTEGRATION-TESTS.md "Export"; test 397); a test with a
    renderer that refuses rate changes in `render()`, as C's does, covers it on this branch.
- **Determinism** is C4's guarantee: the same `RenderKey` gives a byte-identical file on the same build
  and platform. Export relies on it (INV-03: export equals `svault render` for the same recipe).
- **Dither** is TPDF seeded by the recipe hash (doc 11 §2.3), so dithered renders are deterministic.
  For conversion-only renders of originals the seed is the source content hash (proposal for C).

### 4.2 The rendered-audio cache: contract C6 `render-cache/1.0` (prototype; Stream F provides)

D-10 (approved) and C6 describe two different lifetimes. This design keeps them as two **areas** of one
content-addressed store, with separate budgets and separate cleanup, so a disposable-cache cleanup can
never remove a render a DAW project depends on.

| | **Render cache** (disposable) | **Rendered Audio** (D-10, kept) |
|---|---|---|
| Holds | export renders, preview renders of heavy recipes, pack preview renders (F-22) | drag-out renders |
| Location | the app's cache folder, `Renders/<2 hex>/<key>.wav` | user-visible, configurable, default `~/Music/Sonic Vault/Rendered/` (doc 10 §3) |
| Bound | size budget (proposal: 2 GB default, user-set), LRU eviction | none: kept until the user deletes them, with a warning (D-10) |
| Pins | an export job (for its duration), a pack project (optional, so re-exports are fast) | not evictable at all |
| `cache_entries.kind` | `preview_render`, held by pins while needed (ADR-0028; no `export_render`) | `dragout_render` |
| Deleting it | always safe: removes only files under the cache's `Renders/` folder | explicit command listing every file and where it was dragged (B-04) |

**Prototype** (`sv/export/RenderCache.h`). Since the third increment it implements contract C6
(`contracts::RenderCache`); see ADR-0024.
- **Ids.** Ids and file stems are `renderKeyDigest(key)` in both areas: `Renders/<2 hex>/<digest>.<ext>`
  and `<kept folder>/<digest>.<ext>`.
- **Render function.** It receives a fresh staging directory. A result whose key, location or SHA-256
  differs is refused (`render_mismatch`). A render function that throws is `render_failed`; the key is
  not left in flight and its staging directory is removed.
- **Path lengths.** The staging directory is `Renders/.staging/<first 8 of the digest>-<last 12 of a
  UUID>/`, so the deepest path the store asks a renderer to write is 107 characters below the cache
  folder (measured by a test; it was 187 with the full digest and UUID). Windows programs without a
  long-path manifest cannot open paths of 260 characters or more; Windows CI is the only Windows use.
- **Pins.** Releasing a pin that does not exist returns `not_found`.
- **Index format.** `render-cache-index/2` (C4 key fields). An index of format 1 counts as damaged, and
  the disk is reconciled.
- **Index.** A snapshot replaced atomically, plus an append-only journal. Each journal line is
  CRC-checked and carries a sequence number, so an operation already in the snapshot is never applied
  twice. A torn or corrupt line stops the replay at that point, and the index is reconciled with the disk.
- **Insert order.** Renders and their index entries are written so that a crash can only leave either a
  render file with no entry (removed at start-up) or an entry with no file (dropped at start-up).
- **Pins.** Pins and LRU touches are not synced individually: export-job pins are dropped at start-up,
  and a crash loses only recency.
- **Subjects.** Export and previews record which original or virtual sample each entry was rendered
  for (`setSubject`, a journaled operation; the first subject recorded is kept). They are kept in the
  snapshot with each entry's last-use time. These are optional fields of `render-cache-index/2`: an
  index without them reads as before.
- **Database mirror (`sv_export_db`, `CacheMirror.h`; agreed with the lead, 14 December 2026).**
  - The index stays the authority. `mirrorRenderCache` makes `cache_entries` and, where migration 12
    is present, `cache_pins` say the same, in one transaction, with nothing read from or written to
    files inside it.
  - Kinds follow ADR-0028: cache-area entries are `preview_render`, kept entries `dragout_render`.
  - The owner is the recorded subject, or one found from the key: a conversion of an original by its
    PCM hash; a render by its recipe hash and source PCM hash. An entry with neither is left out and
    reported.
  - A kept copy of a cached key has its own `cache_key`: SHA-256 of `"sv-render-cache/kept\n"` +
    digest.
  - Without `cache_pins` only the `pinned` flag is written. Rows of the two render kinds that the index
    no longer holds are deleted; no other row is touched.
  - When the app calls it (after a job, at start-up) belongs to the export GUI, which is not yet
    approved.

**Interface** (as first designed, before C6 was published; superseded by `sv/contracts/RenderCache.h`):

```cpp
namespace sv::rcache {
struct Entry { render::RenderKey key; std::filesystem::path file; std::uint64_t bytes; std::string outputSha256; };
enum class Area { cache, kept };
class RenderCache { public: virtual ~RenderCache() = default;
    virtual std::optional<Entry> find (const render::RenderKey&) = 0;                 // touches LRU time
    virtual Result<Entry> insert (const render::RenderResult&, Area) = 0;             // atomic move into the store
    virtual Result<PinId> pin (const render::RenderKey&, PinOwner) = 0;                // export job, pack project
    virtual void unpin (PinId) = 0;
    virtual Result<EvictionReport> enforceBudget() = 0;                                 // LRU, never pinned, never 'kept'
    virtual Result<ClearReport> clearCacheArea() = 0; };                                // never touches 'kept', sources or exports
}
```

**Rules and their tests (planned).**
- **Keys.** `cache_key` = SHA-256 of the canonical JSON of the `RenderKey`; file name = key hex. A stale
  render cannot be found under a new key (doc 10 §3).
- **Atomic insert.** C4 renders into `Renders/.staging/`; insert renames into place on the same volume; a
  crash leaves only staging files, which the start-up sweep removes.
- **Index and disk reconciled** at start-up:
  - index rows without files are dropped;
  - files without rows in the cache area are removed, but only regular files named like renders inside
    two-hex-digit shard folders;
  - links and foreign files are left and listed;
  - kept-area files without rows are reported, never deleted;
  - nothing outside the cache area is ever removed by reconciliation.
- **Eviction.** Least recently used first; pinned entries and the kept area are never evicted. A pin is a
  row per owner (proposed `cache_pins` table, section 11), so two jobs pinning the same render do not
  release each other's pin; `cache_entries.pinned` stays the fast "any pin" flag.
- **Deleting the cache** removes files only under the cache's own folder, by entry, after checking each
  path is inside it (no recursive delete of a configurable path). Tests hash sources and exports before and
  after (planned).
- **Concurrency.** One lock for the index; renders run outside it, and concurrent requests for one key
  wait for a single render. An entry being copied into the kept area is held busy, so it is not evicted.
  Tested under ThreadSanitizer. Never touched by the audio thread.

## 5. Batch renaming: the naming engine (prototype)

### 5.1 Template language `naming-template/1.0`

```
template := ( literal | "{{" | "}}" | field )*
field    := "{" token [ ":" format ] ( "|" filter )* [ "=" default ] "}"
format   := "0"? width          (integers: zero-padded width, e.g. {n:03})
          | "." decimals        (decimals: fixed decimals, e.g. {tempo:.1})
filter   := upper | lower | nospace
```

| Token | Value | Source |
|---|---|---|
| `name` | the item's name (virtual sample name, or the original file name without extension) | catalogue / C |
| `original` | the original source file name without extension | catalogue |
| `category` | the item's category (resolved value) | catalogue |
| `section` | the name of the item's top-level folder under the pack root (a pack's "category folder") | tree |
| `folder` | the name of the node the item is in | tree |
| `tempo` | BPM; whole numbers print without decimals, others with up to two | catalogue |
| `key` | musical key text, e.g. `Fm` | catalogue |
| `root` | root note name in the chosen convention (C3 or C4 = middle C, D-12) and accidental style (`#`, `s` or flats) | catalogue / recipe |
| `root_midi` | root note as a MIDI number | catalogue / recipe |
| `type` | `one-shot`, `loop`, ... | catalogue |
| `n` | 1-based position in its collection node, in the user's order (in `flat` and `sections` exports several nodes share a folder, so use `global` there) | tree |
| `global` | 1-based position in the whole export | tree |
| `count` | number of items in its collection node | tree |
| `pack`, `pack_short`, `manufacturer`, `version` | pack metadata | pack project |
| `channels` | `mono` or `stereo` (of the output) | item / target |

- Unknown tokens, unknown filters, unbalanced braces, a `/` in literal text and an empty template are
  rejected when the template is parsed, with the character position.
- **Missing values.** A token with no value and no default renders empty, and one adjacent separator
  (`_`, `-`, space, `.`) is dropped, so `{category}_{name}` without a category gives `name`, not `_name`.
  Each missing value is reported as a plan warning (or an error if the user asks for strict templates).
- The extension is never part of the template: it comes from the output format (or the original's
  extension for copies).

### 5.2 Name pipeline (each file and folder name component)

1. Render the template (or take the node name for folders).
2. **Unicode NFC** (section 5.4).
3. **Transliterate** to ASCII when the target's charset is `ascii` (device profiles): canonical
   decomposition, combining marks dropped, `ß`→`ss`, `æ`→`ae`, `ø`→`o`, `œ`→`oe`, `ł`→`l`, `đ`→`d`,
   `þ`→`th` and similar; anything else becomes the replacement character.
4. **Sanitise** for the file system (5.3): forbidden characters → replacement (`_` by default); control
   characters removed; leading dots removed (macOS hides them); trailing dots and spaces removed where the
   file system strips them; Windows reserved device names (`CON`, `PRN`, `AUX`, `NUL`, `COM1`–`COM9`,
   `LPT1`–`LPT9`, with or without extension) get the replacement character appended; empty → `untitled`.
5. **Length**: the stem is shortened at a code-point boundary (never splitting a base character from its
   combining marks) so that stem + collision suffix + extension fits the strictest of: the file system's
   limit (UTF-8 bytes or UTF-16 units) and the device's display or name limit (characters).
6. **Collisions** (5.5), under the target's equivalence (case and normalisation).
7. **Path length**: if the target has a path limit, a relative path over it is a plan error (never a
   silent truncation of folder names).

### 5.3 File-system rules (defaults; device profiles can tighten them)

| Target | Forbidden in names | Name limit | Case | Normalisation | Status |
|---|---|---|---|---|---|
| APFS (macOS default) | `/`, NUL; `:` avoided (Finder shows `/` as `:`) | 255 UTF-8 bytes | insensitive by default (sensitive variant exists) | insensitive, preserving | to verify (limit unit and normalisation behaviour on macOS 13 to 15) |
| HFS+ (Mac OS Extended) | `:` (`/` in Finder), NUL | 255 UTF-16 units | insensitive by default | stores a variant of NFD | to verify |
| exFAT (SD cards over 32 GB, USB drives) | `" * / : < > ? \ |`, 0x00–0x1F | 255 UTF-16 units | insensitive | not normalised (bytes kept as given) | to verify |
| FAT32 (VFAT long names; SD cards up to 32 GB) | `" * / : < > ? \ |`, 0x00–0x1F | 255 UTF-16 units | insensitive | not normalised | to verify |
| NTFS (Windows drives read on a Mac) | as FAT, plus Windows reserved names | 255 UTF-16 units | insensitive (by default) | not normalised | to verify |
| ext4 (some Linux-based devices) | `/`, NUL | 255 bytes | sensitive | not normalised | to verify |

Conservative choices, on purpose: collision detection treats names as equal when they are equal after
**full Unicode case folding and NFD**, even on targets that might distinguish them. A false collision
costs a suffix; a missed one loses a file. Windows reserved names and trailing dots and spaces are
handled on every FAT-family target because devices and Windows machines read the same cards.

### 5.4 Unicode on macOS

- **We write NFC.** File names are converted to NFC before writing, on every target.
- **APFS** preserves the bytes it is given and compares names normalisation-insensitively; **HFS+**
  converts names to a decomposed form; files that came from HFS+ or older tools therefore often carry
  NFD names (e.g. `é` as `e` + U+0301). Both to verify on the owner's macOS version.
- **Devices** read FAT/exFAT bytes as given. A name written as NFD by another tool may show as `e´` or
  `?` on a device display, which is one reason hardware profiles default to ASCII names.
- **Implementation.** `sv_export` normalises with tables generated from the Unicode Character Database
  (Unicode 15.1.0, as shipped in Python 3.13's `unicodedata`) by
  `modules/sv_export/tools/gen_unicode_tables.py`; the C++ algorithm (recursive canonical decomposition,
  canonical ordering, canonical composition with blocking, algorithmic Hangul) is tested against
  reference strings produced by Python's independent implementation. The tables are data under the
  Unicode License v3 (a licence-register row is proposed). On macOS, CoreFoundation's
  `CFStringNormalize` is an alternative with no tables, but it would make results differ between macOS and
  the Linux and Windows test builds, so the portable implementation is preferred.

### 5.5 Collisions (deterministic)

Two names collide when their **collision keys** are equal: NFD + full case folding on case-insensitive
targets, NFD only on case-sensitive ones (so NFC and NFD spellings always collide). Policies:

- **suffix** (default): two passes. Pass 1 counts the keys. Pass 2 walks items in plan order: an
  unduplicated name keeps its name; for a duplicated key, the first occurrence keeps the bare name and
  each later one gets the smallest `_k` (k ≥ 2) whose key is neither another item's bare name nor already
  taken. The suffix is fitted inside the length limit by shortening the stem, never by cutting the suffix.
  Result: stable across runs, independent of hash order, and a later item named `Kick_2` keeps its name.
- **skip**: later duplicates are left out and reported.
- **fail**: the plan has an error listing every collision; nothing is written.

Folder names among siblings use the same rule. Collisions with files already at the destination are
not resolved by renaming: they are a destination conflict (section 7).

## 6. Export conversion (design; renderer is Stream C's)

**Preservation rule (Independent Review 01).**
- **Copies.** An original is copied byte for byte unless the target explicitly requires a different
  container, rate, depth or channel count. Its rate, depth, channels and metadata chunks are therefore
  preserved.
- **Renders.** Only a `convert` target, and only for the items that do not conform, renders instead.
- **Manifest.** The manifest states each item's `source_format` and `output_format`.
- **Tests.** The tests check both cases with independent readers: a keep export of six formats with
  `smpl` and `acid` chunks, and a 44.1 kHz, 16-bit convert export.
- **Metadata of renders** (`smpl`, `inst`, `acid`) is the C4 encoder's job (doc 11 §2.3). It is not
  claimed here.

- **Chain** (doc 11 §2.3): sample-rate conversion (r8brain, already a dependency; none when rates match)
  → channel format → word length (16 or 24-bit integer with TPDF dither, optional noise shaping; 32-bit
  float without dither) → encoder (WAV or AIFF writer with `smpl`, `inst`, `acid` chunks; FLAC later via
  libFLAC, licences first).
- **Channel format.** Stereo to mono: (L + R) / 2 by default (no clipping), left-only as an option; the
  choice is recorded in the manifest. Mono to stereo: duplicate. Proposal for the owner: whether
  hardware profiles that require mono default to summing or to the left channel.
- **Overs.** A true-peak check before quantisation reports every over per file; nothing is limited
  silently (doc 11). The QA report (F-21) shows them before export.
- **Copy versus render for originals.** Copy when the original's container, rate, depth and channels are
  accepted by the target unchanged; otherwise a **conversion-only render** (an identity recipe). This needs
  C4 to accept an identity recipe, or a separate `convert()` entry point: open question for Stream C
  (section 13).
- **Metadata chunks.** Root note (`smpl`), loop points (`smpl`), tempo and one-shot flag (`acid`). Which
  devices read which chunks is listed per profile, all to verify.

## 7. Folder and ZIP export (prototype)

### 7.1 Pre-flight (before anything is written)

**Paths: shown as given, compared resolved.**
- **Shown as given.** Every path the exporter reports, records or writes through is the destination as
  the user gave it, made absolute but never resolved: the report's target, leftovers, cleanup lists and
  `export_jobs.destination_path`.
- **Compared resolved.** Every safety comparison uses resolved paths on both sides, with links and
  macOS's `/var` → `/private/var` followed and Windows 8.3 short names (`RUNNER~1`) expanded. Those
  comparisons are: the library guard, cleanup's library check and duplicate detection, and the render
  store's own-folder and library checks.
- **Why.** A resolved path is the wrong thing to show the user (it is not the folder they picked). An
  unresolved path is the wrong thing to compare: two spellings of one folder would look different.
- **The render store** records its own files under its resolved folders, because it chose them.
- CI found the mixed form on macOS and Windows; a test with a destination reached through a link
  reproduces it on Linux.

- **Library guard.** The final export path, after resolving symbolic links of its existing parent, must
  not be inside a registered library, and no registered library may be inside it (a later replace could
  otherwise remove library files). Comparison is component-wise, using the collision key rules of the
  destination's file system (case-insensitive on macOS defaults).
- **Destination.** The parent folder exists and is writable; the target name (pack folder or `.zip`)
  does not exist, or the caller passes a **replace confirmation** (7.3).
- **Space.** Free space ≥ estimated size × 1.1 (doc 11 §2.4); the estimate is the sum of source sizes for
  copies and of frames × channels × bytes for renders.
- **Sources** online; per-item problems are reported in the plan, not fatal.
- **Destination case** (lead decision E-114). This applies to a folder export planned with case-sensitive
  rules (ext4), when nothing else has blocked it. Plans made with case-insensitive rules cannot clash by
  case, and ZIP entries do not live on the destination's file system, so neither is probed.
  - **The probe.** A file `.sv-case-probe-<uuid>` is created exclusively in the destination folder,
    through the export file-system port. It is never created inside a library. It is closed, looked up
    under an upper-case name, then removed, and the removal is checked.
  - **A case-insensitive destination** (NTFS; APFS by default). The plan's paths are compared with the
    plan's collision keys, plus full case folding. The later path of each clashing pair is refused, and
    so is every item inside a clashing folder. Each refused item gets `name_collision` with its reason.
    The job fails with `name_collision` before anything is written, instead of failing later with
    `destination_exists` at the first folder.
  - **A failed probe** is `case_probe_failed`, never a pass. That covers a probe that cannot be created,
    closed or found, and one that cannot be removed, whose path the message gives for removal by hand.
  - **Tests.** They run through FaultFs's case-insensitive emulation on every platform (ASCII case
    only), and on the real file system, whichever kind it is. A pair differing in non-ASCII case
    (`Écho`/`écho`) shows that the product's comparison folds more than the emulation does.

- **Absolute path lengths** (lead decision E-114, item 3). The planner's `maxPathUtf16Units` limits paths
  inside the export, for a device's card. The pre-flight separately counts every path the export writes,
  renames or removes. Each is counted as given and in its longest form:
  - inside the staging folder `.sv-export-<uuid>/` (47 units plus a separator);
  - for a replace, also the existing target's files under the staging folder's `replaced/`.
  - **Limits.** On Windows without long-path support, files may have at most 259 UTF-16 units and folders
    at most 247 (MAX_PATH less the NUL; CreateDirectory keeps 12 for an 8.3 name), per Microsoft's
    documentation. The tests write exports at exactly these limits, so Windows CI checks them. No limit
    is checked elsewhere.
  - **Refusal.** An over-long path is `path_too_long`, and so is every item inside an over-long folder.
    Each refused item has its own code and reason. The check runs before the case probe and before the
    existing-target check, so a replace confirmation cannot override it.
  - **Programs.** `programPaths()` gives the paths `buildPrograms` can write, before anything is written.
    The caller passes them as `ExportRequest::plannedExtraFiles`, and the pre-flight counts them. Every
    extra file is also counted just before it is written, planned or not; one over the limit fails the
    job with `path_too_long`, and nothing reaches the target.

### 7.2 Writing (atomic)

```mermaid
flowchart LR
  S["create dest/.sv-export-&lt;job uuid&gt;/<br/>marker file first"] --> W[write each item into the payload:<br/>exclusive create, copy or render, verify, fsync]
  W --> P[programs] --> M[manifest last] --> D[fsync staging folder] --> R["rename payload → dest/Pack<br/>(no-replace rename); manifest beside it last"] --> X[remove the staging folder; fsync destination]
  W -- destination failure: disk full, permission denied, I/O --> C[remove staging; job failed; nothing at dest/Pack]
  W -- cancelled --> C2[remove staging; job cancelled]
  W -- item failure: source missing or changed, render failed --> W
```

- **Staging is in the destination folder**, so the final step is a rename on the same volume. Each
  export stages in its own hidden folder `.sv-export-<job uuid>/`. A marker file, `sv-export-staging.json`
  (format, job id, target, kind, time), is written there first. The payload (the pack folder or the
  `.zip`, and a manifest that goes beside the pack) is written inside, then renamed into place.
- **Start-up cleanup** (`cleanUpStaging`, prototype) looks only at the direct children of the
  destination folders recorded in `export_jobs`. It removes a child only if all of these hold: it is a
  real folder named `.sv-export-<uuid>`; it holds a regular-file marker of this format naming the same
  job; and that job is not running. Links, look-alikes, foreign markers, destinations inside a library,
  and folders holding an uncommitted previous export (7.3) are left and listed with the reason.
- **Exclusive create** for every file (fails if it exists), and a **no-replace rename** for the final step
  (`renamex_np(RENAME_EXCL)` on macOS, `renameat2(RENAME_NOREPLACE)` on Linux; on other platforms an
  existence check before `rename`, documented as not atomic against other writers).
- **Copies are verified while written**: the source's xxh3-128 is computed during the copy and compared
  with the content hash pinned in the plan; a mismatch fails the item ("source changed") and its partial
  file is removed from staging. The output's SHA-256 is computed during the write and recorded in the
  manifest and `export_items.output_hash`.
- **Per-item failures do not abort the job** (spec §19): the export is completed with the other items,
  as `completed_with_errors`, and the manifest and report list each failure with its reason.
- **Destination failures abort the job** (disk full, permission denied, I/O error, failed rename): the
  staging folder is removed, nothing appears at the final path, and the job is `failed`.
- **Sources are opened read-only**; the exporter has no API that writes outside the destination.
- **Nothing is removed or renamed while a file inside it is open.** Windows refuses that; Linux and
  macOS allow it, so the mistake shows only there. CI found it in start-up cleanup, which read the marker
  with a stream still open. The tests' fault-injecting file system refuses the same operations on Linux
  (it checks `/proc/self/fd`), so every fault test checks this rule.

### 7.3 Never overwrite without confirmation

If the target exists, the export stops before writing with a conflict report. The GUI shows it; if the
user confirms, it passes back a **replace confirmation** made from that report, which carries a digest of
the existing folder's listing (names and sizes). At execution the digest is recomputed; if the folder
changed since the user confirmed, the export refuses again. Replacing works in this order:
1. The old target (and an old manifest beside it) is moved into `.sv-export-<job>/replaced/`.
2. The new payload is renamed into place.
3. A `committed` file is written in the staging folder.
4. The staging folder is removed.

If the new payload cannot be renamed into place, the old target is put back. If that also fails, the
staging folder is kept and the report names it, and start-up cleanup refuses a staging folder that holds
`replaced/` without `committed`. Nothing the user had is deleted by a failed replace (tested with
injected failures). On macOS 10.12 and later an atomic swap (`renamex_np(RENAME_SWAP)`) could replace
the renames (to verify; design). A ZIP target follows the same rules with the listing digest of the
existing file.

### 7.4 ZIP export (prototype: STORE only)

- **Own minimal writer**, no library: local file headers, data, central directory, end-of-central-
  directory record; CRC-32 (IEEE 802.3 polynomial) computed while writing; sizes and CRC patched into
  the local header after each entry (no data descriptors, which some readers handle poorly); the UTF-8
  name flag (bit 11) set for non-ASCII names; Unix "made by" with modes 0644 for files and 0755 for
  folders, so macOS Archive Utility creates ordinary permissions (to verify); a fixed DOS timestamp per
  job, so the same job gives the same archive.
- **Layout**: entries under `Pack/...`, so unzipping creates the pack folder; the manifest is the last
  entry, `Pack/sonic-vault-manifest.json`.
- **Atomic**: the archive is written as `dest/.sv-export-<job>/Pack.zip` and renamed to `dest/Pack.zip`.
  An item that fails after its entry was started is rolled back (the writer seeks back to the entry's
  start, and the file is cut to its final length when finished).
- **Limits**: no ZIP64 yet, so an export over 4 GiB, an entry over 4 GiB or more than 65,535 entries is
  refused before writing, with that reason. ZIP64 is a small, well-documented extension (APPNOTE 4.5.3)
  to add when needed.
- **Compression**: STORE only. PCM audio compresses poorly with DEFLATE (typically a few per cent; to be
  measured on synthetic material before any claim). If compression is wanted, the candidates are zlib
  (zlib licence), miniz (MIT) or libdeflate (MIT); each goes through the dependency and licence registers
  first. Not proposed now.
- **Never included**: `.DS_Store`, `__MACOSX/`, resource forks, staging files.

### 7.5 Manifest `export-manifest/1.1` (prototype; 1.1 approved, E-107)

A JSON file, `sonic-vault-manifest.json`. Its schema is
`modules/sv_export/schema/export-manifest.schema.json` (JSON Schema 2020-12), and
`prototypes/export/validate_export.py` checks every manifest it reads against it.

**Placement** (`ManifestPlacement`):
- `inside` (default): at the root of every folder export and ZIP.
- `beside`: `<root>.sonic-vault-manifest.json` next to the pack, for devices that show every file. It
  counts as part of the target for the existing-target check and the replace digest.
- `none`: kept in the job report only.

**Fields:**
- `format`, and `job`: id, created time, app version, folder or ZIP.
- `pack` metadata, and `root`.
- `settings`: naming version, template, target file system, charset, hierarchy, collision policy, note
  naming, manifest placement, audio target, profile id and version.
- Per item:
  - output path, kind, item id, name, original file name;
  - method (copy or render) and state;
  - error code and detail, or the reason it was skipped;
  - source and output formats;
  - source content hash and source PCM hash (xxh3-128, bare hex);
  - recipe hash;
  - for written items, output bytes and SHA-256.
- `programs`: path, kind, zones, bytes, SHA-256, notes.
- The plan's `issues`, and a `summary`.

Paths are UTF-8, `/`-separated, NFC. The manifest lets a re-import relink files to their sources and
lets the owner verify a pack (`shasum -a 256`).

**1.1 adds to 1.0:**
- `settings.manifest`;
- `items[].source_format` and `items[].output_format` (container, rate, bit depth, float, channels; plus
  frames for the source and dither for the output);
- `items[].source_pcm_hash`;
- `programs`.

The 1.0 text of this section listed a per-item render key. No version of the writer has written one, and
1.1 does not have it either. A render's key is in the render store's index, keyed by its digest.

## 8. DAW drag-and-drop matrix (SV-R09; plan)

Phase 1 drags **original files** only (`performExternalDragDropOfFiles`, a file URL, never moved), so
nothing can disappear from under a DAW. Rendered drag-out (Phase 3a, D-10) drags a file from the kept
**Rendered Audio** area, never from the disposable cache or a temporary folder, because several DAWs
reference a dropped file where it is until the project is collected (B-04).

| Application (macOS) | On drop of an external file (expected; **all to verify**) | Setting that changes it (to verify) | Risk if the file later moves |
|---|---|---|---|
| Ableton Live 12 | references in place | "Collect All and Save"; collect-on-export options | project shows the file missing |
| Logic Pro 11 | copies or references, by project setting | Project Settings › Assets › "Copy audio files to project folder" | missing if not copied |
| Bitwig Studio 5 | references in place | "Collect and Save" | missing |
| FL Studio 24 (Mac) | references the path | "Zip and save" / consolidate | missing |
| Cubase / Nuendo 13 | copies or references, by preference | Preferences › Editing › Audio › "On Import Audio Files" | missing if not copied |
| Studio One 6 | references | "Copy External Files" when saving | missing |
| REAPER 7 | references by default | Preferences › Media › copy imported media into the project folder | missing |
| Pro Tools | copies or references, by preference | "Automatically Copy Files on Import" | missing if not copied |
| Renoise 3 | loads the sample into the song (embedded) | n/a | none once saved |
| MPC software (desktop) | loads into the project; saving copies into the project folder | n/a | to verify |
| Finder | copies (different volume) or moves (same volume with Command) | modifier keys | n/a |

**Owner test plan** (each row, for originals now and for rendered drag-out in 3a): drag one original and
one rendered virtual sample; save; quit; move the Sonic Vault Rendered folder away; reopen the project;
record copy, reference or embed; restore the folder. Results go into the engineering issue register under
SV-R09 with the DAW version and date. Nothing is called compatible before that.

**Drag kinds** (design): a single sample, several samples, a whole kit or pack folder (Phase 6: drag a
pack project out as a folder rendered into the kept area), and file promises
(`NSFilePromiseProvider`) only for long renders, decided per DAW from the matrix (B-04).

## 9. Hardware sampler export profiles (research; all device facts to verify)

Profiles are data: `schema/export-profiles/<id>.json`, validated by
`schema/export-profiles/export-profile.schema.json`, and read by `settingsFromProfile` (prototype), which
turns a profile's proposed `export` block into the planner's settings. **Every device fact carries its own
status**: in this increment every fact has `source: author-knowledge`, `status: to-verify` and
`check_against`, the document it must be checked against; after checking it becomes `verified` with that
document and the date, or `contradicted` with a note. A profile also carries `compatibility: untested` until the owner's device test passes. Fields:
audio (containers, rates, bit depths, channels, maximum length), names (charset, maximum length, case),
file system of the storage medium, folder layout, program and kit formats, metadata chunks read, and the
verification plan.

| Profile id | Device or format | Program / kit format | Notes for the export (to verify) |
|---|---|---|---|
| `akai-mpc-standalone` | MPC Live 3, Live II, One, One+, X, Key 61 and Key 37 (MPC 2.x/3.x OS) | `.xpm` drum and keygroup programs (XML, undocumented), `.xpj` projects, `.xpn` expansions | WAV 16/24-bit; samples beside the `.xpm` and referenced by name without extension; 128 pads (8 banks of 16); keygroup programs up to 128 keygroups |
| `polyend-tracker` | Polyend Tracker, Tracker+, Tracker Mini | instruments inside projects (proprietary) | WAV; plays at 44.1 kHz; mono on the original Tracker; microSD FAT32 |
| `dirtywave-m8` | Dirtywave M8 (Model:02 and headless) | `.m8i` instruments (proprietary) | WAV of several depths and rates; stereo; microSD |
| `ableton-push-3` | Push 3 standalone (and Live) | Drum Rack and Simpler presets `.adg`/`.adv` (gzipped XML, undocumented) | WAV/AIFF; transfer through Live or Push's file transfer |
| `roland-p-6` | Roland AIRA Compact P-6 | internal sample slots | WAV import over USB; length and slot limits |
| `roland-mc-707-mc-101` | Roland MC-707, MC-101 | tones and kits (proprietary) | WAV/AIFF sample import from SD card (firmware-dependent) |
| `sfz` | SFZ players (sfizz, others) | `.sfz` text: `<control>`, `<global>`, `<group>`, `<region>` | open format, specification at sfzformat.com |
| `decent-sampler` | Decent Sampler | `.dspreset` XML; `.dslibrary` (ZIP) | open but vendor-defined format |
| `generic-folder` | any DAW or computer | none | WAV 24-bit, rate kept; no device limits |

**Program and kit files** follow F-20's rule: no format detail is invented. For undocumented formats
(XPM, ADG, M8 and Tracker instruments), the plan is: the owner saves small reference files from the
device or vendor software (an empty drum program, a one-sample drum program, a two-zone keygroup program);
they become checked-in reference fixtures (text, no audio); the writer fills a template derived from
them; a round-trip test compares against the reference; the owner loads the result on the device. SFZ
and Decent Sampler are written from their public documentation once checked.

**Program writers (prototype, second increment).** `program-sfz/0.1` and `program-dspreset/0.1`
share one zone model and are written from the author's knowledge of the formats (to verify).
- **One program per output folder**, built after the items from their outcomes, so a program never
  references a file that failed.
- **Automatic layout.** A multisample when every item has a root note and there are at least two distinct
  roots: key ranges reach halfway to the neighbouring roots, and equal roots become round robins.
  Otherwise a drum kit on consecutive keys from 36 (one-shot in SFZ).
- **SFZ.** The sample path is the last opcode on its line, so spaces are kept. Paths with `=`, `<`, `>`
  or line breaks are left out with a note.
- **Decent Sampler.** Values are XML-escaped.
- **Tests.** SFZ is parsed back by a test-side parser and Decent Sampler by Python's `xml.etree`.
- **XPM** stays blocked until the owner supplies reference programs.

**MPC-compatible workflows** (design, to verify): (1) a plain folder of WAVs per kit, which every MPC
browses and loads; (2) a folder with an `.xpm` drum program beside its samples (pad order from the kit
builder, F-20); (3) keygroup programs from pitched variations (root notes from recipes); (4) an `.xpn`
expansion later, if the owner wants packs installable from the MPC's browser.

### 9.1 Kit builder (F-20; prototype `sv/export/Kit.h`, `kit/0.1`; engine and data model only)

- **Model.** A kit is pads. A pad plays one MIDI note, which is also its root, so samples play unpitched.
  A pad holds layers; a layer is one catalogue item over a velocity range, optionally one step of a
  round robin (equal ranges, positions 1..n).
- **Planning.** `planKit` plans the kit through the ordinary planner, as one folder. Every distinct item
  is exported once, however many layers use it, and the caller's rules, template, audio target and
  manifest apply as for any export.
- **Issues.** Everything the kit cannot do exactly is an issue:
  - errors: an empty kit, too many pads or layers for a device limit, a duplicate or out-of-range note,
    bad, overlapping or round-robin velocity ranges, a missing item, and a sample path the program
    format cannot hold (`program-refused`, found by a dry run of the writer);
  - warnings: an empty pad, and velocities that play nothing.
- **Program.** `kitPrograms` writes the SFZ or Decent Sampler program from the items actually written.
  A layer whose item failed is left out and named in the program's notes. `kitProgramPath` gives its path
  to the pre-flight (`plannedExtraFiles`).
- **Not written.** Device kit formats (MPC XPM, Polyend PTI, M8 instruments) wait for reference files and
  decisions. There is no GUI.

## 10. Pack QA and previews (Phase 6; design pointers)

F-21's checks (missing samples, clipping, true peak, DC, silence, root and tempo metadata, lengths,
duplicates, naming conflicts, mixed formats, loops) read Phase 1 measurements and the plan; they warn and
suggest, never change anything. The planner already reports naming conflicts, missing template values,
offline sources and device-limit violations as plan issues, which is where QA starts. Preview renders
(F-22) go to the render cache area and never alter pack files (hash check).

**Previews (F-22; prototype `sv/export/Preview.h`; engine only).** `PreviewService::preview` gives what
the export will write for an item, before exporting.
- **A copy** is previewed from its own source file, read-only.
- **A render or conversion** goes through `renderToCache`, the same C4/C6 path export uses: the source is
  opened through C1 and checked, the key comes from the renderer first, then the cache is looked up or
  the item rendered. The result is pinned for the pack project (`PinOwner::Kind::packProject`) until
  `release()`, and the export reuses it.
- **No writes outside the cache.** A preview never writes into a pack or a library, because only C6
  writes, and only in its own folders. The tests hash the pack and the library before and after.

**Prototype (`sv/export/PackQa.h`, `pack-qa/0.2`; headless, read-only through `ExportFs`).** Every
finding names its check, the target it applies to, the path, the other paths involved and a reason.
Nothing is fixed automatically.
- **Entry points.** `checkPlan` checks a plan before anything is written. `checkPack` checks a written
  pack folder against its manifest (inside or beside it).
- **Targets.** A target is a file system's name rules, or a device profile: its name rules plus format
  limits from its facts. A format finding resting on a fact still marked to verify is a warning that says
  so; it is an error only when the facts it uses are verified.
- **First part: integrity and targets** (plans and packs):
  - name collisions after each target's rules, invalid and over-long names, over-long paths;
  - missing and changed sources (size, and with `verifySourceHashes` the content hash);
  - formats a target does not take (from the plan, and from the files' own headers in a pack);
  - the same audio twice (copies by content hash, renders by source, recipe and output format);
  - pack files missing, changed, unlisted or unreadable against the manifest.
- **Second part: metadata** (plans):
  - files written at more than one sample rate (a warning; a conversion target writes one rate);
  - a loop (catalogue type `loop`) without a tempo;
  - with `requireRootNotes`, items without a root note.
- **Second part: content, from the catalogue's Phase 1 measurements** (plans, only when asked):
  - QA measures nothing itself. It reads `sample_features` values supplied in `ItemInfo.measured`:
    `clipped_samples`, `true_peak_dbtp`, `dc_offset`, `lead_silence_ms`, `loudness_max_momentary`.
  - Every threshold is the caller's, and this module sets none (they are owner decisions). A check
    whose threshold is unset does not run, and `QaReport.notRun` says so. Clipping needs no threshold:
    any run Phase 1 counted is reported.
  - Loudness spread is taken over `loudness_max_momentary`, the one loudness value Phase 1 gives short
    one-shots too.
  - Missing data is an error, never a pass. A render or conversion is `not_measured`: Phase 1 measured
    its source, not the output. So is a source without a value a requested check needs.
  - Findings are warnings; `not_measured` is an error.
- **Tests.** Every check has planted failures. A clean plan and pack give no findings, and sources and
  packs are hashed before and after. Mutations that disabled the collision, format, duplicate,
  mixed-rate and not-measured checks each failed the tests.

## 11. Persistence and proposed schema

The existing schema-1 tables cover most of it: `pack_projects` (template, numbering, export settings),
`export_jobs` (state values `pending`, `running`, `cancelled`, `completed`, `completed_with_errors`,
`failed`, the prototype's job states), `export_items` (per item: method `copy`/`render`, pinned recipe
hash, output path, state `pending`/`done`/`skipped`/`failed`/`cancelled`, error code and detail, output
hash and bytes), `cache_entries` and `file_operations` (not used by export: exports are not file
operations inside a library).

**Job and item rows (prototype, `sv/export/Persistence.h`; no schema change).**
- **At start:** one transaction inserts the job (`running`, `settings_json` = `export-settings/1`) and
  every item (`pending`, output path, method, kind, ids, recipe hash).
- **As items finish:** small update batches write each item's state, `errcName` code, detail, SHA-256
  `output_hash` (32 bytes) and bytes.
- **At the end:** the job gets its state, `finished_at` and `report_json` (`export-report/1`: state,
  destination error, leftover, item counts, programs, plan issues).
- **At start-up:** a job still `running` was interrupted. It is marked `failed` and its destination is
  passed to `cleanUpStaging`.
- **Rules.** No file I/O inside these transactions (SV-R26). Programs are not `export_items` rows; they
  are in `report_json` and the manifest. The test inserts the rows into a database migrated with
  `sv_db`, so the schema's CHECK constraints and `json_valid` judge them.

Proposed (`schema/proposed/F-render-cache.sql`, for the lead; allocated migration 12 at integration):
- `cache_pins` (cache entry, owner kind `export_job`/`pack_project`, owner reference, created time), so
  pins are counted per owner and released independently.
- Cache kind, decided by the lead in ADR-0028 (proposed, 14 December 2026): export renders are recorded
  as `preview_render`, held by `cache_pins` while an export job or pack project needs them, and
  evictable like any preview render once the last pin goes. There is no `export_render` kind, and
  migration 12 adds objects only (`cache_entries` is not rebuilt).
- **The item catalogue over the database** (`sv_export_db`, `DatabaseCatalogue.h`, since 14 December
  2026; previously the integration test's glue).
  - Originals come from `sample_files`, with their path under the library's current root
    (`sv_library`), their C1 hash texts, format and online state.
  - Virtual samples come from `virtual_samples` and `recipes`: the source's description, with the
    virtual sample's name and its recipe's SHA-256 hex.
  - Phase 1 measurements for pack QA (`ItemInfo.measured`) are not mapped yet.
- `export_items.output_hash` is a BLOB without a length check; the prototype stores SHA-256 (32 bytes).

## 12. Testing

| Area | Tests (prototype unless marked) |
|---|---|
| Unicode | NFC, NFD and case folding against reference strings from Python's `unicodedata` (Unicode 15.1.0), plus hand-written analytic cases |
| Naming | template grammar and errors; tokens; missing values; filters; formats; every file-system rule; transliteration; length fitting in bytes, UTF-16 units and characters; collision policies; determinism |
| Planner | mock C3 tree to folder hierarchy in each mode; same item twice; empty folders; method choice; issues; byte-identical plans on repeated runs |
| Folder export | writes into a temporary directory; sources hashed before and after; outputs byte-equal to sources; manifest content; existing target refused; replace only with a fresh confirmation; library guard both ways; per-item failures (missing source, changed source); destination failures injected (disk full after N bytes, permission denied, failed rename, failed sync) leave nothing at the target and no staging folder; a cancel part-way leaves nothing (folder and ZIP) |
| Real disk full | on a real small volume (`SV_TEST_SMALL_VOLUME`, e.g. a 4 MB tmpfs; on macOS a 20 MB disk image made with hdiutil; otherwise skipped with the reason): too little free space is refused by the pre-flight from the volume's real free space (`not_enough_space`); the volume filled while writing gives a real ENOSPC, `disk_full`, and nothing at the destination |
| ZIP | archive read back by Python's `zipfile` (names, CRCs, contents, UTF-8 flag) and checked against the manifest's SHA-256 values with `hashlib`; failure injection as for folders |
| Profiles | every profile validates against the schema (when `jsonschema` is available) and against standard-library structural checks; every device fact is to-verify with a document to check it against; no profile claims compatibility; every profile loads into the planner and gives clean names for its target |
| Render cache | budget and LRU order; pins per owner; the kept area never evicted and cleaned only from a confirmed list; restarts, torn and corrupt journals, orphans, staging leftovers, missing files, no double replay; concurrency (one render per key; no pinned render evicted under a janitor thread), also under ThreadSanitizer; sources, exports and link targets untouched |
| Programs | SFZ parsed back by a test-side parser; Decent Sampler by Python `xml.etree`; failed items left out; every program path resolves to a written file |
| Staging | marker written first; cleanup removes only provable leftovers and lists the rest; manifest inside, beside, none; failed replace restores the previous export or keeps it in staging |
| Persistence | rows inserted into a database migrated with `sv_db` (CHECK constraints and `json_valid`) |
| Formats and independent readers | `prototypes/export/validate_export.py` checks every exported WAV and ZIP with Python `wave`, `zipfile`, `hashlib`, its own RIFF reader and ffprobe (when installed; version printed), compares copies byte for byte and by metadata chunk with their sources, and has its own tests that plant each failure |
| Device verification | `sv_export_testpack` and `verification/MPC-LIVE-3-VERIFICATION.md`: an edge-case pack, a procedure and a results template for the owner; facts change only from the returned results |
| Scale | `sv_export_bench`: 1,000 generated originals to a folder and a ZIP, collisions, missing sources, full disk and cancel (MEASUREMENT-2026-12-02-phase2-export.md, sandbox only) |
| Integration | design: with B's store and C's renderer, a full test pack (Phase 6 exit); the 1,000-original export on the reference Mac |
| Devices | owner tests per profile (Phase 6 exit) |

## 13. Open questions and decisions needed

1. **Render-store ownership**: the lead proposed it as Stream F's (two areas, one component), pending the
   owner. The prototype proceeds on that basis.
2. **Conversion-only renders**: settled. C4 `render/1.1` has `convert()`, and it is adopted.
2a. **The C4 key before rendering**: settled. C4 `render/1.2` (PR #10, E-107) has `keyFor` and
   `conversionKeyFor`; export asks the renderer for the key before every lookup, and the stand-in is
   gone. Stream C's FileRenderer must implement both before export can render with it (a 1.1 provider is
   refused).
3. **Stereo to mono** default for hardware profiles: sum or left (owner).
4. **Manifest inside the pack by default** (owner): yes for folders and ZIPs; profiles for devices may put
   it beside the pack.
5. **`export_render` cache kind**: settled by ADR-0028 (lead, proposed): `preview_render`, held by pins.
6. **A shared `Result` type**: settled. `sv::Result` is adopted; `sv::exp::Result` is gone.
7. **Hardware priorities** (owner): which profiles to verify first (proposal: MPC folder and XPM drum
   program, then Polyend Tracker, then SFZ).
8. **Reference files** from the owner's devices for XPM (and later ADG): needed before any program writer.
