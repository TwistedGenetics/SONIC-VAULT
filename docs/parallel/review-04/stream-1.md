# Review 04, Stream 1 (Core, Organisation and Stability): for the independent reviewer

Stream 1 since D-53 (22 December 2026), formerly Streams A and B. Branch `integration-work/A-d52`, from
`origin/integration/2026-12-14` at `e392b525`. **Every result here is implementation-reported**: none has been accepted by
the reviewer. Environment for every local figure unless said otherwise: the cloud workspace (Linux x86-64, 2 shared vCPU,
GCC 13.3.0, system SQLite 3.45.1), builds through `svbuild.sh`, runs through `svrun.sh`. Nothing was run on macOS or
Windows by this stream; nothing was run on the owner's computers.

## 1. The intermittent macOS ClipLoader failures (KI-74): application or test harness?

**Status: not resolved. Nothing in this section has run on macOS. KI-74 is open. The next CI run is the first macOS
evidence for these tests.** The cause found is in the tests, in both occurrences; the evidence is below for checking. An
intermittent failure that has not occurred again is not thereby resolved, and the earlier tests also passed on macOS in
most runs.

Where to find what D-55 names: **ClipLoader deterministic lifetime tests**, section 1.5; **ThreadSanitizer results**,
section 1.6; **Database migration failure and recovery tests**, section 2.2.

### 1.1 The two occurrences

| | Run, job | Test | Message |
|---|---|---|---|
| 1 | Integration run 20 (49467193172), macOS arm64 app job 152278893955 | `tests/unit/test_library.cpp`, "Scanning a library … (INV-01)" | `libc++abi: terminating due to uncaught exception of type std::__1::system_error: mutex lock failed: Invalid argument`, 32 assertions passed before it |
| 2 | Integration run 50962910116, macOS arm64 app job 157329454161 | `tests/unit/test_engine.cpp`, "ClipLoader: a request still loading when the loader is destroyed …" (the regression test written for 1) | `REQUIRE( calls == 1 )`, "2 == 1" |

### 1.2 What the loader does (source, at this branch)

`modules/sv_engine/src/ClipLoader.cpp`:
- `request` (line 47) replaces the one waiting request; the newest wins.
- `run` (222) takes a request on the loader's own thread; a cached clip calls back at once (235); otherwise `load`.
- `load` reads the file in blocks of 16,384 frames. After each block is fed, `publish` (161) hands the clip over **once**
  when 0.25 s is ready and the file is longer than that: `handedOver = true; cb (c, {})` (169 to 170). Only after the feed
  does the loop look for a newer request or the destructor (`superseded`, 99 and 204), and stop.
- Back in `run`, the end of a load calls back only `if (job.cb && ! handedOver && ! abandoned)` (244); a file that cannot
  be opened calls back with the error (249).
- `~ClipLoader` (33 to 36) sets `stopping` and joins the thread. A load in flight finishes the block it is reading.

So, read from the code: **a request calls back at most once**; a load the destructor stops still calls back (at its
hand-over or at its end) **inside the destructor**; a request still queued is dropped; **nothing can call after the
destructor returns**, because the only thread that calls has been joined. One thing a receiver must expect: a request
that was replaced while its block was being read still hands over if that block brings its hand-over (the check for a
newer request comes after the feed). `AppModel` expects it: it compares the clip's sample with the selection
(`app/gui/AppModel.cpp:2894`).

### 1.3 Occurrence 1: the test's callback state was destroyed before its loader

- INV-01's audition block declared the `ClipLoader` first and the mutex, condition variable and counter used by its
  callbacks after it, made three requests, waited for one callback, and left the block. C++ destroys in reverse order: the
  mutex went first, then the loader, whose in-flight request called back and locked the destroyed mutex. macOS's mutex
  refuses that (`EINVAL`); Linux's and Windows's do not.
- **Evidence a reviewer can repeat** (Linux, `tsan` build, 22 December, at `7a837899` with `tests/unit/test_library.cpp`
  taken from `0b3bd827`, the version before the fix): `ctest -R "Scanning a library: discovery" --repeat until-fail:200`
  beside one busy-loop process stopped at the 168th run with `WARNING: ThreadSanitizer: data race`: the loader thread's
  callback (`test_library.cpp:261`, called from `ClipLoader.cpp:165` as it was then, the hand-over) used the condition
  variable the main thread had destroyed at the end of the block (`test_library.cpp:264`). With the fix: 100 of 100, no
  report.
