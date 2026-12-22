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

### Session of 14 December 2026 (recovery after the handover of 13 December)

Recovered from the record (HANDOVER-2026-12-13 §2, §4 and §5; D-50), not from memory. No development
took place from 3 to 13 December. Nothing was redone, and no test or criterion was changed.

**Recovered**
- The agent's last local head `900a898`: 14 commits after the pushed `7e3a134`, including the merge of
  `develop` at `84ceed0` (C1 `pcm-access/1.2`, C2 `embedding/1.2`, PR #11's small volume in Linux CI).
- The three uncommitted files of `handover/2026-12-13/F` (`7297847`), restored as working changes,
  reviewed and tested before commit.

**The two CI defects at `7e3a134`** (PR #8 run 46882559631; the Linux jobs passed). Fixed in the tests in
`6cbfe3c`; product code unchanged.
- **Windows x64.** `test_real_disk_full.cpp` did not compile (MSVC C2664): `fopen` was given
  `path::c_str()`, which is `wchar_t*` on Windows. The filler now writes through `std::ofstream` opened
  with the path.
- **macOS arm64 and macOS TSan.** One test failed in each (1 of 281 and 1 of 278): `previews: copies are
  their source ...` at `test_rendering.cpp:605`.
  - Cause: the cache records its files under its resolved folder (`/private/var/...`). The test compared
    them, by string prefix, with the temporary folder as given (`/var/...`).
  - Fix: both sides are resolved, and the preview's path relative to the cache folder must not leave it.
- In the same run, the real disk-full test ran on macOS for the first time, on its own hdiutil disk
  image, and passed on both macOS jobs.

**Tests** (development workspace: Linux x86-64, GCC, RelWithDebInfo libraries build through the lead's
`svbuild.sh` and `svtest.sh`; system SQLite 3.45; run as root)

| Commit | Command | Result |
|---|---|---|
| `4c287b7` (tree of `6cbfe3c`) | `svtest.sh <F> libs -R "^export: "` | 103 tests: 101 passed, 0 failed, 2 skipped (the read-only case as root; the real-volume case without `SV_TEST_SMALL_VOLUME`) |
| `4c287b7` (tree of `6cbfe3c`) | the same, with a real 4 MB tmpfs as `SV_TEST_SMALL_VOLUME` and `TMPDIR` reached through a link (the macOS `/var` case, emulated; only the passing direction was run, not the old check) | 103 tests: 102 passed, 0 failed, 1 skipped (the read-only case as root). The real-volume test (the changed filler) and the previews test passed; the volume and the temporary folder were left empty |
| `4c287b7` (tree of `6cbfe3c`) | `svtest.sh <F> libs` (every test of the build) with the 4 MB tmpfs as `SV_TEST_SMALL_VOLUME` | 274 tests: 273 passed, 0 failed, 1 skipped (the read-only case as root) |

Python 3 sqlite3 3.53.1 ran the chain check below; the schema proposal's own test is in the export runs above.

**Also this session**
- **Verification index for the owner** finished: `docs/research/export/verification/README.md`.
  - Each device's status: all untested, and no results received.
  - The facts to verify per profile: MPC 15, Polyend 10, M8 10, Push 3 7, P-6 8, MC 9.
  - The commit of each kit, and what each device's results unblock.
  - No samples of the owner's are used, and nothing is installed on his computers.
- **Schema proposal kept current** (`82fd2cd`, a comment only). `schema/proposed/F-render-cache.sql` now
  says it applies on schema 8, not 7. Its test already applies every migration present.
  - A chain check, not committed: Python's sqlite3 3.53.1, in memory. Schema 8, then the B, D, E and C
    proposals (from their pushed heads, and again from their handover branches), then F's.
  - Result: every step applied, integrity ok, 0 foreign-key violations, no shared object names.
- **Render-key conformance** (INTEGRATION-TESTS, "Rendering"): F's side is ready, and the dependency is
  recorded below.

**Render-key conformance: F's side and the dependency on Stream C**
- `tests/streams/export/RenderKeyConformance.h` (`checkRenderKeys`) is header-only and provider-neutral.
  It needs only `sv/contracts/Render.h` and `sv/core/Util.h`, so C's test target can include it as it
  is. The rehearsal's uncommitted test does exactly that (`handover/2026-12-13/rehearsal`, `28d0e91`).
- The C4 and C6 contract headers are identical on F (`6cbfe3c`), C (`46b276d` and `d6ae522`) and
  `develop` (`5f76010`).
- C's `FileRenderer` at `46b276d` implements `keyFor` and `conversionKeyFor`. It names its file
  `<digest>.<format>` from its resolved, lower-case settings, as C4 requires. This was read in the
  source, not run.
- **Needs:** C's `FileRenderer` and `sv_recipe` in one build with F's header, on the rehearsal or the
  integration branch. The run is the lead's rehearsal step.
- **Pass condition:** `checkRenderKeys` reports no problem over C's 17 golden cases on all three
  platforms. The 17 are 11 recipe renders and 6 conversions; the 4 proposed ones need
  `enableProposedMethods`.
- **After that:** replace F's test-only `sv::recipe::Recipe` stand-in (`test_rendering.cpp:27`) with
  `sv_recipe`, once it is on `develop`. Until then, `sv_tests_export` must not link `sv_recipe`: two
  definitions of the type in one program would break the one-definition rule.

**Blocked on the owner (not built)**
- **The MPC XPM writer.** It needs the MPC Live 3 procedure run and the "MPC reference files" folder
  (reference `.xpm` files).
- **The export GUI.** The six screens and the eight questions of 2 December
  (`docs/streams/F-mockup-approval-package.md`) are not approved.

**Pushed and CI**
- **Pushes** (two CI-triggering pushes, the session's budget):
  - `6cbfe3c`: the code commit at the tip. Its "Stream checks" run 49189149101 was cancelled by the
    next push (same tree). The PR's "Build and test" did not start: see the history note below.
  - `515c341`: a merge that changes no file (the history note below).
- **CI at `515c341`** (tree `81621bd`, the tree tested locally). Every job passed.
  - "Build and test" run 49189425402 (pull request #8, built on its merge with `develop`):
    - **Windows x64:** 266 tests passed, 4 skipped. The skips are the report-target link test (skipped
      on Windows by design), the read-only case (POSIX only), the real-volume case (no volume on Windows)
      and the jsonschema ctest. **The build defect is gone.**
    - **macOS arm64:** 282 tests passed, 1 skipped (jsonschema). The previews test and the real-volume
      test (on its own disk image) passed. **The previews defect is gone.**
    - **macOS TSan:** 279 tests passed, 1 skipped (jsonschema), no ThreadSanitizer report. The
      workflow's three Phase 1 timing exclusions are unchanged.
    - **Linux x64 sanitizers:** 274 of 274 passed. The real-volume test ran in Linux CI for the first
      time, on PR #11's 4 MB tmpfs, and passed. The read-only case ran (unprivileged) and passed.
    - **Linux GUI build and screenshot regression:** passed.
  - "Stream checks" run 49189421886 (Linux ASan/UBSan with every stream test, and the Python
    prototypes): passed.
  - "Phase 0 checks" run 49189425417: passed.
- **History note (lead informed; recorded in the lead's session log).** Before the first push,
  `git pull --rebase` linearised the branch. The merge `900a898` was dropped, and `develop`'s 11
  commits up to `84ceed0` were copied onto the branch with new ids (`a75f20f` to `3de2629`). Nothing
  was lost, and the content is unchanged: the tree of `6cbfe3c` is the tree tested locally as
  `4c287b7`.
  - The copies made PR #8 conflict with `develop` (in `DASHBOARD.md` and `decision-register.md`), so
    GitHub ran no pull-request workflow on `6cbfe3c`.
  - `515c341` merges `84ceed0` again, with no file changed. The merge base with `develop` is `84ceed0`
    again, PR #8 is mergeable, and a dry merge of current `develop` is clean.
  - The 11 copies stay in the branch's history: no force-push (rule 11, the lead's instruction).
  - From now on: `git fetch`; push directly when the remote is an ancestor, otherwise use
    `git pull --rebase=merges` (the brief as updated by the lead).

**Next**
- The render-key conformance run with C's `FileRenderer`, on the rehearsal (the lead's step).
- `sv_recipe` replacing the test-only recipe type, once it is on `develop`.
- The XPM writer, after the MPC reference files arrive.
- The export GUI, after the owner's approval.
- Migration 12, at integration (the lead).

**Rehearsal 2 (14 December, the lead's request): the schema test, proposed or built in**
- **Problem.** Rehearsal 2 (`integration/rehearsal-2-migrations`, `e6da783`) builds F's proposal into
  `sv_db` as `0012_render_cache`. "export: profiles and proposed schema (python)" then failed: it
  applied the proposal a second time ("table cache_pins already exists").
- **Fix** (`5b56e39`, `prototypes/export/test_proposed_schema.py` only). Nothing in the test was
  weakened.
  - **Proposed:** no migration creates `cache_pins`. The proposal is applied on top of every migration,
    as before, and no migration may mention `cache_pins`.
  - **Built in:** the migration that creates `cache_pins` must be the proposal byte for byte. Every
    check runs on the database built by the migrations alone. "Adds objects only" is judged just
    before and just after that migration.
  - Two migrations creating `cache_pins` is an error. The test prints the state it ran in.
  - ADR-0028: the LRU test now also checks that a `preview_render` entry becomes evictable when its
    last pin goes.
- **Runs** (both with `svtest.sh ... -R "^export: "`):
  - F at `5b56e39` (proposed, "applied on top of 0008_library_links.sql"): 103 tests, 101 passed,
    0 failed, 2 skipped (root; no volume). The schema test's 7 tests passed.
  - `/home/claude/sv-wt/int-mig-F` (`e6da783` with this test file copied in, built with
    `svbuild.sh`; "built in as 0012_render_cache.sql"): 103 tests, 101 passed, 0 failed, 2 skipped.
    All 7 schema tests passed, including the byte-for-byte check.
- **Sensitivity checks** (scratch copies outside the repository, Python 3 `unittest` run directly, not
  committed). Each result was as intended:
  - a 0012 differing by one byte: the byte test fails;
  - a 0012 without the drag-out exception: the byte test and the drag-out test fail, so the behaviour
    checks run on the built-in SQL;
  - two migrations creating `cache_pins`: the suite errors;
  - an unrelated later migration 0013: everything passes, and its objects are not counted as F's.
- **ADR-0028** (export renders are `preview_render`, held by pins): F's code already conforms.
  `sv_export` writes no `cache_entries` row, because C6 keeps its own index, and nothing uses
  `export_render`. The documents are updated: ARCHITECTURE §4.2, §11 and §13, and this file.
  - The proposal's header comment still calls the cache kind "a decision for the lead". It is left
    unchanged so that it stays byte-identical to 0012; the lead may update both together.
- **CI at `5b56e39`** (the one push the lead approved; every job passed). "Build and test" 49227335682 ran:
  - Windows x64: 266 tests passed, 4 skipped (as before).
  - macOS arm64: 282 passed, 1 skipped.
  - macOS TSan: 279 passed, 1 skipped.
  - Linux x64 sanitizers: 274 of 274.
  - Linux GUI: passed.
  - The schema test (proposed state on this branch) passed in each job.
  - "Stream checks" 49227325337 and "Phase 0 checks" 49227335507 passed too.

**Integration tests for the lead (14 December, D-48; INTEGRATION-TESTS.md "Export" and "Contracts")**
- Written on `integration-work/F` and merged by the lead into `integration/2026-12-14` (`2f4302c`).
  Results: `docs/parallel/integration/EXPORT-CONTRACTS-2026-12-14.md` on that branch.
- Export end to end with every stream's real module: passed, on a fresh library and on the released
  schema 7 library migrated to 12. INV-01 hashes were identical.
- C1, C2, C3, C4, C6 and C7 against their real providers: passed.
- One real defect, test 397: a virtual sample of a 48 kHz source could not be exported to a 44.1 kHz
  target. ADR-0030 below fixes it.

**Lead's decisions after them, done here**
- **ADR-0030 (two-step render)** (`257eae9`).
  - A virtual sample whose output rate is not its source's is rendered through C4 in two steps:
    `render()` at its own rate in 32-bit float, with no dither or word-length reduction; then that
    render through `convert()` for rate, word length, channels and dither.
  - Both are C6 entries, pinned for the job.
  - Tested with a mock that, like C's renderer, refuses a rate change in `render()`. Mutation check:
    with the two-step path disabled, the test fails with `unsupported_settings`.
- **Render cache subjects** (`491cc14`).
  - Export and previews record which original or virtual sample each entry is for (journaled, and kept
    in the snapshot), plus each entry's last-use time.
  - Optional fields of `render-cache-index/2`. Mutation check: an unjournaled subject is lost on
    reopen, and the test fails.
- **`sv_export_db`** (`4572139`), a separate target, so `sv_export` stays headless.
  - `DatabaseCatalogue`: the item catalogue over `sample_files` and `virtual_samples`, moved from test
    glue.
  - `mirrorRenderCache`: `cache_entries` and, where migration 12 is present, `cache_pins`, made equal
    to the index (ADR-0028 kinds), with the index the authority.
  - Tested on a library scanned by Phase 1, without `cache_pins` and with it. Mutation check: without
    the pin inserts, the test fails.
- **Not done:**
  - pack-QA measurements in the catalogue (to follow);
  - when the app runs the mirror (it belongs to the export GUI, not approved);
  - the integration branch's glue catalogue can now be replaced by `DatabaseCatalogue` (the lead's
    branch).

**CI at `4572139`** (the first of the two pushes the lead approved; the second was not needed). Every
job passed.
- "Build and test" 49316944182:
  - Windows x64: 270 tests passed, 4 skipped (as before).
  - macOS arm64: 286 passed, 1 skipped.
  - macOS TSan: 283 passed, 1 skipped, no ThreadSanitizer report.
  - Linux x64 sanitizers: 278 of 278.
  - Linux GUI: passed.
  - The four new tests passed in every job: ADR-0030, cache mirror, database catalogue, cache
    subjects.
- "Stream checks" 49316926727 (Linux ASan/UBSan and the Python prototypes) and "Phase 0 checks"
  49316944170: passed.

### Session of 15 December 2026 (D-51): export in the integrated app

Branch `integration-work/F-gui`, from the integration head `04dfa964` (all six streams, migrations 9 to 13). The
owner's direction D-51 asks F to complete the export GUI and sample-pack creation, software-side profiles and
program generation, and automated export validation; physical device verification is deferred, and unverified
hardware compatibility must be clearly identified. The screens are built to F's proposed designs, not yet
approved; the open questions are answered provisionally where that is easy to change, in
`docs/parallel/owner-questions/F.md` (F-1 to F-12) with preview images.

**Delivered**
- **`sv_export_app` (`ExportService`)**: export as the app runs it, headless and on workers.
  - Scopes: a selection of originals and virtual samples; a C3 node (pack project, collection, folder, smart
    folder) through Stream B's store; a library folder with its sub-folders; a kit.
  - Real providers: C1 `PcmReader`, C4 Stream C's `FileRenderer` (two-step renders, ADR-0030), C's
    `RecipeStore` (the recipe pinned at planning is the one rendered, rule 2), F's render store (C6), owned by
    the service, one per app.
  - Pre-flight and pack QA before anything is written; the job and its items recorded in `export_jobs` and
    `export_items` (with the validation in `report_json`); the render store mirrored into `cache_entries` and
    `cache_pins` (ADR-0028).
  - Every device profile export and every MPC program carries a plan warning `hardware-compatibility-unverified`,
    which reaches the manifest's `issues` and the report.
- **Automated validation (`export-verify/0.1`, `Verify.h`)**: every written file read back and checked against
  the plan: present, bytes and SHA-256 as recorded, the copy's content hash equal to its source's, container,
  rate, word length, float and channels from the file's own RIFF header, the length (copies: the source's;
  conversions: round half to even, computed independently; virtual samples: more than 0 and as decoded),
  decoded by C1 (folders); ZIP entries read sequentially with CRC-32; programs' sample references present in the
  pack; the manifest present, `export-manifest/1.1`, all items, bytes as recorded. Missing data is an error.
- **MPC programs (`program-xpm/0.1`)**: drum and keygroup programs from public format knowledge only, every
  element and its source in `docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md`; marked hardware compatibility
  unverified in the file, the notes, the plan, the manifest and the screens. Round robins, more than four
  layers and loops are left out with a note (packs) or refused (kits).
- **Catalogue**: originals carry their known attributes (root note, tempo, key, loop or one-shot), primary
  category and Phase 1 measurements (pack QA's content checks); virtual samples none of them.
- **Screens (app/gui/ExportSheets, F's file)**: the export sheet (01 settings with live checks, 02 refusals, 05
  pack QA, a progress page with Stop, the final report), the kit builder (03), the Pack builder tab's panel.
  Not built: previews (04), kept-render cleanup (06, paused on F-1 and F-2), the Phase 0 pack metadata and
  naming-template editor, drag onto pads.
- **App hooks (Stream A's and C's files, minimal)**: `MainComponent` (the Pack builder tab's panel,
  `selectTab`), `EditorHost` (`connectExport`: the editor's Export exports the saved virtual sample), `Main.cpp`
  (File > Export, Export Selection, Kit Builder; the export host; `--export-selftest`; the "What works" text),
  `app/CMakeLists.txt`.
- **Paused (owner decisions)**: the editor's Render to store and drag-out tile (F-12: the kept folder), the
  kept-render cleanup screen (F-1, F-2), pack-QA content checks (F-3).

**Tests** (development workspace: Linux x86-64, GCC 13, RelWithDebInfo, system SQLite 3.45, as root; built and run
only with the lead's `svbuild.sh`, `svtest.sh` and `svrun.sh`)

| Commit | Command | Result |
|---|---|---|
| `a1f80821` | `svtest.sh <F> gui` (the whole suite, libraries and app) | 609 tests: 603 passed, 4 failed (3 intended; 1 defect, fixed), 2 skipped |
| `a1f80821` | `svrun.sh` + `F-scripts/selftests.sh` (each self-test on a fresh showcase library, under Xvfb) | `--export-selftest` 31 of 31 checks, exit 0; `--editor-selftest` 54/54; `--integration-selftest` 47/47; `--evidence-selftest` exit 0 |
| `b3b561ed` | `svtest.sh <F> gui -R "^export: \|^integration: "` (after the fix) | 127 tests: 125 passed, 0 failed, 2 skipped (the read-only case as root; no small volume); the 12 integration tests include the 3 new export-in-the-app tests |
| `b3b561ed` | `--export-selftest` again (layout fixes) | 31 of 31 checks, exit 0 |
| `a1f80821` tree, `tsan` build | `svtest.sh <F> tsan -R "export in the app\|^export: export validation\|^export: render cache\|export end to end\|..."` | 23 tests: 22 passed, 1 failed (the defect below), **0 ThreadSanitizer warnings**; the TSan build was deleted afterwards (lead's disk rule) |

- The whole suite at `a1f80821`: 609 tests, 603 passed, 4 failed, 2 skipped. Three failures are the intended ones
  (key/0.3.0, the editor S-5 harness, ai_dsp_port_validation_report). The fourth was a real defect, found by the
  new integration test: a library folder exported without a label was named "Export" instead of after itself.
  Fixed in `b3b561ed` (the planner names it after its root node). Stream F's own tests: 113 passed, 2 skipped (the
  read-only case as root; the real-volume case without `SV_TEST_SMALL_VOLUME`), 0 failed.
- `--export-selftest` checks, with readers independent of the exporter: the copy byte for byte (SHA-256) against
  its source; the rendered virtual sample decoded by C1 and compared sample by sample with the source reversed at
  -6 dB (largest difference 4.53e-05, within the 16-bit word length's dither; limit 1e-3); the MPC program says
  that its compatibility is unverified, in the file and the manifest; the job in `export_jobs` and `export_items`;
  the pins released and the render mirrored (`cache_pins`, `cache_entries`); a destination inside the library is
  refused before anything is written; the kit builder (two velocity layers; an MPC round robin refused; an MPC kit
  exported and read back, 11 files); the Pack builder tab; every library file hashed before and after (12 files,
  unchanged).

**Integration CI run 19 (49462112372, at `bcc68069`, with `a1f80821` merged): two failures in F's code, both fixed**
- *Linux GUI job, "Export self-test in the app", 8 of 10 checks.* CI passes `--export-selftest` a relative
  OUTDIR (`build/linux-gui/export-selftest`), so the self-test's destination was relative. Since `004c063d` the
  export refuses a relative destination: an export goes only to a full path the person chose, and a relative
  one would resolve against the process's current folder. That refusal is the intended behaviour. The self-test
  now makes OUTDIR absolute (`80c78b43`), its checks are unchanged, and a blocked plan prints its blockers.
- *"integration, export in the app: a library folder as a ZIP ..."*, 4 of 59 assertions: the defect found
  locally at `a1f80821` and fixed in `b3b561ed` (a library folder or node exported without a label is named after
  itself). B's organisation changes on the integrated tree play no part in it.
- Both are checked again on the merged tree (`origin/integration/2026-12-14` at `bcc68069`, merged as
  `4a945458`), below.

**On the merged tree** (`4a945458` = `origin/integration/2026-12-14` at `bcc68069` merged, plus `80c78b43`; gui
build, Linux, Xvfb)

| Command | Result |
|---|---|
| `svtest.sh <F> gui` (the whole suite) | 643 tests: 633 passed, 4 failed, 6 skipped. Failed: the 3 intended ones, and `editor: vintage tg.vintage/1: anti-alias filters, response and drive` (Stream C's test, `test_vintage.cpp:343`, `peak <= 1.0` with 1.076 and 1.016: not F's code; reported to the lead). F's tests: `export:` 113 passed, 2 skipped (the read-only case as root, no small volume); `integration:` 12 of 12 passed, including the library-folder ZIP test that failed in CI run 19 |
| `F-scripts/selftests.sh` (fresh showcase libraries) | `--export-selftest` 31/31, `--editor-selftest` 60/60, `--integration-selftest` 82/82 |
| `F-scripts/relative-outdir.sh`: `--export-selftest rel/export-selftest`, run from another folder, as CI calls it | exit 0, 31/31 checks, 8 previews |


### Session of 15 December 2026, later (D-51, F-gui2): previews, Export in the sidebar, drops on kit pads

Branch `integration-work/F-gui2`, from the integration head `0f3a3656` (migrations up to 14), as the lead asked
at 05:20 UTC. The screens follow F's proposed designs, which are not yet approved. Where an owner question is
open, they use F's recommended answer, marked provisional (`docs/parallel/owner-questions/F.md`).

**Delivered**
- **Previews (screen 04), to F's proposed design, provisional (F-8, F-9).**
  - **`ExportService::preview`.** Shows one file of the plan as the export will write it.
    - A copy is its own source file: nothing is made.
    - A conversion or a virtual sample is rendered by the export's own `renderToCache` into the render cache
      (C6), pinned for an owner. The export then reuses that render: no second render, and exactly the
      previewed bytes are written.
    - The source and the result are decoded by C1 for the A/B comparison, at most 120 s each.
  - **Who owns the pins.**
    - Exporting a pack project: the project's node uuid (`PreparedExport::packProjectUuid`). Its previews stay
      kept for the project.
    - Anything else: the sheet's own `session-<uuid>`. Released when the sheet closes, and released at the
      next start (`ExportService::open`) if the app stopped first.
  - **Level match** (F-8, recommended (a)). "As exported" plays with a gain of 20 log10(RMS of the source /
    RMS of the result), limited to ±24 dB. The gain is shown, and a "Level match / Off" switch turns it off.
  - **A/B.** Source and As exported switch while playing, from the same place (start frame, hook below).
  - **Make all previews** renders the rest on a worker without decoding. **Release previews** releases the
    pins; the files stay in the cache until it needs the space. The page shows how many previews are made and
    how many bytes are kept.
  - The export sheet's Previews button opens the page; before, it was unavailable.
- **Export… in the sidebar's right-click menus.**
  - Covered: folders, collections, pack and song projects, and smart folders (not groups), plus a library's
    folders (a one-item menu).
  - It opens the export sheet for that scope.
  - The menu code is A's (`Panels.cpp`), not B's, so the hook is in A's file (below).
- **Samples dropped on kit pads.**
  - Files dragged from the browser or the Finder onto a pad become its layers, and the pad under the drag is
    outlined.
  - Files outside every registered library are refused, and the kit builder says so: a kit refers to the
    catalogue's samples, never to loose files.
  - `KitBuilderSheet::removeLayer` (the Remove layer button's action) is now public, for the self-test.
- **Not built.**
  - The pack details, naming-template and variations editor: D-03 approved no design for it, and F's
    proposals do not cover it. It is owner question F-13.
  - Mono conversion: still unavailable until Stream C validates `tg.channels/1`.

**Hooks in other streams' files** (minimal, each marked in the code)
- `app/gui/AppModel.h` (A): `playEditorClip (clip, loop, startFrame = 0)` passes a start frame to the
  engine's existing `AuditionEngine::play` (the A/B switch).
- `app/gui/Panels.h/.cpp` (A): `Sidebar::onExportNode` and `Sidebar::onExportLibraryFolder`. Each adds one
  "Export…" menu item, only when it is set.
- `app/Main.cpp` (A): the two callbacks are wired to `showExport`; the export self-test's new steps; the "What
  works" text.

**One expectation of the export self-test moved, and is stricter.** Before, the export itself rendered the
virtual sample, and the self-test checked `renders >= 1`. Now the self-test previews that file first, so the
render is checked at the preview step: made now, a cache entry, the file present, and the level match. The export
is then checked to render nothing (`renders == 0`, reused from the render cache), and its read-back checks are
unchanged.

**Tests** (development workspace: Linux x86-64, GCC 13, RelWithDebInfo; built and run only with the lead's
`svbuild.sh`, `svtest.sh` and `svrun.sh`)

| Commit | Command | Result |
|---|---|---|
| `8eac6450` | `svbuild.sh <F> gui` | failed: the preview member `current` clashed with the sheet's page member; fixed in `8a9b5d2b` (nothing was tested on the broken tree) |
| `ebdbb516` | `svtest.sh <F> gui` (the whole suite) | 648 tests: 642 passed, 3 failed (the 3 intended: key/0.3.0, the editor S-5 harness, ai_dsp_port_validation_report), 3 skipped. F's tests: `export:` 115, 113 passed, 2 skipped (the read-only case as root; no small volume); `integration:` 14 of 14 passed |
| `ebdbb516` | `F-scripts/selftests.sh` (fresh showcase libraries, Xvfb) | `--export-selftest` 40/40 (was 31), `--editor-selftest` 60/60, `--integration-selftest` 88/88 |
| `e0d8a506` | `svtest.sh <F> gui -R "^export: \|^integration: "` | 130 tests: 128 passed, 0 failed, 2 skipped (the read-only case as root; no small volume); the 15 integration tests include the 3 preview tests |
| `e0d8a506` | `--export-selftest` again (level-match line, the kit-drop preview) | 40 of 40 checks, exit 0; 11 previews |
| `e0d8a506`, `tsan` build (libraries) | `svtest.sh <F> tsan -R "export in the app\|^export: export validation\|^export: rendering\|^export: render cache\|^export: previews\|export end to end"` | 28 tests: 28 passed, **0 ThreadSanitizer warnings**; started with 14 GB free, deleted afterwards (lead's disk rule). The app itself was not run under TSan |
| `3c576048` (`origin/integration/2026-12-14` at `0d4aeed0` merged, 21 December; no conflicts) | `svtest.sh <F> gui` (the whole suite); `F-scripts/selftests.sh` | 655 tests: 649 passed, 3 failed (the 3 intended), 3 skipped; `export:` 113 passed, 2 skipped; `integration:` 15 of 15. `--export-selftest` 40/40, `--editor-selftest` 60/60, `--integration-selftest` 88/88 (it includes A's check that every menu item has its own ID) |

New checks of `--export-selftest`:
- **Previews.**
  - The virtual sample is rendered through C4 into the render cache, with a cache entry and its file.
  - The level match is 6.000 dB for the render made 6 dB quieter (expected 6.000, limit ±0.05).
  - As exported plays (B), and switching to the source (A) keeps playing.
  - The export renders nothing: it reuses the preview.
- **Kit pads.** A library sample dropped on pad 10 becomes its layer. A file outside every library is refused,
  with the reason. Remove layer takes the dropped sample off again.
- **Sidebar.** Right-click > Export… on the showcase's pack project opens a planned export sheet for that
  node, with the project's uuid as the previews' owner.

New integration tests (`tests/integration/export-contracts/test_export_service.cpp`):
- **Previews of a selection.**
  - A copy is its source and gets no gain.
  - A render is made once and pinned, and a second request is served from the store.
  - The level match is +6.00 dB for -6 dB of gain (within ±0.05).
  - The export renders 0 and writes the previewed bytes (SHA-256).
  - Release frees the pin, and the file stays.
- **Previews of a pack project** stay kept for the project after a restart, while a session's are released. An
  out-of-range item and an empty owner are refused.
- **On four workers at once.** Previews asked for together while another thread reads the counts render
  exactly once, give one file, and never show more than one entry.

### Session of 22 December 2026 (D-51, F-gui3): the pack builder's model, read-back per profile, previews under TSan

Branch `integration-work/F-gui3`, from `origin/integration-work/F-gui2` at `fce586ac`, as the lead asked. Nothing
here is device-verified: every shipped profile stays a draft with compatibility "untested", and MPC programs stay
marked "hardware compatibility unverified".

**Delivered**
- **The pack builder's model, behind no screen** (`sv/export/PackBuilder.h`; D-51 §2). The screens are proposals
  until the owner approves them (F-13).
  - **Pack details (`pack-details/1.0`).** The pack's metadata and naming template as one document.
    - `checkPackDetails` reports, per field: a control character, text that is not UTF-8, a field over its
      length, a version that is not one to three numbers, a template that does not parse (errors); an empty
      name and a short name the target would change (warnings).
    - Canonical JSON out and back. Reading refuses another format and any missing or mistyped member.
    - Nothing stores the details yet: that needs a place in the library database (the lead's schema).
  - **Naming-template editing.** `templateTokens` lists every token of `naming-template/1.0` with its meaning
    and an example. `previewNames` gives the names a template writes for a target's name rules, with the
    missing values, what the rules changed, whether each fits, and how many other names clash with it. The
    planner still decides the names an export writes.
  - **Pitched variations (`pack-variations/1.0`).** `planVariations` turns one source sound into the notes to
    make (every note in a range, a scale, or picked notes) and names each from a template. It refuses what it
    cannot make, never trims it: more than 48 semitones from the source (the recipe's own limit), more than
    128 variations, two variations with one name. `variationRecipe` (in `ExportService.h`, which has the
    recipe model) gives each variation's recipe, checked by the recipe's own validation.
- **Every shipped profile read back against its documented rules** (the lead's item 2).
  - The reader is `tests/streams/export/profile_readback.py`: Python only, no code shared with `sv_export`.
  - Its 34 rules, the source of each and the status of that knowledge are in
    `docs/research/export/FORMAT-RULES.md`; a test checks that the document lists every rule with its status.
  - One integration test per profile, on a real export by the app's service with Stream C's renderer. The test
    names say "FORMAT KNOWLEDGE UNVERIFIED" or "HARDWARE COMPATIBILITY UNVERIFIED" wherever that is so, and each
    test checks that its profile says draft, untested, and has no verified fact.
  - A ninth test fails when a profile is added without a read-back test.
  - **One difference from a device fact, found and reported, not hidden.** For the Polyend Tracker profile a
    stereo source is written in stereo, while the profile's fact `audio.channels` (to-verify) lists mono only.
    Mono conversion waits for Stream C's `tg.channels/1`. Pack QA already warns about that file; the test
    expects exactly this mismatch and checks the warning.
- **The previews page's service calls under ThreadSanitizer** (the lead's item 3).
  - A library-level test makes the calls the sheet makes, on worker threads and a "message" thread at once: the
    play buttons, the level-match switch asking again, Make all previews, the counts, Release, and closing
    while renders run. It is in the integration test program, which the CI TSan job builds.
  - **A defect it was written for, fixed.** A render still running when the sheet closed pinned its result
    after the sheet had released its pins, and the pin stayed until the next start. `ExportService::
    endPreviewSession` now ends the sheet's owner: a late render is refused (cancelled) and leaves no pin.
    `ExportSheet::close` calls it.
- **Design proposals for F-13**: `design/export/07-pack-details-names.html` and `08-variations.html`, rendered
  into `docs/parallel/owner-questions/F/proposal-07-*.png` and `proposal-08-*.png`. Text is 16 px or larger.
  Not built.

**Tests** (development workspace: Linux x86-64, GCC 13, RelWithDebInfo; the lead's `svbuild.sh`, `svtest.sh`,
`svrun.sh` only)

| Commit | Command | Result |
|---|---|---|
| `e46bfc6a` | `svbuild.sh <F> gui` | failed: a test file lacked an include (`RecipeIO.h`); fixed in `6988994a`; nothing was tested on that tree |
| `6988994a` | `svtest.sh <F> gui` (the whole suite) | 673 tests: 667 passed, 3 failed (the 3 intended: key/0.3.0, the editor S-5 harness, ai_dsp_port_validation_report), 3 skipped. F's tests: `export:` 121, 119 passed, 2 skipped (the read-only case as root; no small volume); `integration:` 27 of 27 passed, with the 10 profile read-back tests, the variations test and the sheet test |
| `6988994a` | `F-scripts/selftests.sh` (fresh showcase libraries, Xvfb) | `--export-selftest` 40/40, `--editor-selftest` 60/60, `--integration-selftest` 88/88 |
| `6988994a`, `tsan` build (libraries) | `svtest.sh <F> tsan -R "export in the app\|^export: export validation\|^export: rendering\|^export: render cache\|^export: previews\|export end to end"` | 29 tests: 29 passed, **0 ThreadSanitizer warnings**, including the sheet test. Started with 18 GB free (F's gui build was deleted first to make room); the TSan build was deleted afterwards. The app itself was not run under TSan |

- The profile read-back tests ran with the configured Python; none was skipped.
- F's local gui build was deleted for the TSan run and not rebuilt.

### Session of 22 December 2026, later (F-gui4): names the destination does not take

Branch `integration-work/F-gui4`, from `origin/integration/2026-12-14` at `b04b31bd`. Integration run 50951330923
failed four profile read-back tests on Windows (generic-folder, sfz, decent-sampler, ableton-push-3) at
`REQUIRE (outcome.report.state == completed)`, with the job `failed` and no error printed.

**Cause (inferred; the log did not hold the job's error, and no Windows machine was available).**
- The four failing profiles are exactly the four whose export block uses APFS name rules; the five that passed
  use exFAT or FAT32 rules.
- The tests' pack is named with `?`, its folders with `*` and a trailing dot. APFS rules keep those; Windows
  refuses or changes them.
- So the export was planned with names the destination's file system does not take, started, and failed when it
  created them.

**This is a defect in the export, not only in the test.** Since the first folder exporter (`0548a374`, 1
December), a plan made with rules more permissive than the destination's own file system was started and then
failed part-way. It affects any Unicode-rules export (generic folder, SFZ, Decent Sampler, Push) whose pack,
folder, virtual sample or collection name holds `" * : < > ? \ |` or ends in a dot or space, written on Windows
or onto an exFAT or FAT32 card. Source file names cannot hold those characters there, but names typed in the app
can.

**Fix (`8d8ce959`).** The pre-flight now asks the destination: for each such feature the plan's names have, a probe
file `.sv-name-probe-<uuid>...` is created in the destination folder (never inside a library), checked and
removed. A destination that refuses or changes one refuses the export before anything is written, with error
`name_not_accepted`, the names, and what to do (plan with the destination's file system, or rename). Plain
names are not probed. Windows device names (CON, NUL ...) are not probed.

**Tests**
- `tests/streams/export/test_destination_names.cpp` (4 tests): through an emulation of Windows names
  (`Faults::windowsNames`) on every platform, and on the real file system whichever kind it is.
- The profile read-back tests now print the job's state and error, and, when the destination refuses the
  profile's names, plan again with NTFS rules and read that export back. No test is skipped or weakened.
- At `8d8ce959` (Linux): the whole gui suite, 700 tests: 693 passed, 4 failed, 3 skipped. The failures are the 3
  intended ones and Stream C's `editor: S-5 harness FINDING (H1)`, which also failed in run 50951330923 and is
  not F's. F's tests: `export:` 125, 123 passed, 2 skipped; `integration:` 27 of 27. App self-tests: export
  40/40, editor 60/60, integration 95/95.
- **Not verified:** anything on Windows or on a real exFAT or FAT32 volume. The cause is inferred as above; the
  next Windows run prints the job's error if the export still fails.

### Session of 22 December 2026, later (F-gui5): a test path built from a narrow string

Run 50962910116 on Windows confirmed the F-gui4 cause (the probe refused the names; three of the four tests pass
after planning again with NTFS rules). The Push test still failed at one check of its own: it looked for the
manifest beside the pack with `app.out / (std::string)`. On Windows a narrow string joined to a path is read in
the ANSI code page, and the pack's name has an "ä", so the check looked for another name. The read-back itself
(`MAN-PLACE`) had found the file.

- **A test defect.** Fixed in `6329a85a`: the path is built with `utf8ToPath`, and the test also checks that the
  pack's name survives the round trip. The export self-test's OUTDIR argument is built the same way now.
- **Product code searched for the same pattern** (a path built from a UTF-8 `std::string` without the helper):
  `modules/sv_export/src`, `modules/sv_export/include` and `app/gui/ExportSheets.cpp`. None found: every
  name joined to a path goes through `utf8ToPath`; the other joins are path-to-path or ASCII constants
  (`manifestFileName`, `stagingMarkerName`, the render store's hexadecimal ids).
- At `6329a85a` (Linux): F's tests, 152: 150 passed, 2 skipped (the read-only case as root; no small volume);
  `--export-selftest` 40/40. **Not verified:** Windows.

### Session of 22 December 2026, D-52 and D-53: Stream 3 (Product, Export and Beta Integration)

Branch `integration-work/F-d52`, from `origin/integration/2026-12-14` at `e392b525`. The owner's direction D-53
made the former Stream F "Stream 3". The lead's list of 08:57 UTC, priority 1 first. Every result is
implementation-reported; the reviewer's package is `docs/parallel/review-04/stream-3.md`.

**Done (P1)**
1. **Export failure safety.** A matrix of failure points as folder and ZIP, manifest inside and beside; a separate
   program ends itself at every file an export creates; the app's service records a failed and a stopped job.
   Fixed: an export none of whose files could be written wrote a manifest-only pack and was reported completed
   with errors; the report page told a failed export "Read back: 0 problems".
2. **Source files unchanged.** A guard on every library fixture and on the integration library; the self-test
   checks the hashes after previews, kit drops and a failed export.
3. **Labels.** One source for every label; SFZ and Decent Sampler are now labelled too ("untested in a player");
   the service refuses mono; tests fail when a label is missing or a text claims mono.
4. **Beta documents** in `docs/beta/0.2.0-test-1/`: migration and recovery, the owner's checklist, known
   limitations.
5. **GUI and workflow consistency pass**: `docs/beta/0.2.0-test-1/GUI-CONSISTENCY.md`.

**Done (P2, in part)**
- The search for narrow-string paths across the whole tree: `docs/parallel/review-04/stream-3-appendix-narrow-paths.md`.
- The workflow review is in the stream's report to the lead (a proposal; no workflow file was changed).

**Not done**
- P2: the macOS / FAT32 / exFAT matrix, and the further Windows-name cases (combining marks, emoji, right-to-left
  names, device names, long non-ASCII paths).
- P3 (deferred by the lead): hardware acceptance procedures for MPC Live 3, Polyend Tracker, Ableton Push 3 and
  Dirtywave M8.
- The pack builder's screens (F-13) and storing pack details (a schema change).

**Results** at `8edd60a9`: the whole gui suite 717 tests, 710 passed, 4 failed (the four intended gating failures),
3 skipped; Stream 3's tests `export:` 127 passed and 2 skipped, `integration:` 31 of 31; app self-tests export
47/47, editor 60/60, integration 103/103. No sanitizer build (no threading changed).

**Follow-up of 22 December, 10:10 UTC** (the lead's two items; `5adeae08`)

Fixes outside Stream 3's own files, by former owner:

| Former owner | File | What | Check |
|---|---|---|---|
| C (editor) | `modules/sv_editor/gui/EditorWindowA.cpp`, `.h` | The "Into collection" field's text is fitted to its box: 16 px, stepped down by half pixels to 14 px until it fits. "Not connected to collections yet" was cut at 16 px. The editor is not a screenshot baseline | the editor self-test: `collectionTextFits()` |

Left for Stream 1 (its files are being edited): nothing from the list was a plain defect in `AppModel.*`,
`Panels.*`, `MainComponent.*` or the organisation files. The two "Phase 3" sentences are owner item 32 and were
not touched. The other items of `GUI-CONSISTENCY.md` section 2 need a choice (wording, button height, title
style), not a fix.

In Stream 3's files:
- **The marker-less staging folder.** The start-up clean-up now removes a `.sv-export-<uuid>` folder that is
  empty or holds only an empty marker file, unless its job is running. A folder that holds anything else is left,
  as before. Tests: `test_staging.cpp` (six look-alikes), and the crash test now expects the folder gone when the
  process ended at the marker.
- **Windows device names.** `CON`, `PRN`, `AUX`, `NUL`, `COM1` to `COM9`, `LPT1` to `LPT9` (alone or before a first
  dot) are refused in the pre-flight by rule on a system that refuses them (Windows), never probed. Test:
  `test_destination_names.cpp`, through the Windows-names emulation.

Results at `5adeae08` (one rebuild, 258 s): Stream 3's tests 162, 160 passed, 2 skipped (the read-only case as root;
no small volume); app self-tests export 47/47, editor 61/61 (was 60), integration 103/103. The whole suite was not
run again. Not run on Windows.
