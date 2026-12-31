# The start of a slice at a faster tempo: `tg.eval.slicefit.faster/1`

31 December 2026 (Review 14, ruling 5; D-77). Pushed **before** any measurement by it and before any method for it is written. A research target, no statement about what can be heard.
Ratios **x0.8, x0.9, x0.95** and **identity**. Every ratio, set and method has its own line; nothing is pooled over ratios.

## 1. Words, exact
`x` is the source with `N` frames, `r` its rate, `rhe` rounds a half to even. Marker `s`, its place `o = rhe (s x ratio)`. Slice before it: `m` frames, its slot `d`.
- **Join:** every marker but frame 0 where `d != m`, so where something was cut away. Where `d = m` nothing was spliced; counted apart.
- **Local peak** `L = max (F, the loudest |x| of all channels over [s - W, s + W))`, `W = rhe (r x 10 / 1000)`, kept inside the file; in a loop it goes round. **Floor** `F = 0.001` (-60 dBFS).
- **Applicable:** `L > F`. Joins at the floor are silent; their number is printed.
- **Step** `J = |y [o] - y [o - 1]|`, the greatest of the channels.
- **The source's own step** `D = |x [s] - x [s - 1]|`, the same way. **Reported by itself, never taken off `J`.** Where `D > 0.1 L`, no method that leaves the sound around the marker alone can pass; these joins stay in the count, and their number is printed.

## 2. Criteria
| | | Limit |
|---|---|---|
| **T1** | the step at the marker | `J <= 0.1 L` for >= 95 % of the applicable joins. The worst, and every break alone, are printed |
| **T2** | no step hidden beside the marker | over every frame `k` from the first that differs from the slice's own sound to 1 ms after `o`: `\|y [k] - y [k-1]\|` less the own steps there of the two sounds that may be heard (the slice before, and the source before and behind the marker), at most `0.1 L`, for >= 95 % |
| **T3** | the first millisecond from `o` on | `\|y - x\| <= 0.1 L`, `x` played on from `s`, for >= 95 %. **The reference is the source itself:** it is the sound without a cut |
| | the last millisecond before `o`, the same difference against the source before `s` | reported, no gate |
| **T4** | places and length | every hit at its `o` exactly; `rhe (N x ratio)` frames |
| **T5** | attacks, first 10 ms | at most 1 % of the hits 1 dB weaker, none 3 dB. As ever |
| **T6** | onsets | R1 and R2 >= 0.95, one to one; extra <= hits / 7; new <= hits / 20 together, and <= hits / 7 in every break. As ever |
| **T7** | no swell, no other artefact of a fade | in the part that a method changes, no frame is louder than the louder of the two sounds that meet there (+1e-12). The level of the last 10 ms before `o` against the source's is printed |
| **T8** | identity | the source, bit for bit |

**No marker is moved**, to a zero crossing or anywhere. A slice's own sound from its marker on is judged by T3 and T5 at the marker's place.

## 3. The loop's seam
Only for breaks made as loops. The output is played round: the marker 0 follows the last slice. Its step, hidden step and first millisecond are judged by the same numbers **on a line of their own**, not mixed with the joins inside. Onsets of loops are looked for in two rounds, so the seam is heard once.

## 4. Sounds
1. **Natural**, dense and separated (`natural.py`).
2. **Jungle loops** ([loops77.py](loops77.py)), new: two bars, first hit on frame 0, every tail rings on round the loop, 24 breaks at 132 to 172 BPM (at x0.8: 165 to 215), with rolls of 1/32 (from 45 ms apart, 36 ms at x0.8).
3. **Stress** and **clean stress**, dense: their own verdicts.
- Development: natural 960000 / 960100, loops 977000, stress and clean 910000 / 920000, and all sets known by now.
- **Held out:** [heldout-d77-faster.json](heldout-d77-faster.json), natural 877300001 / 877300101, loops 877400001, stress and clean 877500001 / 877500101 with offset 1.45. One run, after the methods are frozen and pushed.

## 5. Methods
`/2` (= `/3` at a faster tempo), a plain splice, cross-fades, and what development finds. All in Python in the test tree. What goes to the held-out run is named and frozen before it. If none meets everything, the numbers and what each one costs are the result; **no limit is changed.**
