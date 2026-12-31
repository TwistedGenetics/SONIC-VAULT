# G2 for `tg.slicefit/3`: `tg.eval.slicefit3.g2/1`

31 December 2026 (Review 14, ruling 4; D-77). Pushed **before** any check of it is written or run.
The old G2 ("the fade ends in exactly 0 and all of the gap is exactly 0") stays as it is, and `/3` stays **not met** there. This is a second criterion with a name of its own. It is for research and lets nothing into the renderer.

## 1. Words
Slice `i` has `m` frames and its slot `d > m`. The next marker is at `s'` in the source and at `o' = rhe (s' x ratio)` in the output. The gap is `[o + m, o')`, `g = d - m` frames. `Q = rhe (rate x 5 / 1000)`.
Checked from outside: the method gets sounds and markers and gives a sound; its own numbers for fade and run-up are not used.

## 2. Criterion
| | |
|---|---|
| **a. Silent** | Every frame of the gap before `o' - Q` is exactly +0, and so is the last frame of the fade |
| **b. Bounded, from the source** | What sounds in the last `Q` frames of the gap depends on the source frames `[s' - Q, s')` only: other sound anywhere else changes nothing there. Each frame `o' - 1 - j` is `x [s' - 1 - j]` times a gain between 0 and 1 that never rises with `j`, the same for all channels |
| **c. No earlier sound** | Nothing of the run-up sounds before `o' - Q`, wherever that is |
| **d. The attack is not moved** | The first 10 ms from `o'` (or all frames that sound, if fewer) are the source's from `s'` on, bit for bit, and `o'` is the place above |
| **e. No overlap beyond the gap** | The run-up lies wholly inside the gap: the end of the slice before, `[o, o + m)`, is what it is without a run-up. **Read strictly:** where the gap is shorter than the run-up, sound before the gap is an overlap and a failure |
| **f. Frames** | No frame from a marker on is added, lost or moved before the slice's own fade begins. The whole output has `rhe (frames x ratio)` frames |
| **g. Finite** | Every output frame is finite for every finite source, full-scale and very small values too |

It holds only when a to g hold in **every** gap of every accepted render. Nothing is averaged.

**Known now, from the specification:** `/3` adds the run-up into the faded end of the slice where the gap is under 5 ms (SLICEFIT3-SPEC.md, section 3). That breaks **e**. It is counted and reported as a failure of e, with the number of gaps under 5 ms, not read away.
If the reviewer meant "not beyond the gap and the faded end", that is the reviewer's to say; the count for that reading is printed beside it.

## 3. Data
1. Any sound and markers: noise, constants, very small and full-scale values; 8 to 192 kHz; ratios from just over 1 to 2; mono and stereo; markers at random.
2. Breaks: the known sets of `run_corpus.sh`, and the fresh sets of the attribution run (their own rules, pushed before scoring), x1.1 and x1.25.

## 4. Written down beside it, no gate
- **Heard twice:** milliseconds of source before each hit that sound twice, and how loud the second hearing is against the hit (peak of the run-up / peak of the slice).
- **Shortened gap:** the silence that is left, against the silence of `/2`; how many gaps have none left.
- **The loop's seam:** the output played round. The step from the last frame to the first, against the first slice's own peak, and the length of silence before it. `/3` gives the first hit no run-up.
- What the ear says is the blind comparison's to answer. **NOT RUN** until the owner listens.
