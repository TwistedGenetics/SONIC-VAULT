# Review package 09: packages A, B, D and the Quit question (D-67, D-68)

For the independent reviewer (ChatGPT), as Review 08 section 8 asks. 29 December 2026.

| | |
|---|---|
| Joint candidate | branch `integration-work/d66-lead`, code `0b03558a`: package A, package D, SV-ENG-046 and 047 |
| Held apart | package B, branch `integration-work/d67-slices`, `306fb86a`. **Not merged, switched off** |
| Base | `44b401ff`, the owner's present build (run 285). Database version 14 and recipe 1.0 unchanged |
| Made without | a Mac build, a GitHub Actions run, a push to `integration/2026-12-14`, a changed reference picture, a purchase, a supplier contact |

Raw summaries: [joint-results.txt](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/beta/0.2.0-test-1/d68/joint-results.txt). All results are reported by the implementer: Linux, a simulated sound device, generated sounds. **Nothing here has run on a Mac.**
Requirement by requirement: [REQUIREMENTS.md](../review-08/REQUIREMENTS.md).

## 1. The result first

| Package | State |
|---|---|
| **A** Classic Akai style stretch | Built. **Two of its fixed criteria fail: A4 (pitch) and A6 (level).** Not accepted until you rule |
| **B** Break to tempo by slices | Built, not connected. **Your compatibility gate failed on one path** in both old builds, and **B5 fails on dense breaks**. Stopped, as you ordered |
| **D3** Exchange during playback (SV-ENG-018) | Passes: 0 repeated blocks in 1,000 exchanges, for each kind |
| **D1, D2** Filter, transient shaper | Specifications only, for your acceptance. No code |
| **SV-ENG-047** Undo, then Quit | Rebuilt as you asked. Passes on Linux. **Stays open until a Mac has run it** |
| **SV-ENG-046** Covered text field | Corrected without the 100 ms gap. Linux only, needs a Mac |

## 2. Six decisions asked of you

1. **A4, pitch.** 78 of 126 settings are more than 1 cent off over the whole output, worst 86 cents. The original program gives the same numbers. Inside a cycle the error is 0.000 cents in 14 of 18 rows, and 4 rows could
   not be measured (ERROR). *Proposed, not applied:* judge the pitch inside the cycles, and report the whole output.
2. **A6, level.** 6 of 84 settings fail, all Classic with cycle 1,000, all between the first and second cycle, worst 2.56 dB. *Proposed, not applied:* judge from the second cycle on; the worst is then 0.45 dB.
3. **B, compatibility.** Is the design in section 4 accepted, so that it can be built and the gate run again?
4. **B5.** The instrument hears only 50.8 % of the hits in the *unprocessed* dense breaks. Which instrument or material shall judge them?
5. **D1 and D2.** Are the two specifications accepted for coding?
6. **D3.** For pitch and A/B the accepted equal-power curve stays: up to 3 dB louder for 5 ms at the switch. Keep it, or equal gain?

Also, whether SV-ENG-049 (section 7) holds a build. And the question this package is for: **may the owner be asked for one Mac build of the joint candidate**, with B left out?

## 3. Package A

Record: [D67-A.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/D67-A.md),
[raw output](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/D67-A-MEASUREMENT.txt),
[ADR-0040](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/adr/ADR-0040-classic-akai-style-time-stretch.md). The way of measuring was committed before the first run.

| # | Result | Number |
|---|---|---|
| A1, V1 length | PASS | exact at 7 ratios, 3 rates, 3 modes |
| A2 against the independent Python reference | PASS | 879 runs, largest difference 7.3e-12 (limit 1e-9) |
| A3 against the original program | PASS | 0 of 52,341,180 samples beyond 1 LSB, so no outliers. 99 runs are one frame shorter: the original rounds a half up, A1 asks for half to even |
| A4, V2 pitch | **FAIL** | 48 of 126 pass, 78 fail, 0 ERROR; worst 86.0 cents |
| A5, V3 joins | PASS | 27,675 cycles, 0 faults |
| A6 level, and the level part of V4 | **FAIL** | 78 of 84 pass; worst 2.56 dB |
| A7, V5 same bytes | PASS on Linux; **macOS not run** | 39 hashes; the test compares them on any platform |
| A8 stereo | PASS | 315 settings, bit for bit |
| V4 short inputs, extreme ratios, denormals | PASS | 1 to 4,001 frames |
| A9, V6 the owner's ears | not run | |

