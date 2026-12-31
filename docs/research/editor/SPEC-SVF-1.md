# Specification: filter `tg.svf/1` (package D, D1)

**Status: specified, for the independent reviewer. No product code exists or may be written before it is accepted** (Review 08, section 5).
**Accepted by Review 09 (30 December 2026) for the offline and preview stage; how each criterion is judged: addendum 1, section 12. Sections 1 to 11 are unchanged.**
29 December 2026. The equations were checked with a small Python prototype, [check_spec.py](../../../tests/dsp/svf/check_spec.py); it is a check of this text, not
evidence about a product. **The criteria in section 10 are fixed now**, before any product code.

## 1. Parameters (recipe 1.0, unchanged)

| Recipe | Meaning | Range here |
|---|---|---|
| `shape` | lowpass, highpass, bandpass, notch | all four |
| `cutoff_hz`, fc | cut-off, or the middle of band and notch | 20 Hz to min (30,000, 0.45 fs) |
| `resonance`, r | Q = 0.5 x 40^r | 0 to 1: Q 0.5 to 20 |
| `slope_db_oct` | 12 or 24 | 6, 18, 36 and 48 are refused |

- fs is the rate of the render (the source's rate). The upper limits: 3,600 Hz at 8 kHz, 19,845 at 44.1 kHz, 21,600 at 48 kHz, 30,000 from 66.7 kHz up.
- **Limited and shown so:** the control ends at the limit and shows the value it has. A recipe outside the limits (made for a source of another rate, or by other
  means; the schema allows 10 Hz to 30 kHz) is **refused** with the reason (`unsupported_stage`). It is never rendered at another cut-off than it says.
- Order: stage 6, in the order of the chain. Algorithm: `tg.svf/1` only.

## 2. Stages, their Q, and what 12 and 24 mean

Q = 0.5 x 40^r is what the person sets. QA = 1 / (2 cos (pi/8)) = 0.541196100146197 (the lower Butterworth stage of order 4).

| Shape | 12 | 24 | The label means |
|---|---|---|---|
| low, high | one stage, Q | two stages, first QA, then Q / QA | the slope far from the cut-off: 12 or 24 dB per octave |
| band | one stage, Q | two equal stages, 0.643594252905583 Q | order 2 or 4: the slope **on each side** is 6 or 12 dB per octave |
| notch | one stage, Q | two equal stages, 1.55377397403004 Q | order 2 or 4: no slope; 24 has steeper walls for the same width |

The numbers are sqrt (sqrt 2 - 1) and its inverse. It follows:
- **Low and high: the level at the cut-off is exactly Q, at 12 and at 24.** So the control does the same in both. r = 0 gives -6.02 dB there; r = 0.0939509 (Q = 0.7071) is
  Butterworth in both, -3.01 dB; r = 1 gives +26.02 dB.
- **Band and notch: the -3 dB width is fc / Q, at 12 and at 24** (in warped frequency, section 4). The middle of the band has gain 1 at every Q; the middle of the notch is 0.
- For band and notch the interface says "2-pole" and "4-pole" beside 12 and 24, in the text of the box; no new control.

## 3. The recursion

Double precision; `tan`, `exp` from `DetMath`. For each stage and channel, state s1 = s2 = 0 at the first frame:
```
g = tan (pi fc / fs)     k = 1 / Qstage     a1 = 1 / (1 + g (g + k))     a2 = g a1     a3 = g a2
v3 = x - s2
v1 = a1 s1 + a2 v3                 band before scaling
v2 = s2 + a2 s1 + a3 v3            low
s1 = 2 v1 - s1      s2 = 2 v2 - s2      a state below 2^-100 in magnitude becomes 0
low = v2     band = k v1     high = (x - k v1) - v2     notch = x - k v1      a result below 2^-100 in magnitude becomes 0
```
This is the trapezoidal (topology-preserving) state-variable filter. Stages run one after the other, the sum order is as written, no fused multiply-add.

## 4. The analytic digital response

The trapezoidal rule is the bilinear transform. With the prewarp in g the response is exactly that of the analogue prototype at the warped frequency:
```
s = j tan (pi f / fs) / tan (pi fc / fs)
H_low = 1 / P     H_high = s^2 / P     H_band = (s / Q) / P     H_notch = (s^2 + 1) / P     P = s^2 + s / Q + 1
```
and the product over the stages. At f = fc it is exact; towards fs / 2 the response is squeezed, as with every bilinear filter: the slope of a low-pass gets steeper near fs / 2.
That is part of the definition, not an error. In the prototype (768 cases, 8 to 192 kHz) recursion and formula differ by at most 1.3e-10 dB.

## 5. Stability

g > 0 and k > 0 put both poles inside the unit circle for every allowed fc, Q and fs. The structure also stays stable while fc and Q move. Worst case checked:
fc = 10 Hz at 192 kHz, and 19,845 Hz at 44.1 kHz, both at Q = 20: rounding noise at most 7.3e-15 of full scale (-283 dBFS) against an 80-bit run.

## 6. Headroom and clipping

- A tone grows by at most +26.03 dB (low and high at r = 1); band and notch never raise a tone. Any signal at all grows by at most 28.8 dB (low, high), 2.2 dB (band),
  8.4 dB (notch) at r = 1 and fc = 1 kHz, from the sum of the absolute impulse response.
- Nothing inside the stage clips or limits. Over full scale is handled as today: gain and normalising follow, and the export counts clipped samples and says so.
  No automatic gain: the person hears what resonance does.

## 7. Denormals, silence, ends

- The rule at 2^-100 (-602 dB) keeps states from becoming denormal in double, and results in float. After the sound the output reaches exact 0 (in the prototype after 0.12 s at fc = 1 kHz, r = 0.5).
- The render keeps its length. Resonance that would ring past the end of the region is cut there, as with the equaliser; a fade out is the person's choice.
- The filter starts from rest, so a region that begins in the middle of a wave has the filter's own onset.

## 8. Stereo

Channels are filtered separately with the same coefficients: identical channels stay identical bit for bit, exchanged channels give exchanged results, mid and side are both filtered alike.

## 9. Offline, preview, real time

- **Offline and preview:** one render with fixed parameters; no smoothing, no latency. In the editor each new value is a new render that takes over by an exchange
  (ADR-0042). Whether a filter may use the equal-gain curve of ADR-0038 is measured then; until that the equal-power curve stays.
- **A later real-time version** uses the same recursion. New values move on straight lines of 20 ms in log2 (fc) and in r; the coefficients are worked out every 16 frames, counted from
  the start of the voice and not from the block, and held between. A change of shape or slope is an exchange, not a movement. With fixed parameters its output is the offline output
  bit for bit, at every block size. No lock, allocation or file access; states live in the voice.

## 10. Criteria (fixed now)

Judged on the product through `renderAudio`; the reference is section 4 in Python, which shares nothing with the recursion.

| # | Criterion |
|---|---|
| F1 | Response within **0.01 dB** of section 4 at every frequency from 20 Hz to 0.4 fs where the analytic level is -60 dB or more. Rates 8, 44.1, 48, 96, 192 kHz; fc 20, 100, 1,000, 8,000 Hz and the upper limit; r 0, 0.0939509, 0.5, 1; all shapes and slopes |
| F2 | Where the analytic level is under -60 dB, zeros of the notch included: **\|H measured - H analytic\| <= 1.15e-6** of full scale (complex). This is 0.01 dB at -60 dB, so the two criteria meet there |
| F3 | Notch, tone at fc: at most 1.15e-6 (-118.8 dB) of the tone after settling |
| F4 | Level at fc, low and high: Q within 0.01 dB, at 12 and 24, for the four r |
| F5 | -3 dB width of band and notch x Q / fc = 1 within 0.1 %, in warped frequency, at 12 and 24, fc 1 kHz |
| F6 | Against the reference recursion in Python (written from section 3): largest difference 1e-9 of full scale on noise, clicks and tones |
| F7 | No NaN, no infinity, and the state decays to exact 0, for all corners of fc, r, rate with full-scale noise and full-scale square waves, 10 s each |
| F8 | Growth of any test signal under 28.8 dB (low, high), 2.2 dB (band) and 8.4 dB (notch) at r = 1, fc 1 kHz, 44.1 kHz; no clipping in the stage: half the input gives half the output within 1e-12 |
| F9 | Silence in gives exact silence. No value in the output that is not 0 and under 2^-126. Time for 10 s of silence after noise at most 1.5 times the time for noise |
| F10 | Identical channels identical bit for bit; exchanged channels exchanged |
| F11 | Bypass: bit-identical input |
| F12 | Same input, same bytes, twice; Linux and macOS alike |
| F13 | Refused with the reason, the same from `render()` and `keyFor()`: slopes 6, 18, 36, 48; fc under 20 Hz or over the limit; another algorithm. Every old key and golden render unchanged |
| F14 | Real-time version, when it is built: equal to offline bit for bit with fixed parameters at blocks of 1, 64, 128, 512 and 1,000 frames; fc swept 20 Hz to the limit in 20 ms, 1,000 times at r = 1, stays finite and under F8's growth plus 6 dB; the same output for every block size; 0 locks, allocations, frees (the project's hooks) |
| F15 | The owner's ears: one bass and one break |

