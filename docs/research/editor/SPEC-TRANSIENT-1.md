# Specification: transient shaper `tg.transient/1` (package D, D2)

**Status: specified, for the independent reviewer. No product code exists or may be written before it is accepted** (Review 08, section 5).
29 December 2026. The equations were checked with a small Python prototype, [check_spec.py](../../../tests/dsp/transient/check_spec.py); it is a check of this
text, not evidence about a product. **The criteria in section 8 are fixed now.** They were set after the prototype ran and before any product code.

## 1. What it does

Two controls: **Attack** makes the beginning of each hit louder or softer, **Sustain** what comes after it. No threshold: it follows changes of level, so a
quiet and a loud hit are treated alike, down to a floor of -60 dBFS.

## 2. Parameters (recipe 1.0, unchanged)

| Recipe | Meaning | Range here |
|---|---|---|
| `attack_db`, A | gain at the full strength of an attack | -12 to +12 dB |
| `sustain_db`, S | gain at the full strength of a decay | -12 to +12 dB |
| `speed`, p | 0 slow to 1 fast; absent = 0.5 | 0 to 1 |

The schema allows -24 to +24 dB. The control ends at 12; the renderer **refuses** a recipe beyond it (`unsupported_stage`, with the reason) and never renders
it with another value. Algorithm: `tg.transient/1` only. Order: stage 6, in the order of the chain.

## 3. Definition

Sample rate fs, channels x_c, frames n = 0 to N-1, all arithmetic in double, elementary functions from `DetMath`. dB(v) = 20 log10 v.
m = 4^(0.5 - p), so times are doubled at p = 0 and halved at p = 1. A one-pole step for time t in ms: c(t) = 1 - exp(-1000 / (t fs)).

| Constant | Value | Constant | Value |
|---|---|---|---|
| fast attack | c1 = c(0.5 m) | floor E | 10^(-60/20) = 0.001 |
| fast release | c2 = c(50 m) | dead zone | 2 dB |
| slow rise | c3 = c(20 m) | full strength at | 8 dB |
| slow fall | c4 = c(400 m) | gain smoothing c5 | c(0.5), not scaled by m |
| | | look-ahead L | round-half-even (fs / 1000) frames, 1 ms |

**Detection, linked.** d[n] = max over c of |x_c[n]|; d[n] = 0 for n >= N. One detector and one gain for all channels.

**Envelopes**, all 0 before the first frame. For n = 0 to N+L-1, in this order:
```
F += (d > F ? c1 : c2) (d - F)                    fast: follows the sound
U  = F > U ? U + c3 (F - U) : F                   rises slowly, falls at once
D  = F > D ? F : D + c4 (F - D)                   rises at once, falls slowly
F, U, D below 2^-100 become 0
```
**Strength.** With F' = max(F, E), U' = max(U, E), D' = max(D, E) and k(r) = min(1, max(0, r - 2) / 6):
```
up   = k (dB (F' / U'))                            0 to 1, the attack
down = k (dB (D' / F')) min (1, dB (F' / E) / 12)  0 to 1, the decay; it fades out in the last 12 dB above the floor
t    = clamp (A up + S down, -12, +12)             the wanted gain in dB
G   += c5 (t - G);   if t = 0 and |G| < 1e-6: G = 0
```
**Output.** g[n] is G after step n + L. y_c[n] = x_c[n] when g[n] = 0, otherwise x_c[n] 10^(g[n] / 20).

**A change from the proposal in D-66, for the reviewer.** It said two followers. With one slow follower the attack of a fast break is lost: the follower that must
fall slowly for Sustain is still high when the next hit comes. U and D split it: the fast follower is compared with one that rises slowly (attack) and one that
falls slowly (decay). In the prototype the ninth of twelve hits 88 ms apart (sixteenths at 170 BPM) then gets +9.7 dB of the 12 asked for.

## 4. Bounds, headroom

- |t| <= 12, G is a mean of values of t, so **|g| <= 12 dB** always, also when A and S are both active.
- Up to 12 dB more level. Nothing clips or limits inside the stage (double). A result over full scale is handled as today: gain and normalising come after it, and the
  export counts clipped samples and says so.
- F, U and D cannot become denormal, nor can G.

## 5. Silence and quiet sounds

- Digital silence stays exact silence. Under the floor all three envelopes read as E, so the gain is 0 dB: noise under -60 dBFS is not raised once the hit before it is over.
- A sound that begins at full level at frame 0 counts as an attack. That is wanted for slices.
- A steady tone of 30 Hz and above and steady noise get no gain: their ripple stays inside the dead zone (at most 1.79 dB at 30 Hz, p = 1). Below 30 Hz, or for a beat
  between two close tones, the level really moves and the stage follows it.

## 6. Bypass

`bypass`, or A = 0 and S = 0: the stage does nothing and the output is the input bit for bit. The controls start at 0.

## 7. Offline, preview, real time

- **Offline** the look-ahead reads the future; the output has the length of the input and **no latency**. State is lost at the end of the region: nothing is appended.
- **Preview in the editor** is the same render, replaced as it is for width (ADR-0038, ADR-0042). There is no second implementation.
- **A later real-time version** uses the same recursion with the sound delayed by L frames, and reports **latency L** (44 frames at 44.1 kHz). A and S move on straight
  lines of 10 ms to a new value; p changes the coefficients at once, the envelopes stay. With fixed parameters its output, moved by L, is the offline output bit for bit,
  at every block size. No lock, allocation or file access: the delay line is made in `prepare`.

