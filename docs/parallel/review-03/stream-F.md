# Stream F: export — evidence for Parallel Development Independent Review 03

## Identity

- **Branch:** `phase-6/export`.
- **Head (14 December 2026, afternoon):** code commit `4572139`. It is the last of three commits that
  carry out the lead's decisions after the integration tests:
  - `491cc14` render cache subjects;
  - `257eae9` ADR-0030 two-step rendering;
  - `4572139` `sv_export_db`: the catalogue and the cache mirror.

  Earlier on the same day:
  - `5b56e39` the schema test, proposed or built in;
  - `6cbfe3c` the two test defects of `7e3a134`;
  - the merge `515c341`, which changes no file.

  See "Session of 14 December 2026" at the end. The product code changed in the three commits above; it
  had been unchanged since `800d366`.
- **Earlier reviewed code commit:** `800d366`. The commits after it, up to `7e3a134`, added only kits,
  mockups and documents:
  - `72471bd` P-6 and MC kits (test tool and procedures);
  - `15ebac4` export GUI mockups;
  - this file's update (`7e3a134`).
- **Merged into it:** `develop` at `84ceed0` (merge `515c341`, which restores the merge `900a898`; see the session section: C1 `pcm-access/1.2`, C2 `embedding/1.2`,
  PR #11's small volume in Linux CI). Before that, `develop` at `5d22f6b` (Review 02, D-35, E-115;
  method versions for profiles 0.2, pack-qa/0.2 and kit/0.1).
- **Earlier version of this file:** written at `6155631` (pushed as `045f53d`). The work done since then
  is listed under "Since the first version of this file" below.
- **Pull request:** #8 (draft) into `develop`. No merge into `develop` or `main` by the stream. The stable
  beta is not touched.
- **Repositories not modified:** Paula's Revenge and DSP-Lab.

## Source paths

| What | Path |
|---|---|
| Export engine: names, planner, exporter, ZIP, staging, profiles, programs, persistence | `modules/sv_export/` (`include/sv/export/*.h`, `src/*.cpp`) |
| Render store, contract C6 | `modules/sv_export/src/RenderCache.cpp`, `include/sv/export/RenderCache.h` |
| Rendering through C4 | `modules/sv_export/src/Rendering.cpp`, `include/sv/export/Rendering.h` |
| Pack QA (F-21) | `modules/sv_export/src/PackQa.cpp`, `include/sv/export/PackQa.h` |
| Kit builder (F-20) | `modules/sv_export/src/Kit.cpp`, `include/sv/export/Kit.h` |
| Previews (F-22) | `modules/sv_export/src/Preview.cpp`, `include/sv/export/Preview.h`; the shared C4/C6 path `renderToCache` in `Rendering.cpp` |
| Manifest schema | `modules/sv_export/schema/export-manifest.schema.json` |
| Device and format profiles | `schema/export-profiles/*.json` and `export-profile.schema.json` |
| Proposed schema (migration 12) | `schema/proposed/F-render-cache.sql` |
| C++ tests | `tests/streams/export/*.cpp` and `*.h`, registered by `tests/streams/export.cmake` |
| Independent validator and Python tests | `prototypes/export/validate_export.py`, `prototypes/export/test_*.py` |
| Architecture and decisions | `docs/research/export/ARCHITECTURE.md`; ADR-0024 to ADR-0027 in `docs/adr/` |
| Verification kits | `docs/research/export/verification/`; generator `tests/streams/export/make_test_pack.cpp` (`sv_export_testpack`) |
| Status | `docs/streams/F-export.md` |

## Current CI

- **14 December 2026, at `515c341`:** every job passed. "Build and test" 49189425402 ran on Windows,
  macOS arm64, macOS TSan, Linux sanitizers and Linux GUI. "Stream checks" 49189421886 and "Phase 0
  checks" 49189425417 passed too. I read these logs myself, filtered; details are in the session
  section.
- **2 December, at `7e3a134`:** run 46882559631 failed on Windows (build) and on macOS arm64 and TSan
  (one test each). These were two test defects, fixed in `6cbfe3c`.

The earlier results below are the lead's summaries; I did not read those logs myself.
- **Run 46836604776, at `e9515ab`.** Attempt 1 failed only SV-R26 on hosted macOS arm64, a KI-66 timing
  flake in Phase 1 code. Attempt 2 passed every job.
- **`045f53d`** (the first version of this file): green on every job (Phase 0, Build and test, Stream
  checks).
- **`54d2900`** (head `800d366` plus this file) and **`72471bd`** (P-6 and MC kits): pushed by the lead.
  PR #8's full matrix was running on them, including the first macOS run of the hdiutil disk-image path
  of the real disk-full test. Their results were not known to me when this was written.
- **`15ebac4`** (the mockups): pushed by me under the lead's new rule (each stream pushes its
  own branch). No CI result is known to me yet.
- **Linux CI.** It runs the real-volume test once the lead's PR #11 (a 4 MB tmpfs on the Linux sanitizer
  job) is merged and develop is merged here.

## Tests at `800d366` (development sandbox: Linux x86-64, GCC, 2 cores, run as root unless stated)