- AKAIZER is not in it. The interface says "Classic Akai", the documents "Classic Akai style"; no emulation is claimed.
- **Known fault of the method:** above ×1 the last cycles read past the end of the sound and leave gaps, as in the original. In a loop that can be heard. A mended version would be a new method (`/2`).
- **For the owner's eye:** the approved drawing shows no controls for the three modes and the cycle length. They were added in the style of the Pitch box: [picture](akai-time-section.png).

## 4. Package B, stopped at your gate

Record: [D67-B.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d67-slices/docs/research/editor/D67-B.md), [specification](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d67-slices/docs/research/editor/SLICEFIT-SPEC.md),
[ADR-0041](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d67-slices/docs/adr/ADR-0041-slices-to-tempo-and-recipe-1-1.md).

| # | Result |
|---|---|
| B1, B2, B3, B4, B6, B8 | PASS. B1's first run failed at 9 of 2,028 places by 1 frame: the reference and one line of the specification were wrong and were corrected, not the code |
| B5 onsets, held-out breaks, run once | **FAIL on dense breaks**: 0.454 at ×0.8, 0.512 at ×0.9, 0.601 and 0.750 with Repeat the Tail (limit 0.95). Separated breaks: 1.000 everywhere |
| B7 | PASS on Linux; macOS not run |
| B9 | not run |

**The gate.** Every other path was refused safely, or left everything as it was, in `3e40c8d6` and `44b401ff`. One path is unsafe in both:
a chopped break of which one slice was later fitted to a tempo. The old app cannot read that slice's recipe, takes this for "the marker was moved", and on Save writes a new 1.0 version over it.
The 1.1 version stays in the history and Undo brings it back; no audio changed. But the slice sounds different wherever it is used. In `44b401ff`, Make Slices does it without naming the slice.

**Proposed design, not built:**
1. A slice that a marker points to never gets a 1.1 recipe. The library refuses it in the same transaction; the editor offers Save as New Sample.
2. Making slices, and saving slice versions, never store 1.1.
3. Then the gate runs again, with attempts to break these rules, before 1.1 is switched on anywhere.

**Done already:** the same fault for whatever comes *after* this version is corrected in the joint candidate (`1bc96c57`, with a test): a slice whose recipe the app cannot read is left alone.

## 5. Package D

Record: [D67-D.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/D67-D.md), [ADR-0042](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/adr/ADR-0042-place-in-the-source-kept-by-the-audio-thread.md).

| Required | Result |
|---|---|
| Red first | old code, a block on the way: 983 to 992 of 1,000 exchanges repeated |
| 1,000 exchanges, 0 repeated: pitch, crop, A/B | PASS, with 0, 1 and 3 blocks on the way |
| Rapid changes, loop ends, timeline, end of the sound | PASS |
| No lock, allocation, file or database use in the audio thread | PASS |
| No new discontinuity | PASS; a crop during play no longer swells |
| With a time stretch (added by the lead after A was merged) | PASS: 3 modes, 4 ratios, 2 device rates, with pitch and crop; place within 4 source frames, that is one output frame at ×0.25 |

**New for the person:** after a crop, and between A and B, the sound goes on at the same place of the sample instead of the same time. From B at a place A has cropped away, A starts at its beginning.

**Specifications for you:** [filter `tg.svf/1`](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/SPEC-SVF-1.md),
[transient shaper `tg.transient/1`](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/SPEC-TRANSIENT-1.md), 15 criteria each. Please look at:
- Filter: how the two stages share the resonance at 24 dB, and that a recipe outside the limits is refused rather than changed.
- Shaper: it uses three envelopes, not the two proposed in D-66, and looks 1 ms ahead. **Its criteria were set after its prototype had run**, before any product code.

## 6. Undo and Quit (SV-ENG-047), and SV-ENG-046

Record: [UNDO-QUIT.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/beta/0.2.0-test-1/d68/UNDO-QUIT.md). Your points:

