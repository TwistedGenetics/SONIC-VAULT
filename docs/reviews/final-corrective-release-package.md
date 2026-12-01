# Independent engineering review: the final Phase 1 corrective release

This package is for ChatGPT, the independent reviewer of SONIC-VAULT. It presents the final Phase 1 corrective release for **independent engineering acceptance**.

It follows the owner's instructions after round 10:
- close SV-R42 and A-18 for owner acceptance;
- keep the discovery work;
- correct SV-R38 (APFS internal storage identification), SV-R39 (waveform envelope precision), SV-R40 (malformed waveform cache robustness) and SV-R41 (explicit octave evidence and conflict detection);
- investigate the single waveform generation failure;
- keep SV-R35 under monitoring.

The work is on branch `phase-1/core-library`, pull request #2, stacked on #1. Earlier packages: [round 10](review-10-package.md), [rounds 7 and 8](review-7-8-package.md), [round 6](review-6-package.md).

**The build.**
- **Commit.** The commit that adds this package carries `[print-dmg]`, and its CI run builds the DMG. Its commit ID, CI run, and DMG name and SHA-256 are in the pull request description, because they exist only once this commit is built.
- **Database schema:** 7. It is unchanged since round 10, so there is no migration in this release.
- **Method versions:** `filename/1.4` and `name-parser/1.4` (one classification pass on first start, nothing decoded) and `waveform/2` (waveforms made again as they are viewed).
- **Identity.** Help › About This Build shows the commit and the schema; `SonicVault --build-info` prints both.

**Evidence.** Everything below is **implementation-generated evidence** unless marked "owner": SONIC-VAULT's own tests, CI runs, sandbox runs and reproductions. Nothing is independently verified.

**Status.**
- Phase 1 is not accepted.
- Phase 2 has not started and is on hold until the remaining findings are reviewed.
- Neither pull request is merged; neither will be without the owner's approval.

**Readings to confirm.** SV-R39 to SV-R41 were received as titles only. Each entry below states how its title was read. **Please confirm or correct these readings.**

The project is private, personal-use and local-first. There is no telemetry, cloud service, activation or licensing. Paula's Revenge and DSP-Lab were not touched. No sample collection, file name or library metadata of the owner's left the owner's Mac.

## 1. What this release closes and changes

