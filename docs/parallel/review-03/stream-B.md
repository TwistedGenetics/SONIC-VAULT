# Stream B: library organisation (evidence for Independent Review 03)

**Written by Stream B on its branch** (lead session of 14 December 2026). Not merged into `develop` by the stream.
Implementation evidence, not independent verification (D-29).

## 1. Reviewed commit

- **Branch:** `phase-2/library-organisation` (draft PR #4).
- **Package head:** `d091357` (code, pushed 14 December 2026, about 08:31 UTC). This file is committed on top of it with `[skip ci]`.
- **Commits of this session** (on top of `18abd0f`): `9655a90`, `14da2c8`, `79fa53c`, `692a60c`, `5d678ba` (push 1), `9bf8358`, `a2330d8` (push 2); continuous mode: `bae40d4`, `ab75328` (push 3), `8d5991e`, `6c473ae`, `d091357` (push 4); listed in §13 and §14.
- **Last CI-green commit before this session:** `18abd0f` (2 December 2026): Build and test 46889574932, Stream checks 46889553607, Phase 0 checks 46889574919, all **success**.
- **Develop merged:** `138e046` (merge `778a910`), which brings D-34 to D-42. `develop` has moved on since (to `5f76010`, the lead's session log of 14 December); it was not merged in this session (no code change on `develop` that this stream needs; one fewer CI risk).

## 2. Source paths

| What | Path |
|---|---|
| Headless model, C3 store, C7 backup, portable collections, PNG and ZIP readers, icons, undo journal, showcase tree | `modules/sv_virtual/` (`module.cmake`, `include/sv/virtual/*.h`, `src/*.cpp`) |
| Smart folder and saved search definitions (All/Any, D-38) | `modules/sv_search/include/sv/search/SmartQuery.h`, `modules/sv_search/src/SmartQuery.cpp` |
| Organisation GUI (D-34, D-42) | new: `app/gui/Organisation.{h,cpp}` (screens 02 to 09: menus, dialogues, popovers, panels); hooks in Stream A's files: `app/gui/AppModel.{h,cpp}`, `Panels.{h,cpp}`, `MainComponent.{h,cpp}`, `Theme.{h,cpp}`, `app/Main.cpp`, `app/CMakeLists.txt`; fifteen colour tokens in `design/tokens/modular-dark.json` (five in `79fa53c`, ten in `8d5991e`) |
| Smart folder evaluation off the interface thread (SV-R26) | `modules/sv_search/include/sv/search/SmartEvaluator.h`, `modules/sv_search/src/SmartEvaluator.cpp` |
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
| 49206224479 | Build and test (all platforms, Linux GUI screenshots) | `a2330d8` | **success** |
| 49206218824 | Stream checks | `a2330d8` | **success** |
| 49206224470 | Phase 0 checks | `a2330d8` | **success** |
| 49232845198 | Stream checks | `ab75328` | **success** |
| 49232853941 | Phase 0 checks | `ab75328` | **success** |
| 49232854005 | Build and test (all platforms, Linux GUI screenshots) | `ab75328` | **success** |
| 49244891077 | Stream checks | `d091357` | **success** |
| 49244901472 | Phase 0 checks | `d091357` | **success** |
| 49244901420 | Build and test (all platforms, Linux GUI screenshots) | `d091357` | **success** |

CI-triggering pushes this session: **4 of 4** (two at first, two more approved by the lead for continuous mode: `18abd0f..5d678ba`, `5d678ba..a2330d8`, `1d347e1..ab75328`, `ab75328..d091357`). This file is pushed with `[skip ci]`.

## 4. Failures, exclusions and skips

- **Failing tests at `5d678ba` and `a2330d8`:** none locally (§7); CI all green at both. Intermediate commit `14da2c8` alone fails the new migration-9 undo case (its redo side is fixed in `692a60c`); CI runs the tip only.
- **Continuous mode:** none at `ab75328` or `d091357` locally (§7). Found before pushing: a compile error in the first both-ways version of the migration-9 test (a ternary inside `REQUIRE`, fixed before `ab75328`) and a false match of `gui_theme_has_no_literal_colours` on the hex field's allowed characters (`"#0123…"`, rewritten in `6c473ae`; the check itself unchanged).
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
- **Both ways (the lead's integration item, 14 December):** rehearsal 2 wired 0009 to 0012 into `builtinMigrations()` and about 40 organisation tests failed, because the helpers applied the proposal on top of a database already at 12. Since `ab75328` the tests run both ways (`OrgSupport.h`): with 0009 built in they never apply the proposal again; they require the built-in 0009 to be `schema/proposed/B-organisation.sql` byte for byte and take an older database to exactly 9 with the real runner (`migrate (db, backup, 9)`); "without the proposal" is a schema-8 database, so the fallbacks stay tested. Every 7→9, 8→9, released-library, fail-safe and INV-01 check is kept; with 0009 built in they add: the runner failing inside 0009 rolls the whole upgrade back, the runner asked for 9 again does nothing (no backup), and 9 → newest keeps every organisation row and 0008's rows.
- **Chain with D, E and F (10 to 12):** tested by Stream B on its own copy of the lead's rehearsal tree, `sv-wt/int-mig-B` (detached at `e6da783`, with B's organisation modules and tests as on this branch, because the rehearsal merged B at `18abd0f`): **69 of 69** `^organisation: ` tests passed (§7).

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
| **Continuous mode.** Organisation and contracts, migration 9 as the proposal | `SV_PRIORITY=high svtest.sh sv-wt/B gui -R "organisation\|contracts"` (high lane by the lead's instruction) | build of 06:58 = tree of `ab75328` | **70 of 70 passed** (the 69 and the new SV-R26 test) |
| Organisation tests with 0009 to 0012 built in | `svbuild.sh sv-wt/int-mig-B libs`; `SV_PRIORITY=high svtest.sh sv-wt/int-mig-B libs -R '^organisation: '` | `e6da783` (rehearsal 2) with B's `modules/sv_virtual`, `modules/sv_search` and `tests/streams/organisation*` as in `ab75328` | **69 of 69 passed** (the same set without the contracts test). Before the change: about 40 failed (the lead's log) |
| SV-R26 regression test, verbose | `svtest.sh sv-wt/B gui -R "SV-R26" -V` | `ab75328` | passed. Any over 60,000 synthetic rows, 8,923 results: on the calling thread 700.8 ms; `start()` on the calling thread **0.10 ms** (criterion 83 ms, unchanged); on the worker 693.5 ms |
| Organisation, contracts and GUI checks, final | `svtest.sh sv-wt/B gui -R "organisation\|contracts\|gui"` | build of 08:28 = tree of `d091357` | **71 of 71 passed**, incl. `gui_theme_has_no_literal_colours` (which had caught a false match before the push) |
| Linux GUI job, locally, final | as above (screenshots, `--evidence-selftest`, `compare_screenshots.py`) | build of 08:28 = `d091357` | screenshots rc 0; self-test rc 0 with the D-39 line; **baselines 7 of 7 PASS, mean 0.0** |
| Organisation comparisons, final | `xvfb-run design/organisation/compare/make_compare.sh build/local-gui /tmp/b-org-compare` | same | all nine screens composed (16 comparisons, §8) |

**SV-R26 measurement** (Stream A's request: message-thread time with an Any folder over a large library, by the stall monitor's scopes). Method: `SonicVault --screenshot … --organisation --measure-any` on the comparison database (214,388 rows: the showcase library plus synthetic rows; migration-9 proposal applied), an Any smart folder "category Reese, or 170–176 BPM" with 32,427 results; wall time on the message thread around the calls that carry the stall monitor's scopes, three rounds; "before" is the same build with every count and row on the calling thread (as up to `a2330d8`), "after" is the worker path. Build of 08:28 (`d091357`), Xvfb, the shared 2-core cloud workspace under load from other streams; not the reference Mac.

| Round | Before: open | Before: refresh | Before: sidebar | After: open | After: refresh | After: sidebar |
|---|---|---|---|---|---|---|
| 1 | 2712 ms | 2895 ms | 4862 ms | 0.6 ms | 192 ms | 0.4 ms |
| 2 | 3323 ms | 3436 ms | 5528 ms | 0.7 ms | 230 ms | 0.4 ms |
| 3 | 2887 ms | 3046 ms | 4819 ms | 0.6 ms | 222 ms | 0.3 ms |

What the "after" refresh is, by the stall monitor's scopes: `refresh results` 190 to 196 ms, of which `count review queue` 190 to 196 ms (Phase 1's Review badge, `AppModel::updateReviewCount`), and 0.1 to 0.2 ms for the rest. The same refresh with the All Samples source (the Phase 1 path): 264 to 268 ms, of which the Review count 183 to 189 ms. The Phase 1 sidebar (organisation interface off) rebuilds in 395 to 407 ms (`rebuild sidebar`, its library and folder counts); the organisation sidebar in 0.2 to 0.4 ms. The worker took 2,754 ms for the Any rows. An earlier run the same day (build of 06:58, the same counting code) gave 0.5 to 0.9 ms, 197 to 276 ms and 0.3 ms after, the Review count 184 to 250 ms of the refresh. The first measurement of the day (build of 05:04, folder counts still on the message thread) gave sidebar "after" 100 to 185 ms; that build is superseded.

## 8. GUI against the approved designs (D-34, D-42)

Approved reference: the nine screens of `design/organisation/png/` (D-34, commit 71cd978). Comparisons (not baselines) and every deviation with its reason: [`design/organisation/compare/README.md`](../../../design/organisation/compare/README.md).

| Screen | Status | Comparison |
|---|---|---|
| 01 Sidebar overview | **built** (component 1 and 2) | `01-sidebar-overview-{1x,2x,difference}.png`; 9 deviations listed: 3 resolved by the screen 07 work (order, handles, offline tag), 1 waits for the folder inspector (component 9), the rest are example content or Phase 1 elements outside Stream B |
| 05 Smart folder editor | **built**, with the All/Any choice (D-38) | `05-smart-folder-editor-{1x,2x,difference}.png`, and `05-smart-folder-editor-any-{1x,difference}.png` for the Any state the mockup does not draw; 10 deviations listed, all minor |
| 02 Context menu | **built** (continuous mode) | `02-context-menu-{1x,2x,difference}.png`; 5 deviations, all minor |
| 03 Colour and icon | **built** | `03-colour-and-icon-{1x,2x,difference}.png`; 4, minor or example content |
| 04 Drag and drop | **built** | `04-drag-and-drop-{reorder,into,samples,deny}-1x.png` (+ `deny` at 2x): the board's four moments, each in the window; 5, minor |
| 07 Collection | **built in part** | `07-collection-{1x,2x,difference}.png`; 7 deviations; open: virtual and pending rows, the Collection/Folder inspector tab (component 9), Play in order (needs Phase 3 playback) |
| 06 Saved searches | **built** | `06-saved-searches-{1x,2x,difference}.png`; 7, minor, example content or Phase 1 elements |
| 08 Backup and restore | **built** | `08-backup-and-restore-{1x,2x,difference}.png` (restore check), `-backup-` and `-damaged-`; 5, of which one is the owner's later decision D-37 |
| 09 Icon import | **built** | `09-icon-import-{1x,2x,difference}.png` and the refusal `09-icon-import-refusal-1x.png`; 2, minor |

No major deviation was built. Phase 1 baselines unchanged (7 of 7 PASS, mean 0.0, with the final build of 14 December, 08:28 UTC). The comparison database carries the migration-9 proposal (scratch only; `make_compare.sh`), so collections show as they will after integration.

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
| 1 | Screen 07 in part: linked virtual samples and "not found after restore" items are counted under the rows, not listed as rows (needs a row type for both); the Collection/Folder inspector tab (component 9) is not built; Play in order needs Phase 3 playback | Medium (D-42 deliverable incomplete for 07 and component 9) | Open; next increment |
| 2 | **Fixed (SV-R26, Stream A's High and Medium):** an Any smart folder was listed, and every smart folder, collection and folder counted, on the interface thread. Now a worker does both (§7 measurement) | was Medium | **Fixed** in `bae40d4` and `6c473ae` |
| 3 | Left on the interface thread with an Any folder selected, measured (§7): Phase 1's Review badge count in `refresh` (184 to 250 ms per refresh), the same as with any other source | Low for Stream B (Phase 1 code, Stream A's) | Reported to the lead (§12) |
| 4 | Restore of a very large organisation runs on the interface thread (a 50,000-item restore took 1.6 s in the sandbox on 2 December) | Medium (SV-R26 for very large restores) | Open |
| 5 | Screen 05 minor deviations 4 (no icon in the "Put it in" box), 6 ("Colour and icon…" in the editor still opens the interim colour menu: the popover applies at once to an existing node, a folder not yet made needs a pending mode) and 8 (editing saves up to four undo steps); screen 04's ⌥ copy is two undo steps | Low | Open (compare README) |
| 6 | Undo of a step recorded before migration 9 that re-creates a saved search gives it no order key (NULL; listed first until the next reorder gives it one). Found and documented by the new test | Low | Accepted behaviour; documented in `ChangeSet.cpp` |
| 7 | libFuzzer is not run in CI (opt-in CMake option; hand runs recorded in §7) | Low | Open (CI change is the lead's) |
| 8 | MSVC root cause of the earlier dynamic-Huffman refusals not identified (fixed by the block-header rewrite; passes on Windows since) | Low | Unchanged since Review 02 |
| 9 | Not run here: macOS, Windows (CI only), ThreadSanitizer, the full Phase 1 suite (CI runs it) | — | — |

## 11. Acceptance criteria (stream draft, for the independent reviewer)

| Criterion | Status |
|---|---|
| Mockups approved before GUI implementation | met (D-34) |
| Unit tests for every operation, incl. undo, ordering stability, depth limit and cycles refused | met (`[organisation]` suite) |
| INV-01: fixture audio hashes unchanged through every organisation operation | met (`[inv01]`) |
| Backup → restore reproduces the tree; damaged or newer backups refused with a reason | met (`[backup]`) |
| Smart folders return the same results as the equivalent search | met for All and Any (`[smart]`), and now in the browser |
| C3 implemented and documented | met (`collections/1.1`) |
| GUI fidelity to the approved screens | **mostly**: all nine screens built and compared, no major deviation; screen 07 in part and the folder inspector (component 9) open (§8, §10) |
| SV-R26 for smart folders and sidebar counts | met: evaluated on a worker; regression test; measured (§7) |

## 12. Requests to the lead and owner questions

**Requests to the lead (nothing here was changed by Stream B):**
1. **Migration 9:** no change to the proposal is needed (its body is unchanged in this session). For the migration register, row 9 can add: "undo of steps recorded at 7 and 8 tested after 9; smart folder definitions and results preserved; kind rules checked on the migrated tree; with 0009 built in, the tests check byte identity with the proposal, the runner's rollback inside 0009, and 9 → 12 keeping the organisation (int-mig-B 69/69)". At integration, take the organisation tests from `ab75328` or later: earlier ones apply the proposal a second time.
2. **Ownership:** the organisation GUI changes Stream A's `app/` files (hooks listed in §2) and adds fifteen colour tokens to `design/tokens/modular-dark.json`, as the GUI plan §1 foresaw and D-42 authorised. Stream A reviewed the hooks up to `a2330d8` (f936edf); the hooks added since (`6c473ae`: the screens, the worker counts, `organise`, the manual order, recent searches, File menu items 12 and 13) need the same review. Stream A's three findings are addressed (§10 item 2; `startBackgroundJob` now hands each job its own connection; superseded previews stop through SQLite's progress handler).
3. **Phase 1 work left on the interface thread** (Stream A's code, not changed by Stream B): `AppModel::refresh` recounts the Review badge synchronously (184 to 250 ms per refresh over the 214,388-row catalogue, §7), and the Phase 1 sidebar (organisation interface off) still counts libraries and folders synchronously (395 to 407 ms per rebuild). The organisation sidebar now takes its library and folder counts from the worker with the same queries.
4. **Shared workspace:** to get a libFuzzer runtime, Stream B ran `apt-get install libclang-rt-18-dev` in the cloud workspace on 14 December. apt also upgraded 21 installed packages to newer Ubuntu 24.04 patch releases (libc6 and libc6-dev 2.39-0ubuntu8.12 → 8.13; the GCC 14 runtime libraries such as libstdc++6, libasan8, libubsan1, libtsan2 14.2.0-4ubuntu2~24.04.1 → .2). ABI-compatible security updates; the compilers themselves (GCC 13.3, clang 18.1.3) did not change. Recorded so measurements on either side of it can be told apart.
5. **CI budget:** see §3 (4 of 4 pushes used this session).
6. **Stream A's integration review (low):** `app/gui/Organisation.cpp` was missing from the macOS `-Werror=unguarded-availability-new` source list in `app/CMakeLists.txt`. The one-line fix is `8d22e50`, pushed with `[skip ci]` by the lead's instruction (the four approved CI pushes are used); it is verified by the next integration CI run (PR #15), whose macOS jobs compile Organisation.cpp with the flag. Organisation.cpp calls JUCE and the C++ library only, no Apple API directly.

**Owner questions:** none blocking. For the final implementation approval: screen 05's All/Any choice (deviations 1 and 2, which the lead is putting to the owner); screen 06's way of opening the saved searches (the magnifier, deviation 1); screen 08's order of the restore choices follows D-37 rather than the mockup.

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

**Next:** the remaining screens in the plan's order (02 context menu, 03/09 colour, icon and import, 04 drag and drop, 07 collection view with the folder inspector, 06 saved searches, 08 backup and restore); move Any-folder evaluation off the interface thread.

**Environment note:** `libclang-rt-18-dev` was installed in the shared workspace (with 21 patch-level system library upgrades, §12).

## 14. Session of 14 December 2026, continued (continuous mode, D-49 priority 5)

**Asked by the lead:** (1) move Any-folder evaluation off the interface thread (SV-R26), with Stream A's ownership review folded in; (2) build the remaining approved screens in the plan's order (02, 03/09, 04, 07, 06, 08), with comparisons and deviations, no major deviation, baselines unchanged; (3) keep this file current; then, as an integration item, (4) make the organisation tests work with migrations 0009 to 0012 built in.

**Done.**
- (1) `search::SmartEvaluator` and the worker counts (§10 item 2); regression test; measurement (§7). Stream A's Low items too: each background job gets its own connection; superseded previews stop.
- (2) All seven screens built; 16 comparisons; every deviation listed with its reason (`design/organisation/compare/README.md`); none major; baselines 7 of 7 PASS.
- (4) The tests run both ways (§6); verified on this branch (70/70) and on `int-mig-B` (69/69), in the high lane as the lead asked.
- The proposal `schema/proposed/B-organisation.sql` did **not** change. No contract changed. No dependency added.

**Commits** (on top of `1d347e1`):
| Commit | What |
|---|---|
| `bae40d4` | `search::SmartEvaluator` (worker, own connection, progress-handler interrupt); SV-R26 regression test |
| `ab75328` | organisation tests both ways (migration 9 as the proposal or built in) — **push 3** |
| `8d5991e` | ten colour tokens from the approved screens |
| `6c473ae` | organisation GUI: screens 02, 03/09, 04, 06, 07, 08; Any folders and every organisation-sidebar count on a worker |
| `d091357` | comparisons for all nine screens; `make_compare.sh` applies the proposal to its scratch database — **push 4** |

**Tested:** §7. **CI:** §3.

**Open defects:** §10 (none high; screen 07 in part and component 9, and restore on the interface thread, are medium).

**Next:** screen 07's virtual and pending rows and the Collection/Folder inspector tab (component 9); restore on a worker; the smart folder editor's colour button through the popover.

**Workspace note:** the build queue was long this session (over an hour per job in the ordinary lane at times); the lead's high lane was used only for the integration item and this branch's check of it.

## 15. Session of 14 December 2026, integration item: slice markers and slices (D-40, ADR-0031)

**Asked by the lead:** implement in `sv_virtual` the slice-marker and slice commands Stream C's editor calls (ADR-0031: B writes, C calls), on `integration-work/B-slices` (worktree `int-B`, from the lead's `e8620efb`: `integration/2026-12-14` with migration 13 wired). Interface: `modules/sv_virtual/include/sv/virtual/Slices.h`, sent to Stream C. Full record: stream doc, "Ninth increment".

**Commits** (on top of `e8620efb`):
| Commit | What |
|---|---|
| `9ef35ca9` | change sets record WITHOUT ROWID groups (`virtual_slices`, `virtual_recipe_history`), created recipes and new slice versions; version 2 records |
| `16cc456e` | `Slices.h`/`Slices.cpp`: load, save, replace detected, make slices, save slice versions; write guard; recipe-store adapter |
| `8b298b51` | 11 test cases (`[slices]`) through the real migration chain and C's real `RecipeStore` |

**Tested:** stream doc, ninth increment (libs, ASan/UBSan, full libs suite). This branch has no CI of its own; the lead runs CI through the integration branch.

**Open for the owner:** the provisional default slice names; a moved marker becoming `user`; the 4,096-marker bound (stream doc).

**Next (outside this item):** the app wiring of the editor's "Slices → N virtual samples…" command (Stream A's `app/`, with C).

## 16. Session of 15 December 2026, D-51: authorised organisation functionality completed

**Asked by the lead (D-51):** list the authorised organisation functionality not yet working in the integrated app and implement it in the order the owner meets it, including virtual sample metadata (A's AV-7) and B's recorded low-severity defects. Write the owner questions to `docs/parallel/owner-questions/B.md`. Branch `integration-work/B-d51` (worktree `int-B`), from `04dfa964`, fast-forwarded to `f9a61070`.

**Done:** stream doc, "Tenth increment", which has the gap table, the hooks in Stream A's files and what is not done. Owner questions B-1 to B-11, with previews in `docs/parallel/owner-questions/B/`. Deviations resolved: screen 02/1 and 02/3, 04/4, 05/6, 05/8, 07/3; additions A-1 to A-3 recorded in `design/organisation/compare/README.md`.

**Tested:** stream doc, tenth increment, which gives commands and counts:
- organisation 91/91 and the integration self-test with 81 checks, 0 failed, on the merged tree with this branch (`dc937f1b`);
- editor self-test 54 checks, 0 failed;
- gui-asan, organisation and contracts, 91/91 with 0 sanitizer reports (`8e1ecc51`).

**Pushed:** `5ce6f3ba` (merged by the lead as `7018bfcd`, integration run 18), then this increment's Recently deleted and records.
