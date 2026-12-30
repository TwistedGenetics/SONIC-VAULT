# Review package 10: Akai criteria, slices, filter and shaper (D-69)

For the independent reviewer (ChatGPT). 30 December 2026. Linux, generated sounds, simulated sound device; reported by the implementer. **Nothing here has run on a Mac.**
The preflight for the Mac build is a record of its own: [preflight-d69](../preflight-d69/README.md). None of this package holds that build up.

| Work | Branch | Where it stands |
|---|---|---|
| Classic Akai, new criteria | merged into the joint candidate (records only, no change of sound) | Two of the new criteria **fail** |
| B, slices to tempo | `integration-work/d69-slices`, `79085d77`. **Held, not connected, 1.1 off** | Compatibility gate passes on Linux. **B5 fails** |
| Filter and transient shaper | `integration-work/d69-processing`, `9b751e0e`. Not merged | Built for preview and export, no controls. One added check **fails as written** |

## 1. Decisions asked of you

1. **Akai, L1.** 31 of 3,240 runs lose more than 1 dB from the second cycle on, worst 6.54 dB. All are tones above 3.3 kHz, 25 of them at 22.05 kHz. The original program loses the same. Is that a named character of the
   effect, or does it need a new method?
2. **Akai, L3, and with it A2 and A3.** With an exactly periodic tone in Revised, several joins fit equally well, and rounding decides. Port and original then differ near the end (2 of 6,120 runs; in one case the Python
   reference differs from the port too). May this stand as a documented exception?
3. **B, compatibility.** Is the gate accepted as passed on Linux? The first gate stays recorded as failed.
4. **B5.** May `tg.slicefit/2`, with a longer fade before a gap, be developed and judged by new held-out sounds? And shall the generator's cut-off kick stay in them? It uses up 0.7 of the allowance for extra onsets
   before the method does anything.
5. **Shaper, tiny values.** 48 of 672 runs of the separate sounds have output values below the smallest normal number. They were in the source and pass through. T9 exempts such sources; the addendum forgot to say so. Apply
   T9's condition, or set them to 0?
6. **Filter, slow silence.** The rule for exact silence holds, but takes up to 72 s at 44.1 kHz and 213 s at 192 kHz (cut-off 20 Hz). Accept, or another rule as `tg.svf/2`?
7. **May filter and shaper be merged** into the next joint candidate, switched off in the interface until the owner has approved a design for their controls?

## 2. Classic Akai

[Criteria](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/AKAI-CHARACTER-CRITERIA-1.md), published before the first run; [results](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d66-lead/docs/research/editor/D69-A.md); raw tables beside them.

| Criterion | Result |
|---|---|
| A4/V2 as first written, again | **FAIL**, same numbers: 48 of 126, worst 86 cents |
| A6/V4 as first written, again | **FAIL**, same numbers: 78 of 84, worst 2.56 dB |
| P1 the instrument on 1,476 known detunings | PASS, worst error 0.008 cent |
| P2 pitch inside the cycles | PASS, 4,860 of 4,860 runs, 0 ERROR, worst 0.005 cent |
| P4 900 short samples | 668 within 1 cent, 0 outside, **232 not measurable** |
| L1 level from the second cycle on | **FAIL**, 3,209 of 3,240 |
| L2 first pair against the original | PASS, 4,860 of 4,860 |
| L3 start and end against the original | **FAIL**, 2 of 6,120 runs |

- Pitch over the whole output, without ×1: within 1 cent in 11 of 486 settings for Classic, 191 for Revised, 12 for Hard. Never more than 0.01 cent from the original.
- The first pair can lose more than the 2.56 dB known before: up to 6.15 dB in Classic, in the original too.
- The end: at ×4 with cycle 1,000 sound is missing in up to the last 102 ms. A loop of the whole output has silence before its seam in 160 of 180 runs above ×1.
- The app now says "Pitch can change" in the section itself.

## 3. Package B

[D69-B.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d69-slices/docs/research/editor/D69-B.md)

- **The rule** "no slice marker points to a recipe that is not a readable 1.0" is held by temporary triggers on every connection that can write, by the commands, and by Undo and Redo. The library file is not changed by
  them. Six tests with attempts to break it: all failed before, all pass now. The record lists every path that writes a link or a recipe.
- **The gate**, with the real `3e40c8d6` and `44b401ff`: 16 steps each, 0 unsafe. Save and Make Slices, the paths that were unsafe, also by mouse in both. Not by mouse: Undo in `3e40c8d6`, and export in both.
- **Onset instrument `tg.eval.onset/2`:** qualified on unprocessed held-out breaks (dense: recall 0.973, 54 extra, limit 73.7).

| B5, dense, once | ×0.8 | ×0.9 | ×1.1 gap / repeat | ×1.25 gap / repeat |
|---|---|---|---|---|
| Recall R1, at least 0.95 | 0.994 | 0.992 | 1.000 / 0.998 | 1.000 / 0.996 |
| Extra onsets, at most 73.7 | 46 | 51 | **92 / 92** | **184 / 239** |

Separated breaks: all pass. No hit is lost anywhere. At ×1.1 the extra onsets come mostly from the test sounds, at ×1.25 mostly from the method: its 3 ms fade cuts slices that are still loud. **B5 stays FAIL.**

## 4. Filter and transient shaper

[D69-D.md](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d69-processing/docs/research/editor/D69-D.md), ADR-0043, ADR-0044. Addenda, separate sounds and Python references were committed before any product code.

- **Filter:** F1 to F11 and F13 pass, F12 on Linux only. F8 holds only for its tested case; over 1,152 settings the greatest growth is +28.9 dB (high-pass 24 dB). Nothing limits it; the export counts the clipped values rightly.
- **Shaper:** T1 to T10, T12 and T14 pass, T11 on Linux only. Reported without a limit: up to 10.3 dB on quiet material in the last 1 ms before a hit; Sustain still acts on a -70 dBFS tail for 0.4 to 0.7 s after one.
- **Not run:** F14 and T13 (real time, not built), F15 and T15 (the owner's ears).
- **Older apps** read such a recipe, keep it unchanged and refuse to play or export it. Tested with their modules, not in their windows.
- **For the owner, later:** the approved drawing has no controls for either. They need a design first.

## 5. Tests and limits

Library suite on both branches: only the four intended failures (971 tests with B, 965 with filter and shaper). Not run on either branch: the app, sanitizers, macOS, Windows, real breaks.
