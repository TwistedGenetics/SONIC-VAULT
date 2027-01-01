# SONIC-VAULT 0.2.0: defect register and corrective plan (D-57)

Source: the owner's acceptance test of build `36039673`, 22 December 2026
([verbatim](../../parallel/owner-instructions/2026-12-22-owner-acceptance-testing-and-corrective-directive.md)). The lead updates this
file as evidence arrives.

**Reproduced by a failing test on the owner's build's code (A, 19:04 UTC, Linux, `18a431bd`):** 001, 011, 014.

**States:** OPEN (not started) · CAUSE FOUND (read in the code, not yet reproduced by a test) · INVESTIGATE (cause not known) · FIXED (corrected
with a regression test on a branch) · VERIFIED (passes in CI on macOS) · OWNER CONFIRMED · BLOCKED. Only the owner sets OWNER CONFIRMED.

**Run 280 (`3e40c8d6`, 23 December 2026, 05:20 UTC):** the tests of 001 to 006, 008 to 014 and 016 to 022 pass on macOS, unit tests and the checks in
the app; VERIFIED means that and no more. Not possible there: dropping a file into another program (016), a real MIDI keyboard (005, tested with
simulated and virtual inputs) and what the owner hears. 007 is built and off; 015 needs the owner's Mac.

**Owner's retest of `3e40c8d6`, 23 December 2026 (D-59): 48 of 49 checks pass.** All entries below except 002 and 007 are owner-accepted within the
tested workflows; **002 is open again** (no audible difference between narrow and wide; workstream C). 007 stays built and off.

## 1. The 22 entries

"Cause" was read by the lead at `36039673`. Each worker reproduces the defect with a failing test before changing anything.

| ID | Defect | Work | State | Cause as far as known |
|---|---|---|---|---|
| 001 | No collection groups or way to make one | A | ACCEPTED | New items are added only with the "+" on an existing group's heading. Only the demonstration data creates groups, so a real library has none and no "+" |
| 002 | Stereo width makes no audible difference | B | **CLOSED: accepted by the owner on `44b401ff`, 28 December (D-66)**, five tests on his own output, live adjustment, A/B and Ableton included | **Reproduced at the device, 24 December, before any correction:** the original went on, or was started, under the editor: a list's sound with Repeat on, the strip's Play below a docked editor, Space and Return from the lists, a sound still loading. The formula is right. Does not explain why pitch passed ([review-06](../../parallel/review-06/README.md)). Earlier findings: **Measured at the device's two channels, 23 December:** the processing is right at 0 to 200 %, live and exported, but while the control is dragged the old sound goes on until the mouse is released, and with slice keys B plays the processed slice. A break with little stereo in it also changes hardly audibly. Which of these the owner met is not known. The earlier record said that a change is heard during the movement; that was false. | The formula is a correct mid/side one. Two suspects: the stage starts at 100 % (no change), and Play falls back to the **original** without saying so when a stage is refused, as width is on a mono file. **Confirmed by B:** changes made during playback were not heard until Play was pressed again, and after a refused stage was removed the window stayed on "B Original". The width calculation itself measures correctly (0 to 200 %, four known signals; SONIC-VAULT's own test, DSP-Lab still to measure) |
| 003 | Region Start/End tabs hard to drag | B | ACCEPTED | |
| 004 | Slice markers cannot be moved | B | ACCEPTED | |
| 005 | MIDI device change needs a restart | D | ACCEPTED | MIDI inputs are opened once, at launch; the editor shows the first one opened |
| 006 | Equal slicing does nothing at first | B | ACCEPTED | "Equal" makes as many slices as there already are; with none there is nothing to divide, and there is no count control. Also open: Sensitivity did not change the number of transients on a clean sample (18 at 5, 30, 60 and 95) |
| 007 | One-bar breaks refused for tempo | D | BLOCKED (built, off; waits for the independent reviewer) | The tempo method refuses anything under 2.0 seconds. A bar at 172 BPM is about 1.4 s |
| 008 | Conflicting root notes, embedded C3 shown | C | ACCEPTED | Embedded WAV root outranks other evidence; no review or accept control |
| 009 | Generic FX filed as Vocal effect | C | ACCEPTED | The taxonomy node `vocals.fx` lets the bare word "fx" mean "Vocal effect" |
| 010 | Duplicates hard to find; odd high similarity | E, second wave | ACCEPTED | |
| 011 | Pack builder shows the wrong sample | A | ACCEPTED | Opening the Pack builder tab went back to All Samples and re-ran the list, which selected its first row (`MainComponent::showTab`). The same first sample therefore always appeared |
| 012 | Save As and Export Audio in the editor | B | ACCEPTED | Not built |
| 013 | Search turns names into filters | C | ACCEPTED | Names are split into tokens first: "Test123" becomes 123 → Tempo 118–128; "808_Bass_01_F" gives F → Note F |
| 014 | Double-click does not open the editor | A | ACCEPTED | Double-click opens only edited samples and slices |
| 015 | Ableton and Sonic Vault audio together | D | ACCEPTED | The owner heard both together (D-59); no defect was found |
| 016 | Drag processed audio out of the editor | B | ACCEPTED | The drag tile is not connected to a renderer |
| 017 | Type-to-search in long menus | C | ACCEPTED | Not built |
| 018 | Root note cannot be set when empty | C | ACCEPTED | A note without an octave was refused in silence. The owner's exact case was not reproduced |
| 019 | Play shown active before playing | B | ACCEPTED | The Play button's state starts as "on" |
| 020 | Fit does not show the End marker | B | ACCEPTED | |
| 021 | Loop works only after off and on | B | ACCEPTED | The Loop button starts as "on" while the player's loop starts "off" |
| 022 | No multiple selection | A | ACCEPTED | Never built: the browser holds one selected row |

