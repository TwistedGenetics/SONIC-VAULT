# D-62, stream E: editor, playback, storage, stereo width

Branch `integration-work/d62-editor`, base `1c54aa3e`. Implementation-reported: Linux, simulated output device, generated sounds. No Mac, no listening.

## 1. Width (SV-BETA-002): the result before any correction
Run of `5e5fe3c3` (the base with the new self-test, no correction), 24 December 2026, 14:31 UTC, 1920 x 1200. Raw: [evidence/width-before-5e5fe3c3.txt](evidence/width-before-5e5fe3c3.txt).
The test uses the real main window with mouse and keys. The sound has one tone in the middle and an equally loud one in the side, so the width that is heard can be read off
the device's two channels. The app and a separate script (`tests/dsp/width/measure_entry.py`) agree on every capture.

**The lead's hypothesis is reproduced.** With Repeat on, a double-click on a sample plays the original, opens the editor, and the original goes on. Width typed to 0 %, typed to
200 %, and held at 0 % with the mouse: each time the device got the original, side at 100.0 %. Docked and in a window of its own alike.

| Way in which the person hears something else than the edit | Device got | State |
|---|---|---|
| The list's sound goes on when the editor opens; width typed 0 %, 200 %, or dragged | the original, 100.0 % | **Proven fault** |
| **Play in the strip below a docked editor** (always in view, lit): it plays the sample chosen in the list behind the editor. The edit was at 0 %, then 200 % | the original, 100.0 % | **Proven fault** |
| Docked, the keyboard in the folder list: Space, Return | the original, 100.0 % | **Proven fault** |
| The list's sound is still being loaded when the editor opens: it starts under the editor | the original, 100.0 % | **Proven fault** |
| Editor in its own window: a sample played in the list, then back to the editor | that original, 100.0 % | **Proven fault** |
| An editor that is open is brought forward (Command-E) while the list plays | the original, 100.0 % | **Proven fault** |
| An edited sample opened from Groups: the list's sound goes on | the edit **as saved** (0 %), so later changes are not heard | **Proven fault** |
| Play in the editor, 0 %, then 200, 100, 0 % while it plays | 0.0, 200.0, 100.0, 0.0 % | Excluded |
| An edited sample from Groups, Play in the editor: its saved 0 %, then 200 % | 0.0, 200.0 % | Excluded |
| Docked, the keyboard in the editor: Space, Return, Down; the folder list: Down | silence | Excluded (Space plays nothing in the editor: question 1) |
| A device at 48 kHz | 0.0, 100.0, 200.0 % | Excluded |
| A device with one channel | the left channel only; the side tone changes in level | No width can be heard, but a change can |
| A held MIDI or screen key keeps its old width; the stage switched off | by the width self-test of D-59: as designed | Not a fault; not run again here |
| Play in order running when the editor opens | the test did not get the editor open | Not reproduced before the correction (the test was at fault). By reading it would have gone on; after the correction it ends (tested) |

**What this does not explain.** The owner passed pitch. The proven faults hide pitch just as they hide width, unless pitch was tried with the editor's own Play or its keys. Two
explanations fit every one of the owner's answers, pitch included, and lie outside what can be tested here:
1. **The two channels are added together after the app** (one loudspeaker, "Play stereo audio as mono", a mixer in mono). The middle does not depend on the width: in the exported
   files at 0, 100 and 200 % it is the source's within the limits below. In mono the three widths are therefore the same sound, while pitch is heard.
2. **The sample has little or no side.**

**Only the owner's retest closes SV-BETA-002.**

## 2. Review 05 section 3, step 2: the files at 0, 100 and 200 %
`tests/dsp/width/measure_exports.py` reads the source and the files itself and uses no code of the app. Two sources with a strong side (tones; independent noise), nothing clips.
24 files (32-bit float, 24-bit, 16-bit, dragged out): **0 checks fail**. The review's limits for 32-bit float: 0 %: L-R at most 1e-6; 100 %: every sample the source's;
200 %: S/S0 within 0.01 dB; the middle within 1e-6. For integer files: under 1.5 steps in the middle and side, under 3 in L-R (TPDF dither under 1 step and rounding of half a step, apart in each channel).
This run also shows that the formula needs no change.

