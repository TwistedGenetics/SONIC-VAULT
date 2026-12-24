# Delivery: new layout, Groups, Save & Add, Pack Name, stereo width (D-59 section 11, D-61)

**Mac build ready, 24 December 2026, 05:37 UTC (section 3).** An engineering test build, not an approved beta. Nothing was merged into `main`, no beta branch was made and nothing was
run on the owner's computers.

| # | Item (D-59, section 11) | Where |
|---|---|---|
| 1 | Roadmap | [roadmap.md](../../registers/roadmap.md) |
| 2 | Acceptance register | [ACCEPTANCE-REGISTER.md](ACCEPTANCE-REGISTER.md) |
| 3 | Defect and feature registers | [DEFECT-REGISTER.md](DEFECT-REGISTER.md); [feature-register.md](../../registers/feature-register.md) |
| 4 | Interactive proof of concept | [poc/](poc/) (`groups-save-and-add.html`), approved 23 December 2026, 17:28 UTC |
| 5 | Architecture and data model | [GROUPS-SAVE-ADD-CONTRACT.md](../../architecture/GROUPS-SAVE-ADD-CONTRACT.md), [GROUPS-SAVE-ADD-GUI.md](../../architecture/GROUPS-SAVE-ADD-GUI.md); ADR-0037 and 0038 in the candidate. The database stays at schema 14 |
| 6 | Stereo width, root cause | `STEREO-WIDTH-ROOT-CAUSE.md` in the candidate |
| 7 | DSP-Lab evidence | `DSP-LAB-VERIFICATION.md`, `width-raw/` in the candidate; section 1 |
| 8 | Virtual variation workflow | `d59/SAVE-AND-ADD.md`, `d61/SAVE-AND-ADD-GUI.md` in the candidate |
| 9 | Migration and recovery | Section 2; [groups-raw/](groups-raw/) |
| 10 | Regression results | Section 1 |
| 11 | Commits | Section 4 |
| 12 | Independent review package | [review-05](../../parallel/review-05/README.md) |
| 13, 14 | Mac DMG and SHA-256 | Section 3 |
| 15 | Focused retest | `OWNER-RETEST-D61.md` in the candidate |

## 1. Regression results

Linux, cloud workspace, night of 23 to 24 December 2026, first the joint code `8d08928c`, then the final product code `62890e74` (tests `ad09c18b`); the table gives the last run of each check.

| Check | Result |
|---|---|
| Full suite, 896 tests | 892 pass; the 4 intended failures |
| App self-tests at 1920x1200, 1512x982 and 1024x768 | editor 160 (159 at the smallest, 1 not testable there), integration 122, similarity 98, selection 70, export 58, MIDI 7, Groups 99, lists 95, pack name and Finder 50, Save & Add 115: 0 failed, also on a stand-in for the display of GitHub's Mac (Save & Add 108, 2 not testable there); Save & Add 20 times in a row at two sizes: 40 of 40 |
| Stereo width at the device's two channels | 127 rows and 6 sweeps: 0 failed, in five runs here and in runs 281 and 282 on GitHub's Mac |
| DSP-Lab, algorithms and limits unchanged | 122 pass, 4 fail; reference 76 pass, 2 fail: the same six as before, explained in the report |
| Memory checker (AddressSanitizer, UBSan) on the new screens | 8 self-tests on `6ff6d242`, 0 reports. Four checks missed their time limits there, because that build is slower; the two in the pack-name test now wait instead of counting |
| Mac's C++ library, 73 changed files | 0 errors |
| 100,000 samples and 5,000 folders | all 15 times under 50 ms on the longest hold (`cf1d0a4f`) |
| Reference pictures, old window | 5 of 7; `main-grid-search` and `main-grid-analysis` as before. The new window changes all of them: new references need the owner's approval |

GitHub Actions, 24 December 2026:

| Run | Commit | Jobs | Result |
|---|---|---|---|
| 281 | `b576c818` | all five | macOS 901, macOS ThreadSanitizer 898, Windows 877, Linux with sanitizers 896 tests: only the 4 intended failures, no sanitizer report. Older app self-tests and width pass on the Mac. The four new self-tests could not type there: they never brought the app to the front |
| 282 | `420cd3ed` | Mac app | the same 4; layout 95 of 95. The pack-name self-test stopped the process (SV-ENG-024: the test's helper, proven with a backtrace) |
| 283 | `e6126b2a` | new screens only | no crash; Groups 99 of 99, layout 95 of 95, pack name 48 of 52, Save & Add 102 of 106; the 8 are faults of the tests |
| **284** | **`1c54aa3e`** | Mac app | the same 4 of 901; editor, integration, selection 68, similarity, MIDI, export 58, Groups 99, layout 95, pack name and Finder 50, width 127 rows and 6 sweeps: 0 failed. **Save & Add: 98 of 113** |

**Save & Add in run 284, stated plainly.** The self-test takes the keyboard away from the folder's question on purpose and expects it back; the app gives it back only within the question's first second, and
that Mac was slower than that. The question stayed open and 13 checks followed from it; the fifteenth took the main window for an unknown one, because macOS keeps it 760 points high on a
768-point display. Runs 283 and 284 have the same product code (their difference is three self-test files), and every failed check of each passed in the other, except the wrong window
comparison, which is no check of the app. So each Save & Add check has passed on a Mac, but not all in one run. To be corrected in the test with the next build; not worth another run by itself.
Not testable on that display (1024 x 768): the editor docked inside the main window, and its window beside the folder lists. Those have passed on Linux only.

## 2. Migration and recovery

A library made by the owner's build `36039673`, opened by the new one: 177 checks, 0 failed. Schema 14 before and after, no value of the person lost or changed, source files
byte for byte the same, stops during the first start recovered, going back to the old build works. Organisation: preserved from `3e40c8d6` and back
([groups-raw/](groups-raw/)). Limit: folders deeper than 16 levels cannot be changed by `3e40c8d6`. Not covered: the owner's real library.

## 3. The Mac build

- **File:** `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-1c54aa3e-macOS.dmg`
- **SHA-256:** `678e858cb04cd0bba95b94e4b5e1cc44e65851f3f6d9bb5e851e9710183e51d0`
- **Where:** <https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/51512085855>, "Artifacts", `SONIC-VAULT-macOS-test-build` (a ZIP with the DMG in it; the SHA-256 is that of the DMG)
- **Commit shown by the app:** `1c54aa3e2af7`. Schema 14. Apple silicon. Unsigned: macOS asks at the first start.
- The packaged app was started from the DMG in CI, upgraded libraries of schemas 2 to 7 with a backup, opened schema 14 and refused a newer one unchanged.
- The files of runs 281 and 282 are superseded: they lack SV-ENG-022 (second route) and 023.

## 4. Commits

Base `3e40c8d6` (owner-tested, unchanged). Streams, all merged: `d59-width`, `d59-groups`, `d59-save-add`, `d59-export`, `d59-gui-groups`, `d59-gui-lists`, `d59-gui-save-add`,
`d59-gui-export`, `d59-gui-edited-waves` (all `integration-work/`), joined on `integration-work/d59-lead`; `integration-work/d61-mac-tests` for the Mac. `main` and `beta/0.1.0-phase1` are untouched.

## 5. Changed in the look, for the owner

- The two halves with one bar; the heading Libraries; a path with folder buttons above each list.
- The strip with the waveform starts low, or hidden in small windows; a height you set is kept.
- In narrow lists the name comes first and the rating is only in the information.
- Save & Add in the place of "Save as new variation"; the editor inside the main window where it fits.
- The pack's name at the top left of the export window, and what will be written in the middle.
- Deleting a folder still asks first (the mock-up deleted at once).

## 6. Open

- **Owner:** the retest; new reference pictures (this window, search, Analysis, wording); screen and interface size; a Window menu that lists the open editors; the layout line (drum
  kit or instrument) in the export window; which sample was used for width.
- **Independent reviewer:** [review-05](../../parallel/review-05/README.md).
- **Not proven:** a real drop from Finder, dragging out of the new lists, Ableton, and the feel of width on real speakers: only on the owner's Mac.