The 4 MB tmpfs volume was mounted with `mount -t tmpfs -o size=4m tmpfs /tmp/f-export-gen/small`, which is
permitted in the sandbox.

| Run | Command | Result |
|---|---|---|
| Release with debug info | `tools/dev/locked-build.sh ctest --test-dir build/local -R "^export: " -j2` | 103 tests (101 Catch2 + 2 Python): 0 failed, 2 skipped (the read-only case as root; the real-volume case without `SV_TEST_SMALL_VOLUME`) |
| Real small volume | `SV_TEST_SMALL_VOLUME=/tmp/f-export-gen/small tools/dev/locked-build.sh ctest --test-dir build/local -R "real volume"` | 1 test, passed |
| Unprivileged, with the volume | `setpriv --reuid=65534 ... SV_TEST_SMALL_VOLUME=... build/local/tests/sv_tests_export "[export]"` | 101 test cases, all passed (80,318 assertions) |
| ASan + UBSan, with the volume | `SV_TEST_SMALL_VOLUME=... UBSAN_OPTIONS=halt_on_error=1 build/asan/tests/sv_tests_export "[export]"` | 101 cases: 100 passed, 1 skipped (root); no sanitizer report |
| TSan, with the volume | `SV_TEST_SMALL_VOLUME=... TSAN_OPTIONS=halt_on_error=1 build/tsan/tests/sv_tests_export "[export]"` | 101 cases: 100 passed, 1 skipped (root); no report |
| Python 3.13.18 | `python3.13 -I -m unittest discover -s prototypes/export -p "test_*.py"` | 29 tests OK |
| Python 3.12.3 | same, with `python3.12` | 29 tests OK, 3 skipped (no jsonschema, reason printed) |
| Verification kits | `sv_export_testpack <dir>` with `akai-mpc-standalone`, `polyend-tracker`, `dirtywave-m8`, `ableton-push-3`, `roland-p-6` and `roland-mc-707-mc-101` (the last two at `72471bd`) | 46 files each, folder and ZIP; `validate_export.py` passed every one |
| Mockups | `design/export/tools/render.sh` (headless Chrome 1600 × 1000 at 2x) | 6 pages rendered, each reporting 14 px as its smallest text. A planted 12 px text made the check fail. |

**Mutation checks** made since Review 02 (each failed the tests, then the code was restored):
- the program path-length checks removed, in the pre-flight and at write time;
- a kit without the duplicate-note check, and with failed items kept in the program;
- previews pinned for an export job instead of the pack project;
- a failed case probe passing silently, with the per-item codes dropped;
- an off-by-one path limit, with no counting of the replaced export;
- a predicted render key that ignores dither;
- the Polyend profile with its manifest inside and channels 1;
- disabled mixed-rate and not-measured findings.

## Failures, exclusions and skips

- **Failures.** At `7e3a134` (run 46882559631), two real defects were found in new tests: the Windows
  build of `test_real_disk_full.cpp`, and the macOS previews path check. Both were fixed in `6cbfe3c`
  (see the session section). Apart from those, there are none in Stream F's tests, locally or in the CI
  runs above. The earlier CI failure, SV-R26 on macOS, is Phase 1 code.
- **Skips.**
  - "folder export: a real read-only destination is refused": skipped as root (chmod cannot deny root)
    and on Windows (POSIX permissions only). It runs unprivileged on Linux, and on macOS CI. The refusal
    is covered on every platform by injection.
  - Python: the JSON-schema tests skip when `jsonschema` is absent, and print the reason. CMake marks the
    JSON-schema ctest as Skipped (exit 77), never Passed.
  - The rendering tests' independent validation reports SKIP if no Python was found at configure time.
    One was found in every run above.
  - "disk full on a real volume" is skipped without `SV_TEST_SMALL_VOLUME`, on Linux and Windows, and
    prints the reason. On macOS it makes and attaches its own 20 MB disk image with hdiutil, so macOS CI
    runs it; if hdiutil fails, the test fails rather than skips. In the sandbox it ran on a 4 MB tmpfs.
- **Exclusions.** None: no export test is excluded from ctest on any platform. The macOS TSan job's three
  exclusions are Phase 1 timing tests.
- **Not tested at all.**
  - Real hardware: no device fact is verified.
  - Stream C's real renderer (FileRenderer), which is not on `develop`.
  - A real full disk on Windows: there the test needs a volume prepared outside the test. Linux CI has
    had one since PR #11 (a 4 MB tmpfs); the test ran and passed there on 14 December (run 49189425402).

## Contract and format versions