### Found by our own testing in this round

| ID | What | Work | State | Cause |
|---|---|---|---|---|
| SV-ENG-001 | Every rendered WAV (editor Export Audio, edited sounds in pack export) loses its loop points and root note, with no message | Export worker (`ac3b4d4e73e99aa48`), `integration-work/fix-F`; verified by D | FIXED | `Encode.cpp` writes only the audio chunks; the recipe's `metadata_out` flags are read by nobody. Found 22 December 19:41 by D's DSP-Lab fixtures; confirmed in the code by the lead |
| SV-ENG-002 | A pack export that converts an unedited sample (rate, word length) loses the source file's own loop and root, with no message; copied files keep them | Export worker, `integration-work/fix-F2` | FIXED | `renderToCache` in `Rendering.cpp` converts the audio only. If the correction is not ready in time, it is a stated limitation |
| SV-ENG-003 | Use after free: "Choose in Browse" in the Pack builder went on using the panel after leaving the tab had deleted it. Added in this round (`977c4fde`), never in a build the owner has | Lead (`7770825b`), found by B's ThreadSanitizer run | FIXED | The callback is owned by the panel that `showTab` deletes. Repeated at 22:34 UTC with a click on the real button: 0 reports |
| SV-ENG-004 | Review Duplicates and the Similar tab: Show in Browser and Open in Editor fail for full tracks, DJ mixes, reference music and hidden offline copies, with an untrue message | E, `integration-work/fix-E2` | FIXED | They look for the file in All Samples, which leaves music out, while the duplicate groups include it. Found by the export worker's review of the merged tree. Passes on the combined tree (84 checks; 19 of them failed before) |
| SV-ENG-005 | After a library is removed, Undo can write old ratings, categories or tags onto unrelated files added afterwards, or fail and block every earlier Undo. **Also in the build the owner has** (`36039673`), for single edits | A, `integration-work/fix-A3` | FIXED | Undo steps and the selection keep row ids; SQLite reuses the ids of removed last rows. Found by the export worker's review, confirmed in the code by the lead, and **reproduced in the app** on 750bb397 (both cases fail, `7728a68a`). Corrected on `fix-A3` and merged; both cases now pass, full suite with only the 4 intended failures (Linux) |
| SV-ENG-006 | Smaller findings of the review: "Add to" leaves out virtual samples without saying so; three actions on very large selections hold the window; accepting a suggestion is stored in two steps | C, `integration-work/fix-C2` | FIXED | See the review report, findings 3, 4 and 7. Finding 5 (wrong tab lit after Show in Browser) goes with SV-ENG-004. Passes on the combined tree; on 13,012 files the menu opens in 0.05 s (was 0.12), a drag starts in 0.06 s (was 0.35) |
| SV-ENG-007 | After Save As, double-clicking the original brings the new item's window forward | none in this build | INVESTIGATE | Opening a sample that has an edited version opens that version, by the existing rule. A change of the rule is a product decision; stated as a limitation |
| SV-ENG-008 | In the editor a click on Play straight after Stop, while the window is busy, was taken as another Stop: Play had to be clicked twice. Also closes: the smart folder editor could be deleted twice | B, `integration-work/fix-B2` | FIXED | The button showed Play lit until the next poll after Stop. Added in this round (`c587274e`), never in a build the owner has. Corrected; the checks pass, also under AddressSanitizer |
| SV-ENG-009 | The words "vocal fx" in a search, typed or saved, now mean Vocals or all Sound effects; they used to mean Vocals. Consequence of SV-BETA-009, never in a build the owner has | C, `integration-work/fix-C2` | FIXED | The search uses the same word list as the names. Found by D with a library made by the owner's build. Corrected in `4463bcd2`, passes on the combined build `7dd0096f` with a library made by the owner's build |
| SV-ENG-010 | The note worked out from a root note set by hand is stored as if the person had set it, so it may stay when the root note is reset or changed. Same code in the owner's build | C, `integration-work/fix-C2` | FIXED | `resolveSample` copies the source of the root note to the derived row. Reproduced by D in both builds. Corrected in `4463bcd2`, passes on the combined build `7dd0096f` with a library made by the owner's build; frozen rows are put right by the one-time update. The first correction (`4463bcd2`) would have stopped the one-time update on a library that already holds a frozen row, because the guard for the person's values refused the change; found by its own test, corrected in `138c4aa8`, tests pass with the new object linked in, passes on the combined build `7dd0096f`, frozen rows included |
| SV-ENG-011 | An error on one file ends the one-time name update for all later files, and the folder scan with it, and stops at the same file at every start | C, `integration-work/fix-C2` | FIXED | The exception leaves `updateMetadata` (`Stages.cpp`) and is caught only at the end of `Scanner::run`. Found by reading, after SV-ENG-010 showed such an error. Corrected in `c90fa0e6`, reviewed by the lead, merged in `7dd0096f`: a savepoint for each file, the file named in the log and counted in the status line; trouble of the whole database still ends the pass. 13,012 files: 12.8 to 13.3 s (12.5 to 12.7 before). Passes on `7dd0096f`; its message was cut off in the top bar, shortened in `2618c193`, in the combined build `b38a2244`; still cut at 150 % interface size |
| SV-ENG-012 | When a scan, or Analyse Selected Samples, cannot store a result (one refused file; the database full, unwritable or failing), **the whole app closes**. **Same code in the owner's build** | C, `integration-work/fix-C2` | FIXED | The exception destroyed the thread that hands out the work while it was still running, which ends the program. Proven by scans in child processes: "terminate called" in 8 runs without the correction, none with it (3 rounds, 198 checks each). Corrected in `6f1e1c64`: threads are stopped and joined first, then the error is shown; one refused file is skipped, counted and named in the log. ThreadSanitizer: 42 tests, no report. In the combined build `b38a2244` |
| SV-ENG-013 | The check before a pack export does not name an edited sample that cannot be rendered, nor one whose source file was replaced; both show up only as failed files during the export. The pack is then written without them; **the unprocessed audio is never put in their place** | Export worker, `integration-work/d59-export` | CORRECTED in the D-61 candidate, tested on Linux | `ExportService::prepare` never asks the renderer. Failing test at `104f5a37`; the same export code is in `3e40c8d6` (that build itself was not run). The report can cut the failed row off and shows "every check passed" beside "Completed with errors". It can be reached today, rarely: see SV-ENG-015, and variations of 8-bit sounds (SV-ENG-016) |
| SV-ENG-014 | An edited sample is exported without a root note, even when its original has one; nothing in the app ever gives a recipe a root | Editor worker, `integration-work/d59-save-add` | CORRECTED in the D-61 candidate, tested on Linux | The established root of the source (set or accepted by the person, in the file, or in the name with its octave; never one that was only measured) is handed to the renderer beside the recipe, moved by the repitch: contract C4 render/1.4, approved by the lead. The recipe, its hash and the audio stay as they are |
| SV-ENG-015 | A long fade, then a higher pitch: the sound becomes shorter than its fade, the edit no longer renders, and it can still be saved | Editor worker | CORRECTED in the D-61 candidate, tested on Linux | Raising the pitch does not shorten the fades, as moving Start or End does; Save and Save As have no check. Proven through the editor's own code, not by mouse |
| SV-ENG-016 | An edit of an 8-bit sound cannot be exported with bit depth "Keep", and nothing says so before the export; by reading the same for MP3, OGG and ADPCM sources. Exact copies of originals are not affected | Export worker, `integration-work/d59-export` | CORRECTED in the D-61 candidate, tested on Linux | The writer has no such format. Decided by the lead: 8-bit sources are written as 16-bit, sources without a bit depth as 24-bit, and the list before the export says so |
| SV-ENG-017 | Found by the export worker: an exact copy of an ADPCM file is reported as a failed check; the "Refused" cards before an export can be cut off; a library added while another scan runs may wait for the next scan | Export worker | FIXED, on the joint branch `d59-lead` | Being corrected on `integration-work/d59-export`. A link inside a new folder that leads into a registered library is measured only: the folder walk stays as it is |
| SV-ENG-018 | Found by the width worker: when a new render replaces the sound that plays, a device block played between reading the position and the exchange can be repeated (512 frames, seen once in about 100 exchanges) | Width worker | **CORRECTED** in the joint candidate (D-68), Linux only; needs a Mac | Gain, width, fades, equaliser and vintage since ADR-0038; pitch, crop, A/B and the time stretch now too (ADR-0042). Red: 983 to 992 of 1,000 exchanges repeated; now 0 of 1,000 for each. It is still in the owner's build `44b401ff` |
| SV-ENG-019 | Found by the lead in the first pictures: after a folder is chosen, clicking a sample in it left the information on the folder | Layout stream | CORRECTED in the D-61 candidate | The information follows every chosen sample, in both lists; self-test with the mouse |
| SV-ENG-020 | An edited sample had no waveform; the strip said "Drawing the waveform" for ever and "Original (never modified)". In `3e40c8d6` too | Editor stream | CORRECTED in the D-61 candidate | Drawn from its rendered sound: 0 of 1,340 columns differ from the exported file by more than 1.5 px |
| SV-ENG-021 | A drag that ends where it began emptied Redo. In `3e40c8d6` too | Width stream | CORRECTED in the D-61 candidate | All 13 boxes tested with the mouse |
| SV-ENG-022 | On a display narrower than 1,220 points the editor's window could be made smaller than its smallest layout | Editor stream | CORRECTED in the D-61 candidate | Two routes: a display too small, and a place chosen earlier (`fdc26980`); one rule for both. Self-tests at four displays, 100 % and 150 % |
| SV-ENG-023 | With the editor in its own window, its tile dropped on a divider: the question for the new folder's name opens in the main window, behind the editor. Nothing is lost or saved | Editor worker, while correcting the tests for GitHub's Mac | CORRECTED (`64803a5b`) | The main window was not brought to the front before asking. Escape now cancels every question with a text field. Not in `3e40c8d6` (new in D-61); in the first Mac build `b576c818` |
| SV-ENG-024 | Pack-name self-test on GitHub's Mac: the process stops (Trace/BPT trap) when Cancel is clicked in the export window; never on Linux | Lead, run 282 | CLOSED: the test, not the app; confirmed on the Mac, run 283 | The test helper ran the system's event loop inside a step, so the step that clicks Cancel ran a second time inside itself and went on with a deleted button. Imitated on Linux: 3 crashes in 3 runs, with a backtrace. The nested loop is gone; a guard is in all four tests |
| SV-ENG-025 | Going to the sample editor did not end the lists' sound; the strip below a docked editor played the original behind it. In `1c54aa3e` and before | Editor stream, D-62 | CORRECTED on the joint branch | Part of 002; 19 of 117 checks failed before, 0 of 203 now |
| SV-ENG-026 | During a drag, when a folder near the lower edge opened and the rows moved, letting go without moving put the item into the wrong folder | Groups stream, D-62 | CORRECTED on the joint branch | The folder that opened stays the target until the pointer moves; red before, green after |
| SV-ENG-027 | A slow drag opened no further folder after the first | Groups stream, D-62 | CORRECTED on the joint branch | The pause counted from single mouse events |
| SV-ENG-028 | The export window said "No name clashes" when files were renamed to stay apart, and "All sources are available" from the last scan | Groups stream, D-62 | CORRECTED on the joint branch | Clashes: red before, green after. Sources: found by reading, no red run |
| SV-ENG-029 | After a Save & Add was undone in the main window, the editor could count the edit as saved and close without asking | Save & Add stream, D-62 | CORRECTED on the joint branch | A reused step number, and a check made only twice a second; seen in 2 of 4 runs |
| SV-ENG-030 | A question for a name could be without the keyboard on a slow Mac (run 284) | Save & Add stream, D-62 | CORRECTED on Linux; on a Mac not confirmed | A limit of one second; imitated with a delay of 1.3 s |
| SV-ENG-031 | In a window about 644 points high the divider's menu is one line too tall; its last grey note is cut off | Groups stream, D-62 | CORRECTED on the joint branch, D-63 | The lines move closer in a window too low for them |
| SV-ENG-032 | **Blocker of Review 06.** After an undone Save & Add, Quit or Close could skip the question about unsaved changes; after a Redo it asked although all was saved | ChatGPT, by reading; reproduced in stream I | CORRECTED on the joint branch; awaits Review 07 | 88 of 266 checks failed with the old code, 0 of 331 and 0 of 172 now. The library is asked at that moment (`SavedState.cpp`) |
| SV-ENG-033 | After a second editor opened, Play in the first was lit for a moment and a click counted as Stop | Stream I (self-test, 1 of 6 runs) | CORRECTED on the joint branch | The forced order is red before, green after; that the failing run had this order is inferred |
| SV-ENG-034 | Undo order: a folder's name typed after another change overtook it; a second name joined the first step | Review 06, finding 3 | CORRECTED on the joint branch | Red before, green after |
| SV-ENG-035 | Tab and Shift-Tab did nothing in a question | Stream I, Review 06, finding 5 | CORRECTED on the joint branch | The question used up every key |
| SV-ENG-036 | An output with one channel got the left channel only | Review 06, finding 2 | CORRECTED on the joint branch, ADR-0039 | (L + R) / 2; two channels bit for bit as before |
| SV-ENG-037 | A pack was written without a file that became unreadable after the check, as "Completed with errors" | Review 06, finding 4 | CORRECTED on the joint branch | The export stops, names the file and leaves nothing |
| SV-ENG-038 | The source was called "unchanged" from one comparison at opening | Review 06, finding 7 | CORRECTED on the joint branch | "verified at opening", looked at again |
| SV-ENG-039 | A click beside the open Save & Add chooser closed it and also pressed what lay there, such as Undo | Lead, on the joint tree at 1024 x 768 | CORRECTED on the joint branch | Red before at every size; 6 of 6 runs green after |
| SV-ENG-040 | The Save & Add list with 5,000 folders sometimes opens in more than 50 ms (up to 100 ms; mostly 36 to 48) | D-63, three trees, also without this cycle's changes | **OPEN, cause not known** | The limit is not changed |
| SV-ENG-041 | Width on a test tone: 6 to 11 steps are heard while the control moves quickly; at least 10 are wanted (13 on 23 December) | D-63, also on the base `05ec99c9` | **OPEN, cause not known** | A small cost of this cycle is not excluded; the check is not changed. 25 December, `44b401ff`: 11 steps, passed; stays open, because it comes and goes |
| SV-ENG-042 | When the app is very busy, a second quick press of Space in the editor is taken for the key held down and is ignored | Lead, saved-state self-test in the sanitizer build (2 of 2 runs); never in the ordinary build | CORRECTED on the joint branch (`44b401ff`, D-64) | By reading: the release is noticed by a timer, not by the key event. Now taken from the key event; red before, green after, docked and own window. A real Mac keyboard is not tested |
| SV-ENG-043 | Moving the marker of a slice already made, then Save: "Could not save". The editor lost which slice the marker had made. Nothing in the library was damaged | Lead, two-editor test for Review 07; the same code is in `3e40c8d6` and `1c54aa3e` | CORRECTED on the joint branch (`44b401ff`, D-64) | Red before, green after, with two real editors and the real question |
| SV-ENG-044 | The keyboard at the main window's own frame (after a slow change of windows): Space does nothing for an editor inside that window | Lead, tracing two failures of the memory-checker build; the same code is in `1c54aa3e` | CORRECTED on the joint branch (`44b401ff`, D-64) | Red before, green after; memory-checker build 428 of 428 |
| SV-ENG-045 | Editor in its own window, Width just typed: a click on another sample in the list gave no sound; the step took 99 s | Mac run 285 on `44b401ff`, once; not on Linux, also not with an overloaded processor (2 runs) | **OPEN, cause not known; twice on the Mac** | The owner could not reproduce it, 28 December. Not closed by that. The self-test on `6cfc4223` records what the app knows if it happens again. **Run 286 (`e8ccb518`): again, at the same step.** The click did not change the chosen sample, so it did not arrive; the next one did. A late display does not reproduce it on Linux. The next candidate logs who gets the press. Run 287 (`480edb50`): did not happen; the first click worked. **Stays open** (Review 11) |
| SV-ENG-046 | A second question over one with a name field: when the main window is given the keyboard, the field behind takes it | Mac run 285; passes on Linux | CORRECTED (D-66; D-68 without the 100 ms gap), Linux only | On a Mac typed text could reach the hidden field (read in the code). The field now gives the keyboard up and has it again. The covered-field checks passed in run 286. Run 287: passed on the Mac again |
| SV-ENG-047 | Slices saved, Command-Z in the main window, Command-Q: the app closes without a question, and the slices are lost, because Redo does not outlive the app | **The owner, 28 December**, on `44b401ff` | **OPEN until verified on a Mac** (Review 08). Now read from the undo journal, with the words and actions of Review 08 (`4c5a025f`) | Red before (24 of 511), green after, with 0 to 1500 ms between the keys: [CORRECTIONS.md](../../parallel/package-d66/CORRECTIONS.md), [package 09](../../parallel/review-09/README.md). Its automatic checks passed on the Mac in run 286. Owner test still to come. Run 287: passed on the Mac again |
| SV-ENG-048 | A slice that a later version of the app made is taken for "the marker was moved": Save or Make Slices writes a new version over it. The later version stays in the history, Undo brings it back, no audio changes | Package B's compatibility gate, 29 December; in `3e40c8d6` and `44b401ff` | CORRECTED for this version (`1bc96c57`, D-68), Linux only. The old builds keep the fault | It can only happen when a newer recipe exists; recipe 1.1 is switched off for this reason |
| SV-ENG-049 | Several editors in windows of their own: another editor lies in front of the one just brought forward, so the test's click on Save & Add reaches nothing | Address sanitizer build only (much slower) | **CAUSE PROVEN on Linux, tests corrected (D-69); OPEN until a Mac has run them** | JUCE on Linux takes a late "moved" or "shown" message of the display for "came to the front"; the test display has no window manager. No press that reached nothing ever changed the library. [Preflight](../../parallel/preflight-d69/README.md). **Run 286: the correction did nothing on a Mac**; 17 checks failed for the same kind of reason. The tests now wait for the display on macOS too (`480edb50`). **Run 287: passed on the Mac, 3 of 3, window order confirmed by macOS.** Closing is for the reviewer |
| SV-ENG-050 | A question with a text field: once, after Tab, the main window had the keyboard for a moment instead of the question | Saved-state test, ordinary build, once, 30 December, with other work on the machine | **OPEN, watched** | Possibly SV-ENG-052; not shown. Typed text cannot reach the covered window (046). Run 287: did not happen |
| SV-ENG-051 | Slices brought back by Redo or Restore, then Quit within about a second: "changes that are not saved", though nothing was unsaved | New test of a changed original, D-69 | CORRECTED (`2647f90a`), Linux only | The editor now looks at the library before it asks. Nothing was lost by it |
| SV-ENG-052 | A name box over which another question was closed can stay without the keyboard: it asked for it once only, and not again if its window did not have the keyboard at that moment | Found on Linux with a display that answers late, D-70 | CORRECTED (`2f78cedc`), Linux only | It now asks again as soon as its window has the keyboard. No typed text reached another field in the tests. Its check passed on the Mac in run 287 |
| SV-ENG-053 | Pitch change (Repitch) followed by Classic Akai: a Mac may choose other joins than Linux. The app holds two copies of the pitch code, built with and without fused arithmetic, and the linker keeps one; the test program keeps the other | Package A, D-71, Linux with arm64 under emulation; **not shown on a real Mac** | **Repair confirmed in the Mac app** (run 288, `3e6890be`: no fused code, both copies agree). **Still open:** 54 of 72 values are not equal to Linux, joins move in 6 made-up sounds; cause: last digits of the system's maths ([RUN-288](RUN-288.md)). Waits for the reviewer and for the owner's step D6 | Repitch itself differs by at most -262 dB (not audible). Akai Revised after it: other joins in 79 to 80 of 542 made-up sounds, 2 of them among 120 breaks, there -38 dB at most. Classic Akai alone is not affected. No library data at risk. [D71-A](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-akai/docs/research/editor/D71-A.md). Repair: one rule for every user of the resampler, render key 0.3.1, older renders kept |
| SV-ENG-054 | A scan compiled its SQL again for every file and asked the file system while it held the write lock, so that rating or tagging had to wait | ThreadSanitizer, D-73; cause found in D-74 | CORRECTED (`e503bcb8`), Linux | longest wait 23 to 5 ms idle, 43 to 10 ms busy; limit unchanged |
| SV-ENG-055 | A render whose file was removed by hand while the app ran made every export of that sound fail until the next start | Found by a new test, D-74 | CORRECTED, Linux | no wrong sound was given; now it is made again |

