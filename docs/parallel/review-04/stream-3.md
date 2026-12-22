# Review 04: Stream 3 (Product, Export and Beta Integration; former Stream F)

For the independent reviewer (owner direction D-54). Written 22 December 2026 on `integration-work/F-d52`, from
`origin/integration/2026-12-14` at `e392b525`. Line numbers are at `5adeae08`, the last commit on that branch that
changes code or tests.

**Everything here is implementation-reported. Nothing is assumed accepted.**

**Second edition, 22 December 2026 (owner direction D-55).** New: A.6 (export transaction and recovery, with the
fault table), B.3 rewritten (dither: measurements, then the proposed policy), D (changed expectations). Line
numbers in the sections written for D-54 are still those of `5adeae08`; the D-55 sections name tests and
functions instead of lines.

**Where it was run.** Unless a CI run is named, results are from the development cloud workspace (Linux x86-64,
GCC 13, RelWithDebInfo), with the lead's queue scripts: `svbuild.sh <worktree> gui`, `svtest.sh <worktree> gui
[-R <pattern>]`, and `svrun.sh` with `F-scripts/selftests.sh` for the app self-tests. The branch has had no CI
run. Per section, "cross-platform" says which CI run covered the code, or that none did.

**Contents**
- A. Export integrity (A.6: the export transaction and recovery, D-55)
- B. Engineering decisions that are Stream 3's: Q2 (ADR-0028 and ADR-0030), Q61 (pack-QA content limits), Q25
  (dither: measurements and the proposed policy, D-55)
- C. Whole-run results and how to reproduce them
- D. Changed expectations in existing tests (D-55), old and new text
- Appendix: [narrow-string paths across the tree](stream-3-appendix-narrow-paths.md)

---

## A. Export integrity

### A.1 Failure safety

**Criterion (owner, D-52, verbatim):** "Ensure export failures never leave incomplete or misleadingly successful
packs." No numeric threshold. Stream 3's reading, for the reviewer to accept or correct: after any failure,
nothing at the destination looks like a finished pack (no pack folder, no archive, no manifest); the job is
reported failed or stopped with its reason; no item is reported written; what cannot be removed is the export's
own hidden, marked staging folder.

**Superseded in part by A.6 (D-55):** the order of the commit steps and the start-up recovery described there
replace what this paragraph says about them; the tests of this section still pass, with the one change listed
in section D.

**How an export was written at `5adeae08`** (`modules/sv_export/src/Exporter.cpp`): into a hidden folder `.sv-export-<job id>`
beside the target, with a marker file first; the manifest is written last; the payload is then renamed into
place; a `committed` note is written (line 986); the staging folder is removed. Start-up clean-up
(`cleanUpStaging`, from line 1030) removes only folders it can prove are the app's.

**Tests** (`tests/streams/export/test_failure_safety.cpp`):

| Test (line) | What it does | Cases |
|---|---|---|
| "no failure of the destination leaves anything that looks like a finished pack ..." (114) | 11 failure points through the fault-injecting test file system (`FaultFs`, `tests/streams/export/ExportTestSupport.h`): disk full in the first file, in a later file, at the end; the volume removed in the first file, at the end; permission denied for a file (the archive, for a ZIP), for the staging folder; the final rename; fsync; stopped once the first file is open; stopped before anything is written. Each as folder and ZIP, manifest inside and beside | 44 |
| "a destination that refuses the names ..." (173) | a pack named with `?` on the Windows-names emulation | 4 |
| "when a source or a render fails ..." (198) | one item fails: `completed_with_errors`, the manifest lists and counts the failed item. Every item fails: the job fails, nothing is written | 8 |
| "the process ended in the middle of an export ..." (259) | a separate program, `sv_export_abort_helper` (`tests/streams/export/export_abort_helper.cpp`), runs one export and calls `std::_Exit` when the export creates its N-th file, for every N. Then the destination is inspected and the start-up clean-up is run | 7 + 7 + 3 + 4 = 21 (folder inside, folder beside, ZIP inside, ZIP beside) |
| `tests/integration/export-contracts/test_export_service.cpp` "failure safety in the app ..." (1227) | the app's export service: the destination removed after planning; stopped before it starts. The job row in `export_jobs` is `failed` or `cancelled`, with the reason in `report_json` | 2 |
| app self-test (`app/Main.cpp`, `--export-selftest`) | the sheet shows a failed export as "Export ended", "Failed", "Nothing was written" | 4 checks |

**Raw results** (`5adeae08`, Linux): all of the above pass. `svtest.sh <wt> gui -R "failure safety"`: 5 tests
passed, 0 failed. Assertion counts are in the test log (`build/local-gui.test.log`); the crash test alone made
576 assertions in the first run on the branch, before it was corrected.

**Defects found by these tests, and fixed**

| # | Defect | Since | Fix (commit; file:line) | Result before | Result after |
|---|---|---|---|---|---|
| 1 | An export none of whose files could be written still wrote a pack holding only a manifest, and was reported `completed_with_errors` | `0548a374`, 1 December (the first exporter) | `0d999f62`; `Exporter.cpp:910` (`nothing_written`) | state `completed_with_errors`; a folder with a manifest at the destination | state `failed`; nothing at the destination; each item keeps its own error |
| 2 | A failed job's report structure still carried the manifest text built before the failure | `0548a374` | `0d999f62`; `Exporter.cpp:767` | `manifestJson` not empty | empty |
| 3 | The sheet's report page told a failed export "Read back: 0 problems", "Pack QA on the written pack: 0 errors", and "Every file was read back and checked" | `a1f80821`, 15 December | `bb9c65fa`, `8edd60a9`; `app/gui/ExportSheets.cpp:1707` (`reportStateWord`) and the report page below it | as quoted | "Nothing was written"; no pack-QA line; "The export did not complete, and no pack was left at the destination" |
| 4 | A process ended while the staging marker was being written left an empty hidden folder that the clean-up would never remove | `0548a374` | `5adeae08`; `Exporter.cpp:1051` | the folder stayed, reason "no marker file" | removed when empty or holding only an empty marker; a folder holding anything else is still left (`test_staging.cpp`, six look-alikes) |

**An expectation changed by the stream that owns it** (for the reviewer to accept or reject).
`tests/streams/export/test_rendering.cpp`, section "the renderer's own error reaches the item unchanged":

| | As written before | As changed in `8edd60a9` |
|---|---|---|
| When all 7 items fail | `REQUIRE (rep2.state == JobState::completedWithErrors)` | `REQUIRE (rep2.state == JobState::failed)`, `destinationError.code == nothing_written`, no item done, nothing at the destination |
| Result at `e392b525` | passes | would fail |
| Result at `0d999f62` (defect 1 fixed, expectation not yet changed) | **fails**: `2 == 1` at `test_rendering.cpp:410` (raw: "job: failed (nothing_written: none of the 7 files could be written ...)") | passes |

It is a behaviour test of the stream's own module, not a measured criterion. The section's own subject (each
item carries the renderer's error unchanged) is still asserted. Reproduce: `svtest.sh <wt> gui -R "rendering
failures are per item"` at each commit.

**Cross-platform.** Not run on any CI platform: `integration-work/F-d52` has had no run. The crash test starts a
second program with `runProgram`, which has a Windows branch, but that has not been exercised with this helper.