| Contract or format | Version | Role in Stream F |
|---|---|---|
| C1 PCM access | `pcm-access/1.2` (since `900a898`) | consumer: hashes, sources for rendering (`PcmReader`). 1.2's new `decoder` field is not used by export. |
| C3 collections | `collections/1.1` | consumer: tree and items. The new `count()` and paged `items()` are not used. |
| C4 render | `render/1.2` | consumer: `keyFor` and `conversionKeyFor` before every lookup; `render` and `convert` |
| C6 render cache | `render-cache/1.0` | provider (`sv_export::RenderCache`) |
| Export manifest | `export-manifest/1.1` (E-107), JSON Schema 2020-12 | written with every export |
| Naming template | `naming-template/1.0` | |
| Render-store index | `render-cache-index/2` | |
| Staging marker | `sv-export-staging/1` | |
| Job settings and report | `export-settings/1`, `export-report/1` | |
| Profiles | `export-profile/1.0`; device profiles 0.2 (the manifest moved beside the pack), format and generic profiles 0.1 | |
| Programs | `program-sfz/0.1`, `program-dspreset/0.1` | |
| Pack QA | `pack-qa/0.2` | |
| Kit model | `kit/0.1` | proposed for the method-version register |

## Migration compatibility

- **No migration of its own.** Stream F changes no table. It writes `export_jobs` and `export_items`,
  which exist since schema 1. Since `4572139`, through the cache mirror (`sv_export_db`), it also writes
  `cache_entries` rows of kinds `preview_render` and `dragout_render` (schema 1) and, where migration 12 is
  present, `cache_pins` rows. No other kind of row is touched. The test inserts the rows into a database migrated by `sv_db` (schema 8
  on this branch), so the real CHECK constraints judge them.
- **Proposed for migration 12** (allocated by the lead, who owns migrations):
  `schema/proposed/F-render-cache.sql`.
  - It adds a `cache_pins` table only, and changes no existing table.
  - The Python test applies it on top of `schema/sonic_vault.sql` and every migration (0002 to 0008)
    and checks its behaviour.
  - Its interaction with migrations 9 to 11 of other streams is not tested in the repository: they are
    not on `develop`. A one-off check on 14 December (in memory, not committed) applied schema 8, then
    the B, D, E and C proposals, then F's. All applied, with integrity ok, 0 foreign-key violations and
    no shared names. Details are in the session section below.
- **Cache kind, decided** (ADR-0028, the lead, proposed 14 December): export renders are
  `preview_render`, held by pins; there is no `export_render`. F's code already conforms: `sv_export`
  writes no `cache_entries` row (C6 keeps its own index), and the schema test pins `preview_render`
  entries and checks that they become evictable when the last pin goes.

## Review 02 items for F: status and evidence

| # | Item | Status | Evidence |
|---|---|---|---|
| 1 | Engine, cache, hardware-profile validation; MPC Live 3 first; no MPC claim | continuing; no claim | Every profile `compatibility.status` is `untested`, guarded by `test_review_02_defaults` (Python). The XPM writer still waits for reference files. |
| 2 | Verification order: Polyend, M8, Push 3, P-6, MC-101/707 | all six kits ready (`93731ba`, `0aed8e7`, `800d366`, `72471bd`) | `verification/*-VERIFICATION.md`; `sv_export_testpack <dir> <profile>`. Every profile stays untested until the owner returns results. |
| 3 | Channels preserved by default; stereo to mono only when explicit or verified | holds; guarded | Every profile has `export.audio.channels` 0. The Python guard refuses any other value unless `audio.channels` is verified. Copies are byte-identical (validator). |
| 4 | Manifests optional; outside device-sensitive folders | done (`cdf2e25`) | The six device profiles write the manifest beside the pack (0.2). The placement can be inside, beside or none. Each device's verification plan checks that the device ignores it. |
| 5 | Mixed rates a warning unless a verified format needs one rate | done (`4fd501d`) | Fact `audio.uniform_sample_rate`: an error only where it is verified. Tested with verified, to-verify and no fact. |
| 6 | Kept renders preserved until owner-authorised deletion | holds | "the kept area (D-10) is never evicted and is cleaned only from a confirmed list". Unindexed kept files are reported, never deleted. |
| 7 | Regression tests for the cases below, with the platform each ran on | done | see the next table |
| 8 | C4 1.2 adoption; precomputed keys match output keys | adopted (`6c7461a`); conformance check added (`35dac6e`) | `checkRenderKeys` over export's golden set (36 renders) with the C4 mock: no mismatch. Stream C's 17 golden renders wait for its FileRenderer. |

**Item 7: tests and where they ran.** "CI" means the lead reported them passing in run 46836604776 (at
`e9515ab`) on Linux ASan/UBSan, macOS arm64, macOS TSan and Windows. On macOS that is apart from the
unrelated SV-R26 failure. "Sandbox" means only my Linux runs.

