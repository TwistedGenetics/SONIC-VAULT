# AKAI-CHARACTER-CRITERIA, version 1

30 December 2026, D-69. An addendum to [S5-CRITERIA.md](S5-CRITERIA.md) section 2, asked for by Independent Review 09, decisions 1 and 2.
**It was committed before any new measurement of the product.** A change after that needs version 2 and new fixtures.

## 1. Scope
- Only `tg.akai.classic/1`, `tg.akai.revised/1` and `tg.akai.hard/1` (CLASSIC, REVISED, HARD).
- The criteria for transparent stretching (S5-CRITERIA T1 to T11) are unchanged. Nothing here may be quoted for a transparent stretcher.
- A1 to A3, A5, A7 to A9 and V1, V3, V5, V6 stay as they are.

## 2. The original results stay
| Criterion | Result | Number |
|---|---|---|
| A4 / V2, pitch over the whole output | **FAIL** | 48 of 126 settings within 1 cent, 78 not; worst 86 cents |
| A6 / V4, level between neighbouring cycles, all pairs | **FAIL** | 78 of 84 settings within 1 dB; worst 2.56 dB |

A pass of a criterion below is a pass of **that** criterion, named with its number. It is never a pass of A4, V2, A6 or V4.
The original measurement (`tests/dsp/akai/measure.py`, unchanged) is run again and its failures are reported beside the new results.

## 3. Definitions
- C, F, R, s_k, T, L as in [DSP-SPECIFICATIONS §13](DSP-SPECIFICATIONS.md): C cycle frames, F cross-fade frames, T ratio; R = max (1, ⌊C / 20⌋) for REVISED, else 0. n source frames.
- **Uncontaminated interior** of output cycle k ≥ 1: output frames kC + F up to, not including, the smallest of (k + 1) C, the output's end, and
  kC + n − 2 − ⌊kC / T⌋ − R. So: after the cross-fade, before the next cycle, and no read at or past the source's last frame.
  It comes from the rule alone, not from the joins that the product reports. Under 3 frames an interior is not used.
