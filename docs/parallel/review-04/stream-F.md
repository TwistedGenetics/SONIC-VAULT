# Review 04: Stream 3 (Product, Export and Beta Integration; former Stream F)

Branch `integration-work/F-d52`, from `origin/integration/2026-12-14` at `e392b525`. Written 22 December 2026.

**Every result here is implementation-reported.** Nothing below has been accepted by the reviewer. Measured in
the development cloud workspace only (Linux x86-64, GCC 13, RelWithDebInfo), with the lead's `svbuild.sh`,
`svtest.sh` and `svrun.sh`. Nothing was run on Windows, on macOS or on a real removable volume.

## 1. Defects found and fixed in this branch, by severity

| # | Severity | Defect | Since | Fix | Test |
|---|---|---|---|---|---|
| 1 | P1 | An export **none of whose files could be written** (every source or render failed) still wrote a pack folder or archive holding only a manifest, and was reported `completed_with_errors` | the first exporter (`0548a374`, 1 December) | The job now fails with `nothing_written`, writes nothing, and each item keeps its own reason (`modules/sv_export/src/Exporter.cpp`) | `test_failure_safety.cpp`, "when a source or a render fails ... every item fails" |
| 2 | P1 | The export sheet's report page told a **failed or stopped** export "Read back: 0 problems", showed "Pack QA on the written pack: 0 errors", and its footer said every file was read back | the report page (`a1f80821`, 15 December) | "Nothing was written", no pack-QA line, and a footer that says the export did not complete (`app/gui/ExportSheets.cpp`) | export self-test: "the sheet says so" (headline and state word); the picture `export-09-failed-report.png` |
| 3 | P2 | A failed job's report structure still carried the **manifest text** it had built before failing | the first exporter | Cleared when a job fails | `checkFailedReport` in `test_failure_safety.cpp` |
| 4 | P2 | **SFZ and Decent Sampler programs** carried no plan warning: only MPC programs and device profiles were labelled in the manifest and the report | `a1f80821` | Every unverified profile and program format is labelled from one source (`programUnverifiedNote`, `profileUnverifiedNote`) | `test_export_service.cpp`, "labels: ..." |
| 5 | P2 | The export **service accepted a request for mono** (`audio.channels = 1`); only the screen did not offer it | `a1f80821` | Refused with the reason while `monoConversionValidated` is false | "labels: nothing writes or claims mono ..." |

## 2. An expectation changed by the stream that owns it (for the reviewer to accept or reject)

`tests/streams/export/test_rendering.cpp`, section "the renderer's own error reaches the item unchanged".

| | As written before | As changed |
|---|---|---|
| Expectation when all 7 items fail | `REQUIRE (rep2.state == JobState::completedWithErrors)` | `REQUIRE (rep2.state == JobState::failed)`, `destinationError.code == nothing_written`, no item done, nothing at the destination |
| Result at `e392b525` (before defect 1 was fixed) | passes | would fail: the state was `completed_with_errors` and a folder with only a manifest was written |
| Result on this branch | fails: the state is `failed` | passes |

- This is a behaviour test of Stream F's own module, not a measured acceptance criterion or threshold. It is
  listed because the stream that wrote the expectation changed it.
- Why: owner direction D-52, "export failures never leave incomplete or misleadingly successful packs". The
  section's own subject (each item carries the renderer's error unchanged) is still asserted, unchanged.
- To reproduce both: `svtest.sh <worktree> gui -R "rendering failures are per item"` on `e392b525` and on this
  branch.

## 3. What the failure-safety tests show, and what they do not

`tests/streams/export/test_failure_safety.cpp`, with the fault-injecting test file system (`FaultFs`) and a
separate program that ends itself in the middle of an export (`sv_export_abort_helper`).

- **Shown, as folder and ZIP, manifest inside and beside (44 cases):** for disk full (three places), the volume
  removed (two places), permission denied (a file or the archive; the staging folder), the final rename, fsync,
  and stopped by the person (two moments): nothing at the destination looks like a finished pack, the job is
  reported failed or stopped with its reason, no item is reported written, and nothing is left. When the volume
  is gone the clean-up cannot run either: what stays is the hidden, marked staging folder, the report names it,
  and the start-up clean-up removes it.
- **Shown:** a destination that refuses the names writes nothing; one failing item gives `completed_with_errors`
  with a manifest that lists the failed item and counts it; every item failing gives a failed job and no pack.
- **Shown by ending the process at every file the export creates:** before the last file, only the hidden staging
  folder exists; at the last file (the "committed" note, written after the finished pack was moved into place) the
  pack is whole and equal to an uninterrupted export's, and only the staging folder is extra.