Also from D-57 §5: analyse selected samples, progress and cancel (after 022); legible inspector; visible measured BPM, pitch and key with
accept and reject (C); clear unavailable / experimental / validated marks.

### Owner decisions to build in this round (D-58)

| Item | What | Work |
|---|---|---|
| 3 b | Near duplicates and the repitched / other-note section off by default, one switch | E, with 010 |
| 42 b | Visible "not reviewed" badge on the vintage styles | B |
| 43 b | "Larger interface" setting, 115 %, off by default | B |
| 32 yes | The "Phase 3" sentences corrected (three places: two in the module area, one in the audition bar); seven baselines for the owner's eye | B |
| 45, 46 yes | Mono export and length-preserving stretch stay out; already so | none |

Rule from D-58 for every worker: a stage that cannot run is **named in the interface**, and original audio is never played, exported or
dragged out as if it were processed.

## 2. Workstreams

| Work | Owns | Entries |
|---|---|---|
| A. Library, collections, selection, pack builder | `Panels`, `MainComponent`, `Organisation`, the pack builder panel, selection in `AppModel` | 022 first (others depend on it), 014, 001, 011 |
| B. Sample editor | `sv_editor`, `EditorHost` | 019, 021, 006, 020, 003, 004, 002, 012, 016 |
| C. Search, taxonomy, metadata | `sv_search`, `NameParser`, taxonomy, `Inspector`, category menus | 013, 009, 018, 017, 008 |
| D. MIDI, tempo, audio device, DSP-Lab evidence | MIDI and audio device code, `ml_Tempo`, reference fixtures | 005, 007, 015, D-57 §6 |
| E, second wave | similarity | 010, then analyse selected |

