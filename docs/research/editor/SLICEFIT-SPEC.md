# Break to tempo by slices: `tg.slicefit/1` and recipe 1.1

29 December 2026, package B of D-67. Written and committed **before** any code. It fills in what
[Review 08](https://github.com/TwistedGenetics/SONIC-VAULT/blob/develop/docs/parallel/review-08/INDEPENDENT-REVIEW.md) section 4 asks to be defined. The criteria B1 to B9 of the D-66 package are not changed.

## 1. What it does

Every slice keeps its sound and pitch and moves to its place at the new tempo. Nothing is stretched.

| Name | Meaning |
|---|---|
| region | source frames `[A, B)`, end exclusive; `n = B - A`, at least 1 |
| points | `p_0 .. p_(K-1)`, source frames. `p_0 = A`. The others come from the slice markers |
| `s_i = p_i - A`, `s_K = n` | start of slice i in the region. Slice i is `[s_i, s_(i+1))`, **end exclusive**. The last slice ends at the region end |
| `m_i = s_(i+1) - s_i` | frames of the slice's own material |
| ratio `r` | output length / input length = source BPM / target BPM (one division in binary64) |
| `rhe` | round half to even |
| `o_i = rhe (s_i x r)`, `N = rhe (n x r)`, `o_K = N` | start of slice i in the output; output length. The product is one binary64 multiplication |
| `d_i = o_(i+1) - o_i` | the slot: the output frames that belong to slice i, `[o_i, o_(i+1))` |
| `F = rhe (rate x 3 / 1000)`, in integers | the fade, 3 ms: 132 frames at 44.1 kHz, 144 at 48, 265 at 88.2, 288 at 96, 576 at 192. Part of the version, not a control |

Slots never overlap and cover the output. A slice writes only in its own slot and reads only its own material.
All positions depend on the points, the ratio and the rate, never on the audio, so every channel is cut at the same frames.

## 2. The rules

1. **Ratio 1:** the output is the input, bit for bit, all slices and the last one included. Rules 2 to 5 are not used.
2. **Same length (`d = m`):** the slice is copied. No fade: the next slice goes on exactly where this one ends.
3. **Shorter slot (`d < m`):** the first `d` frames are copied, then the last `f = min (F, floor (d / 2))` of them are faded out.
4. **Longer slot (`d > m`), tail `gap` (the default):** the slice is copied, the last `f = min (F, floor (m / 2))` frames **of the material** are faded out, the rest is silence (+0.0).
5. **Longer slot, tail `repeat`:** section 3.

**Fade-out:** `tg.fade/1`, raised cosine, `f` frames. The last faded frame is exactly 0. The frame before the fade is unchanged.
**Clamping:** a fade is never longer than half of what is heard of the slice, so at least the first half of a slice, with its attack, is untouched.
The start of a slice is never faded or changed. If a marker lies in the middle of a loud sound the output steps there; put markers on attacks.
**The last slice** is treated as every other one. Its slot ends at `N`.

## 3. Repeat the tail

The end of the slice is played backwards, forwards, backwards and so on, falling in level, until the slot is full.

- Gap `g = d - m`. Tail length `T = min (rhe (rate x 50 / 1000), floor (m / 4))` frames: the last `T` frames of the material. The first three quarters of a slice, with its attack, are never repeated.
- A leg is `L = T - 1` steps. Tail frame `k = 1 .. g` follows the material's last frame, which is `k = 0`.
- **Traversal:** with `q = floor (k / L)` and `j = k - q x L`: read frame `m - 1 - j` when q is even (backwards), `m - 1 - L + j` when q is odd (forwards). A turning frame is played once. Neighbouring output frames are always neighbouring source frames.
- **Level:** each leg halves it (6.02 dB). In leg q: `2^-q x (1 - w (u) / 2)`, `w` the raised cosine from 0 to 1, `u = clamp ((j - 1) / (L - 2), 0, 1)`. So the level is still at a turning frame and one frame on each side of it, and a turn cannot make a step greater than one the source has. Level never rises above 1: a tail cannot clip.
- **End:** the tail ends at `e = g`. If `g > L` and the last leg would have only `r = g mod L` frames with `0 < r <= F`, then `e = g - r`: no turn may lie in the last fade. The last `F` frames of `[1, e]` are faded out as in section 2; frames after `e` are silence (at most 3 ms).
- The material itself is not faded; it is bit-identical to its last frame.
- **Fallback:** if `L < F + 1` (slice shorter than about 12 ms) or `g < F + 1` (gap of 3 ms or less), this slice gets the tail `gap`.

It is deterministic and the same in all channels, as only positions and the rate decide.

## 4. Refused, with a reason; nothing is written

The whole plan is made and checked before the first output frame. A refusal, an error or a cancellation leaves the caller's output as it was.

| Code | When |
|---|---|
| `slices_none` | no point after the region start (there are no markers in the region) |
| `slices_too_many` | more than 4,096 slices |
| `slices_start` | the first point is not the region start |
| `slices_order` | points not strictly ascending; a duplicate is named as such |
| `slices_outside` | a point outside `[A, B)`; the end B is not a point |
| `slices_ratio` | ratio not a number, or outside 0.5 to 2 (both allowed) |
| `slices_too_close` | ratio not 1, and a slice has fewer than 2 frames of material or fewer than 2 frames in the output. This includes two points that round to the same output frame |
| `slices_format` | rate outside 1,000 to 768,000 Hz, no region, no channels, or channels of different length |
| `cancelled` | the caller stopped it |

Points are never sorted, merged or moved silently by the stage.
**From markers to points** (a helper, `slicePointsOf`): markers strictly inside the region are taken in order and the region start is put before them. A marker on the region start is that point. Markers before the start, on the end or after it are not used. Two equal markers are refused.

## 5. Recipe 1.1

| Member | Rule |
|---|---|
| `schema_version` | `"1.1.0"` exactly when slices are used. Everything else stays `"1.0.0"` with the same bytes and hash |
| `time.algorithm` | new value `"slices"` |
| `time.slice_points` | the points of section 1: integers, source frames at `source.sample_rate`, 2 to 4,096 of them, the first equal to `region.start_frame` |
| `time.tail` | `"gap"` or `"repeat"`, always written |
| `time.mode` | `ratio` (with `ratio`) or `bpm_sync` (with both tempos) |
| `engine.algorithms.stretcher` | `"tg.slicefit/1"`, required: it names the version of all constants above (3 ms, 50 ms, a quarter, 6 dB, the curves) |

- All of it is in the canonical text and so in the hash.
- The rate is `source.sample_rate`. It is already in the recipe, and the renderer refuses a source with another rate, length or audio hash.
- `slice_points` or `tail` without `slices`, `slices` without them, and a 1.1.0 recipe with nothing new in it are errors. So there is one text for one sound, and a 1.0 app never meets a 1.1 recipe that it can read.
- With `slices`: `akai`, `transient_preserve`, `target_frames` and the unused one of ratio and tempos must be absent; they would change the hash and not the sound.
- **Crop:** points and region are in the same coordinates. When the region start moves, or the end moves before a point, the old points no longer fit and the recipe is an error, not a guess. A new crop needs new points.
- **Refused by the stage, because the mapping is not verified yet:** reverse, any pitch change, an enabled loop, `fit_frames`. The reason names the combination.

## 6. Off in the app

Nothing in the shipped app may write recipe 1.1. The one place that stores a recipe refuses it unless a switch is on; the switch is a constant, off, with a test. The stage is not connected to the renderer in this round.

## 7. How each criterion is measured

All at the stage itself, on its input and output in binary64, before any other effect.

| # | Measurement |
|---|---|
| B1 | `N` against an independent Python calculation (*), for ratios 0.5, 0.8, 0.9, 1, 1.1, 1.25, 2 and tempo pairs, at 44.1, 48 and 96 kHz |
| B2 | the first frames of every slice found at `o_i`, compared bit by bit |
| B3 | every slice compared bit by bit up to its fade or the end of its material |
| B4 | whole output compared bit by bit at ratio 1, both tails |
| B5 | below |
| B6 | the last frame of every fade is 0; at every turning frame both steps are compared with the largest step in that slice |
| B7 | two runs compared; identical channels; a channel alone and in a pair; a hash printed for other platforms |
| B8 | 100 random marker sets: positions, and guard frames with a marked value (NaN) around the region and in the other slices |

(*) Corrected on 29 December, after the first run: this row said "in exact fractions", which contradicts section 1. The double nearest to 1.1 is a little
more than 1.1, so an exact product with it turns a true half (47,560.5) into 47,561, where section 1 and decimal arithmetic give 47,560. 9 of 2,028 places
differed, each by 1 frame, all at such a half. The reference now uses the product of section 1. The rule and the C++ code were not changed.

An independent Python reference is written from this text, not from the C++ code.

### B5, and what the instrument can hear

B5 says "recall at least 0.95" of `tg.eval.onset/1` and does not say against what. Checked before any code, on **unprocessed** breaks for development
(`svtest::breaks::evaluationSet`, sets 1, 3 and 4, 1,548 annotated hits): the instrument finds **47 %** of the hits (set 1: 0.473, 3: 0.465, 4: 0.469).
On the development seeds of the new sets it finds 0.537 (dense) and 1.000 (separated).
It needs a rise of 10 dB in 6 ms, and most hits of a dense break fall into the ring of the one before. So even an untouched break cannot reach 0.95 against its annotation.
The limit is not changed. Fixed now, before the code:

- **Set D (dense):** 24 new breaks of that generator. **Set S (separated):** 24 new breaks with short decays, in which the instrument can hear the hits.
  Both with new seeds, in [`tests/dsp/slicefit/HeldOutBreaks.h`](../../../tests/dsp/slicefit/HeldOutBreaks.h). Run once, at the end.
- Slice points are the annotated hits. Ratios 0.8, 0.9, 1.1 and 1.25, both tails. Tolerance 20 ms, as T3 of the S-5 criteria. The mono mix is measured.
- **R1, the plain reading:** recall against all annotated hits, at their computed places. **R2:** recall against the hits that the instrument hears in the unprocessed break, at their computed places.
- **Extra:** an onset in the output within 20 ms of no annotated hit and of no onset of the unprocessed break, both at their computed places. Limit: hits / 7.
- Judged for each set, ratio and tail over its 24 breaks together; every single break under the limit is listed.
- R1 of the unprocessed set is printed beside it. **If R1 fails, B5 is reported as failed on that set**, with R2 beside it. Which reading counts for dense breaks is the reviewer's decision.

Generated breaks say nothing about real ones. That is B9, the owner's ears.
