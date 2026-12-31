# Rules for the fade before a gap: `tg.eval.slicefit.gapfade/1`

31 December 2026 (Review 12, section 1, ruling 2). Pushed **before** the refusal is written and before the held-out sounds below are made.
B6 of `tg.slicefit/2` stays as accepted: it is about turned tails. Nothing here changes a verdict, and `/2` keeps its bytes.

## 1. Words
A slice has `m` frames, its slot `d`, the rate is `r`. `x` is the source, `y` the output, both counted from the start of the slice.
- The fade has `f` frames: `min (15 ms, floor (m / 2))` before a gap, `min (3 ms, floor (d / 2))` where a shorter slot cuts the slice. It covers `[e - f, e)`, `e = min (m, d)`. No fade when `d = m`.
- `P = round-half-even (r x 10 / 1000)`: the protected attack, 10 ms.
- `A` is the greatest `|x|` of the slice.

## 2. The refusal
At any ratio other than 1, a slice whose fade starts before frame `P` (`e - f < P`) is not fitted, and with it the whole sound is not: nothing is rendered.
Before a gap this means a slice under 20 ms. At a shorter slot it means a slot under 13 ms. A slice without a fade is never refused for its length.
- The reason names the slice by its number and its place, its length, and what would be needed. If there are more, their number is said.
- No marker is moved, added, taken away or merged. No other method, tail or tempo is chosen. The recipe is not changed.
- It is a rule for **using** `/2` (the render stage of a recipe). `tg.slicefit/2` itself, as a method, stays bit for bit what it was. `/1` is not touched: its B5 is FAIL and it is no candidate.

## 3. Criteria
| # | | Limit |
|---|---|---|
| **G1** | Every step inside the fade and into it (`k = e - f` to `e - 1`) | `abs (y[k] - y[k-1]) <= abs (x[k] - x[k-1]) + pi / (2 f) x max (abs x[k], abs x[k-1])`, plus 1e-15. `f` is the **real** length of this fade. Where the sound is accepted, the part the fade adds before a gap is therefore at most `0.157 A` a millisecond |
| **G2** | The end | `y[e-1]` and all of the gap are exactly +0 |
| **G3** | The next slice | its first frame is the source's, bit for bit. So the step into it is exactly its own first value, never more |
| **G4** | That step at hits | on held-out **natural** breaks with the markers at the annotated hits: for at least 95 % of the starts behind a gap, the step is at most 0.1 of the slice's own peak (-20 dB) |
| **G5** | Attack | the first `P` frames of every accepted slice (or all frames that sound, if fewer) are the source's, bit for bit |
| **G6** | Tail | everything before the fade is the source's, bit for bit. Energy lost by a whole accepted slice before a gap: at most 2.0 dB for steady noise of any length, 1.0 dB from 60 ms on. On the held-out natural breaks: 95th percentile <= 1.0 dB, worst <= 3.0 dB (as B5) |
| **G7** | Refusal | refused exactly when section 2 says so, for every length of slice and slot around the limits; the first such slice is named; output and recipe unchanged |
| **G8** | Ratio 1 | the source, bit for bit, whatever the markers; never refused for a short slice |
| **G9** | Dense breaks | markers at the annotated hits, x0.8, x0.9, x1.1, x1.25: no break of the held-out natural and stress sets is refused |
| **G10** | Markers of a user | random, crowded, and two close together: each is either refused with the right slice, or G1, G2, G3, G5 hold |

G1, G2, G3, G5, G7, G8, G10: mono and stereo (the same decision and places for both), 8 to 192 kHz, x0.5 to x2 with the values next to 0.5, 1 and 2.
**G4 is not something the method can bring about.** A marker in the middle of a loud sound gives a full step from silence, by G3. Such steps are reported, not refused: Review 12 asks for the refusal of short slices only.
If G4 fails, it is a finding about the method on breaks, and stays recorded.

## 4. Data
- Development: seeds 960000 to 969999, 910000, 920000, and generated signals in the tests.
- Held out: [heldout-d73.json](heldout-d73.json), new patterns and tempos, natural seeds 831100001 and 831100101; stress seeds 831200001 and 831200101, offset 0.55. For G4, G6 (breaks) and G9. Run once with [gapfade.py](gapfade.py), after the code is pushed.

## 5. The range that may be called qualified
B5 was measured at **x0.8, x0.9, x1.1 and x1.25**, and `gap` passed there **on generated natural breaks only**; on stress sounds it failed. So the widest statement is: *x0.8 to x1.25, natural generated breaks, not on stress sounds and not on real breaks.*
Outside it the method works and is **not qualified**: at x0.5 R1 was 0.936, under 0.95; at x0.67, x1.5 and x2 it was only printed. Controls must not offer x0.5 to x2 as tested. The renderer says which side a ratio is on; it does not refuse for it.

## 6. After Review 13, ruling 4 (31 December 2026, D-74): 25 ms, and a corrected number
Sections 1 to 5 stay as they were pushed. This section adds to section 2 and corrects one sentence of section 3 (G1). No limit of any criterion is changed.

**The rule of use `tg.slicefit.use/2`.** Where a slice of `/2` fades out before a gap (`d > m`), it must be at least 25 ms long: `1000 m >= 25 r`, in integers, **without rounding**. In frames, the next whole number up:

| Rate | 8000 | 11025 | 22050 | 44100 | 48000 | 88200 | 96000 | 192000 |
|---|---|---|---|---|---|---|---|---|
| Shortest slice, frames | 200 | 276 | 552 | 1103 | 1200 | 2205 | 2400 | 4800 |

- It is **not** asked of a slice without a fade (`d = m`), of a slice that a shorter slot cuts (there the 13 ms of section 2 stay), at ratio 1, of `/1`, or of any other stretch mode or edit.
- Refused with `slices_short`. The reason gives the slice's number, place and length (rounded down, so that 24.99 ms does not read as 25.0), what is needed, how many more there are, and what the person can do: move or remove a marker, or keep the original tempo. Sound and recipe stay unchanged.
- **Whose rule it is.** A rule of the render stage about *using* `/2`: it decides whether a recipe renders. It is no part of the method. `tg.slicefit/2` gives the same bytes as before for every slice, the short ones too (`test_slicefit2.cpp`, unchanged).
  So the method's identity, recipe hashes and render keys stay. **No stored sound changes: `/2` was never switched on** (`writeSchema11` and `enableSlices` are false), so there is no stored recipe, render or cache entry of it. The rule before (20 ms) was `tg.slicefit.use/1`.

**The number in G1.** G1 itself is right: `pi / (2 f)` of the level a frame, with the real `f`. The sentence behind it ("at most `0.157 A` a millisecond") took a fade of exactly 10 ms. The method rounds: `f = floor (m / 2)`, whole frames, always downwards. So a fade can be up to half a frame shorter
than half the slice, and at low rates that shows. The exact figure is `pi r / (2000 f_min)` with `f_min = floor (shortest slice / 2)`:

| Rate | 20 ms rule: shortest fade | Adds at most, a ms | 25 ms rule: shortest fade | Adds at most, a ms |
|---|---|---|---|---|
| 8000 | 79 | **0.1591** (written: 0.157) | 100 | 0.1257 |
| 11025 | 109 | 0.1589 | 138 | 0.1255 |
| 22050 | 219 | 0.1582 | 276 | 0.1255 |
| 44100 | 440 | 0.1574 | 551 | 0.1257 |
| 48000 | 479 | 0.1574 | 600 | 0.1257 |
| 96000 | 959 | 0.1572 | 1200 | 0.1257 |
