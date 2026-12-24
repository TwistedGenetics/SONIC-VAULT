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
| Play in order running when the editor opens | the test did not get the editor open | **Not tested yet** |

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