- **Not shown:**
  - A process ended **between** two renames (the pack moved into place, the manifest beside it not yet). The
    helper stops only when a file is created, so this window is not tested. In it, a pack with the manifest
    placed beside it would be at the destination without that manifest.
  - A process ended while the staging marker itself is being written leaves an empty hidden folder without a
    marker. The clean-up cannot prove it is the app's, leaves it, and says why. It holds no pack.
  - Power loss (data not yet flushed by the system), a real card pulled out, a real full disk on macOS, anything
    on Windows.

## 4. Source files unchanged (rule 1)

- Every library fixture of the export tests, and the integration tests' library, now carries a guard that hashes
  every source file when the fixture is built and again when it is destroyed (`tests/streams/export/SourceGuard.h`,
  `tests/integration/export-contracts/IntegrationLibrary.h`). A test that changes a source on purpose says so
  (`accept()`; one place, in `test_pack_qa.cpp`).
- The app's export self-test checks the hashes after previews, after kit drops, after a failed export and at the
  end.
- Not covered: tests that have no source library (the naming, Unicode and pack-builder model tests).

## 5. Labels

- One source for every label (`Programs.h`, `ExportService.h`): the screen label, the plan warning's code and its
  text. The plan warning reaches the manifest (`issues`) and the job report (`plan_issues`).
- The test fails if a profile or program format has no label: for each of the 9 profiles with all three program
  formats, the plan, the manifest and the stored job report are checked. The generic folder has no label by
  design (plain WAV files for a computer: no device, no player format).
- Screens: the labels are drawn from the same functions. The test checks the functions' text, not pixels.
- Mono: refused by the service; no shipped profile asks for it; a scan of the screens' source text, the "What
  works" text, the profiles and the format rules fails on a line that speaks of mono with converting, summing,
  supporting or compatibility without saying it is not so yet. The scan is a word check, not an understanding
  of the text.

## 6. Paths and Unicode on Windows

- The whole-tree list of narrow-string path uses, by owner: [stream-3-narrow-paths.md](stream-3-narrow-paths.md).
  None in Stream 3's product code could carry a non-ASCII name; three were changed to the helpers anyway.
- Not done in this branch (P2): the further Windows-name cases (combining marks, emoji, right-to-left names,
  device names such as `CON`, paths over 260 characters with non-ASCII names) and the macOS / FAT32 / exFAT
  matrix. Known gap from the code: Windows device names are not probed (creating one opens the device), so an
  APFS-rules plan with a file named `CON` would start and fail on Windows.

## 7. Test results

At `8edd60a9` (the last commit that changes code or tests), one build, run once:

| Command | Wall time | Result |
|---|---|---|
| `svbuild.sh <worktree> gui` (first build of the branch) | 259 s | built |
| `svbuild.sh <worktree> gui` (after the corrections) | 66 s | built |
| `svtest.sh <worktree> gui` (the whole suite, once) | 321 s | 717 tests: 710 passed, 4 failed, 3 skipped. The 4 failures are the intended gating failures, untouched: key/0.3.0, the S-5 harness, the S-5 harness finding H1, ai_dsp_port_validation_report |
| the same run, Stream 3's tests | | `export:` 129, 127 passed, 2 skipped (the read-only case as root; no small volume); `integration:` 31 of 31 passed |
| `svtest.sh <worktree> gui -R "^export: \|^integration: "` (first run, before the corrections) | 17 s | 160 tests: 155 passed, 3 failed, 2 skipped. The failures: two wrong expectations in the new tests (the report's key is `plan_issues`; an export ended at its last file has a finished pack), and the rendering expectation of section 2 |
| the same, after the corrections | 15 s | 160 tests: 158 passed, 0 failed, 2 skipped |
| `svrun.sh` + `F-scripts/selftests.sh` (fresh showcase libraries, Xvfb) | 18 s | `--export-selftest` 47/47 (was 40), `--editor-selftest` 60/60, `--integration-selftest` 103/103 |
| `svrun.sh` + `F-scripts/shots.sh` (the 44 pictures of the consistency pass) | 35 s | rendered |

No sanitizer build was made: no threading changed in this branch. To reproduce: check out the commit and run the
commands above with the lead's scripts.

## 8. For the owner (not for the reviewer)

`docs/parallel/owner-questions/F.md`: S3-1 (text size in the whole app) and S3-2 (the label for SFZ and Decent
Sampler files), beside F-1 to F-13.
