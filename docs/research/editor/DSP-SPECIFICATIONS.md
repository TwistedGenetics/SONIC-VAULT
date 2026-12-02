# Rendering DSP specifications (Stream C) — proposed for ChatGPT's review

Asked for by the independent reviewer ("Parallel Development Independent Review 01") through the lead,
2 December 2026. Each section gives the exact maths, what renderer 0.3.0 does today, and the test plan.
Status words: **implemented** (in the default render path, tested), **proposed** (implemented
behind `RenderOptions::enableProposedMethods`, refused in the default path until reviewed),
**specified** (written here, not implemented).

Notation: x is the input of a stage, y its output, n the frame index, c the channel, N the number of
frames, b the word length in bits. All arithmetic is IEEE-754 double unless stated; "round" is
round-half-to-even.

## 1. DC removal (stage 3) — proposed, `tg.dc-remove/1`

**Definition.** Per channel, over the region (after stage 2, before 3b and the reverse):
`y_c[n] = x_c[n] − m_c`, with `m_c = (1/N) Σ_{n=0}^{N−1} x_c[n]`, the sum taken in frame order.

**Why the mean and not a filter.** The schema's description says "high-pass at 5 Hz, zero-phase in
offline render". For samples (mostly seconds long) the mean removes exactly the constant offset and
leaves every non-zero frequency untouched; a 5 Hz high-pass changes the sub-bass envelope of long
kicks and needs edge handling (start-up transients of a forward-backward filter on a sample that starts
at full level). A drifting offset in long recordings is not removed by the mean; for that,
`tg.dc-highpass/1` (2nd-order Butterworth at 5 Hz, applied forward then backward, initial state from
the first frame's value) is **specified** as a separate method, not implemented. If the mean is
adopted, the schema's description needs the lead's change (lead-owned).

**Test plan (implemented).** Constant offset plus a sine: the output mean is below 1e-15 and the output
equals the sine to 1e-15; a channel without offset changes by less than 1e-17; silence stays exactly
zero; reverse after DC removal equals DC removal after reverse (the mean does not depend on order of
the frames to within 1e-16).

## 2. Channel modes and mid/side (stage 3b) — proposed, `tg.channels/1`

Input channels L, R (stereo) or X (mono). Scaling 1/2, so that M and S invert exactly
(`L = M + S`, `R = M − S`) and `|M|, |S| ≤ max(|L|, |R|)` never exceeds full scale.

| mode | input | output |
|---|---|---|
| `preserve` | any | unchanged |
| `mono_sum` | C channels | one channel `(1/C) Σ_c x_c` (for stereo `(L + R)/2`) |
| `left`, `right` | ≥ 2 | one channel, `L` or `R` |
| `swap` | 2 | `(R, L)` |
| `mid` | 2 | one channel `M = (L + R)/2` |
| `side` | 2 | one channel `S = (L − R)/2` |
| `mono_to_stereo` | 1 | `(X, X)`; refused for other inputs |

`invert_polarity[c] = true` multiplies output channel c by −1 after the mode. More entries than output
channels are refused.

**Alternative for review.** The orthonormal scaling `1/√2` keeps energy (`M² + S² = (L² + R²)/2`)
but lets `M` exceed full scale by 3 dB for correlated material. 1/2 is the common sample-editor and
mid/side-mixing convention; the reviewer should confirm.

**Test plan (implemented).** Float inputs make `(L ± R)/2` exact in double, so every mode is checked
bit for bit against the formulas; `M + S = L` and `M − S = R` exactly; mono-to-stereo of stereo input
and swap of mono input are refused; polarity flips sign exactly.

## 3. Clipping — implemented

- The render path (float64) never clips and never limits. Values above full scale pass through every
  stage.
- Integer output clips at word-length conversion to `[−2^(b−1), 2^(b−1) − 1]` and counts every clipped
  sample (`EncodeStats.clippedSamples`).
- Float output keeps values above 1.0 and counts them (`overSamples`).
- Every render reports its true peak before conversion (`RenderedAudio.truePeak`, `tg.truepeak/1`).
- Limiting or soft clipping happens only when the recipe has such a stage (stage 6 `soft_clip`, not
  implemented); there is no hidden limiter.

**Test plan.** Existing: +12 dB on a loud 16-bit source clips and counts (NumPy reference, exact
count); +6 dB float output keeps overs (count checked).

## 4. Normalisation (stage 10)

Applied after gain (stage 9), to all channels with one gain, so the stereo image is kept. Digital
silence (peak 0) is left unchanged. `target` is required (no hidden default).

- **peak — implemented.** `g = 10^(T/20) / max_{c,n} |y_c[n]|`, T in dBFS, T ≤ 0. At T = 0 the
  largest sample is ±1.0: −1.0 is representable in integer formats, +1.0 clips by one step
  (`2^(b−1) − 1`) and is counted. Proposal: the editor defaults to T = −0.3 dBFS (owner decision).
- **true_peak — implemented.** `g = 10^(T/20) / TP`, `TP = max_c tg.truepeak/1(y_c)`, T in dBTP. After
  normalisation the measured true peak equals the target to 1e-12. The reconstructed waveform can
  still exceed T by the 4× meter's sampling error, at most `−20 log10 cos(π f / 4 fs)` for a component
  at f (0.05 dB at fs/8, 0.38 dB at 0.75 × Nyquist).
- **loudness — specified, not implemented.** Integrated loudness L by ITU-R BS.1770-4 (K-weighting,
  400 ms blocks with 75 % overlap, absolute gate −70 LUFS, relative gate −10 LU). `g = 10^((T − L)/20)`.
  If `ceiling_dbtp` is set and the true peak after g exceeds it, g is reduced so the true peak equals
  the ceiling; the result is then quieter than T and the render reports it (never a limiter).
  Material shorter than one 400 ms block has no integrated loudness: proposal: refuse, and offer peak
  or true-peak instead. Test plan: BS.2217 style synthetic signals (a 997 Hz sine at −20 dBFS in both
  channels of a stereo file reads −23.0 LUFS ± 0.1), gating cases, the ceiling case, the short case.
  Determinism needs the K-weighting coefficients from DetMath, not libebur128 (which uses the C
  library).

## 5. Output quantisation — implemented

- Integer: `q = round(x · 2^(b−1) [+ d])`, clipped as in §3, two's complement, little-endian, b = 16, 24
  or 32. The scale 2^(b−1) is the inverse of the decoders' `q / 2^(b−1)`, so unchanged material
  round-trips exactly (tested for 16-bit).
- Float: IEEE float32, round to nearest even, from the double value. 64-bit float output is not
  offered.
- WAV: format tag 1 (PCM) or 3 (IEEE float, with `cbSize` 0 and a `fact` chunk); no other chunks.
  WAVE_FORMAT_EXTENSIBLE is not written (readers beyond dr_wav are untested; F's export work).

## 6. Resampling quality (repitch, later export SRC) — implemented, measurements partial

- **Library and settings.** r8brain-free-src 7.7, `CDSPResampler24`: linear phase, transition band
  2 % of the lower Nyquist (r8brain's `ReqTransBand = 2.0`), stop-band attenuation 180.15 dB
  (`ReqAtten`), `oneshot()` so the filter latency is removed (zero group delay in the result).
- **"Transparent" means here**, for the repitch stage: (a) passband flatness within ±0.01 dB from
  20 Hz to 0.9 × the lower Nyquist; (b) components that would land above the new Nyquist attenuated to
  below −100 dBFS (no audible alias); (c) frequency exact to the ratio within 0.1 cents; (d) no
  latency; (e) THD+N of a −1 dBFS 1 kHz tone below −100 dB. These are proposed targets in line with the
  DSP-Lab draft (D-16), not yet all measured.
- **Measured** (2 December 2026, Linux x86-64): frequency error below 0.04 cents in six cases
  (−24 to +19 semitones); level within 0.01 dB for those tones; a 15 kHz tone shifted +12 st
  (30 kHz at 44.1 kHz) is below −100 dBFS. Not yet measured: the full passband sweep, THD+N.
- **Test plan (to complete).** Swept tones 20 Hz–20 kHz at ratios −24…+24 st (level error at the
  output frequency), tones pushed above Nyquist (residual level), a 1 kHz tone (THD+N by notch), a
  click (latency and pre-ring), every measure against the analytic value.
- **Platform note.** r8brain designs its filters with the C library's `sin`, `cos` and `exp`; repitched
  renders are byte-identical per build and platform, and expected to differ in the last bits between
  C libraries (measured differences are printed by the golden-hash test).

## 7. Dither — implemented, `tg.tpdf/1`

- **When.** Only when the render settings say `ditherMode = "tpdf"`, and only for integer output;
  float output with dither is refused. The default is no dither. Proposal: the export dialog defaults
  to TPDF for 16-bit and none for 24-bit and float (owner decision).
- **Definition.** Before rounding, `d = u1 − u2` LSB, u1 and u2 uniform on [0, 1) from SplitMix64 (top
  53 bits × 2^−53), two draws per sample, in frame order with channels interleaved. Seed: the first
  8 bytes (big-endian) of SHA-256(`sv-dither/1\n` + source hash + `\n` + recipe hash + `\n` +
  settings hash + `\n`), so a dithered render is still a pure function of its key.
- **Properties (tested).** Error `q − x·2^(b−1)` has mean 0 and variance 1/4 LSB² (1/6 from the dither
  plus 1/12 from rounding) for any input; |error| ≤ 1.5 LSB; same key, same bytes.
- **Not offered.** Noise shaping.

## 8. Character versus defect (validation rule for vintage and Akai modes)

Transparent stages and character stages are validated by different rules (D-16):
- **Transparent stages** (resampling, fades, gain, normalisation, the transparent stretcher): aliasing,
  added noise, level or timing errors are defects, measured against analytic references and the
  targets above.
- **Character stages** (vintage sampler F-10, Classic Akai stretch F-11): their intended artefacts
  (aliasing, quantisation noise, grain repetition, the Akai's cycle crossfades) are written down per
  mode as named characteristics with the measurement that shows each (for Classic Akai: cycle length,
  crossfade shape and join positions from the golden outputs measured from recordings; for the
  vintage sampler: sample rate, bit depth and filter of each machine, described as
  "hardware-inspired" unless measured on hardware). A defect in a character mode is anything else:
  clicks at joins outside the cycle rule, wrong lengths, level jumps, non-determinism, crashes,
  denormals. Each character mode's validation document keeps the two lists apart.
