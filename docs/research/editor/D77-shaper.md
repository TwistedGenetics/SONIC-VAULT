# D-77, transient shaper: the new criterion, and its controls

31 December 2026. Branch `integration-work/d77-shaper` from `0986cfb9`. Linux x86-64, GCC. **Nothing here was built or run on macOS or Windows; no sanitizer was run; nobody has listened to it.**
Review 14, ruling 2 (a). `tg.transient/1` and its 18 hashes are unchanged; no DSP, renderer, recipe or schema file changed.

## Result
| Asked | Result | Number |
|---|---|---|
| First wording, "no result between 0 and 2^-126" | **FAIL, kept** | 48 of 672 |
| [Criterion 2](SHAPER-CRITERIA-2.md), committed before the run (`a557577b`): the separate sounds | **PASS** | 0 faults, 672 runs |
| The same, fresh set committed with it | **PASS** | 0 faults, 1,134 runs (54 sounds, 21 settings) |
| Older quality limits (T1 to T10, T12, T14, clipping, headroom, latency) | **PASS** | [older-gates.txt](d77-shaper/older-gates.txt) |
| 18 hashes, borders, chains, threads, FTZ and DAZ | **PASS** | unit tests |
| Controls in the app, 1920 x 1200 | **PASS** | loudness 232 checks, 0 failed |
| Controls in the app, 1024 x 768 with the Dock | **PASS for the shaper**, after the wheel is turned over the rack | loudness 232, 0 failed; Details and Clear not reached (3 places), the known fault |
| Library suite | **4 FAIL, the four intended ones** | 1,146 tests, 8 skipped; run before the last change, which is in the self-test only |

## 1. The criterion
Raw: [criteria-2.txt](d77-shaper/criteria-2.txt), by kind of sound and by setting. Judged on `renderAudio`'s doubles and on the product's 32-bit float WAV, against the independent reference.
- 0 new tiny values, 0 changes at unity (-0 among them), everything finite, 0 unexplained changes (1e-9 of each value's own size).
- The separate sounds: 66,288 tiny source values, all where the gain is 0 dB, all unchanged. They are the 48 runs of the first wording.
- The fresh set has every case: tiny values at unity and under a gain, new tiny results of both signs set to +0, exactly 2^-126 and the floats beside it, -0. No sound had a fault at any setting.
- The judge was tried first on seven stand-ins with one fault each; it found all seven.
- V5 (neutral, bypass) is judged on the fresh set only: the 672 runs have no neutral setting.

## 2. In the app (`--loudness-selftest`)
- Added: on, 0 and 0 dB, 50 %. It changes no bit, neither in the render nor at the simulated device.
- **Played = exported:** what the device got, the 32-bit WAV of Export Audio and a render are the same samples. The first and last 10 ms at the device are not compared (the engine's own fades).
  Outside the app, the exported file is equal to the Python reference in all 249,165 frames ([script](d77-shaper/exported_against_reference.py)). This sound has one channel; two channels are in the 1,806 runs above.
- Each box dragged while it plays: heard with the mouse still down, one Undo step, Undo, Redo without a question. A/B. Switched off and on while it plays: bit for bit the sound without it, and with it.
- Tab, Shift Tab, arrows, Shift and arrows, Return; values outside the range are refused with the range.
- Attack +12 brings an edit of +3 to +14.8 dBFS: the question on Play, and after a drag only when the mouse is let go. Turn Down to Fit: -0.1 dBFS, by Gain alone, one step.
- Saved and opened again: the same settings, the same bits.

## 3. Pictures against the approved drawings
Nine states at three sizes; [d77-shaper/](d77-shaper) has them at the smallest size and three at full size. No reference picture was replaced.
- **Found and corrected:** in the smallest editor the Speed box showed "50" for "50 %". The boxes now have the drawing's widths, and a long value may use the space at its right, as drawn. The self-test measures the longest values. The history says "Add shaper", as drawn.
- Not the drawing's: "refused" shows the reason "does not exceed full scale", because Normalise and the lowest Gain cannot be over full scale here (D74-D, section 2). The reasons as drawn are tested in the library. `refused-range` has no picture of the app.
- In the pictures `both-over` the Details panel lies over the Peak line: the test changes the window's size while it is open.

## 4. Not proved
- **Listening:** nobody has heard it (T15). A real sound device: not used.
- **macOS, Windows, ARM:** bytes not run (T11). **Real time:** not built (T13); the app renders again after a change, it does not process live.
- **Very low bass:** a held tone under 30 Hz is changed, by up to 6.4 dB at speed 100 %. The Speed box's tooltip already says "Held tones below 30 Hz can be changed at fast settings"; no other sentence was added.
- Quiet sound in the last 1 ms before a hit gets up to 10.3 dB of the hit's gain; a tail at -70 dBFS is changed for up to 0.70 s after it.
- Attack -12 lowers the peak of a 20 ms tone by only 4.3 dB. The gain moves up to 1.00 dB between two frames on the separate sounds (0.6 is the limit for T12's own sound only).
- Nearest to a limit: T6 at 60 Hz, -6.3 of 6 dB.
- The made-up sounds say nothing about real breaks.

## 5. Tests that changed
- The tests of "no controls" stay, for a build with the switch off (`NoControls`). The source check now expects the switch on, and still fails when anything else in the product sets it.
- The part of the editor-fixes self-test (also run by editor) about a shaper without controls was rewritten: both switches work both ways and ask nothing. That is why these two have 7 checks fewer (216 and 152); the others are the same.

## 6. App self-tests, 0 failed unless said
1920 x 1200: editor 216, editor-fixes 152, loudness 232, export 58, save-add 197, integration 123, entry 442, saved-state 652. 1024 x 768 with the Dock: editor 215, editor-fixes 151, export 58; loudness: below.
1024 x 768, loudness: 232, 0 failed, in the fourth run. The first three had 5 FAIL each: the mouse did not reach the three boxes and the switch. On this display a newly opened shaper lies below what can be seen, and a person must turn the wheel over the rack first (6 notches of 30 px in the test).
The test did not do that, then turned the wheel at a place outside the rack. Only the test was corrected, not the app. `d77-guard` lays the editor out in the part of a low display that can be seen; the turning should not be needed after the join. **That is not run.**
Details and Clear are not reached by the mouse on this branch, as in D-74; the self-test says so. `d77-guard` corrects it.
Not run: interaction, evidence, midi, similarity, selection, groups, lists, pack-drop, break; the comparison of the main window's pictures.
