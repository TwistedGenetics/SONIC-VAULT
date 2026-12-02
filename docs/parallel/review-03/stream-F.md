# Stream F: export — evidence for Parallel Development Independent Review 03

## Identity

- **Branch:** `phase-6/export`.
- **Reviewed commit:** `6155631`, the last code commit. This document is added in the commit after it, which
  changes documentation only.
- **Merged into it:** `develop` at `3ef2a95` (Review 02, D-35, E-115).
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
| Manifest schema | `modules/sv_export/schema/export-manifest.schema.json` |
| Device and format profiles | `schema/export-profiles/*.json` and `export-profile.schema.json` |
| Proposed schema (migration 12) | `schema/proposed/F-render-cache.sql` |
| C++ tests | `tests/streams/export/*.cpp` and `*.h`, registered by `tests/streams/export.cmake` |
| Independent validator and Python tests | `prototypes/export/validate_export.py`, `prototypes/export/test_*.py` |
| Architecture and decisions | `docs/research/export/ARCHITECTURE.md`; ADR-0024 to ADR-0027 in `docs/adr/` |
| Verification kits | `docs/research/export/verification/`; generator `tests/streams/export/make_test_pack.cpp` (`sv_export_testpack`) |
| Status | `docs/streams/F-export.md` |

## Current CI

- **The latest run is 46836604776, at `e9515ab`.** The lead reported its result.
  - Failed, outside Stream F's code: only hosted macOS arm64, on SV-R26 (`test_scanning.cpp:372`,
    longest write wait 1092.92 ms against a 250 ms limit). This is a KI-66-pattern timing failure in Phase 1
    code. The lead has requested a re-run, and that test is not changed here.
  - Passed: Windows, Linux sanitizers, macOS TSan, GUI screenshots, Stream checks and Phase 0.
- **The run before it was 46828751578, at `e1aefa8`.** Every job passed, the lead reported.
- **Not yet run in CI:** the six commits after `e9515ab`.
  - `ac7fb7c` merge of develop
  - `cdf2e25` device profiles 0.2
  - `93731ba` verification kits
  - `4fd501d` uniform-rate rule
  - `35dac6e` C4 key conformance
  - `6155631` cancellation test
- **How CI results were read.** I have not read the CI logs myself; the CI results above are the lead's
  summaries. The local results below are my own.

## Tests at `6155631` (development sandbox: Linux x86-64, GCC, 2 cores, run as root unless stated)

| Run | Command | Result |
|---|---|---|
| Release with debug info | `tools/dev/locked-build.sh ctest --test-dir build/local -R "^export: " -j2` | 96 tests (94 Catch2 + 2 Python): 0 failed, 1 skipped |
| Unprivileged | `setpriv --reuid=65534 ... build/local/tests/sv_tests_export "[export]"` | 94 test cases, all passed (80,132 assertions; the read-only case runs) |
| ASan + UBSan | `UBSAN_OPTIONS=halt_on_error=1 build/asan/tests/sv_tests_export "[export]"` | 94 cases: 93 passed, 1 skipped; no sanitizer report |
| TSan | `TSAN_OPTIONS=halt_on_error=1 build/tsan/tests/sv_tests_export "[export]"` | 94 cases: 93 passed, 1 skipped; no report |
| Python 3.13.18 | `python3.13 -I -m unittest discover -s prototypes/export -p "test_*.py"` | 29 tests OK |
| Python 3.12.3 | same, with `python3.12` | 29 tests OK, 3 skipped (no jsonschema, reason printed) |
| Verification kits | `sv_export_testpack <dir> akai-mpc-standalone` and `... polyend-tracker` | 46 files each, folder and ZIP. `validate_export.py` passed every one: byte comparison with sources, metadata chunks, RIFF walker, ffprobe 6.1.1, Python `wave` and `zipfile` |

**Mutation checks** made this increment (each failed the tests, then the code was restored):
- a failed case probe passing silently, with the per-item codes dropped;
- an off-by-one path limit, with no counting of the replaced export;
- a predicted render key that ignores dither;
- the Polyend profile with its manifest inside and channels 1;
- disabled mixed-rate and not-measured findings.

## Failures, exclusions and skips

- **Failures.** None in Stream F's tests, locally or in the CI runs above. In CI the only failure is
  SV-R26 on macOS, which is Phase 1 code.
- **Skips.**
  - "folder export: a real read-only destination is refused": skipped as root (chmod cannot deny root)
    and on Windows (POSIX permissions only). It runs unprivileged on Linux, and on macOS CI. The refusal
    is covered on every platform by injection.
  - Python: the JSON-schema tests skip when `jsonschema` is absent, and print the reason. CMake marks the
    JSON-schema ctest as Skipped (exit 77), never Passed.
  - The rendering tests' independent validation reports SKIP if no Python was found at configure time.
    One was found in every run above.
- **Exclusions.** None: no export test is excluded from ctest on any platform. The macOS TSan job's three
  exclusions are Phase 1 timing tests.
- **Not tested at all.**
  - Real hardware: no device fact is verified.
  - Stream C's real renderer (FileRenderer), which is not on `develop`.
  - A real full disk: disk-full is injected, not produced on a small volume.

## Contract and format versions

