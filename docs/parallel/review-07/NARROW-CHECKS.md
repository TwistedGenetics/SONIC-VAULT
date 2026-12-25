# Review 07: the narrow checks, and the Mac acceptance candidate

25 December 2026 (D-64). Lead only, no new streams.

**Candidate: `44b401ff7aa5aef295c496eab1cf1b3711316a94`** on `integration-work/d62-lead`. Three commits after `d1c1aa0c` (the commit of Review 07): `a76ada38`, `703f67fd` (test only), `44b401ff`. Schema 14, unchanged.
No Mac build, no GitHub Actions run, no reference picture changed. `integration/2026-12-14` is still `1c54aa3e` and can be moved forward to the candidate without a merge.

## The seven conditions

| Review 07 | Result | Changed |
|---|---|---|
| 1. Words of the stereo notice | "Very little stereo in the source region: the side is 40 dB below the middle. Width may be hard to hear." Mono: "The source region is mono: left and right are the same. Width may not be heard." The mono **output** has its own sentence, as before. Width is never switched off ([picture](pictures/08-notice-new-words.png)) | words |
| 2. Markers and Undo | A clean editor follows Undo and Redo, and quits without a question. An editor with its own unsaved markers keeps them, says so, and asks; Cancel loses nothing. At once and after a focus change are both tested, and are separate steps in the owner's list | the message is new |
| 3. Newer version saved elsewhere | **Was not met:** Save made the older edit current without saying so (nothing was lost, both stayed in the list of versions). Now Save, Close and Quit say "A newer version was saved elsewhere": Save as Newest, Save as New Sample, Don't Save (when closing) or Cancel. Tested with two real editors; every version stays | yes |
| 4. Deleted edit | Already met and tested (Save makes a new sample, Don't Save, Cancel) | no |
| 5. Export after the original changed | The message after the export now says that it was made from the earlier audio, not from the file as it is now; or that the original could not be checked. Before, only a line in the editor said it, behind that message | yes |
| 6. Unchanged edited sample beside its original in a flat pack | Already met: both are written; places left out are named | no |
| 7. Failed render | Already met: whole pack removed, item and reason named, way back to the settings | no |

**SV-ENG-042 (Space):** corrected. Letting go of the key is taken from the key event, no longer from a timer. Tested in the docked editor and in its own window: two and three
quick presses in one message, a held key, text fields, an open question.

**SV-ENG-043, found by the two-editor test:** moving the marker of a slice that had been **made**, then pressing Save, was refused with "Could not save". The
editor re-read the library before saving and lost which slice the marker had made. The code is the same in `3e40c8d6` and `1c54aa3e`. The older self-test called the save function
directly and missed it. Corrected; nothing in the library was ever damaged by it. Without this correction the
two-editor case of condition 3 cannot happen by hand.

**SV-ENG-044, found while explaining two failures in the memory-checker build:** when the main window's own frame has the keyboard (after a slow change of windows),
Space did nothing for an editor inside that window. The frame now passes its keys on. The failure had been put down to the slow build before; it was a real gap, also in `1c54aa3e`.
Red before (2 failures), green after.

SV-ENG-043 and 044 are the only corrections beyond the review's list.

## Tests on the candidate (Linux)

| | 1920 x 1200 | 1512 x 982 | 1024 x 768 |
|---|---|---|---|
| Saved state | 428, 0 fail | not run | 218, 0 fail, 1 not run (editor inside the main window does not fit) |
| Way into the editor, notices, export | 442, 0 fail | 442, 0 fail | 249, 0 fail |
| Save & Add | 197, 0 fail | 197, 0 fail | 155, 0 fail |
| Groups / lists / packs and drops | 157 / 95 / 87, 0 fail | the same | the same |
| Editor / editor fixes | 160 / 99, 0 fail | 160 / 99, 0 fail | 159 / 98, 0 fail |
| Integration / selection / similarity / export | 122 / 70 / 98 / 58, 0 fail | the same | the same |
| MIDI | 7, 0 fail | not run | not run |
| Reference pictures | 5 of 7 | 5 of 7 | 5 of 7 |

- **Red first:** the new checks on the old code gave 30 failures of 383 ([list](evidence/narrow-red-1920x1200.txt)). The two-editor test was written afterwards; it failed until SV-ENG-043 was corrected.
- **Full suite:** 921 tests: 913 passed, the **4 intended failures** (key/0.3.0, S-5 harness, S-5 H1, AI/DSP port report), 4 skipped (pinned SQLite, folder without write
  permission, read-only destination, full volume).
- **Width self-test:** 127 rows, 6 sweeps, 0 fail. The tone gave 11 steps in the final run. **SV-ENG-041 stays open**, because it comes and goes.
- **Pictures that differ:** main-grid-analysis and main-grid-search, as before. Not replaced.
- **Originals:** byte for byte unchanged in every self-test that checks it.
- **Memory checker (ASan, UBSan):** saved state on the candidate: 428 checks, 0 fail, 0 reports. Save & Add on `a76ada38`: 194 pass, 3 fail, 0 reports; the 3 are
  50 ms time limits, which that slow build cannot keep. The other self-tests were not repeated with it; their last run was on `d1c1aa0c`.

Raw output: [evidence](evidence/). Owner's list: `docs/beta/0.2.0-test-1/OWNER-RETEST-D63.md` on the candidate, with the width sound's generator `tests/dsp/width/make_retest_sound.py`.

## Outstanding

- **SV-BETA-002 stereo width stays open** until the owner hears it on his Mac. Why pitch passed while width failed is not explained.
- SV-ENG-018 (rare repeat of about 0.01 s), SV-ENG-040 (5,000 folders, at times 50 to 100 ms), SV-ENG-041 (steps while Width moves quickly).
- Nothing since `1c54aa3e` has run on macOS; Windows and the engine's thread checker last ran before D-61. The whole app has never run with the thread checker.
- Off until accepted: short-loop tempo, mono export, length-preserving stretch, formants.

## What one Mac build would be

Move `integration/2026-12-14` forward to the candidate with a commit marked `[skip ci]`, so that the push starts nothing, then start `build.yml` by hand with `only=macos`: **one job**, about 50 minutes
(the last took 40; two self-tests are new; it stops at 90). It gives the DMG. The job will end red: the four intended failures and the pictures.
The DMG would carry the number of that last commit; its code is the candidate's. **Not started. It needs the owner's yes.**
