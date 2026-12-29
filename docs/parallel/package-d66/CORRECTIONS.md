# Corrections after the owner's test of `44b401ff` (D-66)

**Commit `6cfc4223e23acdd8b8b5cb84f825b84a9381c572`** on `integration-work/d66-lead`, one commit after `44b401ff`. Database version 14, unchanged. Linux only: no Mac build, no GitHub run.

## SV-ENG-047: Undo, then Command-Q, closes without a question (owner, 28 December)

**Can work be lost? Yes: saved slice markers.** Pitch, effects and other edits still asked in every case tested.

1. Slices are saved. Command-Z in the main window takes them out of the library. That is a step of the library's Undo.
2. An editor with nothing unsaved follows the library. Inside the main window it looks twice a second, so it follows within half a second. Then nothing counts as unsaved.
3. Command-Q closes the app. **Redo does not outlive the app**, so the slices cannot be brought back. The original file and the edited sample itself are untouched.

The old self-test pressed both keys in the same moment, faster than a hand can, and passed. Repeated with a hand's delay, editor inside the main window:

| Time between the two | 0 ms | 150 | 400 | 700 | 1500 |
|---|---|---|---|---|---|
| Before | asks | **closes** | **closes** | **closes** | **closes** |
| Now | asks | asks | asks | asks | asks |

An editor in its own window already asked, unless the person had clicked on it after the Undo.

**Correction.** The editor still follows Undo and Redo, as before. It remembers slices it has shown that are gone from the library, says so once in the window, and asks at Quit and Close: **Save** puts them back,
**Don't Save** leaves them undone, **Cancel** keeps the app open. After Redo it does not ask. It also works over several steps (eight, back to four, back to none).

**This changes one thing Review 07 had allowed**: an editor that had followed Undo could quit without asking. The checklist told the owner so in step 10. For the reviewer to confirm.

**Not covered:** Undo of slices when no editor shows them, then Quit. That is the library's Undo as for any other step; making Redo outlive the app would be the general answer and is a proposal, not built.

## SV-ENG-046: the name field under another question

More than cosmetic, from reading JUCE's macOS code: typed text goes to the field that has the keyboard, whatever lies over it. A name could have been changed unseen. Now a covered field gives the keyboard up and has it
again afterwards. The second half was a fault on Linux too. The test was checked by switching the correction off: it then fails. **The Mac's own behaviour is not tested**; it needs the next Mac run.

## The other open defects, reviewed

| ID | Finding | What happens |
|---|---|---|
| SV-ENG-045, no sound once on the test Mac | The owner could not reproduce it. Cause still not known, so it stays open. The self-test now prints the app's own playback record, the active window and the times if it happens again | open, watched |
| SV-ENG-018, 0.01 s repeated on pitch, crop, A/B | Cause known; gain, width and fades were corrected the same way before | package item D3 |
| SV-ENG-040, 5,000 folders at times 50 to 100 ms | Not seen as a fault by the owner; limit not changed | open, minor |
| SV-ENG-041, steps while Width moves | Owner: real-time adjustment passes. The test on a tone still comes and goes on this slow computer; passed in this run | open, minor |

## Tests on `6cfc4223`

- Saved state 513 (1920 x 1200) and 262 (1024 x 677), 0 fail. Before the correction 24 of 511 failed.
- All other app self-tests at three sizes: 0 fail. Way into the editor 442, 442, 249. Save & Add 197, 197, 155.
- Full suite 921: 913 pass, the **4 intended failures**, 4 skipped, as before.
- Width: 127 rows, 6 sweeps, 0 fail. Reference pictures: the same two of seven differ; none replaced.
- Memory checker (ASan, UBSan), saved-state test on `6cfc4223`: 513 checks, 0 fail, 0 reports. The other self-tests were not repeated with it.

Raw output: [evidence](evidence/).
