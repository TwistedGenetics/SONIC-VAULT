# Specification: filter `tg.svf/1` (package D, D1)

**Status: specified, for the independent reviewer. No product code exists or may be written before it is accepted** (Review 08, section 5).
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
