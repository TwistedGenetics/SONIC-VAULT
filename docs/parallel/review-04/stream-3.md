# Review 04: Stream 3 (Product, Export and Beta Integration; former Stream F)

For the independent reviewer (owner direction D-54). Written 22 December 2026 on `integration-work/F-d52`, from
`origin/integration/2026-12-14` at `e392b525`. Line numbers are at `5adeae08`, the last commit on that branch that
changes code or tests.

**Everything here is implementation-reported. Nothing is assumed accepted.**

**Where it was run.** Unless a CI run is named, results are from the development cloud workspace (Linux x86-64,
GCC 13, RelWithDebInfo), with the lead's queue scripts: `svbuild.sh <worktree> gui`, `svtest.sh <worktree> gui
[-R <pattern>]`, and `svrun.sh` with `F-scripts/selftests.sh` for the app self-tests. The branch has had no CI
run. Per section, "cross-platform" says which CI run covered the code, or that none did.

**Contents**
- A. Export integrity
- B. Engineering decisions that are Stream 3's: Q2 (ADR-0028 and ADR-0030), Q61 (pack-QA content limits), Q25
  (dither on the export path, facts only)
- C. Whole-run results and how to reproduce them
- Appendix: [narrow-string paths across the tree](stream-3-appendix-narrow-paths.md)

---

## A. Export integrity

### A.1 Failure safety

**Criterion (owner, D-52, verbatim):** "Ensure export failures never leave incomplete or misleadingly successful
packs." No numeric threshold. Stream 3's reading, for the reviewer to accept or correct: after any failure,
nothing at the destination looks like a finished pack (no pack folder, no archive, no manifest); the job is
reported failed or stopped with its reason; no item is reported written; what cannot be removed is the export's
own hidden, marked staging folder.

**How an export is written** (`modules/sv_export/src/Exporter.cpp`): into a hidden folder `.sv-export-<job id>`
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

### B.3 Q25 (export side): where dither is applied on the export path

Facts of the export path only. Whether dither should be applied, and which kind, is Stream 2's recommendation.

| Fact | Where |
|---|---|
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

- No sanitizer build on this branch: no threading changed. The previews' threading was last run under
  ThreadSanitizer at `6988994a` (29 tests, 0 warnings, libraries only) and on macOS TSan in run 26.
- The whole suite was not run again after `8edd60a9`.
- CI: none for this branch. The latest CI evidence for export code is run 26 at `e392b525`.

## For the owner, not the reviewer

`docs/parallel/owner-questions/F.md`: F-1 to F-13, S3-1 (text size), S3-2 (the label for SFZ and Decent Sampler).
