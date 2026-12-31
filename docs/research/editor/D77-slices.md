# D-77, slices to tempo after Review 14 (rulings 4, 5, 6)

31 December 2026, branch `integration-work/d77-slices`, from `0986cfb9`. Python and test tree only. **No product code, no renderer stage; all switches stay off.** All sounds are generated. Linux only; nobody has listened. Scripts: [tests/dsp/slicefit77](../../../tests/dsp/slicefit77). Raw output: [d77-slices](d77-slices).

## 1. Result

| Asked | Result |
|---|---|
| A G2 of its own for `/3`, committed first (`4793d4f4`) | **NOT MET.** a, b, c, d, f, g PASS; **e (no overlap beyond the gap) FAIL** where the gap is under 5 ms. The old G2 stays not met |
| Attribution, events frozen first, one held-out run | Done. Old gates on stress: **FAIL stays.** The method's own onsets: at most 3 in a condition |
| Clean counterpart of the stress set, fresh sounds | **PASS** by all old gates |
| 60 ms at 8 and 11 kHz | Cause found, options measured, nothing changed |
| Faster tempos: step at most 0.1 for 95 % of the joins | **FAIL on every dense set, for every candidate.** The source itself steps more. A new method, "handover", holds everything else |
| Real-break script and protocol | Brought in line, own test passes. **NOT RUN**, nothing frozen, no sound of the owner opened |
| Blind listening page | Ready. **NOT RUN** |

## 2. G2 of `/3` ([rules](../../../tests/dsp/slicefit77/G2-RULES.md))
Checked from outside, 336 renders of any sound (8 to 192 kHz, full scale to the smallest numbers) and on known and fresh breaks. Seven faults put in on purpose are noticed.
- **e:** at x1.1, 6 of 702 gaps of the fresh dense breaks; at x1.25 none; at x1.02 nearly all in dense breaks, as every gap is short there. The run-up then lies over the faded end of the slice before. Read as "not beyond the gap and the faded end", it never fails. The reviewer decides which was meant.
- **Way out, looked at only:** a run-up never longer than the gap. It meets e by the way it is built, and G4 stays at 100 % ([numbers](d77-slices/g2-option.txt)). Cost: at x1.01 to x1.02 a run-up of 1 to 2 ms, so a faster rise. It would be a new version.
- **Heard twice:** 5 ms before each hit. Its peak is 0.29 of the hit's in the middle, 0.74 at the 95th percentile, 1.08 at most (fresh, dense). For a quiet hit in loud ringing the return is as loud as the hit.
- **Shorter gaps:** 5 ms less silence: 5.4 instead of 10.4 ms at x1.1, 20.9 instead of 25.9 at x1.25 (median).
- **Loop's seam:** the first hit gets no run-up and comes out of silence, once a round, as with `/2`. The step numbers in `*-g2*.txt` for the seam are of little use: those breaks begin with 50 ms of near silence.

## 3. Whose onsets? ([rules](../../../tests/dsp/slicefit77/ATTRIBUTION-RULES.md))
Fresh sounds, events pushed before scoring, then one run. `/3`, x1.25; `/2` differs by 1 at most.

| | Hits | Old gates: extra (limit) | new (limit) | Heard already in the source | **Exposed**: hidden there, heard now | Method's own |
|---|---|---|---|---|---|---|
| Natural, dense | 702 | 8 (100.3) PASS | 3 (35.1) PASS | 5 | 0 | 3 |
| Natural, separated | 372 | 11 (53.1) PASS | 1 (18.6) PASS | 10 | 0 | 1 |
| **Stress, dense** | 516 | **89 (73.7) FAIL** | **33 (25.8) FAIL**, 6 breaks alone over | 56 | **31** | 2 |
| **Clean stress**: the same breaks, no sound cut off | 516 | 7 (73.7) PASS | 2 (25.8) PASS | 5 | 0 | 2 |

- The four numbers add up to B5's extra onsets; nothing is left out. With the events moved by 60 ms only 6 of the 89 would be excused by chance.
- Control: of 188 clicks put into stress outputs and heard, 180 were counted as the method's own.
- So the stress set fails because of clicks that are in the source. **They are still heard**, and a slower tempo brings 31 of them out.
- It needs the generator's list of cut-offs. A real break has none.

**Proposal for a later production gate, for the reviewer; nothing has been judged by it:**
1. The old gates unchanged on natural, clean stress and real breaks.
2. On stress, beside the old gates' printed FAIL: the method's own onsets at most hits / 20, and hits / 7 in each break.
3. **Exposed clicks are a gate of their own, not an excuse:** at most hits / 20 on natural, clean and real breaks. On stress never more than a plain cut at the same tempo exposes, and each with its place.
4. Before it may be switched on: a way to tell the user, for instance "a click in the original may be heard at 1.2 s", with a mock-up approved by the owner. Whether it can be found without a list of cut-offs is not known.
5. The blind comparison and the real breaks.

By point 3's hits / 20 alone, stress would fail (31 against 25.8).

## 4. 60 ms at 8 and 11 kHz ([numbers](d77-slices/low-rates.txt))
**Cause: chance in short, dull sounds, not the rate and not a fault in the fade.** The fade takes 0.74 dB on average at every rate. How far single noises scatter depends on how much bandwidth the sound has: 0.11 dB at 8 kHz, 0.05 at 48. Noise without anything above 3.5 kHz scatters by 0.12 at **every** rate and is over 1.0 dB in about 2 % of the cases, at 96 kHz too. The gate at 48 kHz uses bright noise and does not see that.