| Case | Test | Ran on |
|---|---|---|
| Interrupted by a crash | `staging: an interrupted export leaves a marked folder that start-up cleanup removes` | CI, sandbox |
| Interrupted by the user (cancel part-way), folder and ZIP | `an export cancelled part-way leaves nothing behind, folder and ZIP` (`6155631`) | sandbox; CI at `045f53d` (result pending) |
| Replacement rollback | `replace: a failed commit puts the previous export back`; `folder export: an existing target is never overwritten without a fresh confirmation` | CI, sandbox |
| Disk full (injected) and pre-flight space | `folder export: destination failures leave nothing behind`; `ZIP export: destination failures leave no archive and no staging file` | CI, sandbox |
| Disk full on a real volume | `disk full on a real volume: refused by the pre-flight, or failed cleanly while writing` (`e5484ac`) | sandbox (4 MB tmpfs: a real ENOSPC); macOS arm64 and macOS TSan on their own disk image, passed in run 46882559631 (`7e3a134`); Linux CI on PR #11's tmpfs from the next run |
| Unicode collisions (NFC/NFD, case folding) | `planner: NFC and NFD spellings of one name collide`; `collision keys follow the target's case and normalisation rules`; `NFD, NFC and case folding match the Python unicodedata reference`; `Écho`/`écho` in `destination case` | CI, sandbox |
| Case-sensitive and case-insensitive destinations | `destination case: ...` (4 cases: FaultFs emulation everywhere, and the real file system in whichever branch it takes); `pack QA: names that collide on another target` | CI (Windows took the insensitive branch), sandbox (sensitive) |
| Platform path-length limits | `destination paths: ...` (4 cases, at the limit and one over, Windows limits passed explicitly); `render cache: paths it asks a renderer to write fit Windows' MAX_PATH budget` | CI (on Windows the at-limit exports were really written), sandbox |
| Path limits for program files | `destination paths: program files are counted, in the pre-flight and before they are written` (`895df81`) | sandbox only |

## Limitations

- **Devices.** No device fact is verified, and no device compatibility is claimed. The kits wait for the
  owner.
- **Real renderer.** Rendering is tested only with the C4 mock. Stream C's FileRenderer, its `keyFor` and
  its golden set are not on `develop`. `sv_recipe` is not on `develop` either; a test-only recipe type
  stands in for it.
- **Pack-QA content checks.** They need the catalogue's Phase 1 measurements (`ItemInfo.measured`); that
  adapter is an integration task. They have no thresholds until the owner sets them.
- **Windows limits.** The Windows limits (259 for a file, 247 for a folder) come from Microsoft's
  documentation. CI wrote exports at exactly those limits on Windows, but only for files and folders
  created through `std::filesystem`.
- **Case emulation.** FaultFs's case-insensitive emulation folds ASCII only. The product's comparison
  folds fully.
- **Performance.** The figures are sandbox measurements (Review 01), not measured on the reference Mac.
- **Kit builder and previews.** These are the engine and data model only. There is no GUI, because no
  export GUI design is approved. Device kit formats (MPC XPM, Polyend PTI, M8 instruments, Live presets)
  are not written.
