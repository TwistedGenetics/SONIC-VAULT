# D-63, stream I: saved state, undo, keyboard, windows

Branch `integration-work/d63-integrity`, base `05ec99c9`. Implementation-reported: Linux under Xvfb, simulated audio output, generated sounds. No Mac.

## 1. Blocker: what was undone counted as saved
**Reproduced on the old code.** Save & Add, Undo in the main window, Quit at once: the app quit without a question and the edit was lost. The same test on the three
editor files of `05ec99c9`: 88 of 266 checks fail ([raw](evidence/integrity-red-blocker-old-editor-1920x1200.txt)). The very first run, on the whole unchanged app, ended early in a
fault of the test itself: it went on with an editor that the old code had closed ([raw](evidence/integrity-red-blocker-first-run-05ec99c9.txt)).

| Fault on the old code | Cause (at `05ec99c9`) |
|---|---|
| Undo, then Quit at once: no question | `EditorHost.cpp:1545` leaves out editors by `unsaved()` before anything is read again |
| Another edit saved under the same step number and label: Quit, Close and opening another version all lose the edit, also a second later | `EditorSaveAndAdd.cpp:538`, `watchOrganisation()` compares a number and a text; both are given again |
| Undo in the Save & Add section of one editor took back the step of another editor | `EditorSaveAndAdd.cpp:464`, `addedIsLastStep()`, the same comparison |
| Redo, then Quit: it asked although everything was saved | the note of what was saved was thrown away at Undo |
| The editor's own sample deleted, or saved over from elsewhere, or its slice markers undone: no question | `EditorHost.cpp:930`, `unsaved()` compared only with what this window had last saved |
| After the markers were undone, Save wrote none of them | `refreshSliceLinks()` took the library's empty set over the editor's |
| The library cannot be read: taken for saved | nothing was read |

**Change.** One question, `editor::inLibrary()` (`sv/editor/SavedState.h`), reads the library at that moment: identity (number and uuid), not deleted, recipe hash, slice markers. Unreadable is
never "saved". Close, Quit, "Show it there", opening another version, the tile and Make Slices use it. Quit looks at every editor again after each answer and asks none twice. Before a
question the editor's markers are held, so Cancel and Save keep what is on the screen. Save on a deleted sample makes a new one; the deleted one stays in Recently Deleted.
Removing a library asks first for unsaved edits of its samples, which could not be saved afterwards. The half-second look serves the display only.
Cost: one look 153 microseconds (1,000 looks, unit test, this shared machine); made when the edit changes and twice a second, not when the title is painted.

| Test | Result |
|---|---|
| New `--saved-state-selftest`, 1920 x 1200, docked and own window | 258 checks, 0 fail ([raw](evidence/integrity-green-blocker-1920x1200.txt)) |
| The same, 1024 x 677 usable, own window | 131 checks, 0 fail; the docked part is not run, the editor does not fit there ([raw](evidence/integrity-green-blocker-1024x677.txt)) |
| New unit tests of `inLibrary` | 4 cases, 1,054 assertions, 0 fail |
| Existing organisation tests tagged undo | 21 cases, 0 fail |
| Existing app self-tests | first run: 5 failures, section 6. On the final code: 0 fail, section 7 |

The data: edited samples, recipes, versions, markers, folders and references are compared row by row after Cancel, Don't Save and Save. Both originals are byte for byte the same.

**Limits.** "At once" calls the function that Edit > Undo calls and the one that Quit calls, in one message. The app itself is not ended by the test. The dialog of Remove Library is not clicked through; the
function it calls is tested. A Save without slice markers is no step of Undo, as before: it can be deleted, not undone.
**One rule added after the first run of the old tests** (`a0820697`): a Save & Add of exactly this edit that was undone is asked about, also when an earlier equal copy is still in the library.
**Assertions of earlier tests changed: none.** In the new test, five counts became "one more than before" after the first green run: other parts of the test save the same recipe.

## 2. Finding 3: `nameNew`
Red on the old code ([raw](evidence/integrity-red-nameNew-05ec99c9.txt)): with a rating between making a folder and naming it, Undo took back the rating first and Redo stayed possible after the newer change;
a second name joined the first step. A fault in the middle of naming already rolled back completely.
Change: the name joins only for the node made last, once, and only while that is the newest step of any kind with nothing to redo (`UndoSession::nameNew`, `Organiser::nameNew`). Else it is a step of its own.
3 new test cases.

## 3. Finding 5: the keyboard in a question
Tab and Shift-Tab did nothing: `OrgDialog::keyPressed` used up every key. (I first took this for the field grabbing the keyboard back; that was wrong.) They now go through the field and the two buttons and stay
in the question; the button that has the keyboard is framed. The field takes the keyboard back only while its question is the one in front. Tested: selected text and caret, Escape from a button, Return, a second
question, a system question over it. The inactive window was tested in D-62 and still is.

## 4. R06-01: Space
Plays the edit, or stops it, docked and in its own window, also from the folder lists beside a docked editor. The name field, the search field and questions keep Space. A key held down does nothing more.
With an editor in its own window, Space in the main window plays the list's sample as before.

