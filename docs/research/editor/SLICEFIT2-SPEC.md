# Break to tempo by slices: `tg.slicefit/2`

30 December 2026 (Review 10, decision 4). Only what differs from [`tg.slicefit/1`](SLICEFIT-SPEC.md) is written here. `/1` stays in the code, frame for frame, with its B5 result: FAIL.

**Why.** Before a silent gap, `/1` ended a slice that was still loud in 3 ms. That is heard as a click that is no hit. In the repeated tail the sound turned round on one frame; the waveform has a kink there, also a click.

## 1. The same as `/1`, bit for bit
Names, places, lengths, ratio 1, refusals, and every slice whose slot is as long as the slice or **shorter** (rules 1 to 3). So at a faster tempo the whole output is the same as that of `/1`.

`X = rhe (rate x 15 / 1000)`, in integers: 662 frames at 44.1 kHz, 720 at 48, 1440 at 96. Part of the version, not a control. `T = min (rhe (rate x 50 / 1000), floor (m / 2))`.

## 2. Longer slot, tail `gap`
The slice is copied and its last `f = min (X, floor (m / 2))` frames are faded out (`tg.fade/1`, raised cosine, the last frame exactly 0). The rest is silence.
Only this tail changes. Everything before it, at least the first half of the slice with its attack, is bit-identical.

## 3. Longer slot, tail `repeat`
Used when `T >= 2 X` (a slice of 60 ms or more) and the gap `d - m >= X`. Otherwise this slice gets the tail `gap`.

- `H = m - X`. Frames `[0, H)` of the slice are bit-identical.
- **Legs** of `T` frames, `q = 0, 1, 2 ...`; leg `q` starts at slot frame `H + q (T - X)`. Its frame `t` reads the slice's frame `m - 1 - t` when `q` is even (backwards) and `m - T + t` when it is odd (forwards). The first half of a slice is never repeated.
- **Turns are cross-fades** over `X` frames: `c (t) = w ((t + 1) / (X + 1))`, `w` the raised cosine from 0 to 1. A leg comes in with `c (t)`, and what was there goes out with `1 - c`: the slice itself over `[H, m)`, each leg over its last `X` frames. The two always sum to 1.
- **Level:** all frames from `H` on are multiplied by `10 ^ (-20 (k - H) / rate)`: 0.4 dB a millisecond, 20 dB in 50 ms. So a sound that is read backwards, and would grow, does not become a new hit.
- **End:** the last `X` frames of the slot are faded out to exactly 0.
- The level never rises above the slice's own highest value (apart from the last binary digit): the tail cannot clip.

The tail depends on the places, the ratio and the rate only, never on the audio, so all channels turn at the same frames.

## 4. Criteria
B1, B2, B4, B7, B8 as for `/1`. **B3:** bit-identical up to the last `f` frames (`gap`) or up to `H` (`repeat`).
**B6:** the last frame of every fade is 0. A turn is no longer one frame, so its step is limited like this: no step between two frames from `H` on is greater than the slice's own greatest step plus `4 A / X`, with `A` the
slice's highest value (the cross-fade and the falling level themselves move that much at most). Accepted in Review 11 as a check of continuity; it says nothing about what is audible. Tests: `test_slicefit2_b6.cpp`.
**B5** by [RULES.md](../../../tests/dsp/slicefit2/RULES.md).

## 5. How the constants were chosen
On development seeds only. Extra onsets, dense natural breaks, limit 85.7:

| `gap`, fade | x1.1 | x1.25 | x1.5 | 95th percentile of the tail loss |
|---|---|---|---|---|
| 3 ms (`/1`) | 5 | 71 | 138 | 0.09 dB |
| 10 ms | 5 | 6 | 6 | 0.23 dB |
| 20 ms | 5 | 5 | 5 | 0.44 dB |
| 30 ms | 5 | 5 | 5 | 0.71 dB |

10 ms is as long as the instrument's own window, so it could suit the instrument and not the ear; 15 ms keeps a distance from it and takes little sound away.
`repeat`: `/1` had 160 at x1.25; a longer end fade and faster falling levels alone did not help (166 to 175); cross-faded turns with 0.12, 0.3, 0.4 and 0.5 dB a millisecond gave 109, 31, 20 and 16.

**Why 4 A / X is enough.** Between two frames the sound itself moves by at most the slice's greatest step. On top: a cross-fade moves `(pi / 2X) x 2A = 3.14 A / X` at most, the falling level `46.05 A / rate = 0.69 A / X`. Together 3.83. The fade at the end of the slot
adds `1.57 A / X`, but it cannot begin before the first turn is over, and by then the level is at most half: 2.7 at most.
**Not covered by it:** the fade before a gap, when a slice is shorter than 30 ms. It is then half the slice and steeper: `(pi / 2) A / f`. And the step from a slot's silent end into the next slice: the first frame of a slice is never changed.

## 6. As a recipe value (Review 11; hidden)
- `engine.algorithms.stretcher` = `tg.slicefit/2`, with `time.tail` = `gap` only. `repeat` with `/2` is refused by the schema and the reader: it is research, and gets a value of its own if it is ever accepted.
- `/1` recipes keep their text, hash and sound. The version is in the hash, so render keys and cached files of `/1` and `/2` are apart.
- The renderer has the stage as 5b, behind `RenderOptions::enableSlices`: false, and set nowhere in the app.

## 7. What the renderer refuses, and the range that was tested (Review 12)
- **`slices_attack`.** At any ratio but 1, a slice whose fade would start inside its first 10 ms is refused, and with it the whole render. Before a gap that was a slice under 20 ms; **since Review 13 it is 25 ms, refused as `slices_short`** ([GAP-FADE-RULES.md](../../../tests/dsp/slicefit2/GAP-FADE-RULES.md), section 6). At a shorter slot it is a slot under 13 ms. The reason names the slice and what can be done.
  Nothing is moved, merged or replaced. The method and its bytes are as before: only the stage of the renderer asks (`sliceFitTouchedAttacks`), and only for `/2`.
- **Tested range: x0.8 to x1.25**, with a gap, on generated natural breaks. `sliceRatioQualified` says so. x0.5 to x2 is what the method can do, not what was found good: R1 at x0.5 was 0.936, under 0.95.
- The fade's own limit: [GAP-FADE-RULES.md](../../../tests/dsp/slicefit2/GAP-FADE-RULES.md).
