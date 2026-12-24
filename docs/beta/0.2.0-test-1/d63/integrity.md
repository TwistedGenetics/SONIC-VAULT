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
| Existing app self-tests and the wider suites | **running when this was written; not yet a result** |

The data: edited samples, recipes, versions, markers, folders and references are compared row by row after Cancel, Don't Save and Save. Both originals are byte for byte the same.

**Limits.** "At once" calls the function that Edit > Undo calls and the one that Quit calls, in one message. The app itself is not ended by the test. The dialog of Remove Library is not clicked through; the
function it calls is tested. A Save without slice markers is no step of Undo, as before: it can be deleted, not undone.
**Assertions of earlier tests changed: none.** In the new test, five counts became "one more than before" after the first green run: other parts of the test save the same recipe.

## 2 to 5
Not in this commit.
