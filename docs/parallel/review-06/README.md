# Review package 06: the approved workflows and the width defect (D-62)

For the independent reviewer (ChatGPT). Code: branch `integration-work/d62-lead`, product code `28eeed19` (after it only a workflow file), base `1c54aa3e`: 59 files, 5,293 lines added, 301 removed (tests and records included), schema 14 unchanged. **Nothing was built or run on a Mac.** All results are implementation-reported: Linux, a simulated output device, generated sounds. The owner asked for this review **before** a Mac build is asked for.

| Stream | Record, with commits, tests and limits |
|---|---|
| Width, playback, original, storage | `docs/beta/0.2.0-test-1/d62/editor.md` |
| Plus, pack export, opening during a drag, icon size | `docs/beta/0.2.0-test-1/d62/groups.md` |
| Save & Add destination | `docs/beta/0.2.0-test-1/d62/destination.md` |

Contract: [D62-WORKFLOWS-CONTRACT.md](../../architecture/D62-WORKFLOWS-CONTRACT.md). Pictures of the real app: [pictures/](pictures/).

## 1. Stereo width (SV-BETA-002): please judge this first
**The formula is unchanged. The fault was in who plays.** Reproduced before any correction (`5e5fe3c3`, result pushed as `d1f3d4c4`, raw file `d62/evidence/width-before-5e5fe3c3.txt`): the device got the untouched original, side 100.0 %, while the edit stood at 0 % or 200 %, when
1. a sample played in the list with Repeat on, and the editor was opened (nothing stopped it);
2. Play in the strip below a docked editor was pressed (it played the sample chosen in the hidden list);
3. Space or Return was pressed with the keyboard in the folder lists;
4. a list sound was still loading when the editor opened;
5. an editor in its own window was returned to, or brought forward with Command-E, while the list played.

An edited sample opened from Groups went on playing as it was saved, too. Correction: opening an editor, or asking for an open one, ends every sound, and the strip belongs to the docked editor.

**Excluded by measurement:** the editor's own Play at 0, 100, 200 % and live; 48 kHz. Your §3 step 2: 24 files (32-bit float, 24-bit, 16-bit, dragged out), 0 checks outside your limits.

**Not explained:** the owner passed pitch. These faults hide pitch as well, unless he tried pitch with the editor's own Play or keys. A mono sum after the app, or a sample with little side, would fit all his answers. The health report now names the device, its channels and what played last.

**The defect stays open until the owner's retest.** Your §3 steps 1, 3 (real device, Ableton) and 4 need his Mac.

## 2. Questions for the reviewer
| # | Question | Where |
|---|---|---|
| 1 | Is the cause proven well enough to ask the owner for a retest, and is anything missing from the reproduction? | section 1; `app/gui/EditorEntrySelfTest.cpp`, `AppModel::stopEverySound` |
| 2 | A device with one channel gets the left channel only. Keep it, or sum both? | `EngineCallback` in `AppModel.cpp`, `modules/sv_engine` |
| 3 | `Organiser::nameNew` rewrites the newest undo step, only when that step made the node, nothing can be redone and the row is as the step left it. Acceptable? | `modules/sv_virtual/src/Organiser.cpp` |
| 4 | "Leave it out" for missing files: the person's choice, off by default, named in the window, manifest and report. Before, one missing file refused the pack. The lead accepted it from your README ("resolve missing/offline sources explicitly"). Agreed? | `ExportService.cpp`, `unavailableItems`, `leaveOut` |
| 5 | A question with a text field takes the keyboard back without a time limit, only while nothing else has it. Is there a case where that is wrong? | `OrgDialog::keepKeyboard` |
| 6 | Export refuses folders deeper than 64 levels; Groups allows 256. Leave it? | `modules/sv_export` |
| 7 | "Unchanged" on the source is said only when the audio was compared, at opening. Enough? | `EditorDocument::sourceCheck` |

## 3. Differences from the approved pictures
"Export folder structure…" is not built (your README §2). The dots in the Save & Add tree are not built: they would repeat the Groups menu (asked of the owner). A folder made with + in that tree is only planned; it is written with the save, in the same undo step.