**Not covered, and risks**
- **The two-rename window.** With the manifest placed beside the pack, the pack is renamed into place and then
  the manifest. A process ended between the two leaves a pack without its manifest. The helper stops only when a
  file is created, so this is not tested. Risk: a complete-looking pack folder whose manifest is still in the
  staging folder.
- **Power loss.** Data the system has not flushed. fsync is called (and its failure is tested), but no test cuts
  power.
- **A real removed volume, a real full disk.** Emulated only. A real small volume is used by one older test on
  CI (`test_real_disk_full.cpp`, skipped locally: no `SV_TEST_SMALL_VOLUME`).
- **Windows and macOS** for everything in this section.
- **Replace.** An export that replaces an existing pack and fails is covered by older tests
  (`test_staging.cpp`, "replace: a failed commit puts the previous export back"), not by the new matrix.

### A.2 Source files unchanged (rule 1)

**Criterion (CLAUDE.md rule 1):** "Source audio is read-only ... Tests hash every fixture before and after."

- `tests/streams/export/SourceGuard.h:13`: a guard that hashes every source file when a library fixture is built
  and again when it is destroyed; the test fails on any added, removed or changed file. Carried by every library
  fixture of the export tests (commit `2b02cccd`).
- `tests/integration/export-contracts/IntegrationLibrary.h:63`: the same in the integration library's
  destructor, so every integration test of export, previews and the read-back checks it.
- One test changes its sources on purpose (a moved, a grown and an edited file, to show pack QA catches them) and
  says so with `accept()`: `tests/streams/export/test_pack_qa.cpp`, "missing and changed sources".
- The app's export self-test hashes the showcase library (12 files) at the start, after previews, after kit
  drops, after a failed export and at the end.

**Raw results:** every guarded test passes at `5adeae08`. The first run with the guard (`8edd60a9` tree) found no
test that changed a source.

**Not covered:** tests without a source library (naming, Unicode, the pack-builder model); the organisation,
editor and similarity tests of other streams; anything on a real library.

**Cross-platform:** not run on CI yet.

### A.3 Names the destination refuses

**History (CI runs, from `docs/parallel/INTEGRATION-TESTS.md` on `develop`)**

| Run | Head | Windows result | What it showed |
|---|---|---|---|
| 24 (50951330923) | `b04b31bd` | 676/684: four profile read-back tests failed at `test_export_service.cpp(597)`, job `failed`, no error text | The four profiles that plan with APFS name rules (generic-folder, sfz, decent-sampler, ableton-push-3); the test's names carry `?`, `*` and a trailing dot. Cause inferred, not read |
| 25 (50962910116) | `9b458182` (with fix `8d8ce959`) | 690/695: three of the four pass; the log shows the probe's refusal ("... has the character *") | Cause confirmed. ableton-push-3 failed at a test line that joined a narrow string to a path (a test defect; fixed in `6329a85a`) |
| 26 (50972931882) | `e392b525` | 693/697: all nine read-back tests pass | macOS 710/714, Linux ASan/UBSan 705/709, macOS TSan 707/711: only the four intended failures on every job |

**The defect.** Since `0548a374` (1 December) nothing checked a plan's names against the destination's own file
system. An export planned with rules more permissive than the destination (APFS rules on Windows; by the same
reasoning on an exFAT or FAT32 card on macOS) started and then failed when it created a name with
`" * : < > ? \ |` or a trailing dot or space.

**The fix** (`8d8ce959`; `modules/sv_export/src/Exporter.cpp`): `probeNameFeature` (line 248) creates one probe
file per risky feature the plan's names have, in the destination folder, looks for it under its own name and
under the name the feature would be changed to, and removes it. `unacceptedNamesAt` (line 276) collects the
names; the pre-flight refuses with `name_not_accepted` (line 546) before anything is written. Plain names are
not probed. Windows device names (`CON`, `NUL`, `COM1` ...) are refused by rule and never probed, since
`5adeae08` (`Exporter.cpp:304`, `NameRules.cpp:32`).

**Tests:** `tests/streams/export/test_destination_names.cpp`, five tests (lines 78, 127, 153, 187, 215), through
`Faults::windowsNames` (an emulation of Windows names over the real file system) and on the real file system.
The nine profile read-back tests plan again with NTFS rules when the destination refuses the profile's names.

**Cross-platform:** the probe and four of the five tests ran on Windows, macOS and Linux in run 26. The
device-name rule and its test (`5adeae08`) have not run on CI.

**Not covered, and risks**
- A real exFAT or FAT32 volume on macOS: reasoned, never tested.
- The emulation looks only at the last path component and ASCII; it is not Windows.
- The probe writes a file into the destination folder and removes it. If removal fails, the pre-flight reports
  it (`case_probe_failed`) and names the file.
- Names with combining marks, emoji and right-to-left text, and non-ASCII paths over 260 characters, on Windows:
  not tested beyond the existing Unicode and path-length tests.

### A.4 Labels: what is not verified says so

**Criterion (owner, D-52):** "Clearly label every hardware export format that has not been tested on a physical
device." and "Do not claim mono export compatibility until the channel processing validation is accepted."

- One source for every label: `modules/sv_export/src/Programs.cpp:144` (`programUnverifiedNote`, with the code
  and the screen label beside it) and `modules/sv_export/src/ExportService.cpp:32` (`profileScreenLabel`,
  `profileUnverifiedIssueCode`, `profileUnverifiedNote`). The plan warning reaches the manifest (`issues`) and
  the stored job report (`plan_issues`).
- Mono: `ExportService.cpp:492` refuses an export that asks for one channel while `monoConversionValidated`
  (`ExportService.h`) is false.
- Tests, `tests/integration/export-contracts/test_export_service.cpp`: "labels: every profile and every program
  format ..." (1026: 9 profiles, each with all three program formats, checked in the plan, the manifest and the
  job report), "a kit's program format is labelled too" (1126), "nothing writes or claims mono ..." (1154).
- Found and fixed (`bb9c65fa`): SFZ and Decent Sampler programs had no label; the service accepted a request
  for mono.

**Limits:** the tests check the label functions' text and the JSON, not pixels. The mono text check is a word
scan of named files, not an understanding of the text. The generic folder has no label by design. "Untested in
a player" for SFZ and Decent Sampler is Stream 3's wording, with the owner as question S3-2.

**Cross-platform:** not run on CI yet.

### A.5 Read-back of every profile

Unchanged since Review 03's follow-up: `tests/streams/export/profile_readback.py` (Python, no code shared with
the exporter) against 34 rules in `docs/research/export/FORMAT-RULES.md`, one integration test per shipped
profile (`test_export_service.cpp:693` onward). All nine passed on Windows, macOS and Linux in run 26. Passing
shows a written export follows what is written down; **no export has been loaded in a player or on a device.**
Known difference: the Polyend Tracker profile writes a stereo source in stereo while its unverified fact lists
mono only (pack QA warns).

### A.6 Export transaction and recovery (D-55, review-04 finding 1): `export-transaction/1`

Implementation-reported, Linux cloud workspace only. Code: `59ece0e3`, `b9c31ae4`, and the flushes between the
steps (lead review of 22 December) in the commit that adds this section.

**The defect.** Before D-55 the pack was renamed into place first and its beside-manifest second. A process
ended, or a volume removed, between the two renames left a pack that looked finished without its manifest. The
service also never ran start-up clean-up, and a job left `running` in `export_jobs` stayed `running` for ever.

