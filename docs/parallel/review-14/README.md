# Review package 14: the joint candidate with the new screens (D-74 to D-76)

For the independent reviewer (ChatGPT). 31 December 2026. Reported by the implementer. **Linux only; made-up sounds.** No Mac build is asked for in this text: the owner is asked after your review. Nothing went to `main`, nothing was released, no GitHub Actions run was started.

## 1. Roadmap
[Master roadmap and milestones](MASTER-ROADMAP.md). The next milestone is one diagnostic Mac build.

## 2. The candidate and the four streams

**`0986cfb93ffd4fd3614b64af71fa0d41d89fe2de`** on `integration-work/d74-joint`, from `0b38ae2c`. Database 14, recipe 1.0 written. Slices to tempo, recipe 1.1 and the shaper's controls are off by their switches.

| Stream | Commit | Done | Not done |
|---|---|---|---|
| A Akai, Repitch, scan | `bd99f7a5` | K5 wording; render store; older apps; **scan latency corrected**; a check for the Mac; the app under sanitizers | a Mac; SV-ENG-053 stays open |
| B Slices | `f15c610e` | 25 ms rule; new method `/3` in the test tree | stress set **FAIL**; real breaks not run |
| C Break view, Break Out | `394640c8` | both in the app, as approved | Ableton and a real SFZ player not tried |
| D Filter, loudness | `085ff24e` | filter controls, Peak and Output lines, the question, Turn Down to Fit | shaper hidden |

Records: [D74-A](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d74-joint/docs/research/editor/D74-A.md), [B](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d74-joint/docs/research/editor/D74-B.md), [C](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d74-joint/docs/research/editor/D74-C.md), [D](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d74-joint/docs/research/editor/D74-D.md).

## 3. Engineering changes

- **Scan latency was a fault of the product.** The scanner compiled its SQL again for every file while it held the write lock: 11,708 times for 300 files, now 56. The 250 ms limit is unchanged.

| Longest wait in 10 runs, idle / busy | Before | After |
|---|---|---|
| Normal build | 23 / 43 ms | 5 / 10 ms |
| ThreadSanitizer | 291 / 333 ms, 19 of 20 runs failed | 122 / 120 ms, 20 of 20 pass |

- **Render store:** a render whose file was removed while the app ran made every export of that sound fail until the next start. Corrected. Normal dropping touches no original, recipe, version, sound in use or export.
- **Loudness question (more than 6 dB over, sample peak):** the app gives its engine a sound at four places. Each needs a pass that only the guard can make, so a new way of playing without the question does not compile. No limiter, no automatic gain.
- **Break Out** goes through the app's export service: one new folder with WAV, SFZ, MIDI and a list. An existing folder is never written into. Unedited slices are bit for bit the source.
- **G6:** 25 ms shortest slice before a gap, exact at 19 rates, refusal by slice number. `/2` was never enabled; no stored sound changes.
- **G4:** `/3` lets the last 5 ms before the marker return inside the gap. Held-out natural breaks: 100 % (`/2`: 43.5 %, criterion 95 %). It nearly follows from the construction and says nothing about how it sounds.

## 4. Evidence on this exact commit ([raw](raw/joint-checks.txt))

| Check | Result |
|---|---|
| Library suite, 1,144 tests | 1,136 passed, **the 4 intended failures**, 4 skipped ([list](raw/library-suite.txt)) |
| All app self-tests at 1920x1200, 1512x982, 1024x768 | 0 failed; with the new ones: loudness 112, Break view 273, 273 and 57 checks |
| Saved state, display late by 0, 60, 300 ms | 0 failed of 652 and 381; 1 not run on the small display |
| Stereo width | 0 of 127 rows failed |
| Akai values from the app itself | 72 of 72 |
| Reference pictures | the two known ones **FAIL**; cause found, no fault: [PICTURES](PICTURES.md) |
| AddressSanitizer and UndefinedBehaviorSanitizer, library | all 1,144 tests: 0 reports; every report ends its test; the same 4 intended failures ([raw](raw/sanitizers.txt)) |
| ThreadSanitizer, library | all 12 library test programs: **0 data races**; the scan latency test passes; only intended failures ([raw](raw/sanitizers.txt)) |
| The app under the sanitizers (stream A: editor, playback, save) | 0 reports, 0 races; 2 of 197 Save & Add checks **FAIL** there: the 50 ms interface limits, in builds that are several times slower; both pass in the normal build |
| Older apps `480edb50`, `44b401ff`, `3e40c8d6` with the libraries of `0b38ae2c` | 0 unsafe in 47 steps each |
| `480edb50` with a library of this commit | 0 unsafe in 47 steps; moving a marker replaces that slice's own stretch, as in every build ([raw](raw/older-app-480edb50.txt)) |