## 3. What was changed
| Subject | Cause (file, function) | Change | Commits |
|---|---|---|---|
| The lists' sound under the editor | `EditorHost`'s constructor and `bringForward()` did not touch it; `recipeChangedWhilePlaying()` returns while another sound has the engine | `AppModel::stopBrowserSound()` ends what sounds, what is still loading or rendering, and Play in order. Called when an editor is asked for, opens, comes forward, or its window becomes the active one | `5719e5f0` |
| The strip and Space with a docked editor | `AuditionBar::mouseUp`, `MainComponent::keyPressed` -> hidden `Browser::keyPressed` -> `togglePlay` -> the row chosen behind the editor | While an editor is docked, the strip's Play and Stop, and Space from the folder lists, are that editor's. Other list keys do nothing behind it | same |
| Another editor's sound (lead's decision) | It went on under a new editor, so its width moved nothing | An editor that opens, or is asked for again, ends every sound, also one still rendering. Clicking between two open windows ends nothing | `93217f40` |
| A MIDI key held while the editor opens | It would have sounded in the new editor | It is not a note until it is pressed again | `5719e5f0` |
| Open, Locate, Reveal Original | New, approved design 4 | A line of buttons above the waveform. **Open Original:** a new edit, the first editor stays with what is unsaved. **Locate Original:** the row chosen and in view, not played; a docked editor moves to its own window. **Reveal Original in Finder:** a file that is gone is said, with the reason | `19b58aab` |
| "Source read-only, unchanged" | It was a fixed text, always shown | The audio read at opening is compared with what the edit was made from, else with what the library measured. "Unchanged", "has changed", or only "Source read-only" when there is nothing to compare. The Source stage says the same | `19b58aab`, `73d6c86d` |
| Storage | New | "Storage..." in the editor and in Audio, MIDI and Preferences: both places in full, sizes and counts, Show in Finder, and that Ableton may depend on dragged audio. It only looks | `19b58aab` |
| Reports | New | Health report: device, type, channels, those in use, rate, and what played last (lists or editor; processed or original). The evidence report has the channel counts and what played last | `19b58aab` |

The width formula, the renderer and the audio thread are unchanged. No schema change, no new dependency.

## 4. Tests
All at `7e5e7520`, Linux, 24 December 2026.

| Test | Result |
|---|---|
| New `--editor-entry-selftest`, 1920 x 1200, docked and own window ([raw](evidence/entry-after-7e5e7520.txt)) | 203 checks, 0 fail; before the correction 19 of 117 failed |
| Its captures and files measured outside the app | 69 captures, 0 fail (before: 18 of 52); 24 files, 0 fail |
| The same at 1024 x 768 (1024 x 677 free), own window only: the editor does not fit inside the main window there ([raw](evidence/entry-after-1024x768-7e5e7520.txt)) | 117 checks, 37 captures, 24 files, 0 fail |
| Earlier app self-tests, 1920 x 1200: editor 160, evidence (exit code 0), integration 122, selection 70, midi 7, similarity 98, export 58, groups 99, lists 95, pack-drop 50, save-add 115 | 0 fail |
| Editor 159 and save-add 108 at 1024 x 768 | 0 fail |
| Width self-test of D-59, its 127 rows and 6 sweeps | 0 fail |
| Full suite, 897 tests | 893 pass, 4 fail: tests 276 (key), 362 and 433 (S-5), 889 (AI port report). They are the gates left failing on purpose |
| New unit test: the source is called unchanged only where it was compared | passes |
| Reference pictures | 5 of 7 pass. `main-grid-analysis` and `main-grid-search` fail; in the run of `73d6c86d` they were byte for byte the pictures of the lead's run I of the last candidate, so this is not new |

**Assertions changed in earlier tests: none.** One set-up changed (lead's decision): in `EditorFixesSelfTest.cpp`, SV-BETA-019, Play is pressed again in the first editor after the second has
opened, because opening now ends every sound. Its assertions are as they were.

**Changed in this stream's own new test:** "the editor's own sound goes on when it is brought forward" was removed after the lead's decision; "an open editor asked for again: every sound ends" replaces it.

**Pictures that would change:** none of the seven main-window references. Every picture of the editor in the app gets the new line of buttons (`editor-in-app.png` and the Save & Add pictures).
Pictures of this stream: `/home/claude/keep/d62/editor/after/`.

## 5. Open, and not verified
1. In the test at 1024 x 768 a main window that came back had the keyboard itself, not its list, so Command-E went nowhere until the list was clicked or given the keyboard. Seen under Xvfb only;
   not known on a Mac, and not caused by this stream as far as is known. The test now gives the list the keyboard first.
2. Not run: Mac, a real device, listening, Ableton, AddressSanitizer and ThreadSanitizer builds (no second build directory was allowed). The device lines of the reports were checked with the simulated device only.
3. The chip's words "Source read-only, unchanged" are seldom visible: the toolbar has room for its lock icon only, in the main window and in windows of usual size. The words are in its tooltip, and
   the Source stage always shows them.
4. "Unchanged" is what was found when the editor opened. A file changed later, while the editor is open, is not noticed.
5. A key held down keeps the width it was pressed with (decided 23 December).

## 6. Owner retest
Use a sample that is clearly wide in headphones, and headphones or two loudspeakers.
1. Turn Repeat on and double-click the sample. The sound stops when the editor opens. Add Stereo width and press Play: at 0 % everything sits in the middle, at 100 % it is as the original, at 200 % wider. Move it while it plays.
2. Do the same with the Play button in the strip at the bottom of the window. You hear your edit, not the original.
3. If you still hear no difference: play with headphones plugged into the Mac, then send us Help > Export Health and Engineering Report and the sample's name. It says which output was used and what played last.

## 7. Questions
**For the owner**
1. Shall Space play and stop in the sample editor? Today it does nothing there. Recommended: yes.
2. After Locate Original a docked editor is in a window of its own, possibly behind the main window. Shall there be a list of open editors in a menu? Recommended: yes.

**For the reviewer**
3. A side meter or a notice for a sample with little or no side would answer the second explanation in section 1 by itself. Not approved, so not built.
