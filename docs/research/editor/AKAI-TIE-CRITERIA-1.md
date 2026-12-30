# AKAI-TIE-CRITERIA, version 1

30 December 2026, D-70, asked for by [Independent Review 10](https://github.com/TwistedGenetics/SONIC-VAULT/blob/develop/docs/parallel/review-10/INDEPENDENT-REVIEW.md), decision 2 and section A.
**Committed before the prototype exists.** A change of a rule, limit or fixture after that needs version 2 and new held-out fixtures.

## 1. Scope
- A **proposal**: `tg.akai.revised/2`, a fixed rule for places that fit equally well. It is a prototype in the test tree. The app does not call it, and no recipe can name it.
- `classic/2` and `hard/2` are measured only to show that they are the same as `/1`: they do not search, so they have no ties.
- `/1` is not changed. L3, L1, A4 and A6 stay FAIL. A pass here is never a pass of one of them.

## 2. The rule of `/2`
As `/1` (DSP-SPECIFICATIONS §13), but the place of a REVISED cycle is chosen like this:
1. The guide g is the mean of all channels, in double precision, as in `/1`. Outside the sound it is 0.
2. Two blocks of the guide are made whole numbers, each with its own scale: the frames that the old cycle would go on to read (from its place, `compared` + 1 frames), and all frames
   that a candidate can read (from centre − R, `compared` + 2R + 1 frames). With p the greatest |g| in the block and 2^(e−1) ≤ p < 2^e: q = round (g · 2^(15−e)), halves away from zero. A silent block is all 0.
3. A place between two frames is read in whole numbers: φ = ⌊256 f + ½⌋, value = ⌊(q[a] (256 − φ) + q[a+1] φ + 128) / 256⌋; at the sound's last frame q[a]; before the first frame and after the last one 0.
4. xy, xx and yy are sums in whole numbers over every second one of the `compared` = max (32, F) frames. They are exact.
5. The score of a candidate is s = ± xy² / yy with the sign of xy; 0 where yy = 0. (It is the squared correlation times xx, and xx is the same for all candidates.)
6. **The first candidate, from −R upwards, whose score is within xx / 65,536 of the best one is taken.** So: earliest place that fits as well as the best to 1.5e-5 of the squared correlation.

Steps 2 to 4 have no rounding that a compiler can change; step 5 is one product of whole numbers and one division, both rounded once as IEEE 754 says, with nothing to fuse.
*Why a tolerance too:* whole numbers alone give the same answer on every machine, but a sound that differs in its last bit could still get another place.
*What it costs:* a wave can be joined up to about 0.004 radians (a quarter of a degree) beside its best place.
*What it cannot do:* a tolerance has an edge. A candidate that lies exactly at the edge can still go either way when the sound itself is changed. T3 measures how often.

## 3. Fixtures (`tests/dsp/akai/ties.py`)
Sets: `dev` (free to use while developing) and `held` (other seeds; run **once**, after the prototype is final and committed). Sound: 32-bit float, amplitude at most 0.5.

| Family | What | Runs |
|---|---|---|
| G | the grid of AKAI-CHARACTER-CRITERIA-1 for REVISED (6 rates × 9 cycles × 10 ratios, 3 tones each), new tones; `dev` has the tones of D-69 | 1,620 |
| T | exact ties: one period of 8 to R frames, 1 to 4 partials, mono or stereo, repeated bit for bit; so at least two places fit exactly equally | 240 |
| T-ulp, T-24, T-16, T-90, T-60 | the same sounds disturbed: every frame moved by −1, 0 or +1 step of the 32-bit float; rounded to 24 bit; to 16 bit; noise at −90 and at −60 dB of full scale | 240 each |
| E | other flat cases: exponential decays, a constant, sound that begins after silence | 60 |
| B | made-up breaks: decaying noise hits and falling low tones, stereo. **Not real breaks** | 120 |
| L | the 120 REVISED runs of D-69's loop table, the two of L3 among them, and those two repeated bit for bit. Known sounds, in both sets | 122 |
| C | CLASSIC and HARD, the grid with one tone | 1,080 |

## 4. Builds
The same two sources (`AkaiStretch.cpp`, and the prototype) are compiled for every row and run on the same files.

| Group | Builds |
|---|---|
| **as the app** (`-ffp-contract=off`) | x86-64: GCC −O0, −O2, −O3, −O3 −march=native; Clang −O2, −O3 −march=native. arm64 (cross-compiled, run under QEMU): GCC −O2, Clang −O2 |
| **fused** (not the app's flags) | x86-64: GCC and Clang −O2 −mfma −ffp-contract=fast; GCC −O3 −march=native −ffp-contract=fast. arm64: GCC and Clang −O2 with the compiler's own default |
| **other order or width** (never used by the project; reported) | GCC −O3 −march=native −ffast-math; GCC −O2 −mfpmath=387 |

arm64 under QEMU is the arithmetic of arm64, but it is not a Mac: Apple's Clang and a real processor stay **not verified**.

## 5. Criteria
| # | Criterion | Limit |
|---|---|---|
| **T1** | `/2`, one answer in every build | joins equal in **every** run of every "as the app" and "fused" build; output bytes equal in every "as the app" build. "Other" is reported |
| **T2** | `/2` follows the rule | joins equal to the Python reference, written from section 2, in every run; in family T the place taken is never later than an exactly equal one |
| **T3** | `/2` with a disturbed sound | T-ulp and T-24: every run keeps all places of the undisturbed one. T-16 and T-90: at least 99% of runs. T-60: reported. `/1` beside it |
| **T4** | `/1` against `/2` | reported: runs and cycles with other places, shift, greatest difference of the output. **Limit:** in the first cycle where they differ, the squared correlations of the two places (double precision, reference) differ by at most 2^−15 |
| **T5** | Pitch inside the cycles, family G | as P2: within 1 cent in every run; an ERROR is not a pass |
| **T6** | Level from the second cycle on, family G | as L1, within 1 dB in every run: **expected to fail as `/1` does** (reading on a straight line is not changed). Also: no run worse than `/1` by over 0.1 dB |
| **T7** | `classic/2`, `hard/2` | bytes equal to `/1` in every run of family C |
| **T8** | `/1` is untouched | `AkaiStretch.cpp` and `.h` unchanged; `akai_golden.json` unchanged and all its hashes equal |
| **T9** | Short, silent, loud and tiny sounds, all channels | as test V4 and A8 for `/1`: finite, no denormals, no louder than the source, equal channels stay equal |
| **T10** | Time | reported, `/1` and `/2` on the same runs |

The same builds are also applied to `/1`. How many of its runs change is **reported**; that is no criterion for `/1`.

## 6. Order
1. This document and `ties.py` are committed and pushed. 2. The prototype is written and tried on `dev`. 3. It is committed. 4. `held` runs once; its raw result is committed. 5. Nothing is changed after that; a failure is reported.
