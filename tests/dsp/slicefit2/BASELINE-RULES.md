# Supplementary gate for B5: `tg.eval.slicefit.baseline/1`

30 December 2026 (Review 11, section 4). Pushed **before** any of its numbers was computed, on any sound.
**It changes no B5 verdict.** B5 of `/1` stays FAIL. B5 of `/2` stays as it was: PASS on the natural set, FAIL on the stress set. The 59 extra onsets of the unprocessed stress breaks are never subtracted.

## 1. The question
Which extra onsets in the output are in the unprocessed break at the same moment of the sound, and which has the processing made or uncovered?

## 2. How they are told apart
Instrument `tg.eval.onset/2`, matching `tg.eval.match/2` (20 ms, one to one), places of the hits, sounds, scores: all as in [RULES.md](RULES.md), files unchanged.

1. Hits are paired with detections first, exactly as for B5. What is left in the output is **all** (the B5 number), what is left in the unprocessed break is the **baseline**.
2. Each baseline onset at source frame `t` in slice `i` is moved to `o_i + (t - s_i)`, the place of that very sound in the output, from the specification, never from the audio. If that part of the slice is cut away it has no place.
3. The places are paired with the left-over detections by the same rule. A pair is **present before**. All other left-over detections are **new**. Baseline onsets without a pair are **gone**. Gone ones are printed and never set off against new ones.
4. Chance: the same once more with all baseline places moved 60 ms later. Printed beside it. It shows how many pairs come about by accident.

## 3. The gate
For each set, ratio (x0.8, x0.9, x1.1, x1.25) and tail, over 24 breaks:

| | Limit |
|---|---|
| New onsets, all breaks together | at most hits / 20 (5 %, as recall allows 5 % to be missed) |
| New onsets, each break alone | at most its hits / 7 (the B5 number, but for every single break) |
| R1, R2, attacks, tails | the limits of B5, unchanged |

`gap` and `repeat` apart; a tail passes on a set when all 8 conditions do. The other ratios (x0.5, x0.67, x1.5, x2) are printed without a gate.

## 4. Known when this was written
The B5 totals of D-70: stress, dense, x1.25: 93 (`gap`), 111 (`repeat`), baseline 59, 516 hits. So at least 34 and 52 must be new, and hits / 20 is 25.8.
**This gate is therefore expected to FAIL for both tails on stress sounds of this kind.** The limit was set at 5 % all the same, because hits / 7 would have been passed by simple subtraction. On natural sounds a pass is expected.

## 5. Reported beside it, no gate
- Every break alone, with all original scores.
- **Where** a new onset lies: in the part of a slice that is bit-identical to the source, or in the changed part (from 10 ms before the fade or the first turn to the end of the slot). 10 ms is the instrument's window.
- **Events known without a detector:** the old generators cut every sound off after a fixed time (kick 0.45 s, open hat 0.40 s, snare and ghost 0.30 s, hat 0.09 s). [events.cpp](events.cpp) writes these frames from the generator's own list. New onsets within 20 ms
  of such a frame, moved as in 2.2, are counted, by the kind of sound.
- For `repeat`: new onsets that `gap` does not have at the same place (20 ms), and what the tail plays there: a cut-off or a baseline onset read again, a turn, or neither.
- Both counts of events also with all events moved 60 ms: what accident alone would give. (This control, the kinds and the number of the turn were added after the first look at development sounds, before the held-out sounds were made. Sections 2 to 4 are as first pushed.)

## 6. Data
Fresh sounds: natural breaks with new seeds, tempos and patterns, stress breaks with new seeds and tempos. Frozen in a preregistration before any of them is made; run once. That run gives this gate's verdict.
The D-70 sounds are known; they are used for the results per break, and their B5 totals must come out as recorded, or the run stops.
Development of the scripts: only the development seeds of RULES.md.

## 7. Real breaks: NOT RUN
None is in the repository and none was downloaded. `baseline.py ... real FOLDER` is ready for the owner's own: `NAME.wav` with `NAME.txt`, one hit a line in seconds, or an Audacity label track. The hits must be set by ear or by hand, not by this app. Files are only read, and their
SHA-256 is compared afterwards. Its result is evidence for the review, not a verdict of this gate.