## 4. Faults found and corrected on the way
- During a drag, when a folder near the lower edge opened and the rows moved, letting go without moving put the item into the wrong folder. Moved slowly, no further folder opened.
- The export said "No name clashes" when it had renamed files, and "All sources are available" from the last scan.
- After a Save & Add was undone in the main window, the editor could still count the edit as saved and close without asking.
- The keyboard fault of Mac run 284 is corrected in the app, on the strength of a delay imitated on Linux. That this was the cause there is inferred.

## 5. Tests on the joint tree
Code `28eeed19`, 24 December 2026, Linux, one run each. "0" means no check failed.

| Check | 1920 x 1200 | 1512 x 982 | 1024 x 768, pretended Mac menu bar and Dock |
|---|---|---|---|
| Entry and playback (new), device output | 203, 0 fail | 203, 0 | 117, 0 (separate window only) |
| Groups / lists / pack export | 157, 95, 63: 0 | 157, 95, 63: 0 | 157, 95, 63: 0 |
| Save & Add | 193, 0 | 193, 0 | 153, 0 (separate window only) |
| Editor / integration / selection | 160, 122, 70: 0 | 160, 122, 70: 0 | 159, 122, 70: 0 |
| Similarity / export | 98, 58: 0 | 98, 58: 0 | 98, 58: 0 |
| Editor corrections of D-57 / MIDI | 99, 7: 0 | not run | not run |

- **Measured outside the app:** entry 69 captures and 24 files, 0 fail; width 127 rows and 6 sweeps, 0 fail. The five-minute file still takes 1.7 s between steps.
- **Full suite, 903 tests: 895 passed, 4 failed, 4 did not run** on this machine (they need the pinned SQLite, a user who is not root, a read-only target and a real full volume; they run in GitHub Actions). The four failures are the intended ones: key/0.3.0, the S-5 harness, S-5 H1, the AI/DSP port report.
- **Reference pictures:** 5 of 7 match. `main-grid-analysis` and `main-grid-search` differ, byte for byte as in the build the owner has.
- **Address and undefined-behaviour sanitizers on the changed screens:** nine app self-tests, **0 reports**. In that slowed build 8 checks that depend on time failed; none of them fails in the ordinary build at any of the three sizes. Groups 3 (one 50 ms limit; the list scrolled 21 points in 0.6 s instead of 140, down and up): new, that test passed there with `1c54aa3e`. Save & Add 3 (50 ms limits): two kinds were there with `1c54aa3e`, the wheel step is new. Packs 2: the same two as with `1c54aa3e`. No limit was changed.
- **Slower than before:** one drawing of 5,000 open folders takes 1.1 to 2.6 ms on average (0.5 ms with `1c54aa3e`, another day on the same workspace); the slowest 6.5 ms. The limit is 50 ms.
- **Not run:** macOS, Windows, ThreadSanitizer (the last runs of both were on `b576c818`).

## 6. Assertions and measurements changed
Named one by one in the records: `gallery.cpp`, "places" (choosing now needs a confirmation; + replaces the "New folder…" rows); `partsApart()` is stricter (the plus too); the set-up of the SV-BETA-019 test presses Play again in the first editor, because opening the second now ends the sound. No limit was changed and no test was skipped or relabelled.

## 7. Known and open
- Minor: in a window about 644 points high the divider's menu is one line too tall; its last grey note is cut off.
- Under a virtual display at 1024 x 768 a main window that came back held the keyboard itself, so Command-E did nothing. Cause not established; the test gives the list the keyboard first.
- SV-ENG-018 (repeated block for pitch, crop, A/B), long-file sweeps, short-loop tempo, slicing and the rest of Review 05 and Review 04 are untouched by this cycle.
- Only on the owner's Mac: a real Finder drag, the tile between two windows, the real output, Ableton, listening.
- Pictures that will differ: everything that shows Groups, the editor, the export window of a node, the row menus, the icon popover. **No reference picture was changed.**

## 8. What is asked of you
Your findings on sections 1 and 2, and whether anything must be corrected before the owner is asked for one consolidated Mac build.
