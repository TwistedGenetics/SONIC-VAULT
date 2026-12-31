# AKAI-TIE-CRITERIA, version 2

30 December 2026, D-70. It replaces the rule and four fixtures of [version 1](AKAI-TIE-CRITERIA-1.md); everything not named here stays as written there.
**Committed before the second form of the prototype. The held-out set was never run, by either form; it has new seeds all the same.**

## 1. Why
The first form of the prototype was run on the `dev` set only ([raw result](D70-A-RAW/dev-form-1.txt)). Two criteria of version 1 **failed there, and that stays recorded**:

| # | Result of the first form on `dev` | Cause |
|---|---|---|
| T3 | FAIL: with noise at −90 dB only 198 of 240 runs kept every place (limit 99%) | the tolerance was too narrow for quiet sounds: −90 dB of full scale is only about 60 dB below the quietest ones |
| T4 | FAIL: 1.2e-3 where 3.1e-5 is allowed, in 27 runs | the place between two frames was read in steps of 1/256 frame. That is too coarse for high tones |

A fault of the fixtures too: T-24 and T-16 rounded a repeated period, which gives a repeated period again. All ties stayed exact, so these rows tested nothing (`/1` also kept 240 of 240).

## 2. The rule, second form
As version 1 section 2, with these changes:
- step 2: q = round (g · 2^(20−e)) (was 15).
- step 3: φ = ⌊2^20 f + ½⌋, value = ⌊(q[a] (2^20 − φ) + q[a+1] φ + 2^19) / 2^20⌋ (was 2^8).
- step 6: the first candidate within **xx / 4,096** of the best one (was 65,536).

The sums stay below 2^53, so they stay exact, up to a sample rate of 600 kHz.
*What it costs now:* a wave can be joined up to about 0.016 radians (0.9 degrees) beside its best place, and more joins differ from `/1`.
4,096 is the narrowest of seven values tried on half of the `dev` ties that kept every place at −90 dB (120 of 120; 8,192 and 16,384 kept 118).

## 3. Fixtures
T-24 and T-16: the sound plus triangular noise of one step each way (dither), then rounded. So the periods differ. All else as before. New seeds for `held`, in `ties.py`.

## 4. Criteria
| # | Change |
|---|---|
| T1, T2, T3, T5 to T10 | none. No limit was loosened |
| T4 | the limit follows the rule: 1/4,096 + 2^−15. (Version 1 allowed the tolerance and 2^−16 beside it.) |

## 5. Order
As version 1, section 6. `held` runs once, with the second form. There is no third form in D-70.
