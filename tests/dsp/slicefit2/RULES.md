# Rules for criterion B5 of `tg.slicefit/2`: `tg.eval.slicefit.b5/2`

30 December 2026. Pushed **before** any work on the method `/2` (Review 10, decision 4 and section B). B5 of `tg.slicefit/1` stays FAIL; nothing here changes that result.

## 1. Order of the work
1. These rules, the new sounds, the annotation and the judge. Pushed.
2. The method, on development seeds only: `natural.py` 960000 to 969999 with the DEVELOPMENT patterns, and the old generators with 510000, 520000, 910000, 920000.
3. Method, held-out seeds, tempos and **new patterns** frozen in `PREREGISTRATION.md` and `heldout.json`. Pushed.
4. One run. Everything reported, failures too. No change and no second run afterwards.

## 2. Instrument
`tg.eval.onset/2` and `tg.eval.match/2` ([MATCHING.md](../onset2/MATCHING.md)), files unchanged. The instrument gets the mono mix and the rate, nothing else. Slice points are the annotated hits, and frame 0.
On each set it must qualify again on the **unprocessed** held-out breaks: recall >= 0.95, extra <= hits / 7. If not, B5 stays unresolved for that set.

## 3. Sounds
| Set | What | Counts for |
|---|---|---|
| **Natural** `tg.eval.breaks.natural/1` ([natural.py](natural.py)) | 24 dense and 24 separated breaks. The decays of the old dense breaks times 0.7, 1 or 1.4, but every sound rings until it is 70 dB down and ends softly. Nothing is cut off, so no click without a name | the gate |
| **Stress**: the old generators, unchanged (`BreakGenerator.h`, `HeldOutBreaks.h`) | with the kick that is cut off after 0.45 s. 24 dense, 24 separated | its own verdict by the same numbers, always printed beside the gate and never left out |

**The annotation** `tg.eval.annotate/1` ([annotate.py](annotate.py)) is made from the audio of each sound alone: its first frame at -60 dB of its own peak. It does not use the time table, a detector or the method.
Hits less than 30 ms apart are one, as before. No hit is left out for being quiet.

## 4. Scores and gates
`gap` and `repeat` are judged **apart**. Each condition is one set, one ratio (x0.8, x0.9, x1.1, x1.25) and one tail, over its 24 breaks together. All of these must hold:

| | Gate |
|---|---|
| R1 | recall against all annotated hits >= 0.95 |
| R2 | recall against the hits heard in the unprocessed break >= 0.95 |
| Extra | detections without a pair <= hits / 7 |
| Attacks | energy of a hit's first 10 ms against the unprocessed break: at most 1 % of the hits 1 dB weaker, none 3 dB weaker |
| Tails (x1.1, x1.25) | energy of a hit's own sound, up to the next hit, against the unprocessed break: 95th percentile of the loss <= 1.0 dB, worst <= 3.0 dB |

- A tail passes B5 when all its 8 conditions on the natural set pass. The limits for R1, R2 and extra are the old ones. The limits for attacks and tails are new, set here, before the method: a longer fade must not be able
  to pass by taking the sound away.
- **If `repeat` fails, it stays unavailable by itself; `gap` is judged without it.**
- If `gap` passes on the natural set and fails on the stress set, that is reported as exactly that. What it means is the reviewer's decision.
- Reported, no gate: the last 30 ms of each hit's sound, every break alone over the limit, and x0.67, x1.5, x2.0 (the method allows 0.5 to 2).
- What a shorter slot cuts off at x0.8 and x0.9 is the purpose of the method and is not scored as tail loss.

## 5. Known when this was written
`tg.slicefit/1` on the development natural set (960000, 960100): instrument qualified (recall 0.975 and 1.000, extra 5 and 11). `gap` passes all 8 conditions, with 71 extra at x1.25 dense (limit 85.7); beside the gate it
fails at x1.5 (138) and x2.0 (137). `repeat` fails at x1.25 dense (161). So a large part of `/1`'s failure came from the old sounds, and the natural set alone cannot show that `/2` is better.
Therefore **`/1` is run beside `/2` in the one held-out run, on both sets**, and the numbers are shown together.

The sounds were changed twice before this text (longer decays, more spread of level, patterns no longer tied to tempos), only from the unprocessed breaks and `/1`, both times to make them harder.
The tail gate counted the silence before the first hit as a hit at first; corrected before this text.

These are generated sounds. They say nothing about real breaks (B9, the owner's ears).