Four workers run at first because the entries are independent by file; the count falls as each finishes. The lead owns schema changes, merges
every branch and runs one CI matrix for the consolidated build.

### Lead decisions in this round

- **18:39, 009:** the name and folder rule versions are raised, so an existing library re-derives its automatic names once at the next start, in the
  background: no decoding, no rebuild, values the owner set, cleared or rejected kept. Conditional on a full before/after list of changed outcomes
  and tests on a populated schema-14 library.
- **18:39, 013:** stored searches gain a version 3 with an "exact text" mark, written only when needed; existing smart folders keep the old, unchanged
  reading. No database schema change. A build older than this one refuses such a folder as "newer" instead of misreading it. ADR-0035 (draft with C).

### Progress count

How it is counted: an entry scores **half** when its correction is committed and **full** when its regression tests pass and its `fixes/<ID>.md`
exists. Work not committed scores nothing. FIXED is not VERIFIED: that needs the consolidated CI run on macOS.

| Stream | Entries | Corrections committed | Tests passed | Score at 22:30 |
|---|---|---|---|---|
| A | 4 | 4 | 4 (Linux; 50 of 50 checks also on 3,012 real files plus 10,000 rows without files). Large batch edits corrected and merged: category on 13,012 samples 0.8 s in the app, its Undo 3.5 s (was over 30) | 100 % |
| B | 10 (with the badge) | 10 | 10 (Linux). Equal slicing is corrected; a wider Sensitivity is with the reviewer. Merged | 100 % |
| C | 5 | 5 | 5 (Linux). The lead read all 1,916 changed test names: each only loses Vocal effect, none gains a category. Full suite: only the 4 intended failures. Merged. 018: the owner's exact case was not reproduced | 100 % |
| D | 4 (005, 007, 015, DSP-Lab) | 4 | 3 (005 with simulated MIDI ports; 015 investigated; DSP-Lab report written, 8 failed rows explained in it). 007 is built, off, and waits for the reviewer. Merged | 88 % |
| F | 2 (SV-ENG-001, 002) | 2, merged | 2 (Linux). 001 confirmed by D's unchanged DSP-Lab fixture. A loop that ends one frame past the audio is left out and said, not guessed | 100 % |
| Second wave | 4 (010 with item 3; analyse selected; 43; 32) | 4 | 4 (Linux), merged. 32's new look waits for the owner's approval | 100 % |