**How F1 to F3 are measured.** The complex response from the impulse response in double, long enough that its rest is under 1e-9 of its largest value, by a Fourier sum at the wanted
frequencies. In addition 24 steady tones with a fit over whole periods; a fit that does not converge is ERROR, not a pass.

## 11. For the reviewer

1. 24 dB with a fixed first stage QA and the resonance in the second, so that the level at the cut-off is Q in both slopes: agreed? Its second stage reaches Q = 36.96 at r = 1.
2. Band and notch at 24 with corrected stage Q, so that the width stays fc / Q: agreed? And the words "2-pole", "4-pole"?
3. A recipe outside the limits is refused, not limited. Agreed?
4. F2's number: the same absolute error that 0.01 dB allows at -60 dB.

## 12. Addendum 1 (30 December 2026, after Review 09), committed before any product code

The reviewer accepted sections 1 to 10 for the offline and preview stage. **F1 to F15 stand as they are.** They were written after the prototype and before the product: they are
**prospective product conformance criteria**, not an independent validation of the design. This addendum says how they are judged and adds what Review 09 asks for. Nothing in it makes a criterion easier.

**Decided by the reviewer:** fixed first stage QA and second stage Q / QA (up to 36.96); the stage Q of band and notch; the words "2-pole" and "4-pole"; refusal, never silent limiting; F2's
number: **complex absolute error 1.15e-6**, so size and phase together.