| Option | Over 1.0 dB at 60 ms, 8 kHz | Cost |
|---|---|---|
| Leave it | 68 of 4,000, worst 1.26 | the known failure stays |
| Fade at most a fifth of the slice (12 ms at 60 ms, 15 from 75 on) | 0 to 2 of 4,000, worst 1.13 | a steeper fade under 75 ms; a new version. Known breaks: no difference, but they have 7 such slices only |
| Fade of 10 ms | 0, worst 0.92 | steeper for every slice |
| Limit on the average loss | | a change of the criterion: the reviewer's |

**Recommended:** the fifth, if there is a next version for other reasons. The old reports stay.

## 5. Faster tempos ([rules](../../../tests/dsp/slicefit77/FASTER-RULES.md), [preregistration](../../../tests/dsp/slicefit77/FASTER-PREREGISTRATION.md))
Definitions pushed first (peak within 10 ms on both sides, floor -60 dBFS, nearest whole frame with halves to even), then development, then one held-out run ([all](d77-slices/held-out-faster.txt)). No limit was changed.

**Handover 3/5:** the old slice is faded out 3 ms before the marker; the source's own last 5 ms before the marker lead into the hit. From the marker on nothing is touched.

| Held out, x0.8 | Dense natural: steps in limit | R1 | Jungle loops: steps in limit | R1 | Hidden step (T2) | Fails |
|---|---|---|---|---|---|---|
| *The source itself, unprocessed* | *80.6 %* | *0.967* | *71.5 %* | *0.956* | | |
| `/2` | 38.3 % | 0.986 | 38.9 % | 0.973 | FAIL | T1, T2 |
| Plain splice | 45.7 % | 0.981 | 38.8 % | 0.980 | FAIL | T1, T2 |
| Cross-fade 3 ms | 80.6 % | **0.928** | 71.5 % | **0.918** | PASS | T1, T6 |
| Cross-fade 5 ms | 80.6 % | **0.938** | 71.5 % | **0.926** | PASS | T1, T6 |
| **Handover 3/5** | 80.6 % | 0.997 | 71.5 % | 0.993 | PASS | **T1** |
| Bridge (no candidate) | 100 % | 0.999 | 100 % | 0.993 | PASS | T7 |

- **T1 cannot be met on dense breaks without changing the sound at the hit.** Ringing hats and snares step by more than 0.1 of the peak all the time: in 99 to 100 % of the joins over the limit (stress sets: 96 %) the source does the same in the 5 ms before. The handover adds nothing to that: beyond the source's own step, 100 % of the joins are within the limit (`/2`: 51 and 60 %).
- Worst step: handover 0.95 dense, 1.26 loops; `/2` 0.92 and 0.91. The handover's are the source's own.
- By break at x0.8, handover: 21 of 24 dense breaks and 24 of 24 loops alone are under 95 %, the worst at 58 and 46 %. Separated breaks: 100 %, all pass.
- **T3 to T8 hold for the handover in every set and at x0.8, x0.9, x0.95 and 1:** attacks bit for bit, places and length exact, no louder frame, no more than 2 new onsets.
- **Loop's seam, by itself** (24 loops): handover 41.7 % of the steps in the limit, worst 0.49, exactly the source's own; `/2` 62.5 %, worst 0.30. **Here `/2` is better by T1**, because it starts from silence and these first hits are quiet at their first frame.
- The bridge meets T1 by turning the source's step into a bump of 5 ms. That is the letter only. Not taken.
- **What the handover costs:** the old sound ends 3 ms sooner than with `/2`; in dense breaks the 10 ms before a hit are between 0.2 dB louder and 1.2 dB quieter than in the source (medians). At very small changes of tempo some of the 5 ms are heard twice.
- Two versions of it, written apart, agree. One author for both.

**For the reviewer, a choice and not a change made here:** (a) T1 stays as it is and no method can pass on dense breaks; (b) T1 counts the step beyond the source's own, `J - D <= 0.1 L`, with T2 and T3 beside it, on new held-out sounds. Recommended: b.

## 6. Real breaks ([protocol](REAL-BREAKS-PROTOCOL.md))
New: `excluded.csv` with fixed reasons, counted; a letter for the record each break comes from; `by_ear`; numbers by rate and by break; the loop's seam by itself. The freeze is refused without another person's marks settled by ear. With waveform-only marks left it is PROVISIONAL and the held-out part stays closed. Own test with generated breaks passes.
**Needed from the owner, once:** are any of the clips time-stretched or made from an MP3 or another lossy file, and do some come from the same record or pack? Then: who marks four by ear?

## 7. Blind listening
`/home/claude/keep/d77/listening/blind-listening.html`: one file, 19.5 MB, no network. 12 trials with 8 made-up two-bar loops, x1.1 and x1.25, mono, all at -19.1 LUFS (BS.1770), `/2`, `/3` and a plain cut in random order; two trials come twice, in two all three are the same. The answers come out as text to paste. The key is in the folder `key` beside it: **give the owner the page only.** Score: `listen.py score KEY ANSWERS`.
Tested in Chrome on Linux with no error and no request to a network. **Safari and macOS: NOT RUN.** Eight trials show large differences only. The faster tempo is not in it.

## 8. Not verified
Any ear; real breaks; macOS and Windows; anything in the product. The generators, methods, rules and checks have the same author.