Lead decision, SV-BETA-010: "Keep this one" is stored in the existing `app_meta` table under `duplicate_choice/`. Accepted: no schema change, it is in
every database backup, and it changes no file. The length rule for closest matches is a submission to the reviewer and is not in the application.

Lead decision, SV-BETA-006: Sensitivity is connected, but its range (4 % to 0.5 % of the strongest hit) seldom changes the count. A strength limit below
50 was proposed; it is a new threshold rule, so it goes to the reviewer and is not in this build. The control says when it changes nothing. Accepted:
new transient slices ignore an onset within 30 ms of the region start (it made a first slice of one frame); stored edits are unchanged.

## 3. Rules specific to this round

1. **Protect what passed.** Before changing an area, the behaviour the owner confirmed there (D-57 §3) has a regression test.
2. **The owner's library is now at schema 14.** Any new migration starts from 14, is the lead's, and is tested on a populated library.
3. Automatic reclassification (009) and new analysis never touch a value the owner set.
4. A new tempo method (007) is a new version beside the frozen ones. A new untouched test set is committed first (rule 13) and the reviewer judges
   it. Until then it is a suggestion, labelled as such, and says "undetermined" when the evidence is thin.
5. New controls follow the approved Modular Dark design. Screenshot baselines are not re-captured without the owner's eye: each one that would
   change is listed.
6. Nothing is reported as tested on the strength of a different test (D-57 §7).

## 4. Not yet tested by the owner

Backup and restore; collections; kit builder; multi-sample packs; ZIP; rate and bit-depth conversion of a selection; processed drag into a DAW;
near-duplicate accuracy; any hardware; complete source-file integrity; seamless loop boundaries; manual values surviving re-analysis.
