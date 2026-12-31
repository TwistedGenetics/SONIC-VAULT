# Specification: transient shaper `tg.transient/1` (package D, D2)

**Status: specified, for the independent reviewer. No product code exists or may be written before it is accepted** (Review 08, section 5).
**Accepted by Review 09 (30 December 2026) for the offline and preview stage; how each criterion is judged: addendum 1, section 10. Sections 1 to 9 are unchanged.**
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

## 10. Addendum 1 (30 December 2026, after Review 09), committed before any product code

The reviewer accepted three envelopes, 12 dB with refusal above, 1 ms of look-ahead, and that below 30 Hz a tone may be modulated at fast settings. **T1 to T15 stand as they are and are frozen here.**
They were written after the prototype and before the product: they are **prospective product conformance criteria**, not an independent validation of the design. This text says how they are judged. Nothing in it makes one easier.

**What is said to the person, and nothing better than this:**
- A sound that is **quiet everywhere** (never over -60 dBFS) comes out bit for bit as it went in.
- **Quiet material just before or after a loud hit is changed.** Up to 1 ms before the hit (the look-ahead) it gets part of the hit's gain. After the hit the envelopes remember it: until they have fallen, quiet material gets
  the hit's Attack or Sustain gain, also when it is itself under -60 dBFS.
- Below 30 Hz a held tone may be modulated at fast settings. It is not transparent for sub-bass there.

**Levels and windows.** f(ms) = floor (ms x fs / 1000). A window a to b of a hit that begins at frame h is the frames h + f(a) to h + f(b) - 1. Its level is 10 log10 (mean of x^2 over these frames + 1e-15): the **floor of a level is
-150 dBFS RMS**, and a change is the level after minus the level before. For the separate sounds a window whose input is under -80 dBFS RMS, or that is not wholly inside the sound, is not measured and is counted as such.

| For | The sound, exactly |
|---|---|
| T3, T12 | 3 s at 44.1 kHz; blocks of 2,000 frames, by turns 1e-4 and 1.0 (80 dB). p = 1; A = S = +12 and -12 |
| T4 | 0.5 sin (2 pi f t), 3 s from frame 0, at 44.1, 48 and 96 kHz |
| T5, T6 | h at 100 ms, 0.8 s, 44.1 kHz: 0.5 min (1, t / 0.2 ms) exp (-t / decay) sin (2 pi f t + 1.2) |
| T7 | twelve hits of 200 Hz, decay 40 ms, each 88 ms (floor to a frame) with h at 0, one after the other; p = 0.5 |
| T8 | the hit of 200 Hz beside noise of 0.1; noise beside noise; and all separate sounds with two channels |
| T10 | T5's hit of 200 Hz, decay 60 ms, made anew at each rate; A and S each +12 and -12, all four pairs; p = 0.5 |

**T4: start, steady interior, end.** L = look-ahead in frames.
- **Start:** the tone begins at full level and that is an attack; until 2 s it is settling. Not judged; when the gain is 0 for good is reported.
- **Steady interior:** frames 2 fs to N - L - 1. Judged: bit-identical. No frame is left out (the prototype left out the last 100).
- **End:** the last L frames. The detector reads 0 after the end, so the gain can move there. Reported: the largest gain. It is a limit of the definition, not a pass.

**End padding.** For the detector the sound goes on with L frames of 0. Nothing is appended to the result; its length is the input's. A decay that is cut by the end of the region stays cut.

**Reported for every hit of T5 and for the separate sounds, no limit set:**
- **gain before the hit:** the largest |g| in frames h - L to h - 1, on a quiet tone of -50 dBFS and on one of -70 dBFS before the hit; and that g is exactly 0 before h - L (judged: this follows from the definition);
- **suppression of short hits:** a tone of 3,000 Hz that lasts 0.5, 1, 2, 5, 10 and 20 ms and stops: change of its peak and of its whole energy, for A = +-12;
- **recovery under the floor:** a hit, then steady material of -70 dBFS: the time from the hit until g is exactly 0 for good, for p 0, 0.5, 1 and A, S = +-12, and the largest gain it gets after 60 ms;
- **headroom:** the largest peak after the stage over the peak before it, never over 12 dB; and the number of clipped samples the encoder reports at 16 and 24 bits, which must be the number counted from outside (judged);
- **latency:** the frame where an isolated full-scale frame comes out: offline 0 frames of delay (judged). A real-time version would report L; it is not built.

