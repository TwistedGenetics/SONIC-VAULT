# Break to tempo by slices: `tg.slicefit/3` (proposal, test tree only)

31 December 2026 (Review 13, rulings 3 and 4; D-74). Only what differs from [`tg.slicefit/2`](SLICEFIT2-SPEC.md) with the tail `gap` is written here. `/1` and `/2` keep their bytes and their results. `/3` exists in Python only: no recipe can name it and the renderer does not know it.

## 1. The fault
Criterion G4: where a slice starts behind a gap, the step from silence is at most 0.1 of that slice's own peak, for at least 95 % of the starts. `/2`: **39.3 %** on held-out dense natural breaks.
In a dense break the sound before still rings when the next hit starts. The gap silences it, and at the hit it is back at full level within one frame.

**No method that starts the slice at its marker, out of silence and unchanged, can do better than 39.3 % there.** The step is then the absolute value of the source's frame at the marker, whatever is done before the gap or to the slice before. That is a property of the breaks.
So one of three things must give: the silence, the frame at the marker, or the place where the sound comes back. The frame at the marker is the attack and must not change.

## 2. Options, with their costs
Development sounds and the D-73 sounds, which are known by now; x1.25; dense breaks, natural / stress of D-73. "First ms": share of starts where the first millisecond after the silence stays under 0.1 of the slice's peak. That is asked for because G4 looks at one frame only.

| Option | G4 | First ms | Cost |
|---|---|---|---|
| `/2`, start at the marker | 39 / 55 % | | the fault |
| Shorten the ringing of the slice before | 39 / 55 % | | **no effect**: the ringing behind the marker is part of the next slice |
| Fade the slice itself in | 100 % | | changes the attack. Excluded by Review 13 |
| Cut at the quietest frame, at most 5 ms before the hit | 86 / 87 % | 19 / 27 % | fails |
| The same, at most 8 ms | 97 / 99 % | 25 / 35 % | **passes G4 by the letter only.** The ringing still starts at full strength, at a zero crossing: a hard cut that looks good in one frame. The place depends on the audio, and stereo channels do not cross zero together. Up to 8 ms of old sound before the hit |
| The same, at most 10 ms | 99.8 / 100 % | 27 / 43 % | the same, with 10 ms |
| Let the slice before ring through the gap | not measured | | the missing sound must be invented. That is the `repeat` tail: more false onsets, research only (D73-B, section 7) |
| Take the old ringing out of the attack | not measured | | changes the attack; needs a separation of sounds that nobody has shown to be clean |
| **A short run-up of 5 ms before the hit** | **100 / 100 %** | **100 / 100 %** | section 5 |
| The same with 3 ms | 100 / 100 % | 82 / 93 % | the first millisecond is too loud too often |
| The same with 8 ms | 100 / 100 % | 100 / 100 % | more old sound before the hit, nothing gained |

**Chosen: the run-up of 5 ms.** It is the shortest whole number of milliseconds with which the first millisecond cannot rise above 0.1 of the level before the hit (`w (1/5) = 0.095`; with 4 ms it is 0.146).

## 3. The method
As `/2`, tail `gap`, with two changes. Both only where a slot is **longer** than its slice. At a faster tempo, and at ratio 1, the output is that of `/2`, bit for bit.

1. **Fade before the gap:** `f = min (X, max (1, floor (m / 3)))` instead of `floor (m / 2)`; `X` is 15 ms as before. It differs for slices under 45 ms only.
2. **Run-up:** the slice behind the gap is announced by the last `q = min (P5, f)` frames of the source **before its marker**, `P5 = rhe (rate x 5 / 1000)`. The frame `j` places before the marker (`j = 0` is the last) is added at output frame `o - 1 - j` with the gain `1 - w (j / q)`, `w` the raised cosine.
   So the gain is 1 on the last frame before the marker, and nearly 0 on the first.

- **From the marker on the slice is the source, bit for bit**, and it lies on its place, `rhe (s x ratio)`. The join at the marker is the source's own: the frames on both sides are its neighbours.
- These frames are the end of the slice before. They sound there too, fading out. When the gap is shorter than the run-up, both are added. Their gains never sum to more than 1, so nothing gets louder than the source: the fade gives `w (t / f)` and the run-up at most `1 - w (t / q)` with `q <= f`.
- The run-up lies in the gap and, if that is short, in the faded end of the slice before (`q <= f`). It never reaches untouched sound.
- Places and gains depend on the markers, the ratio and the rate only, never on the audio. All channels are treated alike.
- Tail `repeat`: there is none in `/3`.
- **Rule of use:** as for `/2` (25 ms before a gap, 13 ms where a faster tempo cuts; `tg.slicefit.use/2`).

## 4. Why a third and not a half
The 25 ms of Review 13 do not make G6 (at most 2.0 dB of steady noise lost) safe by themselves. A fade of half the slice takes 1.63 dB on average at 25 ms, at 30 ms and at 20 ms alike. The longer slice only makes chance smaller. 400 noises each, worst loss of a slice of 25 ms:

| Rate | 8000 | 11025 | 22050 | 44100 | 48000 | 96000 |
|---|---|---|---|---|---|---|
| Half (`/2`) | **2.79** | **2.32** | **2.12** | 1.93 | **2.06** | 1.85 |
| Third (`/3`) | 1.90 | 1.60 | 1.46 | 1.26 | 1.32 | 1.17 |

A third loses 1.01 dB on average. Its cost: a steeper fade for slices under 45 ms, 8.3 ms instead of 12.5 at worst, so a step limit of 0.189 instead of 0.126 of the level a millisecond (G1 goes by the real length, and holds).

## 5. What `/3` costs
- **The gap is not silent to its end.** The last 5 ms hold the run-up. So G2 as written ("all of the gap is exactly 0") does not hold for `/3`, by design; it holds up to the run-up.
- **5 ms of old sound are heard twice**, once fading out, once coming back. Whether the return is heard as a small swell before the hit is for the ear.
- **The ringing still comes back.** `/3` takes the step out of it, not the ringing. A dense break slowed down has holes in its ringing with either version.
- At a **faster** tempo the same step exists: the cut slice ends in 0, the next starts at full value. G4 does not ask about it, and it is the same share of the starts. A cross-fade there was tried on development sounds and **not taken**: recall of quiet hits fell from 0.988 to 0.952 (x0.8, limit 0.95), because the old sound then covers them, as it does in the source.