- **Extra files outside programs.** Any other extra file (such as the test kits' READ ME) is counted only
  when it is written, not in the pre-flight, unless the caller lists it in `plannedExtraFiles`.

## Independent acceptance criteria

Green CI alone is not acceptance. Each criterion below can be checked by someone other than the stream.

1. **Copies are untouched.** Export a folder of WAV, AIFF and FLAC originals with "keep", then run
   `validate_export.py --source-map` on it. Every copied file is byte-identical to its source, with the
   same metadata chunks, and the readers that ran are listed.
2. **Sources never change.** Hash the library before and after any export, cancel, failure or cleanup;
   the hashes must be equal. Every export test does this. A reviewer can repeat it with `sha256sum`.
3. **Atomicity.** While a large export runs (`sv_export_bench`), cancel it or kill the process. After
   start-up cleanup, nothing is at the target, and no `.sv-export-*` folder that cleanup could not prove
   its own was removed.
4. **Case-insensitive destination.** On macOS's default APFS or on Windows NTFS, export a plan made with
   ext4 rules that holds `Kick` and `KICK`. It must be refused with `name_collision` per item before
   anything is written, and no `.sv-case-probe-*` file may be left.
5. **Path limits.** On Windows, export to a destination where an item's staged path is 259 units (written)
   and 260 units (refused with `path_too_long` before writing).
6. **Render keys.** With Stream C's FileRenderer, run `checkRenderKeys` over its 17 golden renders and the
   export settings. The list of problems must be empty, and a 1.1 renderer must fail every case.
7. **Render store.** Kill the process during a render, reopen the store, and check: no orphan in
   `Renders/`, the index matches the disk, and kept files are untouched.
8. **Devices.** Each device profile becomes `tested-loads` only from the owner's returned procedure
   results, for that profile with no overrides.

## Changes since Review 01 (`307beef`)

- **Contracts.** `sv::Result` and `sv_contracts` are adopted (C1, C3, C6). C4 moved to 1.1 and then 1.2:
  keys come from the renderer, and the stand-in settings hash is removed. Manifest 1.1 has its own schema.
- **Render store.**
  - It now uses digest names and short staging directories, so it stays within Windows MAX_PATH; Windows
    CI confirmed this.
  - A render function that throws now returns an error and no longer leaves its key stuck.
  - The cache tests print every error code.
- **Pack QA (F-21, `pack-qa/0.2`).** Integrity and target checks on plans and written packs. Metadata
  checks, and content checks from Phase 1 measurements with the caller's thresholds; missing data is an
  error. Mixed sample rates follow the Review 02 rule.
- **Pre-flight (E-114).**
  - A case probe of the destination, with per-item `name_collision` refusals before writing; a failed
    probe is `case_probe_failed`.
  - Absolute path lengths, counted with the staging folder and, for a replace, the `replaced/` folder.
- **Windows CI fixes.**
  - Report paths are kept as given and compared resolved.
  - The marker file is closed before cleanup.
  - Python is started without a shell.
  - Pack-QA test fixtures were fixed for Windows names and case.
- **Profiles and kits.** The device profiles moved to 0.2 (manifest beside the pack), with guards for the
  Review 02 defaults. The test-pack generator now takes a profile. Kits exist for the MPC Live 3 and the
  Polyend Tracker.
- **Tests.**
  - 66 C++ test cases at Review 01; 101 now.
  - Python tests: 25 at Review 01; 29 now.
  - New since Review 01: a cancellation test, the key-conformance check, the destination case and path
    tests, the program path test, the real-volume disk-full test, the kit builder tests and the preview
    tests.

## Since the first version of this file (`6155631` → `800d366`)

- **Device verification kits.** Every device in the Review 02 order now has a kit:
  - Dirtywave M8 (`0aed8e7`);
  - Ableton Push 3 (`800d366`);
  - Roland P-6 and MC-101/707 (`72471bd`). For a profile with a name limit, the MC kit keeps names
    longer than that limit, so the device shows how it handles them.
- **Export GUI mockups for approval** (`15ebac4`; no GUI code):
  - six screens in `design/export/`;
  - the package `docs/streams/F-mockup-approval-package.md`, with six proposals beyond the approved
    design and eight open questions with defaults.
- **Program files in the path-length check.** `programPaths` predicts their paths for the pre-flight
  (`plannedExtraFiles`), and every extra file is checked again before it is written (`895df81`).
- **Disk full on a real volume.** The test fills a real small volume and gets a real ENOSPC (`e5484ac`).
- **Previews (F-22).** An engine behind C4/C6, sharing `renderToCache` with export (`3b1f8fd`).
- **Kit builder (F-20).** An engine and data model, written with SFZ or Decent Sampler, with issues for
  everything it cannot do exactly (`d1d90d6`).

## Open questions

**Engineering (lead or reviewer):**
1. Migration 12: integrate `cache_pins` from `schema/proposed/F-render-cache.sql`. The cache kind is
   decided by ADR-0028 (`preview_render`). The schema test checks the built-in 0012 byte for byte
   against the proposal once it exists (rehearsal 2).
2. The catalogue adapter for `ItemInfo.measured` (the `sample_features` columns listed in
   ARCHITECTURE §10).
3. When Stream C's FileRenderer lands: run `checkRenderKeys` over its golden set, and replace the
   test-only recipe type with `sv_recipe`.
4. Device kit formats (MPC XPM, Polyend PTI, M8 instruments, Live presets) for the kit builder: each needs
   reference files and a decision before it is written.
5. ~~Linux CI has no real small volume for the real disk-full test.~~ Done by the lead in PR #11; the
   test ran on it on 14 December. Windows CI still has none.

**Owner (product decisions; appearance and workflow kept apart):**
1. **Device procedures.** Run them in the Review 02 order: MPC Live 3 (and send the XPM reference
   files), Polyend Tracker, Dirtywave M8, Ableton Push 3, Roland P-6, Roland MC-101/707. The XPM writer
   stays blocked until the reference files arrive.
2. **Workflow: deleting kept renders.** How is deletion confirmed in the GUI? A proposal is drawn in
   mockup 06: choose, then confirm the exact list. The engine deletes kept
   renders (D-10) only from an explicit cleanup list (`planKeptCleanup`, then `removeKept`). Review 02
   requires owner-authorised deletion. The open questions are:
   - how the list is shown;
   - what the confirmation step is (for example a list with sizes and a single confirm, or per item);
   - whether renders still pinned by a pack project can be selected.
3. **Pack-QA content thresholds** (engineering values, owner's choice). None is set in code. A check
   whose threshold is unset does not run, and the report says so. The values needed:
   - the true-peak limit, in dBTP;
   - the DC-offset limit (absolute, linear);
   - the leading-silence limit, in ms;
   - the loudness-spread limit across a pack, in LU, over `loudness_max_momentary`.
   Clipping needs no threshold: any clipped run Phase 1 counted is reported.
4. **Export GUI.** Approve, change or reject the six mockups in
   `docs/streams/F-mockup-approval-package.md`, and answer its eight questions. The kit builder and
   previews GUI waits for this; the engines are ready.

## Session of 14 December 2026

Recovery after the handover of 13 December (D-50; HANDOVER-2026-12-13 §2, §4 and §5). The stream did not
run from 3 to 13 December. Nothing was redone, and no test or criterion was changed.

**Recovered.**
- The local head `900a898`: 14 commits after the pushed `7e3a134`, including the merge of `develop` at
  `84ceed0`.
- The three uncommitted files of `handover/2026-12-13/F` (`7297847`):
  - the two test fixes;
  - the owner-facing verification index.

**Defects of `7e3a134`** (PR #8 run 46882559631, read with `gh run view --log-failed`, filtered):

| Job | Failure | Cause | Fix (`6cbfe3c`, tests only) |
|---|---|---|---|
| Windows x64 | build: MSVC C2664 at `test_real_disk_full.cpp(23)` | `fopen (path.c_str())`: `wchar_t*` on Windows | the filler writes through `std::ofstream` opened with the path |
| macOS arm64 (1 of 281 failed) and macOS TSan (1 of 278 failed) | `previews: copies are their source ...`, `test_rendering.cpp:605` | the cache records files under its resolved folder (`/private/var`); the test compared them by string prefix with `/var` | both sides resolved; the preview's path relative to the cache folder must not leave it |

In the same run, both macOS jobs ran the real disk-full test on their own disk image, and it passed.
The Linux jobs passed.

**Tested** (Linux x86-64, GCC, RelWithDebInfo libraries build, system SQLite 3.45, as root; built and
run with the lead's `svbuild.sh` and `svtest.sh`):
| Tree | Command | Result |
|---|---|---|
| `4c287b7` = `6cbfe3c` (tree `81621bd`) | `svtest.sh <F> libs -R "^export: "` | 103 tests (101 Catch2 + 2 Python): 101 passed, 0 failed, 2 skipped (the read-only case as root; the real-volume case without a volume) |
| same | the same, with a real 4 MB tmpfs as `SV_TEST_SMALL_VOLUME`, and `TMPDIR` reached through a link (the macOS `/var` case, emulated) | 103 tests: 102 passed, 0 failed, 1 skipped (root). The real-volume test, which runs the changed filler, passed; so did the previews test. Only the fixed check was run under the link, not the old one. |
| same | `svtest.sh <F> libs` (every test in the build), with the tmpfs | 274 tests: 273 passed, 0 failed, 1 skipped (root) |

Not run locally this session: the ASan and TSan builds, which CI runs, and the unprivileged run.

**Schema (migration 12).**
- `schema/proposed/F-render-cache.sql` is kept current (`82fd2cd`, header comment only): it applies on
  schema 8.
- The request to the lead is unchanged. It is in the open questions above and in `docs/streams/F-export.md`.
- Chain check, not committed (Python sqlite3 3.53.1, in memory):
  - schema 8, then the proposals of B, D, E and C, from their pushed heads (`18abd0f`, `1e3d80d`,
    `f71b8a3`, `46b276d`) and again from their handover branches, then F's;
  - every step applied, with integrity ok, 0 foreign-key violations and no shared object names.

**Render-key conformance (acceptance criterion 6).**
- F's side is ready: `RenderKeyConformance.h` is provider-neutral and header-only.
- The C4 and C6 contracts are identical on F, C and `develop`.
- C's `FileRenderer` at `46b276d` implements both key methods and names files as C4 requires. This was
  read in the source, not run.
- The run needs C's `FileRenderer` and `sv_recipe` in one build: the rehearsal or the integration
  branch, the lead's step.

**Pushed and CI.**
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

**Integration tests for the lead (D-48; INTEGRATION-TESTS.md "Export" and "Contracts").**
- Written on `integration-work/F` (`5e33bdd` tests, `ac0dbdf` results) and merged by the lead into
  `integration/2026-12-14` (`2f4302c`).
- Results: `docs/parallel/integration/EXPORT-CONTRACTS-2026-12-14.md` on that branch.
- **Export end to end:** a pack project from B's collections, rendered by C's `FileRenderer` through
  F's cache, written by F's exporter, checked by F's validator.
  - Passed (391 assertions), on a fresh library and on the released schema 7 library migrated to 12.
  - Every file and folder of the library hashed identically before and after (INV-01).
- **C1, C2, C3, C4, C6 and C7 against their real providers:** passed. The guarantees that cannot run
  against a real provider are listed there, with reasons.
- **One real defect (test 397):** a virtual sample of a 48 kHz source could not be exported to a
  44.1 kHz target. ADR-0030 fixes it (below).
- The lead fixed a clang and MSVC narrowing error in one of those tests on the integration branch
  (`a7928ec`).

**The lead's decisions after them, carried out on this branch.**

| Decision | Commit | Tests |
|---|---|---|
| ADR-0030: a virtual sample at another rate is rendered with `render()` at its own rate in 32-bit float, with no dither or word-length reduction, then through `convert()` for rate, word length and dither (dither last); both are C6 entries pinned for the job | `257eae9` | a C4 mock that, like C's renderer, refuses a rate change in `render()`: the 48 kHz virtual sample exports, both steps' settings are checked, the validator passes, a second export renders nothing. Mutation: with the two-step path off, `unsupported_settings` |
| Render cache subjects: what each entry was rendered for, journaled and in the snapshot (optional fields of `render-cache-index/2`) | `491cc14` | kept across journal replay and the snapshot; the first subject is kept; `not_found` and `invalid_argument`. Mutation: an unjournaled subject is lost on reopen |
| The cache index mapped onto `cache_entries` and `cache_pins`: the index is the authority, the mirror is one transaction, ADR-0028 kinds | `4572139` | on a library scanned by Phase 1, without `cache_pins` and with it: owners from subjects and keys, pins per owner, flags, release, eviction, unrelated rows untouched. Mutation: without the pin inserts, the test fails |
| The catalogue adapter in `sv_export` (separate target `sv_export_db`) | `4572139` | originals and virtual samples described from the database; hashes equal the C1 reader's |

**Runs for this increment** (Linux, GCC unless stated, at `4572139`):

| Run | Result |
|---|---|
| `svtest.sh <F> libs -R '^export: '` | 107 tests: 105 passed, 0 failed, 2 skipped (read-only case as root; no small volume) |
| `svtest.sh <F> libs` (every test) | 278 tests: 276 passed, 0 failed, 2 skipped (the same) |
| `svbuild.sh <F> clang` (clang 18; the lead's check for narrowing), then `-R '^export: '` | build OK; 107 tests: 105 passed, 0 failed, 2 skipped |
| Mutation checks (three mutations in one build, then restored and rebuilt) | the three new tests each failed for the intended reason |
| C's real `FileRenderer`: a scratch merge of this branch into the integration head `a7928ec` (local branch `integration-work/F-adr30` in `/home/claude/sv-wt/int-F`, **not pushed**), `-R '^(integration|export): '` | 115 tests: 113 passed, 0 failed, 2 skipped. **Test 397 (the 48 kHz case) passes**, and so does the mirror test with migration 12 built in |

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

**Open defects.** None known in Stream F's code or tests. Test 397's defect is fixed (ADR-0030) and
confirmed with C's real renderer in a local scratch merge. The duplicated history above is a record
defect only (low): it has no effect on content or on merging.

**Blocked on the owner.**
- The XPM writer: the MPC Live 3 procedure and its reference files.
- The export GUI: the six screens and eight questions of 2 December.

**Next.**
- The render-key conformance run with C's `FileRenderer`: done by the lead (`fb9f153`), and passed.
- `sv_recipe` replacing the test-only recipe type, once it is on `develop`.
- Pack-QA measurements (`ItemInfo.measured`) in `DatabaseCatalogue`.
- When the app runs the cache mirror (after a job, at start-up): with the export GUI.
- The XPM writer, after the reference files arrive.
- The export GUI, after approval.

## Session of 15 December 2026 (D-51): export in the integrated app

Branch `integration-work/F-gui`, made by the lead at the integration head `04dfa964`. The head is named in
`docs/streams/F-export.md`, "Session of 15 December 2026". What D-51 asked of F: the export GUI and sample-pack
creation, software-side profiles and program generation, and automated export validation, with unverified
hardware compatibility clearly identified. Physical verification is deferred.

**Recovered:** nothing was needed. The work started cold from the integration head. One server restart during the
session lost no work: commits were small, and the queued jobs survived.

**Built:** see the stream document. In short:
- `sv_export_app` (ExportService);
- `export-verify/0.1`;
- `program-xpm/0.1`, marked unverified everywhere;
- the catalogue's attributes and measurements;
- the export sheet (screens 01, 02, 05, progress, report), the kit builder (03) and the Pack builder tab;
- `--export-selftest`.

The hooks in A's and C's files are listed there.

**Tested:** the tables in the stream document. In short, at `a1f80821`:
- the whole gui suite: 609 tests, 603 passed, 4 failed (the 3 intended, and 1 defect, fixed in `b3b561ed`),
  2 skipped;
- the app self-tests: export 31/31, editor 54/54, integration 47/47, evidence exit 0;
- TSan: 23 targeted tests, 0 ThreadSanitizer warnings.

**Pushed:**
- `a1f80821` and `8ca610ae` [skip ci] (the previews and owner questions), to `integration-work/F-gui`;
- the lead merged `a1f80821` into the integration branch at `b369f7ad`, for integration CI.

**Open:** owner questions F-1 to F-12 (the lead's package Q59 to Q70).

**Not built:**
- previews (04);
- the kept-render cleanup (06; paused on F-1 and F-2);
- the editor's Render to store and drag-out tile (paused on F-12);
- the Phase 0 pack metadata, naming-template and variation editor;
- dropping samples on pads;
- a sidebar context-menu entry for Export (File > Export and the Pack builder tab cover it).

**Later the same session (after integration CI run 19, 49462112372, at `bcc68069`).**
- Two failures in F's code, both fixed and both checked on the merged tree (`4a945458`):
  - the CI GUI job's export self-test, 8/10: CI's relative OUTDIR made the destination relative, which the
    export now refuses on purpose. Fixed in the self-test, `80c78b43`; checks unchanged;
  - the library-folder ZIP integration test: the naming defect, fixed in `b3b561ed`.
- Merged tree, whole gui suite: 643 tests, 633 passed, 4 failed, 6 skipped. Three failures are the intended ones.
  The fourth is C's `editor: vintage tg.vintage/1 ...` (`test_vintage.cpp:343`, peak 1.076 > 1.0), not F's code.
- F's tests on the merged tree: `export:` 113 passed, 2 skipped; `integration:` 12/12.
- App self-tests on the merged tree:
  - export 31/31, also with a relative OUTDIR as CI calls it;
  - editor 60/60;
  - integration 82/82.
- Final previews at `c4968baa`.
- Pushed head: `737ee939`.


## Session of 15 December 2026, later (D-51, F-gui2)

Branch `integration-work/F-gui2`, made by the lead at `0f3a3656` (the integration head after F-gui's merge,
`3c6204b1`, with migrations up to 14). The lead asked for four items. Details, hooks and results are in
`docs/streams/F-export.md`, "Session of 15 December 2026, later".

**Built** (to F's proposed designs, not approved; provisional where an owner question is open):
1. **Previews (screen 04).** A/B, level matched (F-8), rendered once into the render cache, kept for the pack
   project (or while the sheet is open), and reused by the export.
2. **Export… in the sidebar's right-click menus.** For folders, collections, projects and smart folders, and
   for a library's folders. The hook is in A's `Panels` (the menu code is A's, not B's).
3. **Samples dropped on kit pads.** Files outside every library are refused, with the reason.

**Not built:**
- The pack details, naming-template and variations editor (item 4): no approved design, and F's proposals do
  not cover it. Recorded as owner question F-13.
- Mono conversion: unavailable until C validates `tg.channels/1`.

**Hooks:**
- `AppModel::playEditorClip` takes a start frame;
- `Sidebar::onExportNode` and `Sidebar::onExportLibraryFolder`;
- the `Main.cpp` wiring.

**Tested:**
- At `ebdbb516`:
  - the whole gui suite: 648 tests, 642 passed, 3 failed (the 3 intended), 3 skipped. F's tests: `export:` 113
    passed, 2 skipped; `integration:` 14 of 14 passed;
  - the app self-tests: export 40/40, editor 60/60, integration 88/88.
- At `e0d8a506`:
  - F's tests: 130, 128 passed, 2 skipped (the read-only case as root; no small volume);
  - the export self-test: 40/40, 11 previews;
  - TSan (libraries): 28 targeted tests passed, 0 ThreadSanitizer warnings; the build was deleted afterwards.
- At `3c576048` (the integration head `0d4aeed0` merged on 21 December, after a pause of six days; no conflicts):
  - the whole gui suite: 655 tests, 649 passed, 3 failed (the 3 intended), 3 skipped;
  - the app self-tests: export 40/40, editor 60/60, integration 88/88.

**Screenshot baselines:** none changed or promoted. The 11 `export-*.png` files in
`docs/parallel/owner-questions/F/` are previews for the owner package; three are new (`export-03-kit-drop`,
`export-04-previews`, `export-08-sidebar-export`).

**Open:** owner question F-13 (the pack builder's design), beside F-1 to F-12.

## Session of 22 December 2026 (D-51, F-gui3)

Branch `integration-work/F-gui3`, from `origin/integration-work/F-gui2` at `fce586ac` (which the lead merged into
the integration tree as `db2d69b7`). Details and results are in `docs/streams/F-export.md`, "Session of 22
December 2026".

**Built:**
1. **F-13 proposals.** Two Modular Dark design previews for the pack builder (pack details and names; pitched
   variations), text 16 px or larger, in `docs/parallel/owner-questions/F/proposal-07-*.png` and
   `proposal-08-*.png`. Proposals only: the screens are not built.
2. **The pack builder's model, behind no screen** (D-51 §2): pack details (`pack-details/1.0`), naming-template
   editing (token list, name preview for a target) and pitched variations (`pack-variations/1.0`), with tests.
3. **Read-back per profile.** Each of the nine shipped profiles is exported by the app's service and read back
   by an independent Python reader against 34 documented rules (`docs/research/export/FORMAT-RULES.md`), each
   with its source and the status of that knowledge. Test names and profiles say where the knowledge is
   unverified. Nothing is device-verified.
4. **Previews under ThreadSanitizer.** A library-level test drives the sheet's service calls on several threads,
   including closing while a render runs. A pin left behind by a late render is fixed
   (`ExportService::endPreviewSession`).

**Found:** the Polyend Tracker profile writes a stereo source in stereo while its fact (to-verify) lists mono
only. Pack QA warns; mono conversion waits for Stream C's `tg.channels/1`.

**Tested:**
- At `6988994a`:
  - the whole gui suite: 673 tests, 667 passed, 3 failed (the 3 intended), 3 skipped;
  - F's tests: `export:` 119 passed, 2 skipped; `integration:` 27 of 27 passed;
  - the app self-tests: export 40/40, editor 60/60, integration 88/88;
  - TSan (libraries): 29 targeted tests passed, 0 ThreadSanitizer warnings; the build was deleted afterwards.

**Screenshot baselines:** none changed or promoted. The two `proposal-*.png` files are design previews for the
owner package, not app screenshots.

**Open:** owner question F-13 (now with the two proposals and three points to decide), beside F-1 to F-12.

**Not built:** the pack builder's screens (F-13); storing the pack details (needs a schema change, the lead's);
mono conversion (C's `tg.channels/1`).
