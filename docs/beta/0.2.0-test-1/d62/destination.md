# D-62, stream S: the chooser of Save & Add

Branch `integration-work/d62-destination`, base `1c54aa3e`. Linux under a virtual display, generated audio. **Not built or tried on a Mac.** Design: `owner-approved-designs/destination.png`; contract: `D62-WORKFLOWS-CONTRACT.md`, stream S.

## What a person sees

- "Add to" opens **Add edited sample to…**: the places used last, then the tree as Groups shows it (dividers, folders one below the other, chevrons, own pictures and colours), then Collections and Pack projects as sections that open and close.
- A folder that is closed in Groups opens closed. What is opened in the chooser is not stored; Groups stays as it was.
- A click highlights a folder and shows its whole path below. **Select destination** (also Return, or a double-click) hands it to the section. Nothing is saved: Save & Add does that, as before.
- A **+** stands on every row that can hold folders. It asks for a name; the folder then stands in the tree, marked "new", and is made with the save. **A new folder can be nested in a new folder**, as deep as folders can go. One chain is planned at a time: a + elsewhere replaces it.
- Search shows what has the words, what is inside it, and the way to it. Return takes the best one. What is typed can still be the name of a new folder in any divider.
- Keyboard: arrows, Page Up and Down, right and left to open and close, Shift-Command-N for a new folder (as in Groups), Return, Escape.
- Cancel, the cross, Escape and a click beside it change nothing.

## Faults found and corrected

| Fault | Cause | Correction |
|---|---|---|
| Run 284, Save & Add 98 of 113: the question "New folder" does not get the keyboard back; most of the later failures follow from it | `OrgDialog::keepKeyboard` (`Organisation.cpp`) helped only in the question's first 1,000 ms; a slow Mac tells the window later. Reproduced on Linux with 1,300 ms: the same failures in the same order | The time limit is gone. The field asks for the keyboard as long as the question is open in the active window and the keyboard is with nothing or with what the question lies in, so never after the person has clicked elsewhere. This is a correction of the app, not only of the test |
| Run 284: "a window of this app that nobody can see lies at 0,31 1720 x 760" | `SelfTestWindow.cpp` compared bottom edges; the system had cut a window of 1040 to 760, JUCE goes on with 1040 | `sameWindow`: place and width always; the height too unless the window reaches beyond the display, then its top. Checked with the numbers of run 284, and four that must not match |
| An edit counted as saved after its Save & Add was undone, if another step was made within half a second: closing would not have asked | `watchOrganisation` compared only the step's number, and SQLite gives the number again | It compares the step's name too. Also: the editor looks twice a second, less often when busy; it now looks at once before it is closed or replaced (`askToSave`, `onOpenVariation`). Found by the new self-test, which failed in 2 of 4 runs until it was understood; it has a check of its own now |
| Chooser under the lower edge of a small display | It was placed inside the window only | Inside the window and the display |

That the late message was the cause **on the Mac** is concluded from the same pattern of failures, not measured there.

## Tests

| What | Result | Raw, in `/home/claude/keep/d62/destination/` |
|---|---|---|
| Save & Add self-test, 1920 x 1200 (docked and separate window) | 193 of 193, twice | `g4`, `g4-again` |
| The same as a display of 1024 x 768 with 677 free (separate window) | 153 of 153; 2 not run, too small to dock (as before) | `g4` |
| Gallery of the editor's components | 156 of 156 | `g4` |
| Editor, Groups, pack and drop, lists, integration self-tests | 160, 99, 50, 95, 122: none failed | `g4-others` |
| Full suite, on the build before the last two changes to the app's sources | 892 of 897: the four intended failures, and a colour written as a number in the self-test, corrected | |
| Destinations, Groups, Save & Add and theme tests on the final state | 21 of 21 | |

- Nothing left behind, counted in the database (nodes, versions, recipes, items, slices, steps, settings; those marked as removed too): Cancel, Escape, a click beside, closing the editor with a folder planned in the section and one in the chooser, and a save that a trigger makes fail at its last write.
- After one Undo: no folder, no reference, no edited sample in view. The edited sample is then in **Recently deleted** and its recipe stays, as decided in D-59, so that Redo can bring it back.
- 5,000 folders, this machine and build: opens in 25 to 39 ms over the runs (13 to 19 ms recorded for D-61), slowest key in the search 11 to 18 ms, a wheel step with painting 2 to 4 ms.
- Red first: `34eed41d` gave 17 failures of 148 at 1920 x 1200 with both Mac faults uncorrected (`/home/claude/keep/d62/destination/red`).

### Assertions changed, because the approved design makes them untrue
All in `gallery.cpp`, "places":
- "the arrow keys skip the headings; Return chooses": nothing is highlighted at first, so one more key is needed; dividers are rows now.
- "a click chooses the row under it, scrolled": it highlights; "Select destination" hands it over.
- "a new folder without a name asks for one": from the + instead of a row "New folder…".
- "and makes it in that divider", "what was typed is the new folder's name", "the first divider and its folder can be made there": the same results, after one more confirmation.

`SaveAndAddSelfTest`: every assertion is as it was. Steps added: "Select destination" after naming; windows moved into reach on a small display; the late message now comes after 1,300 ms, which is harder than before.

## Changes in files of others
- `EditorHost.h`: `drawIcon` takes a colour; the member `dividers` is gone. `EditorHost.cpp`, `addToOrganisation`: the loop is one call, `askIn`; `askToSave`: looks for undone steps first (one line).
- `EditorWindowA.cpp`, `openPlacePicker`: one call, `openBelow`.
- `Organisation.{h,cpp}`, `OrgDialog::keepKeyboard`: as above. Every question with a text field uses it.
- `SelfTestWindow.{h,cpp}`: `sameWindow`.
- `modules/sv_virtual/*/Destinations.*`: `placeRows`, new; nothing else changed.

## Pictures that would change
- Editor gallery: `save-and-add-places`, `save-and-add-new-folder` (new content); new: `-places-open`, `-planned`, `-refused`. `save-and-add`: the folder icon is grey or the folder's colour, as in Groups.
- Reference pictures of the app (`tests/gui/baselines/linux`): none more. `main-grid-analysis` and `main-grid-search` differ, byte for byte as the previous candidate drew them (`int3-runI`).

## Not verified
- A Mac: the late message there, the window comparison there, a trackpad's scrolling, the look on the owner's display.
- Docked at 1024 x 677: the editor does not dock there (it needs 1220 x 748), so the chooser is tested there in the separate window only.
- Tooltips by eye. The editor's separate window has no `TooltipWindow` of its own that I could find; not examined further.

## Owner retest
1. Open a sample, change its pitch, click "Add to". Press the + on a nested folder, type a name, press Create, then Select destination. Groups must not have the folder yet.
2. Press Save & Add: the folder is there with the edited sample. Press Undo once: both are gone.
3. Do step 1 again but press Cancel: nothing has changed.

## Questions
1. Owner: the dots of the picture are not built (contract, point 4). They would repeat the Groups menu inside the chooser. Are they wanted?
2. Owner: Collections and Pack projects open closed. Right, or should they open as they were left?
3. Reviewer: `keepKeyboard` without a time limit. Is there a case in which the keyboard is rightly with the window itself while a question is open?