**The choice, and why.** The pack (the folder or the ZIP) is the completion marker: it is the **last** thing put
at the destination, by one rename. Everything else an export needs there (the beside-manifest, and the previous
export moved out of the way) is in place, and flushed, before it. So: *no pack at the destination means no
export; a pack at the destination means every required file is there.* The alternative, committing pack and
manifest as one unit, is not available: they are two directory entries beside each other in the user's folder,
and no file system the app targets renames two entries atomically. A separate "complete" marker file left at
the destination was rejected because a person looks at the pack, not at a marker, and device formats do not
expect extra files. The cost of the choice: between two steps a beside-manifest can exist without its pack. It
does not look like a pack, the app's reader never treats a manifest without a pack as an export, and recovery
removes it (only if its SHA-256 is the one this export sealed).

**States and the order of every commit step** (`modules/sv_export/src/Exporter.cpp`, the commit section from the
comment "The commit (export-transaction/1; D-55)" on; names in `Exporter.h`). "Flush" is `syncDirectory` of the
destination folder.

| # | Step | On disk after it | State |
|---|---|---|---|
| 0 | Staging: hidden folder `.sv-export-<job id>` at the destination with the marker `sv-export-staging.json`, then the payload and the manifest written inside it, files and staging folder flushed | destination unchanged except the hidden folder | *staging* |
| 1 | `sealed` written in the staging folder (format `sv-export-sealed/1`: job id, target name, beside-manifest name, the manifest's SHA-256, whether a previous export is being replaced); staging folder flushed | as above | *sealed* |
| 2 | Only with a confirmed replace: the previous pack, then the previous beside-manifest, renamed into `<staging>/replaced/` (never deleted here) | the previous export is inside the hidden folder | *previous aside* |
| 2s | Only with a replace: **flush**. Fails → step 2 undone, job failed | | |
| 3 | Only with a manifest beside: the new manifest renamed from staging to beside the pack's place (never over a file) | a manifest without a pack | *manifest placed* |
| 3s | Only with a manifest beside: **flush**, so the pack's rename can never be on the medium without the manifest's. Fails → steps 3 and 2 undone, job failed | | |
| 4 | **The pack renamed into place (never over anything). This is the commit point.** | pack and manifest complete | *committed* |
| 4s | **Flush**, before `committed` is written and before the staging folder (which holds the previous export) is removed, so the previous export's removal can never be on the medium without the new pack. Fails → see below | | |
| 5 | `committed` written in the staging folder | | *committed, noted* |
| 6 | The staging folder (with `replaced/`) removed; flush (result not used) | only the export | *done* |

A failure at steps 1 to 4 in the running process undoes the earlier steps at once (the manifest moved back into
staging, the previous export renamed back) and the job fails; if undoing is itself impossible (the volume is
gone) the staging folder stays for recovery.

**When the flush after the commit point (4s) fails.** The pack is in place and, as far as the process can see,
complete; what is missing is the system's confirmation that it is on the storage. Decision: the export is
reported **`completed_with_errors`**, never `completed`, with `destination_error.code = "commit_not_flushed"`
and the message "the pack is in place, but the system could not confirm that it is written to the storage (…).
Do not remove the storage yet; check the pack there, or export again." (and, after a replace, where the
replaced export is kept). The staging folder is kept, without a `committed` note and with the previous export
still in it; nothing is deleted. Why not `failed`: a failed export must leave nothing that looks like a pack
(A.1), and here a pack is there, so removing it or calling it absent would both be wrong; why not `completed`:
the last guarantee was not given. The service then reads the pack back as for any written export. At the next
start, recovery finds the pack in place and tidies (`committed`).

**What marks a pack complete:** it is at its final name. Nothing else is consulted by a person or by the app.

**Recovery at the next start** (`cleanUpStaging` in `Exporter.cpp`; called by
`ExportService::recoverInterruptedExports()` at the end of `open()`, `ExportService.cpp`). For every job still
`running` in `export_jobs` (and every job whose recovery is `pending`), the staging folder at its destination is
examined. Only folders proven to be the app's are touched (marker with the job id; the look-alike tests of A.1
still pass).