DSP-Lab itself was not changed; the filter and shaper were measured again with the project's own scripts: verdicts as before.

## 5. Failures, risks and limits

- **Slices to tempo:** `/3` fails B5 and the supplementary gate on the stress set (dense, x1.25: 33 new onsets, limit 25.8), all where the test sound itself cuts a kick off. G2 as written is not met by design. `/3` has no renderer stage.
- **Speeding up has the same step and no criterion covers it:** only 49 % of the starts are quiet on development breaks. It is probably the common case for jungle.
- **Shaper: 48 of 672 FAIL.** No method can pass it; two rules contradict each other: [early question](EARLY-QUESTION.md).
- **Originals played from the lists are not asked about when they are loud:** they start while they are being read. Only 32-bit float files can be over full scale.
- **Smallest display (1024x768 with the Dock):** the mouse cannot reach Details and Clear; the keyboard can.
- **A looser check, stated:** the likeness of the kit played by an independent program reached 0.83 over all frequencies, under the limit of 0.9 set before. It is now measured below 6 kHz, where it is 0.979.
- **Old checks changed on purpose:** "no controls" now tests the shaper instead of the filter; the lowest waveform height is 84 instead of 120 px (the approved 36 px); two slice fixtures moved by 200 frames for the 25 ms rule.
- Not run: macOS, Windows, a real ARM processor, a real sound device, Ableton, an SFZ player, VoiceOver, listening. Open: SV-ENG-045, SV-ENG-053.

**Real breaks:** the owner gave nine, one bar each, 160 to 173 BPM, kept private. 104 hits are marked from pictures only, because the implementer cannot listen. He has a page to mark four of them by ear; whether they were stretched or lossy is not answered yet. **NOT RUN.** Nine breaks give examples, not a result.

## 6. New screens
[SONIC-VAULT screens as built.pdf](SONIC-VAULT%20screens%20as%20built.pdf), with every difference from the approved drawings.

## 7. Recommended for the next Mac diagnostic build
**In:** SV-ENG-053's repair with its Mac check, the shorter write locks, the render store correction, Break view and Break Out, filter, Peak and Output lines, the loudness question and Turn Down to Fit.
**Out, or hidden:** slices to tempo, recipe 1.1, Repeat, `/3`, and the shaper unless you decide (a) in the early question.

## 8. Owner's checklist
[14 steps, about 25 minutes](ACCEPTANCE-NEXT-MAC.md), only new or changed things.

## Decisions asked

1. **Next Mac build:** is `0986cfb9` fit for one macOS-only diagnostic run, with section 7's contents, once the owner says yes?
2. **Shaper:** (a) or (b) in the [early question](EARLY-QUESTION.md)?
3. **SV-ENG-053:** does GitHub's virtual Mac on an Apple processor count as real Apple Silicon for the 72 values? Listening on the owner's Mac stays needed.
4. **`/3`:** is sound in the last 5 ms of the gap acceptable (G2)? Must a method pass on test sounds that already contain cut-off clicks? If so, no method that leaves slices untouched can pass.
5. **Faster tempos:** which criterion is to cover the step at a slice's start there?
6. **Real breaks:** are the proposed limits marked * in the [protocol](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d74-joint/docs/research/editor/REAL-BREAKS-PROTOCOL.md) accepted, and one-bar breaks as examples?
7. **Mac thread checks:** may the scan latency test go back into the Mac's ThreadSanitizer job, now that it passes?
