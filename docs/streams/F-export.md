# Stream F — Sample-pack creation and export

**Branch:** `phase-6/export` (from `develop`; PR into `develop`). **Owns:** `modules/sv_export/`, `prototypes/export/`, `docs/research/export/`, `schema/export-profiles/`, `schema/proposed/F-*`, `tests/streams/export*`, this file. **Started as:** architecture and isolated prototypes.

## Scope (the owner's list)
Sample-pack construction; batch renaming; folder hierarchy export; ZIP export; uncompressed folder export; virtual sample rendering; hardware sampler export profiles; MPC-compatible workflows; drag and drop into DAWs; rendered-audio cache management.

## Rules specific to this stream
Production integration waits for B (collections, C3) and C (rendering, C4): use their mocks. Exports never write inside a library (only `sv_files` may, and only on confirmation). Device profiles are documented from vendor documentation; "compatible" is claimed only after the owner tests on the device or vendor software (Phase 6 exit). Licences first for any ZIP or format library.

## Acceptance criteria (draft, for review)
Architecture document; naming-template engine with collision handling and invalid-character rules per file system; folder and ZIP export with manifests and failure injection (partial writes cleaned up, nothing overwritten without confirmation); render-cache design (contract C6); device profile research notes; DAW drag matrix (SV-R09) plan.

## Integration dependencies
C3 from B, C4 from C. Provides C6 (render cache) to C.

## Status

**1 December 2026, first increment** (branch `phase-6/export`, from `develop` at `b4693c3`). Architecture and
isolated prototypes only; nothing is integrated with B, C or the database, and no profile is verified.

**Delivered**
- [Architecture](../research/export/ARCHITECTURE.md) (proposed): ports for C3 and the catalogue, pack
  construction, rendering through C4 and the C6 cache design (two areas: disposable LRU cache and D-10's
  kept Rendered Audio), `naming-template/1.0`, file-system rules, Unicode on macOS, collisions, folder and
  ZIP export with atomicity and confirmation rules, `export-manifest/1.0`, export conversion, the SV-R09
  DAW drag matrix and owner test plan, device profiles, schema needs, open questions.
- `modules/sv_export` (headless, links `sv_core` only, no new dependency): Unicode NFC/NFD, case folding
  and ASCII transliteration (tables generated from Unicode 15.1.0); name rules for APFS, HFS+, exFAT,
  FAT32, NTFS, ext4; the template engine; the planner (tree, flat, sections; suffix, skip, fail
  collisions); the `ExportFs` port with the real file system; the folder exporter and an own STORE-only
  ZIP writer, both atomic (staging beside the target, no-replace rename), with the library guard,
  replace-with-confirmation, per-item failures and the manifest; a profile loader.
- `schema/export-profiles`: nine draft profiles and their JSON schema. Every device fact is
  `to-verify` (written from knowledge, no vendor document consulted), every profile `untested`.
- `schema/proposed/F-render-cache.sql`: per-owner cache pins (C6), tested on top of schema 7.

**Tests** (commit `8774d95`, Linux x86-64, GCC, sandbox): `sv_tests_export`, 41 Catch2 test cases, all
passed in a RelWithDebInfo build and in an ASan + UBSan build; as root one case (real read-only
destination) is skipped, and run as an unprivileged user all 41 pass. The ZIP tests are checked by Python's
`zipfile` and `hashlib`. Python (standard library): 17 tests for the profiles and the proposed schema; two
validate against the JSON schema with the optional `jsonschema` package (through the legacy RefResolver
and, from jsonschema 4.18, a `referencing` registry) and report skipped with the reason without it. A
separate ctest, `export: profiles against the JSON schema (python jsonschema)`, shows that skip as Skipped.
Fix after the first push (stream checks run 46768088068): the schema's relative `$id` was joined with
itself by the RefResolver of the runner's older system jsonschema; it is now absolute
(`https://sonic-vault.invalid/...`, never fetched) and a stdlib test keeps it absolute.
Not run here: macOS and Windows builds (the macOS `renamex_np` path and the Windows code paths are
compiled only by CI), and no device or DAW test of any kind.

**Not done yet (next increments)**
- C6 render cache implementation (design only); the render path (`ItemSource` for virtual samples and
  conversion-only renders) waits for C4; until then render items fail with `render_unavailable`.
- Program writers (SFZ, Decent Sampler, MPC XPM), the kit builder, pack QA (F-21), previews (F-22).
- Manifest beside the pack; ZIP64; compression (not proposed); start-up sweep of stale staging folders;
  persistence in `export_jobs` and `export_items`; GUI.

**Limitations**
- Collision keys are deliberately conservative (full case folding + NFD); a few names that a
  case-sensitive volume would keep apart get suffixes.
- `upper`/`lower` template filters change ASCII letters only.
- On platforms without an exclusive rename the final step checks then renames (not atomic against other
  writers); Linux and macOS use the exclusive rename.