## 8. Criteria (fixed now)

Judged on the product through `renderAudio`, with an independent Python reference written from this text.

| # | Criterion |
|---|---|
| T1 | Against the reference: largest difference 1e-9 of full scale, at 44.1, 48 and 96 kHz, p = 0, 0.5, 1, all four signs of A and S, on hits, noise, tones and level jumps |
| T2 | Bypass, and A = S = 0: bit-identical, also for samples of -0 and at one and two channels |
| T3 | \|g\| <= 12 dB at every frame, on level jumps of 80 dB at p = 1 with A = S = +12 and -12 |
| T4 | Steady tones of 30, 40, 55, 110, 440 and 5,000 Hz, after 2 s, A = S = 12, p = 0, 0.5, 1: bit-identical to the input |
| T5 | Single hits (60, 200, 3,000, 8,000 Hz; decay 120, 60, 30, 10 ms), p = 0.5: A = +-12 changes the first 10 ms by at least 11 dB and 60 to 200 ms by less than 0.1 dB |
| T6 | The same hits: S = +-12 changes 60 to 200 ms by at least 6 dB and the first 10 ms by less than 0.1 dB |
| T7 | Hits 88 ms apart: A = +12 changes the first 5 ms of the ninth by at least 9 dB |
| T8 | One gain: y_1 / x_1 = y_2 / x_2 at every frame where both are above 1e-6, within 1e-12; identical channels stay identical bit for bit; exchanged channels give exchanged output |
| T9 | Digital silence gives exact 0. A sound that stays under -60 dBFS is bit-identical. For input that is 0 or at least 2^-100 in magnitude: no output value that is not 0 and under 2^-126 |
| T10 | The same change in dB at 44.1, 48 and 96 kHz within 0.1 dB, for the hit of 200 Hz in 0 to 10, 20 to 60 and 60 to 200 ms |
| T11 | Same input, same bytes, twice; Linux and macOS alike |
| T12 | The gain never moves more than 0.6 dB between two frames at 44.1 kHz, on T3's sounds |
| T13 | Real-time version, when it is built: equal to offline bit for bit at blocks of 1, 64, 128, 512 and 1,000 frames; A and S moved 100 times a second: T3 and T12 hold; 0 locks, allocations, frees (the project's hooks) |
| T14 | Refused, with the reason: \|A\| or \|S\| above 12 dB, another algorithm. `render()` and `keyFor()` agree. Every old key and golden render unchanged |
| T15 | The owner's ears: one break and one bass, before and after |

## 9. For the reviewer

1. Three envelopes instead of two (section 3): agreed?
2. Is a recipe between 12 and 24 dB rightly refused, instead of limited?
3. Look-ahead of 1 ms: up to 1 ms of what lies before a hit gets part of its gain. Without it, the first click of a hit escapes Attack -12.
4. Below 30 Hz a steady tone may be modulated at p = 1. Acceptable and said in the notes, or a longer release?

## 11. Addendum 2 (30 December 2026, after Review 10, decision 5), committed before any code or run of D-70

**The result as it was judged stays.** The separate sounds of addendum 1 forbade every result between 0 and 2^-126. 48 of 672 runs broke that: **FAIL as written**, recorded in D69-D, and `measure.py` goes on printing it as FAIL.

**From now on** T9's source condition is applied to the separate sounds too, and two things are told apart. A value is *tiny* when it is not 0 and under 2^-126 in magnitude (subnormal as a 32-bit float).

| Name | The result is tiny and the source, at the same frame and channel, is | Allowed |
|---|---|---|
| passed through | tiny itself, and the result is the same number bit for bit | yes, counted |
| changed | tiny itself, and the result is another tiny number (the gain was not 0) | yes, counted |
| **new** | **0, or normal (2^-126 or more)** | **never** |

This is stricter than T9, which asks only from 2^-100 up: Review 10 says "no newly created subnormals from normal inputs". **By arithmetic the definition of section 3 can break it:** a normal source under 2^-124, still under
the gain of a louder hit, times 10^(-12/20). So section 3's output gets one line, for the reviewer to confirm: *a result that is tiny while its source is 0 or normal becomes 0.* A source value that is tiny itself is never set to 0, and with a gain of 0 dB nothing is touched.

| # | Judged (through `renderAudio`) |
|---|---|
| N1 | Separate sounds, all 672 runs: 0 *new*. The other two are counted |
| N2 | A = S = 0 and bypass, on sounds with tiny source values of both signs and -0: every byte as before |
| N3 | Made to provoke it: loud hits, and between them values from 2^-130 to 2^-100; A, S = +-12, p = 0, 0.5, 1: 0 *new*, everything finite, and every tiny source value under a gain of 0 dB unchanged |
| N4 | The same bytes twice, and on several threads at once |
| N5 | With the processor set to treat tiny numbers as 0 (x86 FTZ and DAZ; ARM FZ): finite, 0 *new*, and different from the normal mode at most where a tiny source value is involved. The app itself never sets that mode (searched in the code) |

N2 to N5 are asked of the filter `tg.svf/1` as well, where its own rule at 2^-100 stands: it gives no tiny result at all, from any source.