| Found | Recovery does | `recovery` |
|---|---|---|
| no `sealed` | nothing was put at the destination: the staging folder is removed | `removed_incomplete` |
| `sealed`, payload still in staging (before the commit point) | the new manifest at the destination is removed, only if its SHA-256 equals the sealed one; each entry of `replaced/` is renamed back, only into a free place; the staging folder is removed | `rolled_back` |
| `committed` present, or payload no longer in staging and the pack at its place (after the commit point) | the staging folder (and the replaced previous export in it, whose replacement the user confirmed) is removed; the pack is left | `committed` |
| something cannot be undone (the previous export's place has been taken meanwhile; a file cannot be removed) | nothing is written over or deleted; the staging folder is left with the reason | `pending` (staging outcome `left`) |
| the destination folder is not there (a card not plugged in) | nothing; tried again at every later start | `pending` |
| no staging folder for the job | nothing | `none_found` |

In every case the job is recorded `failed` with `destination_error.code = "interrupted"` and the `recovery` word
above in `report_json`; its items are no longer `pending` or `done`. **It is never recorded as completed**, not
even after the commit point: the pack is then complete on disk, but nothing read it back, and the record says so
and tells the user to export again to have it checked. An incomplete export is never completed silently:
recovery only goes back, or tidies after the commit point.

**Existing files.** A previous export is touched only when the user confirmed the replace (`req.replace` from
`confirmReplace(preflight)`), is moved aside rather than deleted, and is deleted only with the staging folder
after step 5. If the replace fails midway it is renamed back, at once or by recovery. Renames are no-replace
renames; see the first answer below for where that is exclusive and where it is not.

**Two questions from the lead's review, answered from the code.**

1. *What does `renameNoReplace` do on a volume without an exclusive rename?* (`modules/sv_export/src/ExportFs.cpp`,
   `renameNoReplace`.) On macOS it uses `renamex_np(RENAME_EXCL)`, on Linux `renameat2(RENAME_NOREPLACE)`; both
   are exclusive in the kernel. Where the volume or platform answers "not supported" (macOS `ENOTSUP`/`EINVAL`,
   Linux `EINVAL`/`ENOSYS`: typically exFAT, FAT32 and network volumes), and on Windows always, it falls back to
   **check, then rename**: `exists(to)` and then `std::filesystem::rename`. Yes, there is a window between the
   check and the rename, and in it the plain rename replaces a file (or an empty folder) that another program
   put at that name. It is stated in the code comment at the fallback and in the port's comment ("atomic where
   the platform offers it; architecture §7.2"); it was **not** stated in the reviewer package or the beta's known
   limitations until this section. It needs a second writer creating the same name in the same folder within
   that window; the app itself writes one export at a time per destination. Not changed. What `std::filesystem::rename`
   does on Windows when the target exists was not run here.
2. *In recovery, when the beside-manifest cannot be read, is leaving it reported?* It was not: an unreadable
   manifest (empty hash) or one with other contents was left in place and the staging folder removed with no
   word. That is corrected: the recovery record's detail now says "'<name>' at the destination was left in place:
   it could not be read, so it cannot be told whether it is this export's manifest; no pack belongs to it" (or
   "its contents are not this export's manifest"), and the service appends it to the job's
   `destination_error.detail`. The file is still never removed (it is not proven the export's). Tests:
   `test_export_transaction.cpp`, "recovery never writes over or removes what is not the export's own", second
   and third sections.

**Fault table** (stage × fault → expected state; each row is tested for every variant that has the stage: folder
and ZIP × manifest inside and beside × fresh and replace, 8 variants; the renames are those of steps 2 to 4,
which are 1, 2, 2 or 4 depending on the variant; the flushes are 2s, 3s and 4s, which are 1, 2, 2 or 3). "As
before" means the destination's file names and bytes equal a snapshot taken before the export, including the
previous export when there is one. Test names are in `tests/streams/export/test_export_transaction.cpp` unless
another file is named.

| Stage | Fault | Destination at once | Report / `export_jobs` at once | After the next start | Test |
|---|---|---|---|---|---|
| order of steps | none | export complete, staging gone, nothing of the previous export; observed order: `sealed`, [previous aside, flush], [manifest, flush], pack, flush, `committed`, remove staging, flush | `completed` | | "the pack is the last thing put in place…" |
| each rename (2, 3, 4) | the rename fails | as before; staging removed | `failed` | nothing to do | "a rename that fails at any stage…" |
| flush 2s or 3s | the flush fails | as before; staging removed | `failed` (`io_error`) | nothing found | "a flush of the destination that fails at any stage…" |
| flush 4s (after the commit point) | the flush fails | pack and manifest as a complete export; staging kept, no `committed`, previous export in `replaced/` | `completed_with_errors`, `commit_not_flushed` | pack kept, staging tidied; `committed` | the same test |
| each rename | the volume is removed at the rename | (not reachable) | `failed`, staging reported left | as before; `rolled_back` | "the destination removed at any stage…" |
| each rename before the last | the volume is removed just after it | (not reachable) | `failed`, staging reported left | as before; `rolled_back` | the same test |
| the last rename (commit point) | the volume is removed just after it | (not reachable) | `completed_with_errors`, `commit_not_flushed` (the flush 4s fails on the removed volume) | complete pack and manifest; staging tidied; `committed` | the same test |
| each rename | the process ends just before it (helper exits 42) | no pack; previous export possibly in staging | job would be `running` | as before; `rolled_back` | "the process ended before or after any rename…" |
| each rename before the last | the process ends just after it | no pack | `running` | as before; `rolled_back` | the same test |
| the last rename | the process ends just after it | complete pack | `running` | pack kept, staging tidied; `committed` | the same test |
| file creation (every file, staging) | the process ends at file N (D-52 test, kept) | only the marked staging folder | | removed | `test_failure_safety.cpp`, "the process ended in the middle of an export…" |
| recovery | the previous export's place was taken meanwhile | | | nothing written over; previous export stays in staging; `left` | "recovery never writes over or removes…", section 1 |
| recovery | a manifest at the destination with other contents | | | left alone, and reported | section 2 |
| recovery | this export's manifest cannot be read | | | left alone, and reported | section 3 |
| recovery | the job is running in this process | | | not touched | section 4 |
| in the app, manifest beside: rename 1 at / after, rename 2 at | volume removed, then the job set back to `running` and the service reopened | no pack | `failed`; verification not passed | destination empty; job `failed`, `interrupted`, `rolled_back`; no item `pending` or `done`; no job `running`; a second start finds nothing | `tests/integration/export-contracts/test_export_service.cpp`, "export transaction in the app: an export interrupted at any stage…" |
| in the app: after rename 2 | the same | pack and manifest | not plainly completed (see results) | pack and manifest kept; job `failed`, `interrupted`, `committed` (not read back) | the same test |
| in the app | the destination is not there at the next start | | | job `failed`, `interrupted`, `pending`; put right at the start that sees the destination again | "…stays pending, and is put right when the destination is seen again" |
| restore fails in the running process as well | rename 4 fails and the rename back fails | previous export in staging, no pack | `failed`, staging left | previous export back in its place, byte for byte; `rolled_back` | `test_staging.cpp`, "replace: a failed commit puts the previous export back" |

**Results** at `c18ad0e7` (22 Dec 2026, 12:15 to 12:20 UTC): `sv_tests_export "[transaction]"`: 6 test cases,
7741 assertions, all passed (7 s); `sv_tests_integration_export_contracts "[transaction]"`: 2 test cases, 138
assertions, all passed (1 s). Targeted run (`-R "^export: |^integration: "`): 172 tests, 170 passed, 2 skipped
(the two that need a real read-only destination and a small real volume), 20 s. Whole gui suite: section C.

**The abort helper** (`tests/streams/export/export_abort_helper.cpp`) now also stops between renames:
`sv_export_abort_helper <base> <folder|zip> <inside|beside> <fresh|replace> <none|create|rename-before|rename-after> <N>`;
it ends itself with `_exit(42)` at the Nth file creation or just before or after the Nth rename. Source files:
every one of these tests snapshots the library before and compares after (`SafetyPack`, `SourceGuard`,
`IntegrationLibrary`), and the helper process's library is compared by the parent.

**Not verified, plainly.** A flush (`syncDirectory`) **asks the operating system** to write the folder's
entries to the device. It is `fsync` on the folder (not `F_FULLFSYNC` on macOS); a file system that answers
`EINVAL` to a folder `fsync` is treated as flushed; **on Windows it does nothing** (there is no folder flush;
NTFS journals its metadata, exFAT and FAT32 on Windows do not). Whether the bytes then leave the **drive's own
cache** is not controlled or tested. **Real exFAT/FAT32 media, a card actually pulled out, and power loss are
untested**: "the volume is removed" is the test file system failing every later call, and "the process ended"
is `_exit`, not a machine losing power. Windows and macOS have not run this order of steps at all (no CI run on
this branch). The tests prove the order in which the steps and flushes are *asked for*, and the state after each
injected fault; they do not prove what a medium holds after power loss.

**For the reviewer.** (1) After the commit point an interrupted job is recorded `failed` although the pack is
complete (it was not read back); the alternative is to read it back at recovery and record `completed`; not
built. (2) The 4s decision above (`completed_with_errors` with `commit_not_flushed`): accept, or prefer `failed`
with the pack left, or an attempt to take the pack back out. (3) `F_FULLFSYNC` on macOS and a real flush on
Windows (`FlushFileBuffers` on a volume or folder handle): wanted? They are slow on cards. (4) The
check-then-rename window of answer 1. (5) `ExportServiceConfig::makeFs` was added so tests can inject the fault
file system into the service; the shipped app leaves it empty and uses the real one. (6) The post-commit flush
failure has module tests only; there is no test of it through the service and the screen.

---

## B. Engineering decisions

### B.1 Q2 (Stream 3's part): ADR-0028 and ADR-0030

Both ADRs are **Proposed** (14 December, by the lead) and implemented; neither is accepted.

**ADR-0028: export renders live in the render cache as `preview_render`, held by pins**
(`docs/adr/ADR-0028-export-renders-in-the-render-cache.md`)

| | |
|---|---|
| Decides | An export's render is recorded with the existing cache kind `preview_render`. While an export job or a pack project needs it, a pin holds it (`owner_kind` `export_job` or `pack_project`). No new kind, so the approved `cache_entries` table is not rebuilt; migration 12 adds objects only |
| Alternative rejected | a new kind `export_render`, which needs the approved table rebuilt |
| Implemented | `schema/migrations/0012_render_cache.sql`; the mirror from the render store's index into the database, `modules/sv_export/src/CacheMirror.cpp:34` (owner kinds) and `:109` (kinds written); pins taken for previews at `modules/sv_export/src/ExportService.cpp:659`, released at `:692` and `:700`; session pins left by a stopped app released at open, `:352` |
| Tests | `tests/streams/export/test_database.cpp:181` "cache mirror: cache_entries and cache_pins follow the render store's index"; `tests/integration/export-contracts/test_contracts_real_providers.cpp:354` "C6 against the real provider ... once per key, pins per owner, eviction, kept area"; the export self-test's checks "the job's render-store pins were released" and "the render is mirrored into cache_entries" |
| Result | pass at `5adeae08` (Linux); in run 26 on Windows, macOS, Linux ASan/UBSan and macOS TSan |
| Not covered | Cache accounting cannot tell export bytes from preview bytes by `kind` (only through the pins' owner). Eviction under real disk pressure. A database restored from an older backup while the store on disk is newer (the mirror is rebuilt from the store; not tested as a restore). The previews' "session" owners reuse the `pack_project` owner kind with a `session-` reference, which the ADR does not mention: a design point for the reviewer |

**ADR-0030: a virtual sample exported at another sample rate is rendered at its own rate, then converted**
(`docs/adr/ADR-0030-export-rate-conversion-two-stage.md`)

| | |
|---|---|
| Decides | When the target rate differs from the source's, the export asks the renderer for the source rate in 32-bit float with no dither and no word-length reduction, then passes that render through the renderer's `convert()` for rate, word length and dither. Both steps are cache entries under their own keys |
| Alternatives rejected | resampling inside `render()` (a second resampling path to validate); refusing such items |
| Implemented | `modules/sv_export/src/Rendering.cpp:72` (`twoStep`), `:78` to `:80` (float, no dither for the first step), `:96` (the second step) |
| Tests | `tests/streams/export/test_rendering.cpp:442` "ADR-0030: ... rendered at its own rate in float, then converted" (with a mock renderer: the two calls and their settings); `tests/integration/export-contracts/test_export_end_to_end.cpp:391` (48 kHz to 44.1 kHz) and `:410` (32 kHz and 22.05 kHz to 44.1 kHz), with Stream C's real renderer; `test_export_service.cpp` "a pack project for an MPC profile ..." checks the converted lengths (22050 and 11025 frames) |
| Criterion checked | the output length: frames x target rate / source rate, rounded half to even, computed independently in `modules/sv_export/src/Verify.cpp` and by the Python validator. Audio quality of the conversion is the renderer's (former Stream C's DSP evidence), not measured here |
| Result | pass at `5adeae08` (Linux); in run 26 on all platforms |
| Not covered | The sound of the result: no listening test, and no spectral measurement in the export tests. Rates outside the pairs tested. A recipe whose own processing changes the length together with a rate change is checked only for "more than 0 frames and as decoded" |

### B.2 Q61: pack-QA content limits

**Today none is set.** `QaOptions` (`modules/sv_export/include/sv/export/PackQa.h:124`) holds the limits as
optional values with no defaults, and the app passes none (`ExportOptions::qa`, "content limits: none set").
With no limit, a check does not run, and pack QA lists it under "not run" (`modules/sv_export/src/PackQa.cpp:265`
to `:268`). Missing data is never a pass: an item without the measurement a requested check needs is reported
(`:282` to `:286`, `not_measured`).

**Proposed starting values** (owner question F-3; engineering suggestions, not derived from any measurement of
real material):

| Check | Proposed limit | Reasoning for the number | How it is measured in code |
|---|---|---|---|
| True peak | at most −1.0 dBTP | The common delivery ceiling that leaves room for inter-sample peaks and for later lossy encoding; EBU R 128's maximum permitted true peak is −1 dBTP. For one-shots a stricter or looser value is defensible; none was measured | Phase 1's `true_peak_dbtp` per file, read by the catalogue (`SourceMeasurements::truePeakDbtp`, `modules/sv_export/include/sv/export/Ports.h:30`); compared at `PackQa.cpp:297` |
| DC offset | at most 0.001 (linear; about −60 dBFS) | Small enough to be inaudible as a click at a sample's start, large enough not to flag rounding noise. A judgement, no source | Phase 1's `dc_offset` (mean, linear, worst channel; `Ports.h:32`); absolute value compared at `PackQa.cpp:300` |
| Leading silence | at most 5 ms, for one-shots | A late start that is audible as flam against a grid at fast tempos (at 170 BPM a sixteenth note is about 88 ms; 5 ms is about 6 % of it). A judgement, no source | Phase 1's `lead_silence_ms` (`Ports.h:34`); compared after `PackQa.cpp:285` |
| Loudness spread within a pack | at most 6 LU | Enough to let kicks and hats differ, small enough to flag a file exported at the wrong level. A judgement, no source | Difference between the highest and lowest `loudness_max_momentary` (LUFS, momentary maximum; `Ports.h:31`) over the pack's measured items, `PackQa.cpp:308` to `:312`. This is momentary maximum, not integrated loudness, because short one-shots have no meaningful integrated value |
| Clipping | no threshold: any clipped run Phase 1 counted is reported | Phase 1 already defines a clipped run | `clipped_samples` (`Ports.h:33`); `PackQa.cpp:294` |

**Tests of the mechanism (not of the numbers):** `tests/streams/export/test_pack_qa.cpp:483` "content checks
from Phase 1 measurements, with the caller's limits": each check with a limit, a missing measurement as an error,
no limit as "not run". Passes at `5adeae08`; ran on all platforms in run 26.

**Limits and risks**
- The measurements are of the **source** files, by Phase 1. A converted or rendered export is not measured again,
  and virtual samples have no measurements at all, so the content checks say `not_measured` for them.
- The proposed numbers have not been tried on any real pack. They may flag normal material (for example a
  deliberately quiet texture against a loud kick).
- All content findings are warnings; whether errors block the export is owner question F-4.

### B.3 Dither policy (proposed, for ChatGPT)

**PROPOSED, NOT ACCEPTED.** D-55, review-04 finding 2. Implementation-reported at `fe0a6738`, Linux cloud
workspace. If the reviewer decides differently, the policy function and its tests change. This replaces the
earlier "facts only" section; the facts it listed are measured below.

#### Measurements

Method (`tests/integration/export-contracts/test_dither_policy.cpp`, test "dither measurements"): Stream C's
real renderer (`sv::render::FileRenderer`) converts or renders a test signal (two sines, 997 Hz and 3301.7 Hz,
peak 0.25 of full scale, 88 200 frames mono at 44.1 kHz) with dither "none" and "tpdf", and the written WAV is
read by the test's own reader. e = written integer − unquantised value, in LSB of the output word. The
unquantised value is the source file's own samples (float values, or integers scaled), or, after sample-rate
conversion or a recipe, the same conversion written as 32-bit float without dither (its own rounding is below
0.04 LSB of 24 bits for this signal, and visible only in the two 24-bit rows after resampling).

Expected values used: exact, e = 0; rounding without dither, variance 1/12 = 0.0833 LSB², |e| ≤ 0.5; TPDF once
(triangular, 2 LSB peak to peak; the dither alone has variance 1/6, RMS 0.408 LSB), total error variance
1/6 + 1/12 = 1/4 LSB² (RMS 0.5), |e| < 1.5; TPDF twice at the same word length, 1/2 LSB². Source: Lipshitz,
Wannamaker and Vanderkooy, "Quantization and Dither: A Theoretical Survey", J. Audio Eng. Soc. 40 (5), 1992
(**cited from memory, not re-read for this work: the reviewer should confirm the reference**); the renderer's
own statement is `modules/sv_render/include/sv/render/Encode.h` (method `tg.tpdf/1`). Tolerance in the tests:
variance within 5 % (n ≥ 88 200), |mean| < 0.01.

Raw numbers (22 Dec 2026, 12:01 UTC; `svrun.sh` with `sv_tests_integration_export_contracts "[dither]"`):

| Case | Asked | n | mean | variance | RMS | max \|e\| | non-zero | Reading |
|---|---|---|---|---|---|---|---|---|
| float32 → 16 | none | 88200 | +0.00041 | 0.08402 | 0.28987 | 0.50000 | 88173 | rounded |
| float32 → 16 | tpdf | 88200 | +0.00288 | 0.24925 | 0.49926 | 1.46130 | 88178 | TPDF once |
| float32 → 24 | none | 88200 | +0.00104 | 0.08470 | 0.29103 | 0.50000 | 80425 | rounded |
| float32 → 24 | tpdf | 88200 | +0.00255 | 0.25001 | 0.50001 | 1.47656 | 82378 | TPDF once |
| int24 → 16 | none | 88200 | +0.00042 | 0.08402 | 0.28987 | 0.50000 | 87828 | rounded |
| int24 → 16 | tpdf | 88200 | −0.00144 | 0.25019 | 0.50019 | 1.48047 | 87920 | TPDF once |
| int16 → 16 (written again) | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact; data bytes equal the source's |
| int16 → 16 (written again) | tpdf | 88200 | +0.00506 | 0.24895 | 0.49898 | 1.00000 | 21960 | noise added to exact samples |
| int24 → 24 (written again) | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact; data bytes equal |
| int24 → 24 (written again) | tpdf | 88200 | +0.00087 | 0.25053 | 0.50053 | 1.00000 | 22097 | noise added |
| int16 → 24 (expansion) | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact |
| int16 → 24 (expansion) | tpdf | 88200 | +0.00307 | 0.24903 | 0.49904 | 1.00000 | 21965 | noise added |
| int16 → 32 (expansion) | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact |
| int16 → 32 (expansion) | tpdf | 88200 | +0.00052 | 0.24864 | 0.49864 | 1.00000 | 21930 | noise added |
| int24 → 32 (expansion) | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact |
| int24 → 32 (expansion) | tpdf | 88200 | −0.00093 | 0.25245 | 0.50244 | 1.00000 | 22266 | noise added |
| float32 → float32 | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact; data bytes equal |
| float32 → float32 | tpdf | | | | | | | the renderer refuses: `unsupported_settings` |
| int16 → float32 | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact |
| int16 44.1k → 16 48k | none | 96000 | +0.00009 | 0.08265 | 0.28748 | 0.50000 | 95976 | rounded |
| int16 44.1k → 16 48k | tpdf | 96000 | +0.00003 | 0.24892 | 0.49892 | 1.46875 | 95984 | TPDF once |
| int16 44.1k → 24 48k | none | 96000 | −0.00004 | 0.08470 | 0.29103 | 0.50000 | 87454 | rounded |
| int16 44.1k → 24 48k | tpdf | 96000 | −0.00160 | 0.25280 | 0.50279 | 1.50000 | 89596 | TPDF once |
| int24 44.1k → 16 48k | none | 96000 | +0.00001 | 0.08382 | 0.28952 | 0.50000 | 95972 | rounded |
| int24 44.1k → 16 48k | tpdf | 96000 | −0.00046 | 0.25074 | 0.50074 | 1.46826 | 95979 | TPDF once |
| float32 44.1k → 16 48k | none | 96000 | −0.00001 | 0.08382 | 0.28952 | 0.50000 | 95971 | rounded |
| float32 44.1k → 16 48k | tpdf | 96000 | −0.00119 | 0.25017 | 0.50017 | 1.48730 | 95977 | TPDF once |
| int16, recipe gain −3 dB → 16 | none | 88200 | −0.00102 | 0.08331 | 0.28863 | 0.50000 | 88177 | rounded |
| int16, recipe gain −3 dB → 16 | tpdf | 88200 | +0.00109 | 0.25013 | 0.50013 | 1.44965 | 88183 | TPDF once |
| int16, neutral recipe → 16 | none | 88200 | 0 | 0 | 0 | 0 | 0 | exact |
| int16, neutral recipe → 16 | tpdf | 88200 | +0.00150 | 0.25081 | 0.50082 | 1.00000 | 22122 | noise added |
| float32 → 16 tpdf (one stage) | tpdf | 88200 | +0.00288 | 0.24925 | 0.49926 | 1.46130 | 88178 | TPDF once |
| float32 → 16 tpdf → 16 tpdf (two stages, control) | tpdf, tpdf | 88200 | +0.00438 | 0.49970 | 0.70690 | 2.45938 | 88181 | TPDF twice: variance doubled (ratio 2.005) |
| float32 → 16 tpdf → 16 none | tpdf, none | 88200 | +0.00288 | 0.24925 | 0.49926 | 1.46130 | 88178 | TPDF once (second stage exact) |

What the numbers establish:

- **The renderer does exactly what it is asked, once per call.** With "tpdf" the error variance is 1/4 LSB² in
  every integer case; with "none" it is 1/12 where the values are not on the steps and exactly 0 where they are.
  No defect was found in the renderer (former C's `sv_render`, `sv_dsp`), and **it was not changed**.
- **Undithered expansion and same-length rewriting are exact** (16 → 24, 16 → 32, 24 → 32, 16 → 16, 24 → 24,
  and a neutral recipe): every sample equal, and at the same word length the data bytes equal the source's.
- **The count by variance works:** two TPDF stages at one word length give 0.4997 against 0.2493 for one.
- **The defect was in the export planner** (Stream 3's own code; `Planner.cpp`, formerly
  `f.dither = f.isFloat ? "none" : a.ditherMode`): it asked for TPDF on every integer render or conversion. So
  with the default setting a 16-bit AIFF or FLAC converted to a 16-bit WAV, and a 16-bit file written at 24
  bits, had noise of variance 1/4 LSB² added to samples that were already exact (the "noise added" rows),
  while the screen said "When reducing (TPDF)". Copies were never dithered (they are byte copies), float output
  was never dithered, and a two-step export dithered once (the first step is float with "none"): those three
  were already right.

Before D-55, what each place said: the screen "When reducing (TPDF)" / "Off"; the preview's steps text
"with TPDF dither" only when the depth changed (so a dithered 16 → 16 conversion or virtual sample did not say
it); the manifest `output_format.dither = "tpdf"` for every integer render (true to what was done); the plan
row and the report said nothing about dither.

#### Proposed policy

Dither (TPDF, `tg.tpdf/1`) is applied **only when the word length is really reduced, exactly once, in the final
quantisation**; never to a bit-perfect copy; never to floating-point output; "Off" switches it off everywhere.

| # | Case | Dither | Where in the chain | Count | Why |
|---|---|---|---|---|---|
| 1 | Bit-perfect copy (same format, no processing) | no | no chain: the file's bytes are copied | 0 | the output is the source; any dither would break identity |
| 2 | Reduction 24 → 16 | yes | the conversion's quantisation | 1 | rounding error would otherwise be correlated with the signal |
| 3 | Reduction float → 24 | yes | the quantisation | 1 | as 2; a float source is not on 24-bit steps (measured: rounded) |
| 4 | Reduction float → 16 | yes | the quantisation | 1 | as 2 |
| 5 | Expansion 16 → 24 (also 16 → 32, 24 → 32), nothing else changed | no | | 0 | the samples are exact at the longer word (measured: e = 0); dither would only add noise |
| 6 | Same samples, same word length, written again (container changed: AIFF or FLAC → WAV) | no | | 0 | exact (measured: data bytes equal) |
| 7 | Sample-rate conversion, same word length | yes | after the resampler, at the quantisation | 1 | resampled values are not on the steps (measured: rounded without dither) |
| 8 | Sample-rate conversion with a word-length change, longer or shorter | yes | after the resampler | 1 | as 7, also to a longer word |
| 9 | Processed audio (a virtual sample: any recipe) written as integers | yes | after all processing, at the quantisation | 1 | the render is 64-bit float |
| 10 | Floating-point output (any source, with or without conversion) | no | | 0 | nothing is quantised to integer steps; the renderer refuses the request |
| 11 | Several stages (a virtual sample rendered, then converted to another rate: ADR-0030) | yes | the last stage only; the first is 32-bit float, "none" | 1 | dither at an intermediate stage would be requantised and counted twice |
| – | Channel change (mono ↔ stereo) to integers | yes | at the quantisation | 1 | treated as new values (conservative; a mono → stereo duplication is in fact exact) |
| – | Lossy source (MP3, Ogg), 32-bit integer source | yes | at the quantisation | 1 | decoded lossy audio is not on integer steps; sources reach the renderer as float32, which holds 24 bits exactly but not 32 |
| – | Dither set to "Off" | no | | 0 | the user's choice; rows 2 to 4, 7 to 9 and 11 are then rounded |

**Implementation** (`fe0a6738`): one function, `reducesWordLength(item, output format)` in
`modules/sv_export/src/Planner.cpp` (declared in `Planner.h`), used by `outputFormatFor`, which every user of an
item's format already calls (rendering, manifest, verification, pack QA, preview, plan text). The renderer's
unused `exactAtWordLength` (which inspects sample values) was not used, because the decision must be known when
the plan is made and the render key formed.

What each place now says, per file: the manifest's `items[].output_format.dither` is what was applied to that
file ("tpdf" or "none"), `settings.audio.dither` the user's setting; the plan row and the report row
(`methodText`, `ExportService.cpp`) end with ", TPDF dither", ", no dither (exact)" or ", dither off" for every
file written as integers; the preview's steps text (`ExportSheets.cpp`, `stepsText`) says "TPDF dither, once, at
the final word length", "no dither: the samples are exact at this word length" or "no dither (switched off)".
The screen's label is unchanged and is now true. No screenshot baseline was changed, and the whole gui suite at
`c18ad0e7` has no baseline failure (section C).

**Tests** (same file, test "dither policy", one section per row, through the planner, the real renderer and
Stream F's render store as an export item is made):

| Row | Check | Measured |
|---|---|---|
| 1 | copy: dither "none", bytes equal the source file | 176 444 bytes identical |
| 2 | int24 → 16: "tpdf", TPDF once | var 0.25019, max 1.48047 |
| 3 | float32 → 24: "tpdf", TPDF once | var 0.25001, max 1.47656 |
| 4 | float32 → 16: "tpdf", TPDF once | var 0.24925, max 1.46130 |
| 5 | int16 → 24: "none", exact | 0 non-zero of 88 200 |
| 6 | int16 → 16, container changed: "none", exact | 0 non-zero |
| 7 | int16 44.1k → 16 48k: "tpdf", once | var 0.24892 |
| 8 | int16 44.1k → 24 48k; int24 44.1k → 16 48k: "tpdf", once | var 0.25280; 0.25074 |
| 9 | virtual sample (gain −3 dB) → 16: "tpdf", once | var 0.25013 |
| 10 | float output: "none" for originals, resampled, virtual; float32 → float32 exact | 0 non-zero |
| 11 | virtual sample, render then 44.1k → 48k → 16: "tpdf", once; 2 renders for the float reference, 1 more for the integer output | var 0.25187 (twice would be 0.50) |
| others | lossy, 32-bit integer, channel change: "tpdf"; FLAC 16 → 16 and 16 → 24: "none"; "Off" respected | planner checks only |

Result: 2 test cases, 796 assertions, all passed (1 s); run again at `c18ad0e7`, every printed number identical.

**Limits and questions for the reviewer.**
1. A virtual sample whose recipe changes no sample value (neutral, or a trim or reverse only) is exact at its
   source's word length (measured: neutral recipe → 16, e = 0) but is dithered by row 9, because the planner does
   not inspect recipes. Detecting it needs the recipe at plan time; not built. Should it be?
2. The channel-change and 32-bit-integer rows are conservative assumptions, not measured cases.
3. Sample-rate conversion to a *longer* word (row 8, 16-bit 44.1k → 24-bit 48k) is dithered at 24 bits. It is
   correct by the rule (the values are not on the steps); the reviewer may prefer no dither there.
4. Dither is plain TPDF, no noise shaping; the seed comes from the render key, so an export is reproducible.
5. The reference after resampling is a float32 file; in the two 24-bit resampled rows this adds up to 0.04 LSB
   to e (seen in max |e| = 1.50000 and in non-zero counts below n).
6. Not measured: FLAC and AIFF sources (row 6 uses a WAV whose catalogue entry says AIFF, so the renderer's
   path is the real one but the decoder is WAV's); rates other than 44.1 → 48 kHz; stereo; Windows and macOS.
7. Render keys change for files whose dither changed, so cached renders of those are made again (no data loss).

---|---|
| A file that is **copied** is never dithered: its bytes are the source's | `modules/sv_export/src/Planner.cpp:31` (`outputFormatFor` returns the source's format with dither "none" for a copy) |
| A file that is **rendered or converted** to an integer word length is asked for the target's dither mode; to floating point, for none | `Planner.cpp:36`: `f.dither = f.isFloat ? "none" : a.ditherMode;` |
| The default mode is TPDF | `modules/sv_export/include/sv/export/Planner.h:29` (`ditherMode = "tpdf"`); every shipped profile sets `"dither": "tpdf"` |
| The export passes that mode to the renderer and applies no dither itself | `modules/sv_export/src/Rendering.cpp:13` (`s.ditherMode = f.dither`) |
| In a two-step export (ADR-0030) the first step is float with dither "none"; dither is asked for only in the final conversion | `Rendering.cpp:78` to `:80` |
| The mode asked for is written into the manifest per item and into the job's settings | `modules/sv_export/src/Exporter.cpp:636` and `:673`; `modules/sv_export/src/Persistence.cpp:70` |
| The screen offers "When reducing (TPDF)" and "Off" | `app/gui/ExportSheets.cpp:1080` |

**A mismatch for the reviewer.** The rule at `Planner.cpp:36` asks for TPDF on **every** integer render or
conversion, not only when the word length is reduced: for example a 16-bit source converted from 48 kHz to
44.1 kHz at 16 bits, or a 16-bit source written at 24 bits. The screen's label says "When reducing", and the
comment at `Planner.h:119` says "tpdf for integer renders that change the word length; none otherwise". The
code's own reason is in the comment at `Planner.cpp:36`: a render quantises from 64-bit float, so every integer
output is a word-length reduction from the render's working precision. Whether the renderer then dithers in
each of these cases is the renderer's behaviour (former Stream C), not checked by the export tests. The label,
the comment and the rule should be made to agree once Stream 2's recommendation is accepted; nothing was
changed.

**Tests:** the export tests check that the mode is passed and recorded (`test_rendering.cpp`, and the
manifest checks); none measures the dither's effect. The export self-test compares a render with the
reversed source at −6 dB sample by sample: largest difference 4.49e-05 (limit 1e-3), which is consistent with
16-bit TPDF dither but is not a measurement of it.

---

## C. Whole-run results and how to reproduce

Commands, with `<wt>` the worktree: `/home/claude/lead/svbuild.sh <wt> gui`, then
`/home/claude/lead/svtest.sh <wt> gui` (the whole suite) or `... -R "^export: |^integration: "` (Stream 3's
tests), and `/home/claude/lead/svrun.sh <name> F-scripts/selftests.sh <wt> gui <outdir> export editor
integration` (the app self-tests on fresh generated libraries, under Xvfb). Outside the workspace the same are
`cmake --build` and `ctest` with the repository's presets.

| Commit | Command | Wall time | Result |
|---|---|---|---|
| `8edd60a9` | whole gui suite, once | 321 s | 717 tests: 710 passed, 4 failed, 3 skipped. The 4 are the intended gating failures, untouched: key/0.3.0, the S-5 harness, the S-5 harness finding H1, ai_dsp_port_validation_report |
| `8edd60a9` | Stream 3's tests in that run | | `export:` 129, 127 passed, 2 skipped (a real read-only destination, as root; no small volume); `integration:` 31 of 31 |
| first run on the branch (`2b02cccd` tree) | Stream 3's tests | 17 s | 160: 155 passed, 3 failed, 2 skipped. Failures: two wrong expectations in the new tests (the report's key is `plan_issues`; an export ended at its last file has a finished pack), and the rendering expectation of A.1 |
| `8edd60a9` | Stream 3's tests | 15 s | 160: 158 passed, 2 skipped |
| `5adeae08` | Stream 3's tests | 14 s | 162: 160 passed, 2 skipped |
| `5adeae08` | app self-tests | 19 s | export 47/47, editor 61/61, integration 103/103 |
| gui builds | `svbuild.sh` | 259 s, 66 s, 258 s | built |

| `b9c31ae4` + D-55 working tree | Stream 3's tests, first runs | 20 s | 169, then 171 tests; 1 failed each time and was resolved: `test_staging.cpp` (expectation changed, section D item 3), then the method text (section D item 1) |
| `c18ad0e7` tree before its last test edit | Stream 3's tests | 19 s | 172: 2 failed, both the expectation of section D item 4 |
| `c18ad0e7` | Stream 3's tests | 20 s | 172: 170 passed, 2 skipped |
| `c18ad0e7` | **whole gui suite, once** | 302 s | 729 tests: 722 passed, 4 failed, 3 skipped. The 4 are the same intended gating failures, untouched (key/0.3.0, the S-5 harness, S-5 harness finding H1, ai_dsp_port_validation_report). Skipped: the pinned-SQLite version test, and Stream 3's two real-volume tests |
| `c18ad0e7` | app self-tests | 17 s | export 47/47, editor 61/61, integration 103/103 |
| D-55 gui builds | `svbuild.sh` | 181 s, 335 s, 23 s, 267 s, 122 s, 21 s | built (one earlier attempt failed to compile: a static function called a member; fixed in `b9c31ae4`) |

- No sanitizer build on this branch: no threading changed (D-55 included: the transaction, the planner's dither
  decision and the preview flag add no thread and no shared state). The previews' threading was last run under
  ThreadSanitizer at `6988994a` (29 tests, 0 warnings, libraries only) and on macOS TSan in run 26.
- The whole suite was run twice on this branch: at `8edd60a9` and at `c18ad0e7`.
- CI: none for this branch. The latest CI evidence for export code is run 26 at `e392b525`.

## D. Changed expectations in existing tests (D-55), old and new text

Three existing expectations were changed on purpose, each because the behaviour it fixed was the defect or was
replaced by the D-55 design. None was weakened to make a failure pass unseen; each first failed against the new
code. Two more, in the new D-55 tests themselves, followed the lead's flush correction.

1. **Method text of a rendered item** (`tests/integration/export-contracts/test_export_service.cpp`, test
   "integration, export in the app: a selection of an original and a virtual sample…").
   Old: `CHECK (ex::methodText (prepared->plan.items[1], prepared->plan.settings.audio) == "rendered from its recipe");`
   New: `CHECK (ex::methodText (prepared->plan.items[1], prepared->plan.settings.audio) == "rendered from its recipe, TPDF dither");`
   Why: every file written as integers now says what is done about dither (B.3).
2. **The manifest's dither per item** (`tests/streams/export/test_rendering.cpp`, test "convert: an explicit
   target converts only what does not conform").
   Old: `CHECK (it["output_format"]["dither"].asString() == (it["method"].asString() == "render" ? "tpdf" : "none"));`
   New: `reduces` is computed from the manifest's own `source_format` (a render, and: a recipe, or a float source,
   or more than 16 bits, or another rate than 44 100 Hz), then
   `CHECK (it["output_format"]["dither"].asString() == (reduces ? "tpdf" : "none"));`
   Why: "TPDF for every render" was the defect (B.3). The same test's check that the second step of a two-step
   export is asked for "tpdf" is unchanged.
3. **An interrupted replace whose restore also failed** (`tests/streams/export/test_staging.cpp`, test "replace:
   a failed commit puts the previous export back").
   Old section "restoring also fails: the staging folder is kept, and cleanup will not delete it":
   `CHECK (clean.removed.empty()); REQUIRE (clean.left.size() == 1); CHECK (clean.left[0].second.find ("previous export") != std::string::npos);`
   and the previous export still under `<staging>/replaced/` (left for the person to move back by hand).
   New section "restoring also fails: the staging folder is kept with the previous export in it, and recovery
   puts it back": after the failed export, `CHECK_FALSE (fs::exists (target));` and the previous export under
   `replaced/` as before; after clean-up, `clean.recovered[0].outcome == rolledBack`, `restored == 1`,
   `clean.left.empty()`, `snapshot (target) == previous` (byte for byte), and only "Stage Pack" at the destination.
   Why: recovery now restores (A.6); the person no longer has to.
4. **The volume removed just after the pack's rename** (new D-55 tests, changed after the lead's review:
   `test_export_transaction.cpp`, "the destination removed at any stage…", and `test_export_service.cpp`,
   "export transaction in the app: an export interrupted at any stage…").
   Old: `CHECK (rep.state == JobState::completed);` (and `outcome.report.state == ex::JobState::completed`).
   New: `CHECK (rep.state == JobState::completedWithErrors); CHECK (rep.destinationError.code == errc::commitNotFlushed);`
   (in the app also `CHECK (state() != "completed");`). Why: the flush after the commit point (4s) fails on the
   removed volume, and that is not reported as plain success (A.6).

Earlier on this branch (already in the first edition of this document): `test_rendering.cpp`, an export whose
every item fails is `failed` with `nothing_written`, formerly `completedWithErrors`.

---

## For the owner, not the reviewer

`docs/parallel/owner-questions/F.md`: F-1 to F-13, S3-1 (text size), S3-2 (the label for SFZ and Decent Sampler).