- Free space is checked against an estimate before writing; a disk filled by another program during the
  export is handled as a destination failure (tested by injection).

### Second increment (2 December 2026)

Branch `phase-6/export`, on top of `e317b98` (pushed by the lead; stream checks run 46770805043 passed).

**Delivered**
- **C6 render cache** (`render-cache/1.0`): two areas, a budgeted LRU cache with per-owner pins and the
  kept area of D-10, which is never evicted and is cleaned only from a confirmed list.
  - Crash-safe index: a snapshot plus a CRC-checked, sequence-numbered journal, reconciled with the disk
    at open.
  - Concurrency: one render per key; pinned renders never evicted.
  - Deletes only inside its own folders.
- **Programs.** SFZ (`program-sfz/0.1`) and Decent Sampler (`program-dspreset/0.1`) writers, built after
  the items from their outcomes: a drum kit, or a multisample with key ranges and round robins. XPM is
  blocked until the owner sends reference files.
- **Staging.** Each export stages in `.sv-export-<job uuid>/`, with a marker file written first.
  - Start-up cleanup removes only folders it can prove are its own and lists the rest.
  - A failed replace puts the previous export back, or keeps it in staging; cleanup refuses that case.
- **Manifest placement:** inside, beside the pack, or none. Profiles load the placement and their
  program formats.
- **Persistence.** Job and item rows mapped onto the existing `export_jobs` and `export_items` (no
  schema change), checked against the real schema through `sv_db`.
- **Rendering.** Through the C4 mock and the C6 cache. Formats are preserved (copies untouched) unless
  an explicit target converts, which applies only to the items that do not conform. The manifest
  records `source_format` and `output_format`.
- **Independent validation.** `prototypes/export/validate_export.py` reads back with Python `wave`,
  `zipfile` and `hashlib`, its own RIFF reader, and ffprobe 6.1.1 when installed (a separate program,
  not linked).
- **MPC Live 3 verification kit** (Independent Review 01): an owner procedure, a generated 46-file
  edge-case test pack and a results template. No fact is verified yet.
- **Phase 2 exit measurement** in the sandbox (1,000 originals, folder and ZIP). See
  [the measurement record](../research/export/MEASUREMENT-2026-12-02-phase2-export.md).

**Not done:** Polyend, M8, Push 3, P-6 and MC verification kits (next, in that order); the XPM writer
(needs reference files); the kit builder and pack QA (F-21); previews (F-22); the GUI; adoption of
`sv_contracts` and the shared `sv::Result` (waiting for `develop`); macOS and Windows builds (CI only).

### Third increment (2 December 2026)

On top of `307beef` (pushed by the lead), after merging `develop` at `35f3c33` (PR #3: `sv_contracts`,
`sv::Result`, C1 `PcmReader`).

**Delivered**
- **Contracts adopted.** `sv::Result` replaces the module's own type; the error codes are unchanged
  strings. C3's types are used directly (`CollectionStore`, full `NodeInfo`). Hashes are C1 hash text
  inside the module, with bare hex only in the manifest (which now also has `source_pcm_hash`).
- **C6.** The render store implements contract C6: digest ids and names in both areas, a staging
  directory per render, `render_mismatch`, and `not_found` on release.
- **C4.** Rendering goes through `render/1.1`: `render()` for virtual samples, `convert()` for
  conversion-only renders. Sources are read through C1.
- **ADRs 0024–0027** (proposed): the two-area store, the own ZIP writer, copy unless a target converts,
  and export names (Unicode tables, conservative collision keys).
- **Test pack.** Stream F's own `smpl` writer (test tree), so the pack has root-note files without a loop.