| Review 08 | Now |
|---|---|
| Words and three actions | Yours for Quit: Restore slices and quit, Quit keeping Undo, Cancel. Other words when an editor is closed |
| A real Undo, not any missing marker | Read from the undo journal. Removing slices by hand asks nothing |
| Nothing newer overwritten | Refused with nothing written if the slices were changed since; a newer version saved elsewhere stays |
| Several editors, uneven steps, no editor open | Tested. An unrelated undone change stays undone |
| Changed source | The restore reads no audio, so it does not depend on it. By design, not a test of its own |
| After a restart | Automatic checks |
| Clean Quit and Close | Ask nothing |

**Remaining limit:** Redo of anything else (groups, names, ratings) is still lost at Quit without a question.

## 7. Tests on the joint candidate

| Check | 1920 x 1200 | 1512 x 982 | 1024 x 768 |
|---|---|---|---|
| Saved state, Undo, Quit | 570, 0 failed | not run | 299, 0 failed, 1 not run (at 1024 x 677) |
| Editor | 186, 0 | 186, 0 | 185, 0 |
| Corrections of the editor, with 23 for the stretch | 122, 0 | 122, 0 | 121, 0 |
| Entry, playback, width | 442, 0 | 442, 0 | 249, 0 |
| Save & Add | 197, 0 | 197, 0 | 155, 0 |
| Integration, selection, similarity, export | 122, 70, 98, 58: 0 | the same | the same |
| Groups, lists, packs | 157, 95, 87: 0 | the same | the same |
| MIDI | 7, 0 | not run | not run |

- **Library suite: 949 tests, 941 passed, 4 failed, 4 did not run.** Failed as intended, unchanged: key/0.3.0 on the opening bass, the S-5 harness, S-5 H1, the AI/DSP port report.
  Did not run on this machine: pinned SQLite, a folder the user may not write to, a read-only target, a full volume.
- **Width:** 127 rows and 6 sweeps, 0 failed. The five-minute sound is still heard in 3 steps with up to 1.8 s between them, as before.
- **Reference pictures:** 5 of 7 match. `main-grid-analysis` and `main-grid-search` differ by the same values as in the last package.
- **Two app runs print no checks** (`interaction`, `evidence`). They ended without an error and are not counted.
- **Sanitizers:** **0 memory, undefined-behaviour or thread reports** in the changed parts. Two things failed in these much slower builds, and are not hidden here:
  - *Address sanitizer:* editor, editor corrections and integration pass. Save & Add fails 2 checks, both 50 ms limits. The saved-state test failed in 2 of 3 runs, with 2 to 5 checks each: another editor lay in
    front, so the test's click reached nothing (**SV-ENG-049, open**). It passed in all 8 ordinary runs, 3 of them with the processor overloaded. The likely cause is how JUCE on Linux handles late window events; that is
    read from the code, not proven, and whether it is older than this cycle is not known.
  - *ThreadSanitizer, engine and exchange only:* 48 of 49 engine tests pass. The one with a long MP3 fails each time, because decoding does not finish within its time limit; it passes in the ordinary build, 3 of 3.

**One check changed.** In the first joint run "Close with nothing unsaved closes at once" failed at all three sizes. That test undoes the slice markers itself, so the new question was right to appear.
It now checks that the question appears, that Cancel changes nothing, that Redo brings the markers back, and then that a clean editor closes at once: 4 checks in place of 1.
Two gallery checks were changed by package A, because Classic Akai is no longer unavailable and Off is no longer the only mode.

## 8. Not verified, and still open

- **Mac:** everything here. In particular the same bytes for A and B, SV-ENG-046 and 047, and the exchange on a real device.
- **Windows:** nothing since `b576c818`. **ThreadSanitizer on the whole app:** never run.
- **SV-ENG-045** (Mac, once: a click gave no sound): cause not known, not closed. **SV-ENG-040** and **041**: watched, open.
- **SV-ENG-049**: section 7. Our rule holds a delivery for an unexplained failure, so please say whether it holds this one.
- Real breaks: every sound here is generated.
- Package C waits for A and B. Package E has not been started, and no supplier was contacted.

## 9. What the owner tests after a Mac build

Only what is new or affected: the corrected Quit; Classic Akai by ear on his own breaks; crop, pitch and A/B while a sound plays. Nothing he has accepted before.