| Contract or format | Version | Role in Stream F |
|---|---|---|
| C1 PCM access | `pcm-access/1.1` | consumer: hashes, sources for rendering (`PcmReader`) |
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

## Migration compatibility

- **No migration of its own.** Stream F changes no table. It writes `export_jobs` and `export_items`,
  which exist since schema 1. The test inserts the rows into a database migrated by `sv_db` (schema 8
  on this branch), so the real CHECK constraints judge them.
- **Proposed for migration 12** (allocated by the lead, who owns migrations):
  `schema/proposed/F-render-cache.sql`.
  - It adds a `cache_pins` table only, and changes no existing table.
  - The Python test applies it on top of `schema/sonic_vault.sql` and every migration (0002 to 0008)
    and checks its behaviour.
  - Its interaction with migrations 9 to 11 of other streams is not tested: they are not on `develop`.
- **Open for the lead:** `cache_entries.kind` has no `export_render`. Adding it means rebuilding the
  table. The alternative is to record export renders as `preview_render`.

## Review 02 items for F: status and evidence

| # | Item | Status | Evidence |
|---|---|---|---|
| 1 | Engine, cache, hardware-profile validation; MPC Live 3 first; no MPC claim | continuing; no claim | Every profile `compatibility.status` is `untested`, guarded by `test_review_02_defaults` (Python). The XPM writer still waits for reference files. |
| 2 | Verification order: Polyend, M8, Push 3, P-6, MC-101/707 | Polyend kit ready (`93731ba`) | `verification/POLYEND-TRACKER-VERIFICATION.md`; `sv_export_testpack <dir> polyend-tracker`. M8 and later kits follow in this order. |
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
| Interrupted by the user (cancel part-way), folder and ZIP | `an export cancelled part-way leaves nothing behind, folder and ZIP` (`6155631`) | sandbox only |
| Replacement rollback | `replace: a failed commit puts the previous export back`; `folder export: an existing target is never overwritten without a fresh confirmation` | CI, sandbox |
| Disk full (injected) and pre-flight space | `folder export: destination failures leave nothing behind`; `ZIP export: destination failures leave no archive and no staging file` | CI, sandbox |
| Unicode collisions (NFC/NFD, case folding) | `planner: NFC and NFD spellings of one name collide`; `collision keys follow the target's case and normalisation rules`; `NFD, NFC and case folding match the Python unicodedata reference`; `Écho`/`écho` in `destination case` | CI, sandbox |
| Case-sensitive and case-insensitive destinations | `destination case: ...` (4 cases: FaultFs emulation everywhere, and the real file system in whichever branch it takes); `pack QA: names that collide on another target` | CI (Windows took the insensitive branch), sandbox (sensitive) |
| Platform path-length limits | `destination paths: ...` (4 cases, at the limit and one over, Windows limits passed explicitly); `render cache: paths it asks a renderer to write fit Windows' MAX_PATH budget` | CI (on Windows the at-limit exports were really written), sandbox |

## Limitations

- **Devices.** No device fact is verified, and no device compatibility is claimed. The kits wait for the
  owner.
- **Real renderer.** Rendering is tested only with the C4 mock. Stream C's FileRenderer, its `keyFor` and
  its golden set are not on `develop`. `sv_recipe` is not on `develop` either; a test-only recipe type
  stands in for it.
- **Pack-QA content checks.** They need the catalogue's Phase 1 measurements (`ItemInfo.measured`); that
  adapter is an integration task. They have no thresholds until the owner sets them.
- **Programs.** Program files (SFZ, Decent Sampler) are not counted in the absolute path-length check.
- **Windows limits.** The Windows limits (259 for a file, 247 for a folder) come from Microsoft's
  documentation. CI wrote exports at exactly those limits on Windows, but only for files and folders
  created through `std::filesystem`.
- **Case emulation.** FaultFs's case-insensitive emulation folds ASCII only. The product's comparison
  folds fully.
- **Performance.** The figures are sandbox measurements (Review 01), not measured on the reference Mac.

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
  - 66 C++ test cases at Review 01; 94 now.
  - Python tests: 25 at Review 01; 29 now.
  - New since Review 01: a cancellation test, the key-conformance check, and the destination case and
    path tests.

## Open questions

**Engineering (lead or reviewer):**
1. Migration 12: integrate `cache_pins` from `schema/proposed/F-render-cache.sql`, and decide
   `cache_entries.kind` for export renders (a new `export_render` kind needs a table rebuild).
2. The catalogue adapter for `ItemInfo.measured` (the `sample_features` columns listed in
   ARCHITECTURE §10).
3. When Stream C's FileRenderer lands: run `checkRenderKeys` over its golden set, and replace the
   test-only recipe type with `sv_recipe`.
4. Whether program files should be included in the absolute path-length pre-flight. They are named only
   while writing.

**Owner (product decisions; appearance and workflow kept apart):**
1. Run the MPC Live 3 procedure, and send the XPM reference files. The XPM writer stays blocked until
   then.
2. Run the Polyend Tracker procedure. Its channel check decides whether that profile may ever convert
   stereo to mono.
3. Pack-QA content thresholds: true peak, DC offset, leading silence and loudness spread. None is set in
   code.
4. Owner-authorised deletion of kept renders: the cleanup list exists. How the owner confirms it in the
   GUI is a workflow decision.