**CI fixes** (first full-matrix run, draft PR #8, run 46793436348):
- macOS and Windows target paths: reports now keep the destination as given, and comparisons resolve
  both sides.
- Windows start-up cleanup: the marker was still open when the folder was removed.
- Windows Python tests: `cmd.exe` quoting; Python is now started without a shell.

Each fix was reproduced on Linux where possible (a destination behind a link; an emulated Windows
sharing rule). The Windows process start is checked only by the next CI run.

**Open:** the C4 key cannot be formed before rendering without Stream C's settings hash and renderer
version (architecture §13, 2a); a stand-in is used and a mismatch is refused. `sv_recipe` is not on
`develop`: virtual-sample rendering is tested with a test-only recipe stand-in.

### Fourth increment (2 December 2026)

On top of `1fdc9d6` (pushed by the lead), after merging `develop` at `f1a4571` (PR #10: C4 `render/1.2`;
C3 `collections/1.1`).

**Delivered**
- **Manifest 1.1** (approved, E-107). It is written from now on, with its JSON schema
  (`modules/sv_export/schema/export-manifest.schema.json`). The independent validator checks it.
- **Windows render-cache failures** (PR #8 run 46804165979):
  - Every acquire, release and render check in the tests now prints the error code and message.
  - Fixed, and reproduced on Linux by a path-length test (187 characters before the fix): the
    staging-directory name made Windows paths too long (MAX_PATH).
  - Fixed: a render function that throws left its key in flight.
  - The confirmed causes and the guesses are listed in the report.
- **C4 `render/1.2` adopted.** The key comes from the renderer (`keyFor`, `conversionKeyFor`) before any
  lookup, and the stand-in is gone.
  - A 1.1 renderer (`unsupported_operation`) is refused and never served.
  - A key naming another source or recipe is refused before the lookup.
- **Pack QA (F-21), `pack-qa/0.2`.**
  - First part: integrity and target checks of plans and written packs.
  - Second part: metadata checks (mixed rates, loops without a tempo, root notes), and content checks
    from Phase 1 measurements, with the caller's thresholds. Missing data is an error.
  - Architecture §10.
- **Build.** The export tests link `sv_platform`, which the shared `TestSupport.h` needs since `f1a4571`.
- **Windows run 46819518758** (at `c3fe5ed`): every render-cache and rendering test passed, which
  confirms the MAX_PATH diagnosis. Two pack-QA tests assumed Linux file names, and both were fixed in
  the tests, not the product:
  - Names Windows cannot hold ("Kick?", "CON") are now catalogue names only, not source files.
  - The collision test probes the local file system. Where it is case-sensitive, the pack is written
    and checked. Where it is not, the export must be refused (`destination_exists`, nothing written).
  - The refusal is also checked everywhere, through a case-insensitive emulation in `FaultFs`.

**Open**
- Content-check thresholds are owner decisions; none is set in code.
- Stream C's FileRenderer must implement `keyFor` and `conversionKeyFor` before export can render with it.
- `sv_recipe` is not on `develop`; a test-only recipe type stands in.
- The pack-QA test fixes for Windows are checked only by the next CI run.
- Device kits wait for the owner's order; the XPM writer waits for reference files.

### Fifth increment (2 December 2026)

After merging `develop` at `c0c96bb` (PR #9). PR #8 run 46828751578 at `e1aefa8` passed every job.

**Delivered** (lead decision E-114)
- **Accepted by the lead:** one source decode per rendered item and export, even on a cache hit.
- **Destination case pre-flight.**
  - A folder export planned with case-sensitive rules probes the destination before writing. The probe
    is `.sv-case-probe-<uuid>`, created and removed through `ExportFs`, never inside a library.
  - On a case-insensitive destination, clashing paths are refused per item (`name_collision`), and
    nothing is written.
  - A failed probe is `case_probe_failed`.
  - Tests: the FaultFs emulation on every platform, the real file system, a probe that cannot be created
    or removed, and the cases that must not probe.
- **Absolute path lengths.** The pre-flight counts the destination, the staging folder and, for a
  replace, `replaced/`. On Windows: 259 for a file, 247 for a folder. Tests are at the limit and one over.
- Architecture §7.1 and ADR-0027.

**Open**
- The Windows limits come from Microsoft's documentation. The at-limit tests check them on the next
  Windows run.
- Program files are not counted in the path-length check.

### Sixth increment (2 December 2026): Review 02

After merging `develop` at `3ef2a95` (Review 02, D-35, E-115). Evidence for Review 03:
[`docs/parallel/review-03/stream-F.md`](../parallel/review-03/stream-F.md).

- **Device profiles 0.2.** The manifest is written beside the pack. Channels stay as recorded unless the
  channel fact is verified, and no compatibility is claimed. A Python test guards these defaults.
- **Verification kits.** One generator for every device. The Polyend Tracker kit is ready, after the
  MPC Live 3 kit.
- **Pack QA.** Mixed sample rates are an error only for a verified uniform-rate format.
- **C4 1.2 conformance.** `checkRenderKeys` compares precomputed keys with the keys of the renders over
  export's golden set (36 renders, C4 mock).
- **Interrupted exports.** A test cancels part-way through a folder export and a ZIP export.

### Seventh increment (2 December 2026)

- **Verification kits** for the Dirtywave M8 and Ableton Push 3, which makes four devices with kits.
- **Program files** (SFZ, Decent Sampler) are counted in the absolute path-length check, both in the
  pre-flight and just before they are written.
- **A disk-full test on a real small volume.** It runs on a tmpfs given as `SV_TEST_SMALL_VOLUME`, or on
  a disk image on macOS. Elsewhere it is skipped with the reason.
- **Previews (F-22)** and the **kit builder (F-20)**: the engine and data model only, behind C4/C6, with
  no GUI.
- The Review 03 file is updated for head `800d366`.

### Eighth increment (2 December 2026)

- **Verification kits** for the Roland P-6 and MC-101/707, which completes the Review 02 order: six
  devices now have kits.
- **Export GUI mockups for the owner's approval.** Six screens are in `design/export/` and the package
  is `docs/streams/F-mockup-approval-package.md`. There is no GUI code.
- From now on the stream pushes its own branch after each tested, committed increment (the lead's rule,
  12:35).