- The first cycle (k = 0) is a copy of the source. It is used only where the whole output is one cycle, and those cases are counted apart.
- **Estimator** (`tests/dsp/akai/character.py`, `estimate`): one frequency for all interiors of a run, and for every interior its own amplitude and
  phase, in least squares. Nothing is assumed about the phase from one cycle to the next. Search 200 cents each way of the source's frequency on a
  grid (steps of at most 20 cents and 1/8 of the longest interior's resolution), then a bounded search. At most 40,000 frames a run, in interiors
  spread evenly, never fewer than 8 interiors where there are as many.
- **Second method**, reported and not judged: x[n−d] + x[n+d] = 2 cos (ωd) x[n]. It has no phase, no search and no start value.
- **Uncertainty**: 3 standard errors from the fit's own geometry, with rounding noise of 2⁻²⁴/√12 for every frame, times √T above ×1 (cycles then read the same frames again).
- **Unmeasurable** (each an ERROR, counted and listed, never a PASS): `TOO_SHORT` (no interior of 3 frames, or too few frames for the unknowns), `OUT_OF_RANGE`
  (the best fit lies at the edge of the search), `CONTAMINATED` (the fit leaves over 1e-5 of full scale), `UNSURE` (3 standard errors over 0.1 cent).
- **Cycle level**: the source is a pair of channels, sine and cosine of the same tone, amplitude 0.5. Both channels share the joins. Level of a cycle = mean of (left² + right²) over its C frames, in dB
  of the source's own. *Why not the RMS of one channel, as in A6:* a cycle of 20 frames holds a part of one period, so its RMS changes with the phase although the level does not.
  The pair has the same level at every phase. The original way stays in the repeated run of `measure.py`.
- **Steady cycle**: a whole cycle from k = 1 on whose reads, and the reads of what it fades from, end before the source's last frame.

## 4. Criteria
| # | Criterion | Limit |
|---|---|---|
| **P1** | The estimator, before the product: known detunings from −86 to +150 cents (also ±0.9 and ±1.1), in segments of the grid's own shapes with own phases, and through the Python reference | every measurable case within 0.1 cent of the known value, and on the right side of 1 cent. Otherwise stop: P2 and P4 are not judged |
| **P2** | Pitch inside the cycles, CLASSIC, REVISED and HARD, whole grid | within **1 cent** of the source in every run. An ERROR is not a pass |
| **P3** | Whole output, first tone of every setting: DSP-Lab's `estimate_frequency` with its defaults; greatest line beside the tone (dB of the tone, Hz, cycle rates); share of the energy beside it | **reported**, per mode, rate, ratio and cycle, beside the original program's. A difference over 0.01 cent or 0.1 dB is listed |
| **P4** | Short samples (below) | P2's limit; what cannot be measured is counted |
| **L1** | Level between neighbours, **from the second cycle on**, CLASSIC and REVISED | within **1 dB** in every run. HARD reported |
| **L2** | First to second cycle, all modes, beside the original program: same input file, same frames, both as they come and both made 16 bit the same way | not worse than the original by over **0.001 dB**. The loss itself is reported in full. **It is not a new permitted limit** |
| **L3** | Start and end, all runs | the first cycle is the source bit for bit; no frame over 1 LSB at 16 bit from the original, the last ones included |
| **T1** | End of the sound above ×1: where sound is missing, how long; below ×1: how much of the source's end is never played | **reported**, and whether the original does the same |
| **T2** | The whole output looped | **reported**: step at the seam, silence before it, beside the original |
| **T3** | Lengths of exact halves | **reported**: ours, the original's, and whether the frames both have are equal |

*Numerical tolerance of L2:* the original works in single precision (about 1e-7 of full scale, 1e-6 dB here) and 16-bit rounding moves the level of a cycle by about 1e-4 dB at most. 0.001 dB is above both and a thousandth of the criterion.

## 5. Fixtures (new; drawn by seed in `character.py`, not used before)
- **Grid**: 3 modes × 6 rates (22,050, 44,100, 48,000, 88,200, 96,000, 192,000) × 9 cycles (20, 50, 100, 200, 400, 700, 1,000, 1,400, 2,000) × 10 ratios (0.25, 0.3737, 0.5, 0.8, 1, 1.0375, 1.25, 1.618, 2, 4) = 1,620 settings.
  Three tones each: seed 6903, frequency even in log from 55 Hz to 10 kHz (at most 0.4 of the rate), any phase. 4,860 runs. Source: 0.4 s, or longer where 14 output cycles need it.
- **Short samples**: seed 6904, 900 runs: 2 to 6,000 frames, cycle 20 to 2,000, ratio 0.25 to 4, all even in log; the same tones.
- **End**: a source of ones, 0.05, 0.35 and 1.7 s, 3 rates, 5 cycles, 10 ratios. The output then is the share of the sound that is there. In REVISED the joins depend on the sound, so its end is an example.
- **Loop**: tones of 45, 100 and 441 frames a period, whole periods, 44,100 Hz, 4 cycles, 10 ratios.
  *(Note of 30 December 2026, D-71; no criterion changes: "whole periods" means the length. The sine was calculated for every frame, so the periods differ in their last bits.)*
- **Halves**: every exact half for 1 to 201 frames at nine ratios.
- **Detunings**: seed 6901.

×1 is in the grid for the algorithm. The app does not run the stage at ×1, so totals are also given without it.

## 6. What the definition already says (written before measuring)
- P2 can hardly fail: a cycle is a copy of the source at its own speed. It proves that the copy runs at the right speed, and nothing about the pitch a listener gives the whole.
- Two waves in opposite phase lose 10 log (5/9) = 2.553 dB over a CLASSIC cycle and 10 log (0.8) = 0.969 dB over a REVISED one. 2.55 dB is therefore the most the cross-fade alone can take.
- In CLASSIC every join after the first has the same phase difference, so the cross-fade takes the same from every steady cycle.
- **L1 is expected to fail for high tones.** Where C / T is not a whole number of frames, cycles are read between two frames on a straight line. That dulls high tones, by a different amount in each cycle.
  The tones go to 10 kHz all the same. Results are also given by band (55 to 500, 500 to 2,000, 2,000 to 5,000, 5,000 Hz up) and by whether C / T is whole. That split explains; it excuses nothing.
- Above ×1 sound is missing from at most (C + F + R)(T − 1) + R frames (and a few for rounding) before the output's end. D-67 wrote about C (T − 1); that is where silence begins, not the first loss.

## 7. Order
1. This document and `character.py` are committed and pushed. 2. `validate` runs once and its result is committed (P1). 3. The product is measured once. 4. No limit, fixture or method changes after that. A fault in the method is reported and stops that point.

The tool was tried for crashes with other seeds, and with the Python reference in place of both programs; no result of the product was seen.