**Separate sounds** ([tests/dsp/effects/fixtures.py](../../../tests/dsp/effects/fixtures.py), committed with this text): 56 sounds, drawn once from one seed and not run through anything before: dense hits, bass with breaks, opposed
channels, quiet tails, hits at block edges, tones of 8 to 45 Hz, single hits with drawn phase, rise, decay and level, slices of 1 to 441 frames, and full scale. On each, for the four sign pairs of A and S at 12 dB and p = 0, 0.5, 1:
- judged: T1's 1e-9; |g| <= 12 dB; T8's one gain (a channel that is the other turned over stays that, bit for bit); nothing not finite; no result between 0 and 2^-126;
- reported, without a limit: the change of 0 to 10 ms and 60 to 200 ms of each hit, as a distribution; the largest movement of the gain between two frames; the gain on the tones under 30 Hz.
A result here that looks bad is reported as it is. The definition, the constants and these sounds are not changed after they are seen.

**Not built and not claimed:** the real-time version (T13), its delay line, its flush and the alignment of its bypass. Preview and offline are one and the same render.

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

## 12. Addendum 3 (30 December 2026, after Review 11, decision 6), committed with its red tests, before the change

Review 11 accepts addendum 2's line, **strictly for newly made nonzero subnormal outputs, at the precision of the output**, which is a 32-bit float. Addendum 2 drew the border in double precision. That is a hair too wide:
a double from 2^-126 (1 - 2^-24) up is written as 2^-126, a normal float, and must not become 0. So, in place of addendum 2's line:

*tiny (v): v is not 0, and subnormal, once rounded to a 32-bit float (to nearest, ties to even): 2^-150 < |v| < 2^-126 (1 - 2^-24). A result that is tiny while the value the stage got is not tiny becomes +0. Everything else stays as computed.*

| Case | What happens |
|---|---|
| A source value of 0 | stays 0 **with its sign**: -0 stays -0 |
| A new tiny result, of either sign | **+0**. The sign is not kept: the value is gone |
| A source value that is tiny | never set to 0. Under a gain of 0 dB the same bits; otherwise times the gain |
| Gain 0 dB everywhere, bypass | nothing is touched |
| A stage behind another one | "source" is what the stage gets, not the file. A tiny file value that a first shaper raises to a normal one is normal for a second |
| Fades, gain, normalising, equaliser and other stages | not this rule. They compute as they always did, and a fade can end in tiny numbers; old renders keep their bytes |
| The filter `tg.svf/1` | its own accepted rule: under 2^-100 everything is 0, so no tiny result at all, also not from a tiny source |

**Processor modes.** The rule compares double numbers around 2^-126, which are ordinary doubles (a double becomes subnormal only under 2^-1022). So FTZ and DAZ (x86) and FZ (ARM 64) change neither the comparison nor the product.
They act in two other places: reading a tiny source float gives 0, and writing a tiny float gives 0. Both only lose tiny values; neither makes one. The app sets no such mode. ARM: this is how the processor is defined, and the tests set FZ there; **not run on Apple Silicon or Windows.**

Judged (`test_effects_tiny.cpp`): the rule at its exact borders, both signs, in both modes; 54 renders of chains of filter and shaper in both orders, with a second shaper, cropped and reversed: 0 new tiny floats, also in the bytes of the file; the same chains on eight threads, half of them with the mode set.
The 18 recorded hashes stay. The 48 of 672 of addendum 1 stay FAIL.
**No saved edit is affected:** no version given to anyone renders this stage.

## 13. Addendum 4 (31 December 2026, after Review 14, ruling 2)

The definition is unchanged. The gate for showing the controls is [SHAPER-CRITERIA-2](SHAPER-CRITERIA-2.md); the 48 of 672 of addendum 1 stay FAIL.