## 5. R06-02: the Window menu
Between Library and Help. The open editors by name, "(2)" for a second of the same name, "Edited" where something is not saved, a tick at the one used last. Choosing one brings it forward and ends every sound (rule of
D-62); its edits and undo steps are untouched. It follows opening, closing, saving under a name and renaming; an editor closed meanwhile cannot be chosen by mistake.

## 6. The 5 failures of 23:32 at `4ae773a8`
| Failure | Cause |
|---|---|
| `save-add`: "waited 20 s for the editor to know...", "the edit and the planned folders are still here" | **My change, fully explained.** The tile dragged onto the folder had saved the same edit; that copy was still there when the later Save & Add of it was undone, so the editor said "saved" for good and the test waited in vain. It was no delay. The app is corrected (`a0820697`), the test is as it was; a new check does the same on purpose |
| `editor-fixes`: "the first editor to play again" and "019: another sample's editor shows Play off" | **An older fault of the app that a person can meet.** Opening an editor ends every sound, but Play in the first editor stays lit until the engine's next block and that window's next look. A click on a lit Play is sent as Stop (`EditorGui.cpp:1022`, `EditorHost::hostEvent`), so nothing plays, however long one waits. Opening holds the message thread, so a click made during it is handled in exactly that moment. **Order forced by a new test** (every sound ended and Play clicked in one message): red each time on the old code, green now. Corrected: that click means Play. Read and excluded: a late stop (commands reach the engine in order) and the look that finds a sound ended. The failing run itself was not recorded at that level, so that it was this order is a conclusion |
| `save-add`: "no step of it takes 50 ms": the list of 5,000 folders opened in 50.6 ms | **Cause open.** By reading, none of my code runs in that step. Without my changes (width stream's app): 38.9 to 99.8 ms, 3 of 6 runs over the limit. With them: 39.3 to 47.8 ms, 0 of 6. Most runs of D-62 had 24 to 39 ms. The limit is not changed. The drawing time of the tree is stream P's item 6 |

The control is the app in the worktree of `integration-work/d63-width`, whose head was `7b9ea149`; that app was built again at 01:50, after the control, so its exact tree is not proven. In it `editor-fixes` failed in the same two checks in 1 of 6 runs.

6 repeats of each on the final code: `editor-fixes` 99 checks, `save-add` 193, 0 fail in all 12 ([raw](evidence/integrity-repeats.txt)).

"Choosing an editor brings it forward, and the other one's sound ends" failed twice, once on each display: **my new test looked too soon.** `stop()` only sends the engine a command, which it takes at its next block. The
test waits 200 ms now, as the others do. It passed once on each display since; that is few repeats.

## 7. Final code `3fa97d62`
| Test | Result |
|---|---|
| `--saved-state-selftest` 1920 x 1200 | 331 checks, 0 fail ([raw](evidence/integrity-final-1920x1200.txt)); red before items 2 to 5: 20 of 303 ([raw](evidence/integrity-red-items-2-5-1920x1200.txt)) |
| The same, 1024 x 677 usable | 172 checks, 0 fail; docked part not run, no room ([raw](evidence/integrity-final-1024x677.txt)) |
| Organisation tests tagged undo; `inLibrary` | 24 cases (run at `a0820697`) and 4 cases (at `4ae773a8`), 0 fail; what came later does not touch them |
| Existing app self-tests, 1920 x 1200 | editor 160, editor-fixes 99, integration 122, selection 70, midi 7, similarity 98, export 58, groups 157, lists 95, pack-drop 63, save-add 193, entry 203; interaction and evidence exit with 0: 0 fail |
| Reference pictures | 5 of 7 pass; `main-grid-analysis` and `main-grid-search` fail as in D-62. None replaced |
| Editor, organisation and integration unit suites | run at `4ae773a8` only: the two S-5 gates fail as intended, nothing else |

**Not run:** the full suite (the lead runs it on the joint tree), the earlier app self-tests at 1024 x 677, sanitizers, Windows, Mac, a screen reader, a real held key of a keyboard, a minimised window.
**Pictures that would change:** none of the references. Every main-window menu bar on Linux gets "Window".

## 8. Per finding and decision
Blocker: done. Finding 3: done. Finding 5: done; a real Mac is still needed. R06-01: done. R06-02: done.

## 9. Hooks in files of other streams
`AppModel.h` (W): `changes()`, `nameNewNode()`, `beforeLibraryGoes`. `Panels.cpp`: Remove Library asks first. `GroupsPanel.cpp` (P): one line in `finishRename`. `EditSession`/`EditorDocument` headers: small additions.
`EditorHost.cpp` is also changed by stream W: a merge has to look at it.

## 10. Owner retest
1. Edit a sample, Save & Add it, choose Edit > Undo in the main window and quit at once. The app asks. Cancel, choose Redo, quit: it does not ask.
2. In the editor press Space to play and again to stop. Type a name with a space in it: nothing plays.
3. Open two samples, choose one in the Window menu. It comes forward with its edits.

## 11. Questions
1. Reviewer: after Undo of saved slice markers, an editor that is clicked again follows the library and drops them, as approved before; an immediate Quit asks and keeps them. Is this difference right?
2. Reviewer: another version saved from elsewhere makes an editor "not saved" though its own version is still in the list of versions. The contract says so; is the extra question wanted?
3. Owner: should the Window menu also list the main window? Not built.
