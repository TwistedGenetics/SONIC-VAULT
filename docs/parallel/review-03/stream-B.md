# Stream B: library organisation (evidence for Independent Review 03)

**Written by Stream B on its branch** (lead session of 14 December 2026). Not merged into `develop` by the stream.
Implementation evidence, not independent verification (D-29).

## 1. Reviewed commit

- **Branch:** `phase-2/library-organisation` (draft PR #4).
- **Package head:** `a2330d8` (code, pushed 14 December 2026, about 03:40 UTC). This file is committed on top of it with `[skip ci]`.
- **Commits of this session** (on top of `18abd0f`): `9655a90`, `14da2c8`, `79fa53c`, `692a60c`, `5d678ba` (push 1), `9bf8358`, `a2330d8` (push 2); listed in §13.
- **Last CI-green commit before this session:** `18abd0f` (2 December 2026): Build and test 46889574932, Stream checks 46889553607, Phase 0 checks 46889574919, all **success**.
- **Develop merged:** `138e046` (merge `778a910`), which brings D-34 to D-42. `develop` has moved on since (to `5f76010`, the lead's session log of 14 December); it was not merged in this session (no code change on `develop` that this stream needs; one fewer CI risk).

## 2. Source paths

| What | Path |
|---|---|
| Headless model, C3 store, C7 backup, portable collections, PNG and ZIP readers, icons, undo journal, showcase tree | `modules/sv_virtual/` (`module.cmake`, `include/sv/virtual/*.h`, `src/*.cpp`) |
| Smart folder and saved search definitions (All/Any, D-38) | `modules/sv_search/include/sv/search/SmartQuery.h`, `modules/sv_search/src/SmartQuery.cpp` |
| Organisation GUI (D-34, D-42) | new: `app/gui/Organisation.{h,cpp}` (screen 05); hooks in Stream A's files: `app/gui/AppModel.{h,cpp}`, `Panels.{h,cpp}`, `MainComponent.h`, `Theme.{h,cpp}`, `app/Main.cpp`, `app/CMakeLists.txt`; five colour tokens in `design/tokens/modular-dark.json` |
| Tests, benchmark, fuzzing | `tests/streams/organisation.cmake`, `tests/streams/organisation/` (`test_*.cpp`, `fuzz/`, `fixtures/`) |
| Proposed migration 9 | `schema/proposed/B-organisation.sql` |
| Approved mockups and comparisons | `design/organisation/png/` (approved, D-34, commit 71cd978); `design/organisation/compare/` |
| Documents | `docs/streams/B-library-organisation.md`, `B-png-decoder-evaluation.md`, `B-libpng-review.md`, `B-mockup-approval-package.md`; `design/organisation/GUI-IMPLEMENTATION-PLAN.md`; this file |

## 3. CI

| Run | Workflow | Commit | Result |
|---|---|---|---|
| 46889574932 | Build and test (PR #4) | `18abd0f` | success (before this session) |
| 46889553607 | Stream checks | `18abd0f` | success |
| 49203112347 | Phase 0 checks | `5d678ba` | **success** |
| 49203112331 | Build and test (macOS arm64 app and tests, macOS ThreadSanitizer, Linux sanitizers, Linux GUI screenshots, Windows x64) | `5d678ba` | **success** |
| 49203105540 | Stream checks | `5d678ba` | **success** |
| 49206224479 | Build and test | `a2330d8` | in progress when this file was written (§13) |
| 49206218824 | Stream checks | `a2330d8` | in progress when this file was written |
| 49206224470 | Phase 0 checks | `a2330d8` | in progress when this file was written |

CI-triggering pushes this session: **2 of 2** (`18abd0f..5d678ba`, `5d678ba..a2330d8`). This file is pushed with `[skip ci]`.

## 4. Failures, exclusions and skips

- **Failing tests at `5d678ba` and `a2330d8`:** none locally (§7); CI at `5d678ba` all green. Intermediate commit `14da2c8` alone fails the new migration-9 undo case (its redo side is fixed in `692a60c`); CI runs the tip only.
- **Exclusions and skips:** none added. The libFuzzer targets are opt-in (`SV_ORG_LIBFUZZER`, clang) and not built by CI. Not run here: macOS, Windows (CI), ThreadSanitizer.
- **Screenshot baselines:** unchanged (7 of 7 PASS locally, mean difference 0.0).

## 5. Contract and format versions

| Contract or format | Version | Where |
|---|---|---|
| C3 collections | `collections/1.1` (count and paged items) | `sv_contracts` (lead), implemented by `makeDatabaseStore` |
| C7 organisation backup | `organisation-backup/1.0` | `sv_contracts` `OrganisationBackup.h`, `Backup.h` |
| Smart query JSON | version 1 (All, byte for byte as before); version 2 only for Any (D-38) | `SmartQuery.h` |
| Portable collection `.svcollection` | 1.0 (stored-only ZIP, manifest with SHA-256) | `Collection.h`, `Zip.h` |
| Organisation undo journal | schema 1's `command_journal`, `command = 'organisation.change'`, 200 steps and 64 MiB, a step over 16 MiB not undoable | `Organiser.h`, `ChangeSet.h` |

No contract changed in this session.

## 6. Migration compatibility

- **Proposal:** `schema/proposed/B-organisation.sql`, number 9 (allocated by the lead). Body unchanged in this session.
- **Tested paths** (all `[migration9]` cases, applied as the runner applies a numbered migration: foreign keys off, one transaction, `foreign_key_check`, `schema_migrations` row 9 with the script's SHA-256):
  - 7→9 through the real 0008, and 8→9, on populated databases: integrity and foreign keys clean, every organisation table and 0008's `library_links` unchanged row for row, saved searches ordered, the Organiser working, a build without 9 refusing the database;
  - the released schema-7 library `library-532f7f9` (7→8 by `openLibraryDatabase`, then 9);
  - fail-safe: a failure part-way rolls back completely; a second application fails and changes nothing;
  - **new (14 December):** organisation steps recorded at schema 7 and at 8 undo and redo after the migration exactly, from a new Organiser (a later session); smart folders (All, Any, and a Phase 1 words-only definition) keep their stored definitions byte for byte and return the same samples in the same order; the migration's kind-rule triggers refuse bad rows on the migrated tree and refusals change nothing.
- **Chain with D, E and F (10 to 12):** not tested by this stream (the lead's rehearsal).

## 7. Tests

Environment: cloud workspace, x86_64 Linux, 2 cores; GCC 13.3, RelWithDebInfo, system SQLite 3.45.1 (CI pins 3.50.4), JUCE 8.0.15; builds with `/home/claude/lead/svbuild.sh … gui`, tests with `/home/claude/lead/svtest.sh … gui`. Not the reference Mac; no performance figures are claimed from these runs.

| What | Command | Code | Result |
|---|---|---|---|
| Organisation and contracts tests | `svtest.sh sv-wt/B gui -R "organisation\|contracts"` | build of 02:29, = `5d678ba` | **65 of 65 passed** |
| Same, earlier runs that found defects | same | builds of 00:47, 01:48, 02:18 | 63/65, 63/65, 64/65: the new migration-9 cases found the undo-across-migration defect (fixed `14da2c8`, `692a60c`) and two test-data mistakes (corrected) |
| Linux GUI job, locally (as `linux-gui` in build.yml) | `xvfb-run tools/gui/make_screenshots.sh`; `SonicVault --evidence-selftest`; `tools/gui/compare_screenshots.py tests/gui/baselines/linux …` | app build of 02:18 (GUI code as committed in `79fa53c`; the later commits change no drawing code) | screenshots rc 0; self-test rc 0, incl. "collapse: through the organiser, outside the undo history (D-39)"; **baselines 7 of 7 PASS, mean 0.0** |
| Organisation comparisons | `xvfb-run design/organisation/compare/make_compare.sh build/local-gui …` | same | composed 01, 05, 05-any (§8) |
| libFuzzer, run 1 | `ENGINE=libfuzzer LIBS=build/local-gui tests/streams/organisation/fuzz/run.sh 180 20261214` (clang 18.1.3, ASan + UBSan) | `14da2c8` + working changes | PNG: 1,913,827 runs in 181 s, 817 new units, no failure. Backup: **UBSan float-cast-overflow** in `SmartQuery.cpp:75` after 81 runs, on input `35d2945ae8ed688b` of the kept corpus → fixed in `5d678ba` |
| libFuzzer, run 2 | same | `5d678ba` | PNG: 2,152,673 runs, 448 new units, no failure. Backup: 146,376 runs, 9,112 new units, **no failure**. Collection: **invariant failed** ("the imported root does not exist") after 210,836 runs → defect fixed after `5d678ba` (§13) |
| libFuzzer, run 3 (seeds minimised) | same | `5d678ba` + the changes committed in `9bf8358` and `a2330d8` | **no failure in any harness** (rc 0). PNG: 2,234,051 runs. Backup: 164,590 runs. Collection: 316,383 runs. Line coverage of the local working corpus (gcov replay): `Png.cpp` 98.45 % of 515, `Backup.cpp` 52.36 % of 508, `Collection.cpp` 52.63 % of 665, `Zip.cpp` 75.53 % of 94, `SmartQuery.cpp` 46.00 % of 250, `Icons.cpp` 93.41 % of 91 |
| Committed seeds | the 40 smallest of each edge-minimal set (`-set_cover_merge`) | `a2330d8` | PNG 40 files, 1,523 bytes; backup 40 files, 19,370 bytes; collection 40 files, 8,579 bytes. Coverage of the committed seeds alone: `Png.cpp` 86.41 %, `Backup.cpp` 40.16 %, `SmartQuery.cpp` 37.20 %, `Collection.cpp` 50.68 %, `Zip.cpp` 75.53 %. Regressions: 2 named inputs |
| Organisation and contracts tests, final | `svtest.sh sv-wt/B gui -R "organisation\|contracts"` | tree of `a2330d8` (seeds before the 40-file cut, a superset) | **69 of 69 passed**: the 65 above, the trashed-root import test, and the three replay tests |

## 8. GUI against the approved designs (D-34, D-42)

Approved reference: the nine screens of `design/organisation/png/` (D-34, commit 71cd978). Comparisons (not baselines) and every deviation with its reason: [`design/organisation/compare/README.md`](../../../design/organisation/compare/README.md).

| Screen | Status | Comparison |
|---|---|---|
| 01 Sidebar overview | **built** (component 1 and 2) | `01-sidebar-overview-{1x,2x,difference}.png`; 9 deviations listed (4 wait for the collection view and folder inspector, 3 are example content, 2 are Phase 1 elements outside Stream B) |
| 05 Smart folder editor | **built this session**, with the All/Any choice (D-38) | `05-smart-folder-editor-{1x,2x,difference}.png`, and `05-smart-folder-editor-any-{1x,difference}.png` for the Any state the mockup does not draw; 10 deviations listed, all minor |
| 02, 03, 04, 06, 07, 08, 09 | **not built** | — (engines done and tested; listed in the README) |

No major deviation was built. Phase 1 baselines unchanged.

## 9. Review 02 items and owner decisions

| Item | Status | Evidence |
|---|---|---|
| D-37 restore adds a new group; replace needs confirmation and a safety backup | done (engine) | `Backup.h`; `[backup]` tests |
| D-38 smart folders match All or Any | done (engine, `072723e`); **GUI control done in this session** (screen 05); the browser now lists a smart folder by its stored rules (it used only the words before) | `[smart][any]` test incl. `resultRows`; screenshots `05-smart-folder-editor-*` |
| D-39 collapse outside the undo history | done (engine `e5aeded`; GUI through the Organiser, self-test check) | evidence self-test line "collapse: through the organiser, outside the undo history (D-39)" |
| Byte-bounded undo storage | done (`7e277bf`) | `[undo]` tests |
| Custom icons in backups; canonical PNG re-encoding | done (`35f8e73`, `4b6f516`) | `[png]`, `[backup]` tests |
| Imported ratings and notes never applied | done (`c41aa26`) | `[svcollection]` tests |
| Duplicate sibling names | done (`a44ef62`) | `[names]` test |
| libpng review | done (`eb701e2`) | `docs/streams/B-libpng-review.md` |
| Coverage-guided fuzzing | in-house driver (`18abd0f`); **libFuzzer and the portable-collection harness in this session** | §7 |
| 7→9 and 8→9 migration tests | done (`764bd38`, `4a33f87`); **completed in this session** with undo across the migration and smart-folder results | §6 |

## 10. Limitations and open defects

| # | Item | Severity | Status |
|---|---|---|---|
| 1 | Organisation GUI screens 02 (context menu), 03 (colour and icon), 04 (drag and drop), 06 (saved searches), 07 (collection view), 08 (backup and restore), 09 (icon import) are **not built**; only 01 and 05 are. The engine behind every one of them is done and tested | Medium (D-42 deliverable incomplete) | Open; next increments, in the plan's order |
| 2 | A smart folder that matches **Any** is listed by evaluating all its rows on the interface thread when selected (`search::resultRows`; the sidebar count likewise on first evaluation, then cached). The C3 measurement of 2 December put a 100,000-row scope at 556 ms (p50) in the sandbox. All folders page through the engine as before | Medium (SV-R26 risk for large Any folders) | Open: move to a worker with progress, or page the union |
| 3 | Screen 05 minor deviations 4 (no icon in the "Put it in" box) and 8 (editing saves up to four undo steps) | Low | Open (compare README) |
| 4 | Undo of a step recorded before migration 9 that re-creates a saved search gives it no order key (NULL; listed first until the next reorder gives it one). Found and documented by the new test | Low | Accepted behaviour; documented in `ChangeSet.cpp` |
| 5 | libFuzzer is not run in CI (opt-in CMake option; hand runs recorded in §7) | Low | Open (CI change is the lead's) |
| 6 | MSVC root cause of the earlier dynamic-Huffman refusals not identified (fixed by the block-header rewrite; passes on Windows since) | Low | Unchanged since Review 02 |
| 7 | Not run here: macOS, Windows (CI only), ThreadSanitizer, the full Phase 1 suite (CI runs it) | — | — |

## 11. Acceptance criteria (stream draft, for the independent reviewer)

| Criterion | Status |
|---|---|
| Mockups approved before GUI implementation | met (D-34) |
| Unit tests for every operation, incl. undo, ordering stability, depth limit and cycles refused | met (`[organisation]` suite) |
| INV-01: fixture audio hashes unchanged through every organisation operation | met (`[inv01]`) |
| Backup → restore reproduces the tree; damaged or newer backups refused with a reason | met (`[backup]`) |
| Smart folders return the same results as the equivalent search | met for All and Any (`[smart]`), and now in the browser |
| C3 implemented and documented | met (`collections/1.1`) |
| GUI fidelity to the approved screens | **partly**: screens 01 and 05 built and compared; 02, 03, 04, 06, 07, 08, 09 not built (§8) |

## 12. Requests to the lead and owner questions

**Requests to the lead (nothing here was changed by Stream B):**
1. **Migration 9:** no change to the proposal is needed (its body is unchanged in this session). For the migration register, row 9 can add: "undo of steps recorded at 7 and 8 tested after 9; smart folder definitions and results preserved; kind rules checked on the migrated tree".
2. **Ownership:** the organisation GUI changes Stream A's `app/` files (hooks listed in §2) and adds five colour tokens to `design/tokens/modular-dark.json`, as the GUI plan §1 foresaw and D-42 authorised. Please have them reviewed by Stream A at integration.
3. **Shared workspace:** to get a libFuzzer runtime, Stream B ran `apt-get install libclang-rt-18-dev` in the cloud workspace on 14 December. apt also upgraded 21 installed packages to newer Ubuntu 24.04 patch releases (libc6 and libc6-dev 2.39-0ubuntu8.12 → 8.13; the GCC 14 runtime libraries such as libstdc++6, libasan8, libubsan1, libtsan2 14.2.0-4ubuntu2~24.04.1 → .2). ABI-compatible security updates; the compilers themselves (GCC 13.3, clang 18.1.3) did not change. Recorded so measurements on either side of it can be told apart.
4. **CI budget:** see §3 (pushes used this session).

**Owner questions:** none blocking. For the final implementation approval of screen 05: the place of the All/Any choice (deviation 1) and the wording of the Any state (deviation 2).

## 13. Session of 14 December 2026 (recovery record)

**Recovered.** The worktree `sv-wt/B` at `18abd0f` with the handover's nine uncommitted files (organisation GUI in seven `app/` files, the stream doc's sixth-increment text, `design/organisation/compare/`). The rebuild, self-test and baseline check that the handover recorded as killed had no result, so all were run again.

**Done.**
- GUI: screen 01 reviewed and tested; screen 05 built with the All/Any choice (D-38); the smart-folder browsing defect fixed (§9); comparisons regenerated; deviations recorded (§8).
- Migration 9 tests completed; they found the undo-across-migration defect (fixed).
- libFuzzer: the portable-collection harness written; all harnesses run under libFuzzer; two real defects found and fixed (out-of-range number casts, trashed import root); the generated corpus replaced by 40 small committed seeds per harness plus named regressions, replayed by ctest on Linux.
- Registered: libFuzzer (LLVM compiler-rt) as a test tool in the dependency register.
- The proposal `schema/proposed/B-organisation.sql` did **not** change.

**Commits** (all on `phase-2/library-organisation`):
| Commit | What |
|---|---|
| `9655a90` | `search::resultRows` for the browser (D-38), tested |
| `14da2c8` | undo across migration 9; two new migration-9 test cases |
| `79fa53c` | organisation GUI: screen 01 sidebar, screen 05 editor with All/Any, tokens, comparisons |
| `692a60c` | undo across migration 9, redo side; journal row id bounded |
| `5d678ba` | never cast an out-of-range JSON number (libFuzzer finding) — **push 1** |
| `9bf8358` | collection import never trashes the root (libFuzzer finding) |
| `a2330d8` | fuzzing restructure: collection harness, libFuzzer, seeds, regressions, replay ctest — **push 2** |

**Tested:** §7 (commands, counts, code). **CI:** §3.

**Open defects:** §10 (none high; the unbuilt screens and Any-folder browsing on the interface thread are medium).

**Next:** the remaining screens in the plan's order (02 context menu, 03/09 colour, icon and import, 04 drag and drop, 07 collection view with the folder inspector, 06 saved searches, 08 backup and restore); move Any-folder evaluation off the interface thread; check CI at `a2330d8` (runs listed in §3).

**Environment note:** `libclang-rt-18-dev` was installed in the shared workspace (with 21 patch-level system library upgrades, §12).
