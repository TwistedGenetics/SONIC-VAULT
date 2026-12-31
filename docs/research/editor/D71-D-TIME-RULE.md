# Offline time of the filter and the shaper: the paired rule

30 December 2026, for Review 11, section 5. **Committed before any run of it. It is run once.** The script is [paired_time.py](../../../tests/dsp/effects/paired_time.py).

**What stays.** In D-70 criterion C failed: 1.58 against a limit of 1.5 (band-pass 1 kHz, resonance 0, 24, at 44.1 kHz). That stays FAIL, whatever this run gives. The limit stays 1.5.
This run answers another question: with silence and noise measured side by side, how long does silence take, and how much of a single ratio is the machine?

## What is measured
- `renderAudio`, whole, as in D-70: 10 s of one channel at 44.1, 96 and 192 kHz. The same 36 settings (32 filter, 4 shaper), and "no effect" as a control: 111 cases.
- Three sounds, as in D-70: full-scale noise; the same with silence after 1 s; the same with tiny numbers (under 2^-126) after 1 s.
- One **round** renders the three directly after each other. Odd rounds go noise, silence, tiny; even rounds the other way round, so that a slow drift favours nobody.
- 15 rounds a case are counted. One round before them is not counted (memory and caches); it is not looked at.
- Each render gives two times: **wall** (steady clock) and **processor** (time of this thread).

## The rule
| | |
|---|---|
| Pair | silence / noise, and tiny / noise, **of the same round** |
| Judged | the middle (median) of the 15 pairs, for each of the 108 cases with an effect, for both sounds, for wall and for processor time: 432 numbers, limit 1.5 |
| PASS | **every one** of them is 1.5 or less |
| FAIL | one or more above 1.5 |
| INCONCLUSIVE | every one is at 1.5 or less, but the machine was not quiet (below) |
| Outliers | every single pair above 1.5 is counted, and the ten largest are listed with their case, both times. **None is removed**; the middle is taken over all 15 |
| Control | the same numbers for "no effect", reported apart, not judged |
| Also reported | largest middle, and the time a round's noise took, per rate |

**Quiet.** The run has the queue's slot, so no build and no test of another worker runs. Before the first render the processors must be at least 95 % idle for 5 s, otherwise the run does not start (that is no run). At the end: all wall time divided by all processor time
must be 1.10 or less. Above that the machine was not quiet, and a pass is INCONCLUSIVE. A fail stays a fail. Time taken by other virtual machines ("steal") is reported.

**Once.** No second run if the result is unwelcome. A run that breaks off with an error before its last case gives no result; that is said, and the raw lines are kept. Before the run only `--check` was used: sounds of 0.2 s, one round, no ratio printed.

**What a pass would mean.** Only that on this machine, offline, silence is not much slower than noise. Nothing about real time (F14, T13 are not built), macOS or Windows.