- Fix (`7a837899`): the state is declared before the loader, in INV-01 and in every other loader test with that order.
- The macOS abort itself was not reproduced (it needs macOS's mutex check).

### 1.4 Occurrence 2: the regression test assumed a timing

- The test started a long file's load with 0.1 s added to each block read, **slept 60 ms**, and required that the request
  had not called back. Its hand-over comes with the first block, about 0.1 s after the load begins. When the sleep takes
  longer, the one legitimate callback has happened: "2 == 1" (the first request's callback and this one).
- **Evidence a reviewer can repeat:** at `43581aea`, change that sleep in `tests/unit/test_engine.cpp` from 60 to 150 ms:
  the test fails every time with the identical message (1 of 1 here, 22 December). Unchanged, it passed 150 of 150 beside
  12 busy loops on Linux: the Linux workspace never slept that long. That the macOS runner did is inferred from the
  message, not measured.
- No request called back twice. Section 1.5's tests now pin that count without any timing.

### 1.5 ClipLoader deterministic lifetime tests (every lifetime and cancellation path; this branch)

**Seams** (test-only, null in the app; `Audition.h` `ClipLoader::TestSeams`): `loadBegun` (loader thread, a request
taken), `blockRead` (loader thread, block n read and not yet fed), `destructionBegun` (destroying thread, after the stop
flag, before the join). A test holds the loader at a seam with a gate and opens it itself. **No test sleeps or depends on
how long anything takes**; every wait is for an event, bounded at 60 s for a hang.

`tests/unit/test_engine.cpp`, five test cases, eleven paths:

| Path | Test, section | What is required |
|---|---|---|
| Destroyed while loading, before the hand-over is due | "…calls back inside the destructor, never after it" / "stopped before the early hand-over was due" | exactly 1 callback, during destruction, with the 16,384 frames loaded |
| Destroyed as the hand-over becomes due | same / "stopped as the early hand-over became due" | exactly 1 callback (the hand-over), during destruction; the load's end does not call again |
| Destroyed after the hand-over | same / "stopped after the early hand-over" | 1 callback before destruction, none after; the clip ends at the 2 blocks loaded |
| The INV-01 pattern written correctly | same / "the INV-01 pattern, as it must be written" | no request answers twice; which answers is not assumed |
| Destroyed while queued (not begun) | "a request not begun when the loader is destroyed is dropped" | 0 callbacks; its file is never opened |
| Cancel, then ask again | "a newer request makes the older ones obsolete" / "cancel, then ask again" | the stopped request and the never-begun one: 0 callbacks; the last: 1 |
| Replaced while its hand-over block is read | same / "an obsolete request whose hand-over comes with the block it was reading" | that request: exactly 1 callback, with its own sample id |
| Two requests for one clip | same / "two requests for one clip" | 1 callback each, different clip objects; the first ends where it stopped |
| Cached hit | "a cached clip, a missing file and a damaged file" | 1 callback with the cached clip itself; no file read |
| Missing file; damaged file | same | 1 callback each, no clip, an error text |
| A callback that asks for the next clip | "a callback may ask for the next clip" | no deadlock; 1 callback each |

Not covered: the path for a file whose length is unknown before decoding (`ClipLoader.cpp:127` to 143; no seam in it);
`prefetch` beyond its use as the busy load; anything on macOS or Windows.

**Results** (implementation-reported; code at `51e8cd76`; Linux x64 cloud VM, 2 cores, GCC 13.3.0, system SQLite 3.45.1):

| Run | Command | Result |
|---|---|---|
| gui build, once | `ctest -R "ClipLoader: "` | 5 of 5 |
| gui build, repeated under load | `ctest -R "ClipLoader: " --repeat until-fail:200` beside 8 busy-loop processes | 1,000 of 1,000 (200 of each), 737 s |
| ThreadSanitizer, repeated under load | the same with `until-fail:100`, `tsan` build, 4 busy loops | 500 of 500 (100 of each), **0 ThreadSanitizer reports**, 882 s (22 December 09:58 to 10:13 UTC; build of `51e8cd76`, deleted afterwards) |

**For the reviewer to decide:** whether this evidence settles "test harness, not application"; whether the loader should
also check for a newer request before handing over (it would end the one answer to a replaced request; the app does not
need it); and how many clean macOS runs of the new tests are wanted before KI-74 closes.

**Reproduce:** `svbuild.sh <worktree> gui`, then `ctest --test-dir build/local-gui -R "ClipLoader: " --repeat
until-fail:200`; for TSan `svbuild.sh <worktree> tsan` and the same in `build/local-tsan`.

### 1.6 ThreadSanitizer results

Linux x64 cloud VM, 2 shared cores, GCC 13.3.0 `-fsanitize=thread`; each test repeated with `--repeat until-fail:100`
beside 4 busy-loop processes; the `tsan` build made for the run and deleted after it. Implementation-reported.

| Code | Tests | Runs | Passed | ThreadSanitizer reports | Wall | When (UTC, 22 December) |
|---|---|---|---|---|---|---|
| `51e8cd76` | the five of section 1.5 | 500 | 500 | **0** | 882 s | 09:58 to 10:13 |
| `5afa225d` (the branch's final code; later commits are documents) | the five, and "A drive that goes away during an audition…" (section 5.3) | 600 | 600 | **0** | 915 s | 11:45 to 12:01 |

The second run is there because the loader changed after the first (`fc2e5a6e`: a test-only seam `loadEnded`, and a clip
that read short of its header is no longer cached).

Earlier, for occurrence 1 (section 1.3): the old test under TSan gave 1 report in 168 runs; with the fix 100 of 100 clean.

**Reproduce:** `svbuild.sh <worktree> tsan`; `ctest --test-dir build/local-tsan -R "ClipLoader: |A drive that goes away
during an audition" --repeat until-fail:100 --output-on-failure`; count `WARNING: ThreadSanitizer` in the output.

**What this does not show:** anything on macOS (its runtime found occurrence 1; Linux's did not abort); the whole suite
under TSan locally (CI's macOS ThreadSanitizer job runs it); the application's own callbacks under TSan.

## 2. Migration safety and database protection (P0-2)

All results implementation-reported. Code at `6e19d737`; tests run in the gui build of `ade0c891` (the same `sv_db` and
`test_upgrade.cpp`), Linux x64 cloud VM, 2 cores, GCC 13.3.0, **system SQLite 3.45.1** (KI-17), 22 December 10:33 UTC.

### 2.1 What the runner does, in order (`modules/sv_db/src/Migrations.cpp`, `migrate`, line 46)

| Step | Source | If it fails |
|---|---|---|
| A library from a newer build is refused | line 53 | nothing written |
| Every recorded migration must be this build's script, by SHA-256 | lines 59 to 66 | refused, nothing written |
| Backup first: `backups/<name>-v<N>-<time>.sqlite` through SQLite's backup interface | line 78; `Database.cpp:209` | the partial file is removed (`Database.cpp:226`), the upgrade stops |
| **New:** the backup is read back: it opens, is at the version being left, passes `PRAGMA integrity_check` | lines 79 to 97 | the backup is removed, "nothing was changed", the upgrade stops |
| All pending scripts and their records in **one transaction**, foreign keys off | lines 100 to 114 | rolled back |
| `PRAGMA foreign_key_check` before the commit | line 116 | rolled back |

The application opens a library only through this (`openLibraryDatabase`, `Migrations.cpp:191`).

**Changed on this branch, in the lead's module, for the lead's review:** `51e8cd76` and `6e19d737` (the partial backup
removed; the read-back). The lead accepted both on 22 December about 11:00 UTC and records the read-back as ADR-0034
(Proposed). Found by the new tests: before, a backup that failed on its first write left a 0-byte file with a
backup's name in `backups/` (tests 142 and 143 failed at `d63be8c6`).

### 2.2 Database migration failure and recovery tests (`tests/unit/test_upgrade.cpp`; fault injection in `tests/unit/FaultVfs.h`)

Every test starts from the schema-7 fixture `tests/fixtures/legacy/library-532f7f9-schema7.sqlite` (written by build
`532f7f9`), copied; "as it was" means the library file's SHA-256 or every row of every table, as each test says.

| Case | Test (line) | Method | Result |
|---|---|---|---|
| Killed during migration | "…the process killed inside any migration…" (987) | a child process is sent SIGKILL after the script of migration 8, 9, … newest ran, before the commit; the parent then checks the file, the backup, and upgrades | Passed, 0.63 s; 7 kill points |
| Disk too full for the backup | "…a disk too full for the backup…" (1022) | child process with `RLIMIT_FSIZE` 64 KiB | Passed |
| Backup cannot be made | "…when the backup cannot be made…" (1058) | a file where the folder should be; first backup write `SQLITE_FULL`; `SQLITE_IOERR_WRITE` after 40 writes | Passed (failed before the fix) |
| Disk full or device error during the migration | "…at any write of the library…" (1106) | the upgrade is repeated, failing from write 1, 2, … of the library's files (database, WAL, shm) to the last | Passed, 29 s, 3,812 assertions: 197 attempts each for disk full and device error; 131 left schema 7 with every row unchanged, 66 ended fully upgraded (the failure came after the commit); a clean upgrade writes 196 times |
| Read-only volume | "…every write refused at SQLite's file layer" (1161) | every write returns `SQLITE_READONLY` | Passed |
| Read-only folder, the system's refusal | "…a folder this user may not write to…" (1176) | `chmod` | **Skipped here** (the workspace runs as root, which ignores permissions); it runs where tests are not root |
| Recorded migrations altered | "…recorded migrations are not this build's…" (1196) | a checksum changed | Passed |
| Reading the backup back writes nothing (ADR-0034) | "…reading the backup back before migrating writes nothing to it…" | the backup is compared, by SHA-256, with a copy the test makes through the same backup interface and never reads back; the folder is listed | Passed, 0.07 s (full suite, `5afa225d`) |
| A backup that fails its check (ADR-0034) | "…a backup that does not pass its check stops the upgrade…" | an index page of the library is overwritten in the file; the backup copies it; the read-back's integrity check finds it | Passed, 0.02 s (full suite, `5afa225d`) |
| Earlier tests, unchanged | lines 437, 508, 687, 868: every released schema (2 to 7) to the newest with backup, integrity and foreign keys checked; a failed upgrade rolled back; the backup restores; a newer library refused | | Passed |

`ctest -R "Migration safety|upgrade|Upgrade|migration|Migration|backup|Backup|schema"`: **59 of 59, 1 of them the skip
above**, 78 s (at `ade0c891`, before the two ADR-0034 tests were added; those ran in the full suite, section 6).

**Which of these run on Windows.** Written to run there (not yet run there): the backup that cannot be made (three
sections), the sweep over every write, the read-only volume at SQLite's file layer, the altered record, the two ADR-0034
tests, and the earlier tests. **Not on Windows** (compiled out, `#if ! defined(_WIN32)`, lines 986 and 1175): the kill
inside each migration and the disk too full for the backup (both use `fork`), and the read-only folder by `chmod`. So on
Windows no test kills the process during a migration, and no test uses the system's own refusal of a write. `FaultVfs`
wraps the platform's default SQLite file layer and has never run on Windows.

**Original criterion** (lead, 22 December 08:57): "tests for kill-during-migration, backup failure, disk full, read-only
volume proving a schema-7 library is intact or restorable byte for byte".

**Limitations.** (1) The kill points are inside the transaction; a kill during the commit itself or a power loss (lost
writes that were reported as written) is SQLite's WAL guarantee and is not simulated. (2) The read-back checks version and
integrity, not that every row equals the library's. (3) After migrating, the runner checks foreign keys, not
`integrity_check`, on the library (a proposal for the reviewer, not built: it costs a full read of a large library at every
upgrade). (4) The kill and `RLIMIT` tests use `fork` and do not run on Windows. (5) **None of these tests has run on macOS
or Windows, nor on SQLite 3.55.0**: the next CI run is the first.

**Reproduce:** `svbuild.sh <worktree> gui`; `ctest --test-dir build/local-gui -R "Migration safety" --output-on-failure`;
the sweep's counts: `build/local-gui/tests/sv_tests "Migration safety: the disk full*"`.

## 3. Reviewer decision Q3: acceptance of the SQLite 3.55.0 pin (ADR-0029)

The full package is `docs/parallel/SQLITE-3.55.0-ACCEPTANCE.md`; this is its index. All implementation-reported.

- **What is decided:** `cmake/SvDependencies.cmake:29` to 37 pins `sqlite-amalgamation-3550000.zip` by SHA3-256 (commit
  `1b693c2b`), replacing 3.50.4, for KI-73 (WAL-reset corruption, fixed in 3.51.3) and KI-71 (GCC UBSan report, worked
  around upstream from 3.51.0).
- **Original criterion** (ADR-0029 and the proposal's section 8; package section 7): the archive hash matches sqlite.org;
  the source is the released `sqlite3.c`; CI passes on all systems apart from the intended failures; the guard test passes
  everywhere; a library and its backup written by the new build open in 3.50.4 with integrity ok; SV-R03 and SV-R26 limits
  unchanged; registers updated.
- **Guard test:** `tests/unit/test_db.cpp:92`, "The pinned SQLite has the WAL-reset fix: 3.51.3 or later (KI-73)": the
  linked library is 3.51.3 or later and is the header compiled against; skipped, never passed, on the system SQLite.

| Evidence | Where | Result |
|---|---|---|
| Pin alone, PR #14, run 49201733924, head `1b693c2b` | package section 5 | 5 of 5 jobs succeeded; "SQLite 3.55.0" printed on Linux, macOS, Windows |
| Integrated beta, run 49446656675, head `e1db3339` | section 5 | only the intended failures; guard Passed in all four test jobs |
| Linked version per job, run 50951330923, head `b04b31bd` | section 5 | macOS 157291189305, Windows 157291189321, Linux ASan 157291189259: "SQLite 3.55.0", guard Passed. **macOS ThreadSanitizer 157291189299 (read 22 December 10:35 UTC, now complete): guard test #12 Passed, so 3.51.3 or later and header equal to library; the version text is not printed in that job; 698 tests, 4 failed, the four intended** |
| Downgrade check, 22 December, Linux, `asan` build on 3.55.0 at `bbf1cbae`'s code | section 6 | the migrated library (schema 14) and its schema-7 backup open in 3.50.4, integrity ok, 13 `sample_files`, 4 `sample_user`; 3.50.4 wrote to the library and 3.55.0 reopened it; 39 of 39 database tests on that build |
| KI-71 | section 4 | 3.50.4 reproduces CI's report at `sqlite3.c:80248:14`; 3.55.0 gives none |

- **Procedure to repeat:** package section 7, items 1 to 6; the downgrade method is section 6 (three steps).
- **Limitations:** the KI-73 race itself is not reproduced (no test can time it; section 3); the 3.50.7 backport is not
  verified; the archive hash was read from sqlite.org through a page summary, not by a download from this workspace;
  local test runs link the system 3.45.1 except the 22 December `asan` build; the downgrade check was not run on a Mac;
  no step prints the version from the packaged application; **section 2's new migration tests have not yet run on 3.55.0**.

## 4. Reviewer decision Q2 (Stream 1's part): ADR-0031, ADR-0032, ADR-0033

All three are "Proposed" by the lead and implemented. Results implementation-reported. Cross-platform: the tests named
ran in integration run 50951330923 (`b04b31bd`, 22 December) on macOS, Windows, Linux ASan and macOS ThreadSanitizer,
whose only failures were the intended ones (and four export tests on Windows, reported to the lead then); I read the
ThreadSanitizer job's log (157291189299) for this record and not the other three again.

### 4.1 ADR-0031: slice markers in `virtual_slices` (migration 13)

- **Decides:** where the editor's slice markers live; a slice is an ordinary virtual sample with its own recipe and
  `variation_of_id`; `sv_virtual` owns the writes, one transaction and one undo step per command; automatic detection
  never removes or moves a user marker or a marker that has a slice; making slices twice makes no duplicates.
- **Implemented:** `schema/migrations/0013_slice_markers.sql` (33 lines, `e8620efb`; byte-identical to
  `schema/proposed/C-slice-markers.sql`, compared with `cmp` on 22 December); `modules/sv_virtual/src/Slices.cpp`:
  `saveSliceMarkers` 244, `replaceDetectedMarkers` 274, `makeSlices` 317, `saveSliceVersions` 398.
- **Tests:** `tests/streams/organisation/test_slices.cpp`, 11 cases (lines 122 to 700): validation and order (154), rule 4
  (237), independent slices and no duplicates (285), deletion in both directions (479), refusals (522), the write guard
  (629), no library file changed (700). Upgrade: `test_upgrade.cpp:868` takes every released schema through 13.
  `ctest -R "organisation: Slices|organisation: INV-01: slice"`.
- **Not covered:** `tests/streams/editor/tools/check_slice_storage.py` (the lead's 14 checks) is run by hand, not by
  ctest; more than 4,096 markers is refused by a design bound, not a measurement; no test with a real long recording;
  slice names have no approved design (owner question in B's record).

### 4.2 ADR-0032: organisation undo records, version 2

- **Decides:** how undo records rows that the row-image scheme could not: the marker and history tables as whole groups
  per virtual sample, recipes only as created, a new recipe version as three fields; a record holding any of these is
  version 2, refused whole (`newer_version`) by a build that does not know it; version-1 records keep their bytes.
- **Implemented:** `modules/sv_virtual/src/ChangeSet.cpp`: the version written 438, an unknown version refused 477, a
  version-1 record holding version-2 rows refused 503, the table rules `checkTableRules` (about line 204), conflict on
  apply 673.
- **Tests:** `test_slices.cpp`: undo and redo restore the exact rows (372), undo refused when the slices changed since
  (437), records keep to the table rules (597); `test_backup_acceptance.cpp:285` (a schema-14 library holding version-2
  records); and new on this branch, section 5.2's property test (seeded sequences of every command, slice commands
  among them, with every undo and redo compared table for table).
- **Not covered:** an older build reading a version-2 record is shown only by the version check in this build, not by
  running an older build; undo across an editor save between steps is refused by design and is outside the property test.

### 4.3 ADR-0033: audio-hash successions (migration 14)

- **Decides:** when a rescan gives a file a new decoded-audio hash while its bytes are unchanged, the scanner records
  old and new hash, method, decoder and evidence (`frames_identical`, `frames_differ`, `not_checked`) in the same
  transaction; rows are history (a trigger refuses UPDATE); nothing is carried over automatically (Q55, Q57 with the owner).
- **Implemented:** `schema/migrations/0014_audio_hash_successions.sql` (43 lines, `0f3a3656`; byte-identical to
  `schema/proposed/A-audio-hash-successions.sql`, `cmp`, 22 December); `modules/sv_library/src/Scanner.cpp`: table
  detection 30, the reader `audioHashSuccessions` 34, the insert 150; `Library.h:146`.
- **Tests:** `tests/unit/test_scanning.cpp:821` (recorded with evidence, through the test-only method and decode hooks)
  and 916 (a database without the migration scans as before); Stream 3's
  `tests/streams/similarity_service/test_keep_preview.cpp:94` reads real scanner output. `ctest -R "uccession"`.
- **Not covered:** no shipped decoder or method has changed yet, so every succession in a test comes from the test
  hooks; evidence `not_checked` is written when the old method cannot be computed, which no shipped method can cause
  today; nothing run on the owner's library.

## 5. P1 items (parked after D-54 put P0 first; committed, targeted tests only)

All implementation-reported; gui build, Linux cloud VM.

### 5.1 Row drag carries the row's identity (`d7318e38`)

- Before: `Browser` kept two row indices from mouse-down to mouse-up (`app/gui/Panels.cpp`). A list made again while the
  button was down (a scan ending, an edit elsewhere) made them name other rows.
- Now: the drag holds the dragged row's id and kind and the id and kind of the row the insert line stands before, or "the
  end" (`AppModel::RowIdentity`, `manualIdentity`, `manualIndexOf` in `app/gui/AppModel.h`; `Browser::setReorderTarget`,
  `syncReorder`, `dropReorder` in `Panels.cpp`). Indices are derived at paint, at each drag event and at release. A held
  row that is gone ends the drag; a line whose row is gone moves nothing.
- Test: a check in the app's integration self-test (`app/Main.cpp`, "Row drag by identity"): with another row removed
  while a row is held, the release moves the row that was picked up to where the line stood; held row removed, nothing
  moves; line's row removed, nothing moves; Undo restores the saved order each time. Result: ok; the self-test exit 0, 0
  checks failed.
- Limits: the check drives `previewReorder` and `dropReorder`, not real mouse events; that the old code fails the check is
  reasoned from the source (its index would be past the end of the shorter list), not run. No screenshot changed.

### 5.2 Undo/redo property test (`ade0c891`, `tests/streams/organisation/test_undo_property.cpp`; design: Stream B's checkpoint)

- A real scanned library per sequence; 36 commands with valid and invalid arguments (nodes, items, smart folders, saved
  searches, virtual samples, Recently deleted, slice markers and slices, icons, backup and both restores, collection export
  and import, batches including abandoned ones, collapsing); bursts of undo and redo. The ten organisation tables are
  compared as stored after every command with the test's own record; `canUndo`, `canRedo`, `undoCount` against the record;
  every library file's size and time after every command, SHA-256 and the catalogue rows every 25 and at both ends; at the
  end undo everything, redo everything, reopen the database and compare again.
- Results: 40 seeds of 250: 8,816 commands, 4,493 recorded steps, 4,881 undos, 2,762 redos, longest history 134, 27 s.
  3 seeds of 900: 2,409 commands, 1,633 steps, 1,245 undos, 642 redos, 432 steps dropped at the bound of 200, 10 s. Every
  command that records steps recorded at least one. **It found no defect.**
- Limits: the test has not been shown to fail on a seeded fault (no mutation run), so "found nothing" is weaker than it
  reads; outside it by design: `deleteVirtualSamplesNow`, the editor saving a version between steps, `UndoSession`'s
  ordering with the metadata undo, the byte bounds of the history; `collapsed` is left out of the comparison (D-39).
  Reproduce one sequence: `SV_UNDO_PROPERTY_SEED=<n> sv_tests_organisation "Undo property: one sequence*"`.

### 5.3 A drive that goes away mid-scan, mid-audition, mid-migration (`fc2e5a6e`)

- Mid-scan (`tests/unit/test_library.cpp`, two tests, "[volume]"): after a complete scan of 24 files with the person's
  ratings on some, a full rescan in which the library's folder is moved away at the 6th file found by the walk, or at the
  6th file decoded. Required and found: no crash; every row keeps its id, UUID, path and content hash; no row "missing";
  the person's rows unchanged; integrity ok; the next scan reports "offline"; after the return one scan leaves all 24
  analysed; every file's SHA-256 unchanged. Passed, 0.5 s and 0.7 s.
- Mid-audition (`tests/unit/test_engine.cpp`, "A drive that goes away during an audition…"): the file is cut short while
  the loader holds one block and its folder is moved away. Found while writing it: **a clip that read short was cached as
  the file's whole audio**, so it would have kept playing short after the drive returned. Changed (`ClipLoader.cpp`,
  `AudioClip::shorterThanHeader`): such a clip plays and is not cached. Required now: one callback with what was read; a
  request while away answered once with an error; the whole file loads after the return. Passed.
- Mid-migration: not a separate test. A database whose drive fails is section 2.2's device error at each of 197 writes.
- **Not simulated anywhere:** a read that blocks or returns a device error inside a decoder on a file already open, a
  forced unmount, the application's interface during any of this, macOS volume events. These need a real drive: an owner
  question, not something to run here. The three tests are skipped on Windows (an open file cannot be cut or its folder
  moved there).

## 6. Builds and runs behind this record, and the full suite

All in the cloud workspace through the shared build slot (wall time includes waiting for it).

| Build or run | Code | Compile | Wall |
|---|---|---|---|
| gui build | `70480657` | 238 s | 405 s |
| gui build, incremental | `d63be8c6` | 13 s | 192 s |
| gui build, incremental | `51e8cd76` | 22 s | 64 s |
| tsan build (deleted after its run) | `51e8cd76` | 104 s | 114 s |
| TSan repeats, 500 runs | `51e8cd76` | | 882 s |
| gui build | `ade0c891` | 237 s | 551 s |
| gui build, incremental | `5afa225d` | 14 s | 602 s |
| **full gui suite** | `5afa225d` | | 360 s of tests, 1,154 s wall |
| tsan build (deleted after its run) | `5afa225d` | 71 s | 705 s |
| TSan repeats, 600 runs | `5afa225d` | | 915 s |

No CI run was started by this stream.

**Full suite, gui build, `5afa225d`, 22 December 11:22 to 11:28 UTC, system SQLite 3.45.1** (`svtest.sh <worktree> gui`): 727
tests; 719 passed; **4 failed, the four intended gating failures** (224 key/0.3.0; 308 the S-5 harness; 375 the S-5 harness
finding H1; 720 ai_dsp_port_validation_report), unchanged and visible; 4 skipped: 12 the SQLite guard (system SQLite,
KI-17), 149 the read-only folder (root), 411 and 480 two export tests that need a real read-only destination and a real
full volume. The app's integration self-test at `ade0c891`'s code: exit 0, 0 checks failed; the editor, export and
evidence self-tests were not run on this branch.