**Stability.** Section 5 proves stability for fixed parameters. It does **not** prove it for two stages whose parameters move. The sentence "the structure also stays stable while fc and Q move" is no proof
of that either. The real-time version stays subject to F14, with quick exchanges of shape and slope, every rate and corner, and checks of bypass and latency. It is not built here.

**F1, F2, how measured.** One full-scale frame, then silence, long enough for 45 nepers of the slowest stage (section 12, F7: "nepers"); the largest value of the last 1 % must be under 1e-9 of the largest
value of all, else ERROR. Fourier sum at 400 frequencies evenly spaced in the logarithm from 20 Hz to 0.4 fs, and at fc x 0.99, 0.999, 0.9999, 1, 1.0001, 1.001, 1.01 where these are inside. For the notch
those seven also give the **phase error near the notch**, reported. The 24 steady tones are drawn by `numpy.random.default_rng (0x7CF92E5C)`, the seed of the separate sounds, and not drawn again.

**F3 to F5.** F3: tone of 1 s at fc after 30 nepers of settling, level by a fit of cosine and sine. F4, F5: from the response above, the edges of F5 found by bisection on the measured response.

**F6, sounds.** Noise, clicks and tones, and the separate sounds below. The recursion of the reference is Python written from section 3.

**F7, silence: ten seconds are not enough.** The slowest stage at fc = 20 Hz, r = 1 falls 1 neper in 0.59 s, so 2^-100 takes over 40 s. There is a second, slower way, found while this was written: near the end one state
can be held at 0 by the rule at 2^-100 while the other is still up to 2^-100 / (2 a2). Alone it falls only by (1 - 2 a3) a frame. That adds most at a **low cut-off and a high rate, at any resonance**.
What is left then is under 2^-88 (-530 dB): nobody hears it and it is not denormal. But it is not 0. So the test waits for exact 0 as long as this **bound**, in frames:
```
100 / d  +  sum over the stages of  max (0, -ln (2 a2)) / -ln (1 - 2 a3)  +  16
d = the smallest fall of a stage in nepers a frame = -ln (largest size of its poles);   for k < 2:  d = -1/2 ln ((1 + g^2 - g k) / (1 + g^2 + g k))
```
Measured with a small C program of section 3 ([decay_bound.c](../../../tests/dsp/svf/decay_bound.c), a check of this text, not of a product), 10 s of noise or of a square wave first, all settings of F7:

| Cut-off 20 Hz, rate | 8 kHz | 44.1 kHz | 48 kHz | 96 kHz | 192 kHz |
|---|---|---|---|---|---|
| Slowest to exact 0 | 44.5 s | 71.9 s | 75.3 s | 115.3 s | **212.7 s** |
| Longest bound | 67.3 s | 124.4 s | 131.2 s | 220.4 s | 415.5 s |

At 100 Hz the slowest is 13.4 s, at 1 kHz 0.94 s. No setting was over its own bound; the nearest used 0.99 of it.

F7 passes when after 10 s of full-scale noise, and of a full-scale square wave at fc, **both states of every stage and the output are exactly 0 at the bound or earlier**, with no NaN and no infinity on the way. All rates,
cut-offs, shapes and slopes of F1, r 0, 0.0939509, 0.25, 0.5, 0.75, 1. The states are read from the stage itself; the output also through `renderAudio` for the worst corner of each rate. The bound is a bound of the test. It is not a promise about time to the person.

**F8 is only about fc = 1 kHz at 44.1 kHz.** Its numbers are the sum of the absolute impulse response there. They are no bounds for other settings. For all settings:
- a **headroom sweep**: the sum of the absolute impulse response of the product, for every setting of F7's list; the largest per shape and slope is reported. No limit is set; it must be within 0.01 dB of the same sum from the reference;
- the sound that reaches it (full scale, with the signs of the impulse response turned round in time) goes through `renderAudio`: the result must reach the sum within 0.01 dB, so nothing limits, clips or turns down;
- the same result to 16 and 24 bits: the number of clipped samples that the encoder reports must be the number counted from outside; to 32-bit float: every value kept and counted as over;
- the editor's own warnings are not changed. Resonance can be loud: up to 26 dB for a tone, more for the worst sound.

**F9.** Time: the median of 5 runs, 10 s of noise against 10 s of silence that follows 10 s of noise, the stage alone. **F12.** SHA-256 of the output of fixed renders, held in a data file; macOS compares them when it runs.

**Separate sounds** ([tests/dsp/effects/fixtures.py](../../../tests/dsp/effects/fixtures.py), committed with this text): 56 sounds, drawn once from one seed. On each: F6, F10 (where there are two channels: also a channel that is
the other turned over stays that, bit for bit), nothing not finite, and the peak, reported. Four settings a sound, drawn by the same seed.

**States and slices.** The filter starts from rest at the first frame of the region and its ringing is cut at the last. A region from the middle of a wave gets the filter's own onset. That is in section 7 and is no fault.

## 13. Addendum 2 (31 December 2026, after Review 12, ruling 5): what the rule at 2^-100 does to very quiet sound

Nothing in the method changes; `tg.svf/1`, its bytes and its 24 recorded hashes stay. This says plainly what section 3 already defines.

- **A filter that is on is not transparent for very quiet sound.** Every result under 2^-100 (about -602 dBFS) in magnitude becomes exactly 0 (+0), and so does every state. A 32-bit float goes down to
  2^-126 as an ordinary number and to 2^-149 as a subnormal one. So a source may hold values, ordinary ones among them, that an active filter removes, at every cut-off and resonance.
- It is the filter's own rule, about the filter's own results. It is **not** the shaper's rule ([SPEC-TRANSIENT-1](SPEC-TRANSIENT-1.md), addendum 3), which leaves every tiny value of the source as it is. No text may say that
  all active stages keep the source's tiny values.
- The border: a result of exactly 2^-100 or more stays, with its sign; anything less is 0. Each channel is judged alone, so a loud right side does not save a quiet left one, and does not disturb it.
- **Bypass, and an edit without a filter, are exact:** every value of the source comes out bit for bit, tiny ones and -0 too.
- For 16- and 24-bit sources it is without effect on their values: their smallest step is 2^-15 and 2^-23. Resonance that dies away passes the border on its way to silence.
- Another behaviour would be another method (`tg.svf/2`), never a change of this one.

Tested in `test_d73_processing.cpp` (border from both sides, both signs, stereo, ordinary quiet floats, bypass) and `test_effects_tiny.cpp`.