| Finding | Reading (where only a title was given) | Outcome | Evidence |
|---|---|---|---|
| **SV-R42** external-SSD discovery | | **Closed for owner acceptance.** The owner confirmed the folder holds only three audio files (an oversight). The discovery corrections found while investigating are kept | Owner confirmation, 1 December 2026; `[discovery]` tests |
| **SV-R38** APFS internal storage | | Volumes compared by physical disk (APFS: the container's physical store); Apple Fabric is internal; an external startup disk is external | Rules tests; macOS: the Data volume is internal, an APFS disk image is not |
| **SV-R39** envelope precision | Every column contains its samples exactly and reaches beyond them by a stated, small amount; non-numbers never reach the screen | Exact quantisation bound; edges refined to the finest block; NaN and infinity handled | Per-column tests against the PCM; reproduction against `cd65325d` |
| **SV-R40** cache robustness | Nothing in the waveform cache can crash the app or be drawn; it is made again | Checksummed, fully validated format 2; damaged entries made again; read and write errors survived; damaged file set aside | Fuzz and hostile-entry tests under ASan and UBSan; reproduction of an out-of-bounds read in `cd65325d` |
| **SV-R41** octave evidence and conflicts | Octaves only from explicit evidence or measurement; explicit evidence recorded and respected; every disagreement, octaves included, detected and shown | Explicit evidence always recorded and first; octave conventions recognised; octave conflicts flagged and described | Scanned test with nine cases |
| **Waveform failure** | | Cause not established (no reason recorded). Failures now counted by reason; known-undecodable files not decoded again; passing failures retried; early-ending reads not cached | Failure test; the next owner report |
| **SV-R35** | | Monitoring: 0 foreground intervals over 83 ms in the owner's round 10 session | Report |

## 2. What to review first

| Priority | Item | Where |
|---|---|---|
| 1 | SV-R40: the cache format and its validation | `modules/sv_waveform/src/Levels.cpp` (`encode`, `decode`); `Service.cpp` (`openDisk`, `readDisk`, `writeDisk`, `diskFailed`, `worker`) |
| 2 | SV-R39: envelope bounds | `Levels.cpp` (`LevelBuilder::add`, `finish`, `Levels::envelope`, `accumulate`) |
| 3 | SV-R41: root note evidence | `modules/sv_library/src/Resolve.cpp` (root note block and resolution); `Edits.cpp` (`rootNoteEvidenceOrder`, `rootNoteEvidence`, `rootNoteConflicts`, `rootNoteConflictText`, `automaticAttribute`) |
| 4 | SV-R38: physical disk | `modules/sv_platform/mac/PlatformMac.cpp` (`physicalWholeDisks`, `volumeForPath`); `PlatformPortable.cpp` (`classifyStorage`) |
| 5 | Waveform failures | `Service.cpp` (`generate`, `request`, `reasonCode`); `app/gui/AppModel.cpp` (`waveform`, `waveformFailure`); `app/gui/Evidence.cpp` (Waveforms) |
| 6 | Tests | `tests/unit/test_waveform.cpp` (`[precision]`, `[cache]`, `[failures]`); `tests/unit/test_pitch_and_type.cpp` (SV-R38, SV-R41) |
| 7 | Reproductions against `cd65325d` | `tools/repro/sv_r39_r40_previous_build.sh` |
| 8 | System queries outside the volume refresh transaction | `modules/sv_library/src/Libraries.cpp` (`refreshVolumeStates`); `tests/unit/test_discovery.cpp` |

## 3. SV-R39 and SV-R40: waveforms

Full entries: [engineering issue register](../registers/engineering-issues.md#sv-r39-waveform-envelope-precision).

**Reproduced against `cd65325d`** (`tools/repro/sv_r39_r40_previous_build.sh`, sandbox):

| Defect | `cd65325d` | This release |
|---|---|---|
| Samples just under a quantisation step outside their own column | 1,365 of 1,999 (by under 0.001 step) | 0 |
| Single-sample impulses at a column boundary (off the block grid), drawn in the neighbouring column | Column 40 showed 0.900, column 59 showed -0.800 | 0 in both |
| A cache entry whose block count overflows its byte size | Accepted; drawing it read past the data (SEGV under AddressSanitizer) | Rejected |

**Bounds now guaranteed and tested**, each column against the PCM:
- **Amplitude.** A column's [min, max] contains every sample exactly, and exceeds them by less than one quantisation step (full scale / 32,767), plus the outward float rounding.
- **Time.** A column reaches outside its frames only within the finest block at each edge. That is a single sample for sounds up to 16,384 frames; for longer sounds, the finest block, a power of two of at most 1/8,192 of the sound's length (2,048 frames for ten minutes at 44.1 kHz).
- **Non-finite samples.** NaN and infinite samples are counted and drawn at full scale, never as numbers.

**The cache (format 2).**
- An xxh3-128 checksum.
- Full structural validation before use, the only path to drawing.
- Damaged entries are deleted and made again.
- Read and write errors leave the session on memory instead of ending a worker thread.
- A cache file that cannot be used, or has another layout, is set aside once (`waveforms.sqlite.damaged`) and replaced.
- The cache holds no user data.

**Tests:**
- every truncation (sampled for long entries) and extra bytes;
- 3,000 single-byte changes per signal;
- 500 random blobs;
- ten re-signed hostile headers, plus min above max, -32,768 and a coarse block that does not merge;
- a damaged entry, a foreign layout, a non-database file and an in-use read error.

The Linux CI job runs all of them under AddressSanitizer and UndefinedBehaviorSanitizer.

## 4. SV-R41: explicit octave evidence and conflicts

**Before (`cd65325d`):**
- When a pitch was measured, the name's written octave was never recorded.
- Conflicts compared pitch classes only.

So "Bass_F#3" at 46.25 Hz showed F#0 measured, with no conflict.

**Now:**
- **Recording.** Sampler metadata and a written octave are always recorded, and come before the measurement. "Reset to automatic" offers the same value.
- **Conventions.** A written octave is read in the user's convention (C3 or C4 = MIDI 60). If the measured pitch matches the *other* convention's reading within half a semitone, that reading is used and noted. This is an explained difference, not a conflict.
- **Conflicts.** A conflict is any explicit value that differs (octaves included), a measurement more than half a semitone away, or the name's pitch class. It is flagged (in Review) and described in the inspector with each source and its value.

**Revised while testing.** The first version of this correction ignored conventions. On the showcase library, whose names use C4 = MIDI 60, it raised five false conflicts. The convention rule removed them, and every showcase bass now resolves to the note it was generated at.

**Limitation (KI-64).** A measured octave error that happens to equal the other convention's reading is taken as that reading.

## 5. SV-R38: APFS internal storage

**Before:**
- Volumes were compared by APFS container. A second container on the internal disk was "unknown".
- "On the startup disk" came before external signs, so a Mac started from an external drive called that drive internal.

**Now:**
- The physical disk under each container comes from the I/O Registry.
- Apple Fabric (Apple silicon built-in storage) is internal.
- External signs win.
- The evidence names the container and the physical disk.

**Tests:** the rule cases; on the CI Mac, the Data volume is internal and an APFS disk image is not.

## 6. The single waveform generation failure

The owner reported one failure after round 10. That build recorded no reason, and the files cannot be examined from here, so **the cause is not established**.

From the code, the candidates are:
- a file moved or unreachable since the scan;
- an online-only file;
- a file that cannot be decoded.

The most likely is the last: the browser asked for waveforms of files whose analysis had already failed (the owner's library has two unreadable and four unsupported files). Now:
- **Reasons recorded.** Failures are counted by reason code, with no names, in the report.
- **No second decode.** Files whose analysis failed are not decoded again; the display says why and points to Library Health.
- **Retries.** Passing failures are retried after 20 s when asked for again.
- **Early-ending reads.** A read that ends before its declared length is drawn but not cached on disk.
- **Test reliability.** `waitIdle` waits for the ready callbacks; one test could see five of six under load.

## 7. SV-R42: closed

The owner confirmed that Reveal in Finder opens the registered folder and that it holds only three audio files. The discrepancy was an oversight, and the investigation of that folder is cancelled.

These round 10 corrections are real defects and are kept:
- the walk ended at the first folder error other than "permission denied";
- permission errors were silent;
- files with no extension, folder links and Finder aliases were missed;
- read errors were never retried.

The diagnostics (Library Health › Folder walk, `folder_walks`) and all `[discovery]` tests stay. No further external-SSD testing is requested unless a regression is introduced.

## 8. Tests and CI

**Local (Linux sandbox):**
- 132 of 132 ctest cases pass.
- The new waveform, pitch, storage and discovery tests pass under ThreadSanitizer (29 test cases, 0 reports).
- The evidence self-test, with its privacy check, passes.
- The interaction self-test on a 3,000-file generated library passes: 0 waveform disk reads or decodes on the interface thread, and 0 foreground intervals over 83 ms.

**Flaky test fixed.** The SV-R37 service test failed 8 times in 24 parallel runs before the `waitIdle` correction, and 0 in 30 after.

**CI on `7076f92` and `35c9e30`** (before the last fix):
- Linux with ASan and UBSan: 132 of 132.
- Windows failed two tests on `7076f92`:
  - The new failure test cut a file while it was open, which Windows does not allow. That part now runs on macOS and Linux only (`514280b`).
  - The SV-R03 edit-latency check exceeded its limits on the hosted Windows machine (p99 383 ms, max 1,240 ms). It failed again in one run of `35c9e30` (p99 487 ms, max 698 ms) and passed in the other run of the same commit. It had also failed intermittently at earlier commits, and it measures p99 6 to 19 ms in the sandbox, before and after this cycle.

**Controlled comparison on the hosted Windows machine.** Temporary branches ran the round 10 code and this release side by side, with each timing test run alone eight times:
- **This release:** SV-R03 within the limits in all 8 runs (p99 32 to 105 ms, max 143 to 207 ms); SV-R26 longest wait 16 to 32 ms.
- **Round 10:** 7 of 8 runs within the limits; one run at p99 388 ms.

The failures come from running beside other tests, not from this release. These checks now run alone (`RUN_SERIAL`), with their limits unchanged (E-88, KI-66). The two temporary branches (`ci-compare/...`) could not be deleted from here.

**Found while checking that failure, and corrected (`7335dd1`).** Round 10's storage refresh asked the operating system about each library's drive *inside* its write transaction, against the round 6 rule (SV-R26) that nothing waits on a drive while the write lock is held. Every query is now made first. A test fails with the round 10 structure and passes now.

**This release, `862e9c3d77d9`, CI run 46705769652:**
- macOS: 139 of 139 tests pass, including the APFS disk-image, exFAT disk-image and Finder alias tests. The volume evidence on the hosted Mac reads "APFS container: disk2; physical disk: disk0 (the startup disk)".
- Linux with ASan and UBSan: 133 of 133. Windows: 129 of 129, with the timing checks run alone.
- The evidence self-test, with its privacy check, passes.
- The interaction self-test on the hosted Mac: 0 waveform disk reads or decodes on the interface thread (5,010 lookups); 0 foreground intervals over 83 ms outside scanning.
- Packaged-app check: the app taken out of the DMG is `862e9c3d77d9`, schema 7; schemas 2 to 6 upgrade with a backup; a newer library is refused unchanged.
- DMG: `SONIC-VAULT-0.1.0-862e9c3d-macOS.dmg`, 6,533,434 bytes, SHA-256 `dbe6e2ab37f0d7949fe67ea17e45440c9114d3aecda0daf8479e6362e002280c`. Its decompressed image contains commit `862e9c3d77d9`, migration 0007, `waveform/2`, `filename/1.4`, the root note conflict text and the physical-disk evidence (checked outside a Mac).
- Only the screenshot comparisons fail, by design (KI-34, KI-54).
- Later commits change only documents.

## 9. Decisions and known issues

- **Engineering decisions:** E-81 to E-88 ([decision register](../registers/decision-register.md)).
- **Known issues:**
  - KI-55 is closed;
  - KI-59 is updated (titles received; readings to confirm);
  - KI-61 to KI-66 are new ([known issues](../registers/known-issues.md)).
- **ADR-0009:** gains a `waveform/2` revision. Its style question (D-28) is the owner's, and is still open.
- **Traceability:** the metadata menu is now R-MENU (it was R-SV39), so R-SV39 to R-SV41 follow the findings.

## 10. For acceptance

What the reviewer is asked to assess:
1. The readings of SV-R39 to SV-R41.
2. The corrections and their tests.
3. The waveform failure instrumentation.
4. Whether the evidence suffices for Phase 1 acceptance, given:
   - the owner's acceptance results (`c7b7b5f7`, round 10);
   - the closed SV-R42;
   - SV-R35 under monitoring;
   - D-28 open.

The owner's short checks are in the [testing guide §18](../phase-1/TESTING-ON-YOUR-MAC.md#18-final-corrective-release-short-checks).
