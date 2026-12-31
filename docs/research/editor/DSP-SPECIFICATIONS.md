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

**Review 02 (E-115):** explicit DC removal is region-mean subtraction, as defined above; it stays behind
the proposed-method gate until the numerical validation is reviewed. The high-pass is a separate method.
Its frequency and phase response, as specified (not implemented):
- `tg.dc-highpass/1`: a 2nd-order Butterworth high-pass at fc = 5 Hz (bilinear transform prewarped at
  fc), run forward and then backward. Its magnitude is the square of the single pass:
  `|H(f)|² = (f/fc)⁴ / (1 + (f/fc)⁴)`, so −6.02 dB at 5 Hz, −0.26 dB at 10 Hz, −0.017 dB at 20 Hz, and
  24 dB per octave below 5 Hz.
- Its phase is zero at every frequency (forward-backward). There is no group delay, but the impulse
  response is two-sided, so a sample that starts at full level gets a pre-ringing edge unless the edges
  are handled (initial state from the first frame's value, as above).
- It removes a drifting offset; the region mean does not. It also changes sub-bass below about 20 Hz.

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

**Convention (Review 02, E-115).** `tg.channels/1` uses the **amplitude-preserving** convention:
`M = (L + R)/2`, `S = (L − R)/2`, and the inverse `L = M + S`, `R = M − S`. A signal identical in both
channels keeps its amplitude in M, and `|M|, |S| ≤ max(|L|, |R|)`, so it never exceeds full scale. It
is **not energy-normalised**: `M² + S² = (L² + R²)/2`. The transform and its inverse are exact inverses
in real arithmetic. In double they reproduce L and R exactly whenever `L ± R` is exact, for example for
any 16-bit or 24-bit material, and otherwise within one rounding. The energy-normalised alternative is
`M = (L + R)/√2`, `S = (L − R)/√2`, with inverse `L = (M + S)/√2`, `R = (M − S)/√2`; it keeps
`M² + S² = L² + R²` but can exceed full scale by 3 dB.

**Alternative for review.** The orthonormal scaling `1/√2` keeps energy (`M² + S² = (L² + R²)/2`)
but lets `M` exceed full scale by 3 dB for correlated material. 1/2 is the common sample-editor and
mid/side-mixing convention; the reviewer should confirm.

**Test plan (implemented).** Float inputs make `(L ± R)/2` exact in double, so every mode is checked
bit for bit against the formulas; `M + S = L` and `M − S = R` exactly; mono-to-stereo of stereo input
and swap of mono input are refused; polarity flips sign exactly.

### 2.1 Validation for enabling `tg.channels/1` by default (15 December 2026; written before measuring)

The lead's item of 15 December (05:27; D-51 lists channel handling for Stream C). Stream F's export
shows mono as unavailable until this is done. **If every target below is met**, `tg.channels/1` is
enabled by default:
- in `render()`: stage 3b, channel modes and polarity;
- in `convert()`: C → 1 and 1 → 2.

No key changes, because keys do not depend on the options. The convention (amplitude-preserving, E-115)
and these measurements still wait for the independent reviewer. The definition above is unchanged.

**Targets.** Each is checked with default options, so no proposed methods are enabled.
- (Ca) **Formulas, bit for bit.** Every mode, checked on three sources: float32 sines, float32 noise and
  24-bit integer material. Through `renderAudio`, and through `FileRenderer::render` with its key equal
  to `keyFor()`'s. The output equals §2's formulas bit for bit. M + S = L and M − S = R exactly.
  `mono_to_stereo` gives two identical copies, and polarity flips the sign exactly.
- (Cb) **Levels, analytic.** L = A sin(ωt) and R = A sin(ωt + φ), with A = 0.5 and f = 1 kHz, at 44.1 and
  48 kHz, for φ = 0, π/3, π/2, 2π/3 and 5π/6. The amplitude of `mono_sum` and `mid` is A |cos(φ/2)|, and
  of `side` A |sin(φ/2)|, within 0.0001 dB by the four-parameter fit over the middle 80 %. Two exact
  cases: with R = −L, `mid` is exactly 0 everywhere; with R = L, `side` is exactly 0 and `mid` equals L
  exactly.
- (Cc) **Orthogonal tones.** L = A sin(2π · 440 t) and R = A sin(2π · 3000 t). `mono_sum` holds both tones
  at A/2 (−6.0206 dB re A) within 0.0001 dB.
- (Cd) **More than two channels.** For a four-channel source, `mono_sum` is (0 + x0 + x1 + x2 + x3) / 4,
  bit for bit. Four in-phase sines of equal amplitude keep their amplitude within 0.0001 dB.
- (Ce) **`convert()`.** Stereo → mono and mono → stereo, with and without a rate change:
  - without a rate change, the output equals the formulas bit for bit;
  - with a rate change, it equals r8brain's conversion of the formula's result, byte for byte;
  - (Cb)'s φ = π/3 case converted 44.1 → 48 kHz to mono has amplitude A cos(π/6) within 0.01 dB (§9's
    passband target);
  - `conversionKeyFor()` equals the conversion's key.
- (Cf) **Refusals.** A mode that does not fit the channel count gives `channel_mode_mismatch`, and
  polarity with more entries than output channels gives `polarity_mismatch`. Each has the same code and
  message from `render()` and `keyFor()`. `convert()` still refuses 2 → 3 and 3 → 2
  (`unsupported_settings`), and no longer refuses C → 1 or 1 → 2.
- (Cg) **Independent check.**
  - NumPy recomputes every mode from the dumped inputs, and the results are compared bit for bit with the
    dumped outputs.
  - SciPy (`curve_fit`, frequency free) re-measures the levels of (Cb) to (Cd) (`tools/check_channels.py`
    on `SV_CHANNELS_DUMP`).
- (Ch) **Nothing else changes.** The golden renders and keys stay identical, 17 of 17. The golden table's
  two channel cases, written with proposed methods enabled, render the same bytes with default options.

**Measured, 15 December 2026.** Run 1 was at b010a18b, with tg.channels/1 on by default: Linux x86-64, GCC
13.3, NumPy 2.5.3, SciPy 1.18.1. Job `c-ch-run1`: `sv_tests_editor "[channels]"` with `SV_CHANNELS_DUMP`,
then `tools/check_channels.py`.

| target | result | measured |
|---|---|---|
| (Ca) formulas | **not met as written** | Every mode, mono_to_stereo and polarity equal their formulas bit for bit on all three sources. The clause "M + S = L and M − S = R exactly" fails at **19 of 8,820 frames of the float32 sines**. It holds at every frame of the float32 noise and of the 24-bit material. keyFor() equals the render's key. |
| (Cb) levels | met | 28 levels within 1.6e-08 dB of \|cos(φ/2)\| and \|sin(φ/2)\|. With R = −L, `mid` is exactly 0. With R = L, `side` is exactly 0 and `mid` equals L. |
| (Cc) orthogonal tones | met | 440 Hz −6.020600 dB, 3 kHz −6.020600 dB (expected −6.020600 dB) |
| (Cd) four channels | met | the mean bit for bit; identical channels keep their amplitude (0 dB) |
| (Ce) convert() | met | Bit for bit without a rate change. Identical to r8brain's conversion of the formula with one. φ = π/3 to mono at 44.1 → 48 kHz: −1.249387 dB (expected −1.249387 dB). conversionKeyFor() equals the conversion's key. |
| (Cf) refusals | met | the same code and message from render() and keyFor(); 2 → 3 and 3 → 2 refused |
| (Cg) independent check | met | NumPy: 15 of 15 dumped cases identical bit for bit. SciPy: largest level difference 3.4e-06 dB. curve_fit gave one OptimizeWarning (covariance not estimated). Which fit gave it was not identified; the tool does not use the covariance. |
| (Ch) nothing else | met | 17 of 17 golden renders and keys identical. 18 of 18 keyFor() equal to the render's key. The two channel cases give the same bytes with default options. |

**Why (Ca) failed** (diagnostic job `c-recon`, `/tmp/c-params/recon.py`, on the run-1 dump):
- All 19 frames are n = 441k for k = 1 to 19. There, L is the double residue of 0.5 · sin(2π · 10k), stored
  as float32: −1.2e-15 to −1.2e-13. R is 0.4456.
- L + R then needs more than 53 bits, so it is not exact in double. Every failing frame is one where L + R
  or L − R is inexact (19 of 19), and no frame fails where both are exact (0).
- The largest error is 0.49 ulp of max(|L|, |R|): M + S − L is between −2.5e-17 and 2.7e-17, and
  M − S − R is 0.
- The noise and the 24-bit material have no inexact frame.

§2's own text states the property with its condition: exact "whenever L ± R is exact … and otherwise within
one rounding". The (Ca) target dropped that condition. No processing change can meet it either:
- M = fl(L + R) / 2 is already the correctly rounded value of (L + R) / 2;
- so "equal to the formula bit for bit" and "unconditionally exact reconstruction" cannot both hold at a
  frame where L ± R is inexact.

The statement in §2's test plan, "Float inputs make (L ± R)/2 exact in double", is true only when the two
channels' exponents are close enough; this run is the counterexample. §2 itself is not edited (this note
corrects it).

**Decision taken: held.** The lead's condition was "if it meets its targets", so tg.channels/1 is **not**
enabled by default.
- The gate is one constant, `sv::render::channelsByDefault = false` (Render.h, 3726b34a).
- The tests follow it through `validated()`. While held, they measure the method with proposed methods
  enabled (the bytes are the same, since no other proposed stage is used) and check that the default path
  refuses.
- Stream F's export keeps mono unavailable.

**Amendment proposed after measuring, for the lead and the reviewer** (not applied to the gate):
- New (Ca) reconstruction clause: "exact wherever L + R and L − R are exact in double, which includes all
  16- and 24-bit material; otherwise within 1 ulp of max(|L|, |R|)".
- The test now checks this form, with TwoSum deciding exactness. It requires no inexact frame in the
  24-bit source, and it prints, every run, how many frames fail the clause as written.
- Both results stand: as written, 19 of 8,820 frames fail; amended, 0 fail and the largest error is
  0.49 ulp.
- If the lead accepts, enabling is the single constant set to true. Run 1 measured that state.
- Superseding E-110's "until the independent review" needs a dated register row from the lead.

**Run 2: the held state at 9320fe62** (code of 3726b34a). Job `c-batch2`, same environment, 06:30 UTC.
- (Ca) as amended: met. The formulas and polarity are bit for bit at every check of all three sources. At
  the 19 frames of the sines where L ± R is inexact, reconstruction is within 0.49 ulp; the noise and the
  24-bit material have none. (Ca) as written still fails at 19 frames; the test prints this every run.
- With proposed methods enabled, (Cb) to (Cg) gave the same values as run 1.
- (Cg): NumPy 15 of 15 bit for bit; SciPy 3.4e-06 dB.
- With default options, the default path refuses: `unsupported_stage` from render(), `unsupported_settings`
  from checkConversion().
- (Ch): 18 of 18 golden renders and keys identical, including the new vintage case. 18 of 18 keyFor() and
  conversionKeyFor() equal the render's key.
- The whole editor Catch2 suite: 113 of 114 cases pass. The only failure is the S-5 harness, which is
  intended.

**The SciPy warning in (Cg), identified (22 December; `check_channels.py` at d5599dd4, job `c-batch3`).**
The tool now catches SciPy's warnings and names the fit that raised each. There are three, all
`OptimizeWarning: Covariance of the parameters could not be estimated`:
- `cb-44100-1047` (44.1 kHz, φ = π/3), output `mono_sum`;
- `cb-44100-1047`, output `mid`;
- `cb-44100-2094` (44.1 kHz, φ = 2π/3), output `side`.

Run 1 showed one because Python prints a repeated warning from the same line once.
- **Is the result used?** The fitted amplitude of those three fits is used: they are three of the levels
  in (Cg). The thing the warning is about, the covariance (`curve_fit`'s second return value), is not
  used by the tool.
- The three fits' residual is 4.99e-09 RMS on a signal of peak 0.433, and their levels are −1.249387 dB
  against the analytic −1.249387 dB. The largest level difference over all fits stays 3.4e-06 dB.
- Why SciPy could not estimate the covariance for these three and not the others was **not determined**.
  - **Determined later the same day** (S5-EVALUATION-PLAN §11.1 (K), `tools/diag_curve_fit_cov.py`, job
    `c-batch5` at d4b29b0a). The fitted DC term is about 1e-16, so MINPACK's forward-difference step for it
    (about 1e-24) changes no model value at these two phases at 44.1 kHz. That Jacobian column is exactly
    zero, so `leastsq` returns no covariance. All three warning fits show this and none of the 35 quiet
    fits does; with the analytic Jacobian none warns. The amplitudes are unaffected.
- The C++ projection in `test_channels.cpp` measures the same levels without SciPy (within 1.6e-08 dB).

**CI at 3726b34a** (PR run 49480464423 and stream checks 49480459192, 15 December):
- Linux x64 with sanitizers: 285 of 286 pass. macOS arm64: 293 of 294. macOS ThreadSanitizer: 290 of 291.
  Stream checks: 285 of 286. In each, the only failure is the S-5 harness (intended).
- **Windows x64: the suite did not run (ERROR, no result).** The build stopped in `sv_s5_pghi` (MSVC C2589:
  the `max` macro of `<windows.h>`, included by r8brain). Only the golden print step ran there (18 of 18).
  Fixed in 2043c3a9 by defining `NOMINMAX` for that target on Windows.

**CI at 2043c3a9** (PR run 50930092256, 22 December): Windows x64 277 of 278, Linux x64 with sanitizers 285
of 286, macOS arm64 293 of 294, macOS ThreadSanitizer 290 of 291. In each, the only failure is the S-5
harness (intended). The GUI build and screenshot job passed.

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
  (`2^(b−1) − 1`) and is counted. The editor defaults to T = −0.3 dBFS (Review 02, E-115; `EditSession::normaliseToDefaultPeak`), stored explicitly in the recipe.
- **true_peak — implemented.** `g = 10^(T/20) / TP`, `TP = max_c tg.truepeak/1(y_c)`, T in dBTP. After
  normalisation the measured true peak equals the target to 1e-12. The reconstructed waveform can
  still exceed T by the 4× meter's sampling error, at most `−20 log10 cos(π f / 4 fs)` for a component
  at f (0.05 dB at fs/8, 0.38 dB at 0.75 × Nyquist).
- **true peak against an independent high-accuracy reference (Review 02, E-115).**
  - **Reference:** `tests/streams/editor/tools/check_truepeak.py`, written separately from
    `sv_dsp/TruePeak.cpp`. It is the ideal band-limited reconstruction of the signal taken as zero
    outside its samples: FFT zero-padding by 64, a margin of at least 8,192 zeros on each side, and
    parabolic refinement.
  - **Signals:** written by `sv_tests_editor "true peak: EBU*"` with `SV_TP_DUMP=<dir>`; 48 kHz, one
    channel. Values below are in dB against the reference; negative means the meter under-reads.

  | Signal | Reference (dBTP) | tg.truepeak/1 | libebur128 | sample peak |
  |---|---|---|---|---|
  | EBU 3341 test 15: fs/4, 0.5 FS (abrupt ends) | −5.933 | +0.019 | +0.016 | −3.098 |
  | fs/4, 0.5 FS, other phase | −5.808 | −0.039 | −0.100 | −0.901 |
  | EBU 3341 test 17: fs/6 | −6.012 | −0.009 | −0.009 | −0.009 |
  | EBU 3341 test 18: fs/8 | −5.960 | +0.007 | +0.017 | −0.748 |
  | EBU 3341 test 19: fs/4, 1.41 FS | +3.072 | +0.019 | +0.016 | −3.098 |
  | tone 0.40 / 0.45 / 0.48 / 0.49 fs | −6.02 | 0.000 / −0.108 / 0.000 / −0.010 | the same | the same |
  | single impulse | −6.021 | 0.000 | 0.000 | 0.000 |
  | two equal adjacent samples | −3.922 | −0.056 | −0.149 | −2.098 |
  | two opposite adjacent samples | −5.255 | −0.163 | −0.276 | −0.766 |
  | step | −4.873 | −0.066 | −0.115 | −1.147 |
  | Gaussian noise σ 0.2 (the 0.29 dB case) | −0.919 | **−0.221** | **−0.509** | −0.538 |
  | Gaussian noise σ 0.2, another seed | −0.892 | −0.256 | −0.263 | −0.263 |

  - **EBU 3341 tests 15–19:** tg.truepeak/1 is within their tolerance (+0.2/−0.4 dB of −6.0 and
    +3.0 dBTP); the test checks this.
  - **Over-reads:** at most +0.019 dB, on the fs/4 tones with abrupt ends.
  - **Under-reads:** both meters under-read impulse pairs, steps and noise. This is the 4× limitation:
    the peak falls between the 4× points, and both interpolators roll off near Nyquist.
  - **Cause of the 0.29 dB disagreement with libebur128 (found).** The noise case reproduces it
    (−1.141 against −1.428 dBTP), and the reference shows **libebur128 is the further from the truth**:
    it under-reads by 0.51 dB, tg.truepeak/1 by 0.22 dB. libebur128 interpolates with a 49-tap
    Hann-windowed sinc (12 taps per phase, `interp_create(49, 4)`). Its passband falls to −0.45 dB at
    0.40 fs and −2.18 dB at 0.45 fs. tg.truepeak/1's 97-tap Kaiser (β 8) is −0.006 dB at 0.40 fs and
    −0.80 dB at 0.45 fs (both computed from the filter definitions in Python). White noise carries as
    much energy near Nyquist as anywhere, and its inter-sample overshoots come from that band, which
    libebur128 attenuates more.
  - **No threshold was changed.** The earlier test's 0.5 dB agreement bound against libebur128 on noise
    stays.

- **loudness — proposed, `tg.loudness/1`** (definition written before the implementation, seventh
  increment; until then "specified, not implemented"). Behind `RenderOptions::enableProposedMethods`
  until the reviewer accepts it, like the other proposed methods.
  - **Integrated loudness L** by ITU-R BS.1770-4, for one or two output channels (channel weights
    G = 1; more channels need loudspeaker positions and are refused, `unsupported_stage`).
  - **K-weighting:** two biquads per channel, applied in order, each as Direct Form I,
    `y[n] = b0 x[n] + b1 x[n−1] + b2 x[n−2] − a1 y[n−1] − a2 y[n−2]` evaluated left to right in double,
    zero initial state. Coefficients at the render's rate fs from the analog-prototype parameters used
    by libebur128 (MIT, already in the third-party register; numbers only, no code taken), with
    `K = tan(π f0 / fs)`:
    - stage 1, high shelf: f0 = 1681.974450955533 Hz, G = 3.999843853973347 dB, Q = 0.7071752369554196,
      `Vh = 10^(G/20)`, `Vb = Vh^0.4996667741545416`, `a0 = 1 + K/Q + K²`,
      `b0 = (Vh + Vb K/Q + K²)/a0`, `b1 = 2(K² − Vh)/a0`, `b2 = (Vh − Vb K/Q + K²)/a0`,
      `a1 = 2(K² − 1)/a0`, `a2 = (1 − K/Q + K²)/a0`;
    - stage 2, high pass: f0 = 38.13547087602444 Hz, Q = 0.5003270373238773, `b = (1, −2, 1)`,
      `a1 = 2(K² − 1)/(1 + K/Q + K²)`, `a2 = (1 − K/Q + K²)/(1 + K/Q + K²)`.
    At 48 kHz these give BS.1770-4's published coefficients (stage 1: 1.53512485958697,
    −2.69169618940638, 1.19839281085285, −1.69065929318241, 0.73248077421585; stage 2: −1.99004745483398,
    0.99007225036621) within 10⁻¹⁵ (checked in Python before writing this). In the renderer `tan`, `exp`
    and `log` come from DetMath, so the coefficients and L are bit-identical on every platform.
  - **Blocks:** length `round(0.4 fs)` frames, hop `round(0.1 fs)` (75 % overlap), every block that lies
    wholly inside the signal, from frame 0. Per block j and channel c, `z = mean of y²`;
    `l_j = −0.691 + 10 log10(Σ_c z_{j,c})`.
  - **Gates:** absolute Γa = −70 LKFS (keep `l_j > Γa`); relative
    `Γr = −0.691 + 10 log10(Σ_c mean_{kept} z_{j,c}) − 10` (keep `l_j > Γr` among those);
    `L = −0.691 + 10 log10(Σ_c mean_{gated} z_{j,c})`.
  - **Gain:** `g = 10^((T − L)/20)`, one gain for all channels, after stage 9. If `ceiling_dbtp` C is
    set and `g · TP > 10^(C/20)` (TP = `tg.truepeak/1` of the signal before the gain; the meter is
    linear), then `g = 10^(C/20) / TP`: the true peak equals the ceiling and the result is quieter than T;
    the render reports it. Never a limiter.
  - **No loudness:** when no block passes the absolute gate (digital silence, or everything below
    −70 LKFS) the signal is left unchanged (g = 1) and reported, as peak normalisation leaves silence.
  - **Too short:** an output shorter than one block is refused before rendering, `loudness_too_short`
    (the output length is known from the recipe, so `keyFor()` raises it too); offer peak or true peak.
  - **Reported:** L before the gain, the gain, and whether the ceiling applied.
  - **Targets and checks (written before measuring):**
    - (La) the 48 kHz coefficients equal the published ones within 10⁻¹²;
    - (Lb) EBU Tech 3341 minimum-requirement signals 1–5 (stereo 1 kHz sines: −23 dBFS 20 s;
      −33 dBFS 20 s; −36/−23/−36 dBFS for 10/60/10 s; −72/−36/−23/−36/−72 dBFS for 10/10/60/10/10 s;
      −26/−20/−26 dBFS for 20/20.1/20 s), generated at 48 and 44.1 kHz: L = −23.0, −33.0, −23.0, −23.0,
      −23.0 LUFS within ±0.1 LU, by the renderer's meter and by an independent NumPy meter
      (`tools/check_loudness.py`, SciPy `lfilter` and NumPy gating written from BS.1770-4);
    - (Lc) a 997 Hz sine at 0 dBFS in one channel (mono, and the left channel of stereo) reads
      −3.01 LKFS within ±0.01 (BS.1770's calibration);
    - (Ld) the renderer's meter and the NumPy meter agree within 10⁻⁶ LU on those signals and on noise and
      tone material at 44.1, 48 and 96 kHz;
    - (Le) after loudness normalisation to T the NumPy meter reads T within 10⁻⁶ LU (no ceiling);
    - (Lf) with the ceiling active the true peak equals the ceiling within 10⁻¹², L < T, and it is reported;
    - (Lg) too short: `loudness_too_short` from `render()` and `keyFor()` alike; (Lh) silence unchanged;
    - golden: one loudness case (proposed) added; libebur128 (the product's analysis meter) is compared
      for information only, never as the reference.
  - **Implemented** (seventh increment): `sv::dsp::integratedLoudness` and `kWeighting`
    (`sv_dsp/Loudness.h`, DetMath only; `det::tan` added, within 3 ulp of the C library on [0, 1.2]),
    and stage 10's loudness branch, behind proposed methods.
  - **Measured** (2 December 2026, Linux x86-64, GCC 13.3; `sv_tests_editor "[loudness]"`,
    `tests/streams/editor/test_loudness.cpp`). All targets met; no tolerance was changed.

    | Target | Result |
    |---|---|
    | (La) 48 kHz coefficients | within **8.9 × 10⁻¹⁶** of BS.1770-4's published values |
    | (Lb) EBU Tech 3341 tests 1–5, 48 kHz | **−22.993, −32.993, −23.014, −23.014, −22.979 LUFS** (all within ±0.1) |
    | (Lb) the same at 44.1 kHz | **−22.991, −32.991, −23.011, −23.011, −22.976 LUFS** |
    | (Lc) 997 Hz 0 dBFS in one channel | **−3.0103 LKFS** at 48 kHz, −3.0075 at 44.1 kHz, mono and left of stereo alike |
    | (Ld) renderer's meter against NumPy | within **1.3 × 10⁻¹¹ LU** on 11 signals (calibration, EBU 1 and 5, noise and tones at 44.1/48/96 kHz, the normalised outputs) |
    | (Le) normalised to −23 LUFS | NumPy reads **−23.000000000000** (within 10⁻¹³) |
    | (Lf) target −6 LUFS with ceiling −1 dBTP | true peak equals the ceiling within 10⁻¹²; L = −14.22 LUFS < T; reported; a ceiling that does not bind changes nothing |
    | (Lg) refusals | `loudness_too_short` at 19,199 frames (48 kHz), accepted at 19,200; `unsupported_stage` in the default path; `normalise_target_missing`; `keyFor()` and `render()` give the same code and message |
    | (Lh) silence | unchanged (gain 1, no loudness) |

    The independent NumPy meter (`tools/check_loudness.py`, NumPy 2.5.3, SciPy 1.18.1) first passes its own
    checks against the published material (coefficients within 8.9 × 10⁻¹⁶; the calibration; EBU 3341
    tests 1–5 at both rates, the same values as above to four decimals). libebur128 (the product's
    analysis meter, printed for information only) reads the same values to the printed precision. One
    golden case was added: loudness −20 LUFS with a −1 dBTP ceiling (proposed), recorded on Linux.
  - **Correction.** The earlier test plan here said "a 997 Hz sine at −20 dBFS in both channels reads
    −23.0 LUFS"; by BS.1770's definition such a sine reads −20.0 LUFS (each channel's mean square is half
    the squared peak, and the two channels add 3 dB). EBU Tech 3341 test 1 is the correct form: −23 dBFS
    in both channels reads −23.0 LUFS.

## 5. Output quantisation — implemented

- Integer: `q = round(x · 2^(b−1) [+ d])`, clipped as in §3, two's complement, little-endian, b = 16, 24
  or 32. The scale 2^(b−1) is the inverse of the decoders' `q / 2^(b−1)`, so unchanged material
  round-trips exactly (tested for 16-bit).
- Float: IEEE float32, round to nearest even, from the double value. 64-bit float output is not
  offered.
- WAV: format tag 1 (PCM) or 3 (IEEE float, with `cbSize` 0 and a `fact` chunk); no other chunks.
  WAVE_FORMAT_EXTENSIBLE is not written (readers beyond dr_wav are untested; F's export work).

## 6. Resampling quality (repitch, later export SRC) — implemented and measured

- **Library and settings.** r8brain-free-src 7.7, `CDSPResampler24`: linear phase, transition band
  2 % of the lower Nyquist (r8brain's `ReqTransBand = 2.0`), stop-band attenuation 180.15 dB
  (`ReqAtten`), `oneshot()` so the filter latency is removed (zero group delay in the result).
- **"Transparent" means here**, for the repitch stage: (a) passband flatness within ±0.01 dB from
  20 Hz to 0.9 × the lower Nyquist; (b) components that would land above the new Nyquist attenuated to
  below −100 dBFS (no audible alias); (c) frequency exact to the ratio within 0.1 cents; (d) no
  latency; (e) THD+N of a −1 dBFS 1 kHz tone below −100 dB. These are proposed targets in line with the
  DSP-Lab draft (D-16), not yet all measured.
- **Measured** (2 December 2026, Linux x86-64, GCC 13.3; `sv_tests_editor "[resampling]"`,
  `tests/streams/editor/test_resampling.cpp`), through the repitch stage itself (`renderAudio`), at
  44.1 kHz, for 11 transpositions: −24, −12, −7, −1 st, −37 ct, +12 ct, +1, +7, +12, +19 st −50 ct, +24 st.
  The checks are the targets (a)–(e) above, written before these measurements; no tolerance was
  changed after seeing a result.

  | Target | Method | Result |
  |---|---|---|
  | (a) passband ±0.01 dB, 20 Hz – 0.9 × lower Nyquist | 24 log-spaced tones per transposition (264 in all), amplitude 0.5, IEEE 1057 four-parameter sine fit over the middle 80 % | worst level error **1.0 × 10⁻⁷ dB** (at 19,845 Hz input, pitching down) |
  | (b) content above the new Nyquist below −100 dB | tones landing at 1.05, 1.25, 1.5 and 1.9 × Nyquist after pitching up (14 cases), RMS of the output | worst **−155.5 dB** re the input tone |
  | (c) frequency within 0.1 cents | the fitted frequency against f × ratio | worst **6.6 × 10⁻⁹ cents** |
  | (d) no latency | an impulse at frame 20,000; output peak by parabolic interpolation against 20,000 / ratio | worst **0.10 sample** (the parabolic estimate's own error, see the SciPy check) |
  | (e) THD+N of a −1 dBFS 1 kHz tone below −100 dB | four-parameter fit; residual RMS against the fitted tone's RMS, full band | **−153.0 dB** (pitching down) to **−158.7 dB** (+24 st); 100 Hz and 5 kHz the same within 0.4 dB |

  **The THD+N result is the analysis floor, not r8brain's distortion.** The same fit on the
  unprocessed float32 source reads −152.97 dB (the float32 quantisation of the test tone). Pitching
  down shows exactly this floor, so r8brain adds nothing measurable above it. Pitching up reads lower
  because the low-pass also removes the quantisation noise above the new Nyquist. A float64 source
  would be needed to see r8brain's own distortion; it is below −150 dB whatever it is.

  **Independent check with NumPy and SciPy** (`tests/streams/editor/tools/check_resampling.py`, NumPy
  2.5.3, SciPy 1.18.1). It reads the raw float64 outputs the test writes with `SV_RESAMPLE_DUMP=<dir>`
  and measures them by other methods: a Levenberg–Marquardt sine fit (`scipy.optimize.curve_fit`)
  started from an interpolated FFT peak, and impulse positions from 256× FFT upsampling
  (`scipy.signal.resample`). THD+N agrees with the C++ fit within 0.01 dB in all 11 cases (floor
  −152.96 dB); fitted frequencies are within 5 × 10⁻¹² cents; impulse peaks are within **0.002
  sample** of 20,000 / ratio, at that method's resolution of 1/256 sample. So the latency is zero to
  measurement precision; the 0.10 sample of the C++ test is its parabolic estimate.

  Not measured at that point: rates other than 44.1 kHz, the transition band itself, group delay across
  frequency (linear phase is r8brain's design, not checked here).

- **Further targets, written before measuring** (fourth increment, committed before the test that
  measures them). From r8brain's own documentation of the settings used (README, "Notes": the transition
  band is the spectral space between the filter's −3 dB point and Nyquist, 2 % here; "transition
  frequency range spans 175 % of the specified transition band, which means that for 2 % transition
  band, frequency response below 0.965 × Nyquist is linear"), with "lower Nyquist" as in (a):
  - (f) **Other rates:** targets (a)–(e) hold at 48 kHz and 96 kHz as at 44.1 kHz.
  - (g) **Flat to the transition band:** level within ±0.01 dB up to 0.965 × the lower Nyquist.
  - (h) **The −3 dB point** between 0.975 and 0.985 × the lower Nyquist (documented: 0.98).
  - (i) **Stop band from the Nyquist frequency:** a tone landing at 1.0, 1.005, 1.01 or 1.02 × the new
    Nyquist after pitching up is at least 100 dB below the input tone.
  The same methods as above (four-parameter fit; RMS residual), at 44.1, 48 and 96 kHz, and the same
  independent SciPy re-measurement of the dumped outputs.

- **Measured against (f)–(i)** (2 December 2026, Linux x86-64, GCC 13.3; `sv_tests_editor
  "[resampling]"`, four test cases, 38 s). All targets are met, and none was changed after measuring.

  | Target | Rates | Result |
  |---|---|---|
  | (a) passband ±0.01 dB to 0.9 × | 44.1, 48, 96 kHz; 11 transpositions; 792 tones | worst **1.0 × 10⁻⁷ dB** |
  | (b) above Nyquist (1.05–1.9 ×) | all three | worst **−155.5 dB** |
  | (c) frequency | all three | worst **6.6 × 10⁻⁹ cents** |
  | (d) latency | all three | C++ parabolic estimate within 0.10 sample; SciPy within **0.0019 sample** |
  | (e) THD+N, −1 dBFS 1 kHz | all three | **−152.4 to −177.9 dB**: the analysis floor (below) |
  | (g) flat to 0.965 × | 44.1, 48, 96 kHz; 7 transpositions | worst **5.1 × 10⁻⁷ dB** |
  | (h) −3 dB point 0.975–0.985 × | all three | **0.97997 ×** for every rate and transposition |
  | (i) ≥ 100 dB down at 1.0–1.02 × the new Nyquist | all three, pitching up | worst **−154.0 dB** (−235 dB at an exact octave) |

  **The transition band** is the same at every rate and transposition relative to the lower Nyquist
  (r8brain designs the filter in normalised frequency): −0.31 dB at 0.975 ×, −3.02 dB at 0.98 ×,
  −12.2 dB at 0.985 ×, −32.3 dB at 0.99 ×, −70.0 dB at 0.995 ×; flat within 5 × 10⁻⁷ dB below 0.965 ×,
  as r8brain documents.

  **THD+N is still the float32 floor.** The analysis floor (the fit on the unprocessed float32 tone) is
  −152.97 dB at 44.1 kHz, −156.66 dB at 48 kHz and −152.42 dB at 96 kHz; the processed tones read at or
  below it. At 48 kHz the 1 kHz tone repeats exactly every 48 samples, so its float32 quantisation error
  is periodic and lies in the tone's harmonics; pitching up removes the harmonics above the new
  Nyquist, so those cases read lower still (−177.9 dB at +24 st). None of these numbers is r8brain's own distortion,
  which stays below them.

  **Independent check** (`check_resampling.py`, NumPy 2.5.3, SciPy 1.18.1, 233 dumped outputs, 106 MB):
  levels (the transition band) within 9 × 10⁻⁹ dB of the C++ values; residuals within 6 × 10⁻¹⁴ dB;
  THD+N within 8 × 10⁻⁶ dB; impulse offsets −0.0019 to +0.0019 sample.

  Still not measured then: group delay across frequency (measured below, (j)–(l)).
- **Group delay, targets written before measuring** (sixth increment, committed before the test that
  measures them). Basis: `CDSPResampler24` designs every stage with `fprLinearPhase` (r8brain's
  `CDSPResampler24` constructor), so the delay is the same at every frequency, and r8brain removes it
  (whole and fractional parts, `getLatencyFrac`), so the remaining delay should be zero at every
  frequency; the impulse measurement (d) already put it within 0.002 sample. "Lower Nyquist" as in (a).
  - (j) **Phase delay:** every tone from 20 Hz to 0.9 × the lower Nyquist comes out within
    ±0.01 output sample of its ideal time.
  - (k) **Group delay:** between adjacent tones of that set, the group delay is within ±0.01 output
    sample of zero (so the delay is flat across the passband: linear phase with the latency removed).
  - (l) **Into the transition band:** tones at 0.92, 0.94, 0.96 and 0.975 × the lower Nyquist also come
    out within ±0.01 output sample of their ideal time (a linear-phase filter delays its transition
    band like its passband).
  **Method.** The same 1 s float32 tones as (a), `0.5 sin(2π f n / fs)` (phase 0 at n = 0): the 24
  log-spaced frequencies of (a) plus the four of (l), at 44.1, 48 and 96 kHz, for the 11 transpositions
  of (a). The output of the repitch stage is fitted with the four-parameter fit over its middle 80 %;
  the fitted tone's phase at the window centre `m_c` is compared with the ideal phase
  `2π f ρ m_c / fs` (output sample m is input time `m ρ`, ρ the renderer's pitch ratio). Phase delay
  `τ_p = (ideal − fitted phase, wrapped to ±π) / (2π f ρ / fs)` output samples, positive when late.
  Group delay between adjacent tones i, i+1: `τ_g = (ω₂ τ₂ − ω₁ τ₁) / (ω₂ − ω₁)` with ω the output
  angular frequencies (the slope of phase against frequency). The wrap is unambiguous while |τ_p| stays
  below half a period of the highest tone (more than 1 sample), which (d) already establishes.
  Independent re-measurement with SciPy (`check_resampling.py`, kind `delay`): the phase from
  `curve_fit` of the dumped outputs, and the group delay from those phases.
- **Group delay, measured** (2 December 2026, Linux x86-64, GCC 13.3; `sv_tests_editor "[delay]"`,
  test "resampling: phase and group delay across frequency ... (DSP-SPECIFICATIONS 6j 6k 6l)"): 924
  tones (28 per transposition, 11 transpositions, 3 rates). All three targets are met; no tolerance was
  changed.

  | Target | Result (worst over all rates and transpositions) |
  |---|---|
  | (j) phase delay, 20 Hz – 0.9 × lower Nyquist, within ±0.01 sample | **1.3 × 10⁻⁷ output sample** (96 kHz, −24 st, 39 Hz input) |
  | (k) group delay between adjacent tones within ±0.01 sample | **5.0 × 10⁻⁷ output sample** (96 kHz, −24 st, lowest pair) |
  | (l) phase delay at 0.92 – 0.975 × within ±0.01 sample | **2.0 × 10⁻¹⁰ output sample** |

  The delay is zero to measurement precision at every frequency, up into the transition band: the
  repitch stage is linear phase with its latency removed, as r8brain documents. The largest values
  are at the lowest tones because the delay is the phase divided by the angular frequency: in phase
  terms every tone in the SciPy subset is within **4 × 10⁻¹⁰ rad** of its ideal phase. (For scale, the
  same fit on an unprocessed float32 tone reads 1 × 10⁻¹⁰ sample at 27 Hz, 44.1 kHz, and 1.7 × 10⁻⁸
  sample at 39 Hz, 96 kHz.)

  **Independent check** (`check_resampling.py`, NumPy 2.5.3, SciPy 1.18.1; every tone of −7 st,
  −37 ct and +19 st −50 ct at the three rates, 252 outputs, 116 MB): SciPy's phase delays agree with the
  C++ values within **2.7 × 10⁻⁹ sample**; the group delays computed from SciPy's phases reach at most
  1.9 × 10⁻⁷ sample and agree with the C++ ones within 9.6 × 10⁻⁹ sample.
- **Platform note.** r8brain designs its filters with the C library's `sin`, `cos` and `exp`, so
  repitched renders could differ in the last bits between C libraries. Measured: they do not, on
  linux-x86_64, macos-arm64 and windows-x86_64 (golden-hash test, PR #5 run 46805947452); the golden
  test now fails on any difference, which would then be investigated.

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
- **Default policy (Review 02, E-115).** TPDF only when reducing to integer PCM, with the user's choice
  in the export settings. A conversion whose material is already exact at the target word length is a
  bit-perfect copy and gets no dither by default: callers check `exactAtWordLength()`. The renderer
  itself applies exactly the dither in its settings, so no existing key's bytes change. Making the
  renderer skip dither on its own would change existing keys' bytes and need renderer 0.4.0, which is a
  question for the lead.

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

## 9. Export conversion in `convert()`: sample rate and channels — implemented and measured (seventh increment)

Asked for by the lead for Stream F's convert targets (C4 `convert()`, a conversion-only render of an
original). Written and committed **before** the implementation and before any measurement; the
targets below are not changed after seeing a result without saying so.

**Order of operations.** Read the whole source (float32 → float64), then (1) channel conversion, then
(2) sample-rate conversion, then (3) word length and dither exactly as now (§5, §7). Each step is
skipped when the target equals the source, so a conversion that changes neither rate nor channels is
byte-for-byte what `convert()` wrote before.

**(1) Channels**, with the proposed `tg.channels/1` rules of §2:
- C → 1 (C ≥ 2): `mono_sum`, one channel `(1/C) Σ_c x_c` (for stereo `(L + R)/2`), in double.
- 1 → 2: `mono_to_stereo`, `(X, X)`.
- Every other change (for example 2 → 4, 6 → 2, 1 → 3) is **refused**.
- Gate: `tg.channels/1` is still proposed (§2, the 1/2 scaling awaits the reviewer), so a channel
  change is **refused in the default path** (`unsupported_settings`) and done only when the renderer
  is built with `RenderOptions::enableProposedMethods` **and** the target names a channel count
  (`RenderSettings::channels` ≠ 0 and ≠ the source's). `channels = 0` never converts. (The contract's
  `RenderSettings` has no per-call opt-in field; one would need a contract change, the lead's call.)

**(2) Sample rate**, r8brain-free-src 7.7 `CDSPResampler24 (source rate, target rate, …)`,
`oneshot()`, the same filter settings as the repitch stage (§6: linear phase, 2 % transition band of
the lower Nyquist, 180.15 dB stop band, latency removed).
- Rates: source and target must both be one of the export rates **44.1, 48 and 96 kHz** (whole Hz).
  The six directed pairs between them are converted; a rate outside that set, or a non-integer rate,
  is **refused** when a conversion is needed (until it is measured like these).
  Since §9.1 (14 December 2026), the source may also be any whole-Hz rate from 8 to 192 kHz; the
  target is still an export rate.
- Length: `N_out = round-half-even(N × target / source)`, computed exactly in integers.
- Time: output frame m stands for input time `m × source / target` (frames); frame 0 is time 0. The
  source is taken as silent outside its frames, so the filter's ringing at an abrupt start or end is
  part of the output.
- The channels are converted independently with identical filters; after a 1 → 2 change the two
  channels are identical.

**(3) Word length and dither:** unchanged (§5, §7). The TPDF seed comes from the conversion key, so a
dithered conversion is still a pure function of its key.

**Key.** `settingsHash` already covers the resolved `sampleRate` and `channels`; `conversionKeyFor()`
must give exactly the key `convert()` gives, with the same refusals in the same order (source
format, then settings). Renderer version: stays **0.3.0**. No existing key changes its output (every
conversion that used to succeed is unchanged; the new ones used to be refused, so their keys never
had an output). Any later change to the conversion (resampler settings, `tg.channels/1`) needs a new
renderer version.

**Refused** (`unsupported_settings`, before any frame is read):
- a rate change involving a rate other than 44.1, 48 or 96 kHz, or a non-integer rate (since §9.1: a
  target other than those, or a source outside 8 to 192 kHz);
- a channel change other than C → 1 and 1 → 2;
- any channel change while proposed methods are off;
- as now: bit depths other than 16/24/32 integer and 32 float, dither other than none/TPDF, dither on
  float output, formats other than WAV.
- `render()` (a recipe render) still refuses any rate or channel change: export conversion is
  `convert()` only in this increment.

**Quality targets** (the §6 targets applied to each of the six directed pairs; "lower Nyquist" is half
the lower of the two rates):
- (Xa) passband flat within ±0.01 dB from 20 Hz to 0.9 × the lower Nyquist;
- (Xb) **downsampling** (48 → 44.1, 96 → 44.1, 96 → 48): a tone at 1.0, 1.02, 1.05, 1.25, 1.5 or 1.9
  × the output Nyquist (those below 0.95 × the input Nyquist) comes out at least 100 dB below the input
  tone (output RMS over the middle 80 %);
- (Xc) **upsampling** (44.1 → 48, 44.1 → 96, 48 → 96): no images: for tones at 0.9 and 0.97 × the
  input Nyquist, the residual after the four-parameter fit (images, distortion and noise together) is
  at least 100 dB below the tone;
- (Xd) frequency within 0.1 cents of the input frequency;
- (Xe) no latency: an impulse at input frame 20,000 peaks within 0.5 output sample of
  `20,000 × target / source`;
- (Xf) THD+N of a −1 dBFS 1 kHz tone below −100 dB;
- (Xg) phase delay within ±0.01 output sample, 20 Hz to 0.9 × the lower Nyquist;
- (Xh) flat within ±0.01 dB up to 0.965 × the lower Nyquist, and the −3 dB point between 0.975 and
  0.985 × (as §6 (g), (h));
- (Xi) silence in, silence out: every output sample of an all-zero source is 0;
- (Xj) length exactly `N_out` above, for every pair, for N = 1, 2, 147, 160, 44,100 and 48,000 + 7.
- Channels: `mono_sum` and `mono_to_stereo` bit for bit against the formulas (16-bit integer sources,
  where `(L + R)/2` is exact in float32), alone and before a rate change (the converted channel then
  equals the same rate change of a source that already holds it, byte for byte).

**Method and independent check.** As §6: 1 s float32 tones `0.5 sin(2π f n / fs)` (−1 dBFS for
THD+N), the IEEE 1057 four-parameter fit over the middle 80 %, and an impulse. With
`SV_CONVERT_DUMP=<dir>` the outputs are written as float64 with the C++ values; SciPy re-measures them
by its own methods (`check_resampling.py`: `curve_fit`, FFT upsampling for the impulse). Golden: three
or more conversion cases are added to the golden test (recorded on Linux x86-64); CI prints the other
platforms in the table, and any difference fails.

**Implemented** (seventh increment): `sv::render::checkConversion`, `convertedFrames` and `convertAudio`
in the pure core; `resolveConversionSettings`, `conversionKeyFor` and `convert()` in the file renderer.
`mono_sum` is one function shared with recipe stage 3b.

**Measured** (2 December 2026, Linux x86-64, GCC 13.3; `sv_tests_editor "[convert]"`,
`tests/streams/editor/test_convert.cpp`), through `convertAudio`, for the six directed pairs. All
targets met; no tolerance was changed.

| Target | Result (worst over the six pairs) |
|---|---|
| (Xa) passband ±0.01 dB, 20 Hz – 0.9 × lower Nyquist (24 tones per pair) | **1.0 × 10⁻⁷ dB** |
| (Xb) downsampling stop band ≤ −100 dB (13 tones) | **−154.1 dB** (48 → 44.1 at 1.02 × the output Nyquist); −228 dB for 96 → 48 at exactly 24 kHz, where the sine samples to zeros |
| (Xc) upsampling residual near the input Nyquist ≤ −100 dB | **−154.5 dB** (at 0.97 ×); −157.2 dB at 0.9 × |
| (Xd) frequency within 0.1 cents | **3.9 × 10⁻⁹ cents** |
| (Xe) impulse within 0.5 sample | **0.09 sample** (C++ parabolic estimate); SciPy **0.0009 sample** |
| (Xf) THD+N of a −1 dBFS 1 kHz tone below −100 dB | **−153.0 to −159.1 dB**: at or below the float32 analysis floor of the source rate (−152.97, −156.66, −152.42 dB at 44.1, 48, 96 kHz) |
| (Xg) phase delay within ±0.01 sample | **4.6 × 10⁻⁸ output sample** |
| (Xh) flat to 0.965 × within ±0.01 dB; −3 dB at 0.975 – 0.985 × | **5.1 × 10⁻⁷ dB**; **0.979974 ×** for every pair |
| (Xi) silence in, silence out | every sample exactly 0, every pair |
| (Xj) length | equal to Python's `round(Fraction(N × target, source))` for all 36 cases, ties included (96 → 48 kHz at N = 1, 147, 48,007) |
| channels | `mono_sum` and `mono_to_stereo` bit for bit; stereo → mono at 48 kHz through `convert()` equals, byte for byte, the same rate change of a source holding (L + R)/2; after 1 → 2 both channels equal the mono rate change |

**Independent check** (`check_resampling.py`, NumPy 2.5.3, SciPy 1.18.1, 320 dumped outputs, 153 MB,
`SV_CONVERT_DUMP=<dir>`): levels within 4.1 × 10⁻¹¹ dB of the C++ values; stop-band residuals within
6 × 10⁻¹⁴ dB; THD+N within 1.3 × 10⁻⁵ dB; phase delays within 5.7 × 10⁻¹⁰ sample; group delays from
SciPy's phases at most 1.8 × 10⁻⁷ sample, within 2.2 × 10⁻⁹ of the C++ ones; impulse peaks within
0.0009 sample of `20,000 × target / source` (FFT upsampling, 1/256-sample grid).

**Keys and golden.** `conversionKeyFor` gives `convert()`'s key for every case tested (16 settings
cases, 6 of them with proposed methods, including refusals with the same code and message; the six
golden conversion cases). Six conversion cases are in the golden test, recorded on Linux x86-64:
44.1 → 48 kHz 24-bit, 44.1 → 96 kHz 16-bit TPDF, 48 → 44.1 kHz float, 96 → 48 kHz 24-bit, stereo →
mono at 44.1 → 48 kHz and mono → stereo (both proposed). Any difference on another platform fails.

### 9.1 Source rates other than the export rates (14 December 2026, evening; written before the implementation)

**Why.** Stream F's export (ADR-0030) renders a virtual sample at its source's rate and then calls
`convert()`, and converts an original with `convert()`. Old break and sampler-era material is often at
rates other than 44.1, 48 and 96 kHz: 8, 11.025, 16, 22.05 and 32 kHz, the Amiga's 8,363 Hz, 26.04 kHz
(SP-1200) and 40 kHz (Akai S900, MPC60). Exports of such items at another rate were refused (lead, 20:55).

**Change.**
- **Source rate:** any whole-Hz source rate from **8,000 to 192,000 Hz**.
- **Target rate:** still one of the export rates, 44.1, 48 or 96 kHz. The targets are Stream F's and the
  owner's question, and are not changed here.
- **Range, low end:** 8 kHz is the lowest rate in common use for sampled sound (telephony and the lowest
  sampler and tracker rates). Below it, the up-conversion ratio to 96 kHz would exceed 12.
- **Range, high end:** 192 kHz is the highest common recording rate. Above it, the down-conversion ratio
  to 44.1 kHz would exceed 4.354.
- **Outside the range:** a rate is refused with the range in the message. So is a non-integer rate.
- **Everything else is as §9:** the r8brain configuration (`CDSPResampler24`, `oneshot()`, the repitch
  stage's settings), the length rule, time, channels and keys. Renderer version stays 0.3.0. Every
  conversion that succeeded before is unchanged; the new ones were refused, so their keys never had an
  output.
- **Golden test:** its existing cases must stay identical (render hashes and key digests).

**Quality targets.** (Xa) to (Xj) of §9, unchanged, for each pair measured. "Lower Nyquist" is half the
lower rate, and the tone grids scale with it.
- **Pairs measured:** the source rates 8,000, 8,363, 11,025, 16,000, 22,050, 26,040, 32,000, 40,000,
  88,200, 176,400 and 192,000 Hz, each to 44.1, 48 and 96 kHz (33 pairs), together with the six pairs of §9.
- **Rates between the measured ones:** the code accepts them too. r8brain's filter is specified relative
  to the lower Nyquist, so they are expected to behave alike, but no claim is made for an unmeasured
  pair.
- **D-16:** the thresholds remain the owner's. These results are reported against the proposed criteria
  above and are not called accepted.

**Method.** As §9: the same test cases (`test_convert.cpp`) over the larger pair list. With
`SV_CONVERT_DUMP` set, the outputs are re-measured independently by `check_resampling.py` (SciPy).

**Implemented** (697e71d): `checkConversion` takes a source rate from `minConvertSourceRate` (8,000) to
`maxConvertSourceRate` (192,000) Hz to an export rate. Nothing else in the conversion changed.

**Measured** (14 December 2026, Linux x86-64, GCC 13.3; `sv_tests_editor "[convert]"` at 697e71d,
`tests/streams/editor/test_convert.cpp`, through `convertAudio`; 33 new pairs and the six of §9). Every
target was met and no tolerance was changed. These are the proposed criteria above; the D-16 thresholds
are the owner's, so the results are not called accepted.

| Target | Result, worst over the 33 new pairs |
|---|---|
| (Xa) passband ±0.01 dB, 20 Hz – 0.9 × lower Nyquist (24 tones per pair) | **1.05 × 10⁻⁷ dB** (8,363 → 44.1 kHz) |
| (Xb) downsampling stop band ≤ −100 dB (44 tones, 8 pairs: 88.2 → 44.1 and 48, 176.4 and 192 → all three) | **−155.96 dB** (88.2 → 44.1 kHz at 1.05 × the output Nyquist); −229.0 dB and −235.0 dB at exactly the output Nyquist for 88.2 → 44.1 and 176.4 → 44.1 kHz, where the sine samples to zeros |
| (Xc) upsampling residual near the input Nyquist ≤ −100 dB (50 tones, 25 pairs) | **−154.49 dB** (40 → 48 kHz at 0.97 ×); −157.16 dB or lower at 0.9 × |
| (Xd) frequency within 0.1 cents | **3.1 × 10⁻⁸ cents** (8,363 Hz pairs) |
| (Xe) impulse within 0.5 sample | **0.11 sample** (the C++ parabolic estimate); SciPy **0.0019 sample** |
| (Xf) THD+N of a −1 dBFS 1 kHz tone below −100 dB | **−151.87 to −169.73 dB**. Each is within 0.2 dB of the float32 analysis floor of its source rate, or below it. The same fit on the unprocessed tone gives −151.87 dB at 32 kHz, where the worst pair, 32 → 44.1 kHz, is −151.87 dB, and −169.73 dB at 8 kHz. |
| (Xg) phase delay within ±0.01 sample | **2.7 × 10⁻⁷ output sample** (8,363 → 96 kHz) |
| (Xh) flat to 0.965 × within ±0.01 dB; −3 dB at 0.975 – 0.985 × | **5.3 × 10⁻⁷ dB**; **0.979974 ×** for every pair, as for the §9 pairs |
| (Xi) silence in, silence out | every sample exactly 0, every pair |
| (Xj) length | equal to Python's `round(Fraction(N × target, source))` for all 198 new cases (N = 1, 2, 147, 160, 44,100, 48,007), including 0 frames for N = 1 at 176.4 and 192 kHz to 44.1 and 48 kHz |

The analysis floors (float32 1 kHz tone at −1 dBFS, no processing) at the new source rates:
- 8 kHz −169.73 dB; 8,363 Hz −153.11 dB; 11.025 kHz −152.97 dB; 16 kHz −164.04 dB;
- 22.05 kHz −152.97 dB; 26.04 kHz −152.90 dB; 32 kHz −151.87 dB; 40 kHz −154.31 dB;
- 88.2 kHz −152.97 dB; 176.4 kHz −152.97 dB; 192 kHz −152.06 dB.

**Independent check** (`check_resampling.py`, NumPy 2.5.3, SciPy 1.18.1). It re-measured all 2,063
dumped outputs (1.0 GB, deleted afterwards), 1,744 of them from the new pairs. For the new pairs:
- levels within 2.0 × 10⁻¹⁰ dB of the C++ values;
- stop-band residuals within 8.5 × 10⁻¹⁴ dB;
- THD+N within 6.8 × 10⁻⁵ dB;
- phase delays within 7.3 × 10⁻⁹ sample;
- group delays from SciPy's phases at most 1.0 × 10⁻⁶ sample, within 3.4 × 10⁻⁸ of the C++ ones
  (over all 39 pairs);
- impulse peaks within 0.0019 sample of `20,000 × target / source`.

**Keys and golden.** The golden test at 697e71d (Linux x86-64) gives 17 of 17 renders and 17 of 17 render
keys identical to the recording, and 17 of 17 keys given before rendering equal to the render's. So no
existing key or output changed. No conversion case at a new rate was added to the golden test.

**Not measured:** source rates between the measured ones (accepted, see above), and rates outside 8 to
192 kHz (refused).

## 10. Effect `eq`, minimum phase: `tg.eq.biquad/1` — implemented and measured (eighth increment)

Chosen from the refused stages because its specification is complete without a decision
([REFUSED-STAGES.md](REFUSED-STAGES.md)). Written and committed before the implementation and its
measurements.

- **Reference.** The W3C Audio EQ Cookbook (R. Bristow-Johnson), "Q" form. For each band, with
  `w0 = 2π f0 / fs` (fs the render's rate), `cos = cos w0`, `sin = sin w0`, `α = sin / (2Q)`,
  `A = 10^(gain_db/40)`:
  - `lowpass`: b = ((1 − cos)/2, 1 − cos, (1 − cos)/2), a = (1 + α, −2 cos, 1 − α);
  - `highpass`: b = ((1 + cos)/2, −(1 + cos), (1 + cos)/2), a = (1 + α, −2 cos, 1 − α);
  - `peak`: b = (1 + αA, −2 cos, 1 − αA), a = (1 + α/A, −2 cos, 1 − α/A);
  - `low_shelf`: b = (A[(A+1) − (A−1)cos + 2√A α], 2A[(A−1) − (A+1)cos], A[(A+1) − (A−1)cos − 2√A α]),
    a = ((A+1) + (A−1)cos + 2√A α, −2[(A−1) + (A+1)cos], (A+1) + (A−1)cos − 2√A α);
  - `high_shelf`: b = (A[(A+1) + (A−1)cos + 2√A α], −2A[(A−1) + (A+1)cos], A[(A+1) + (A−1)cos − 2√A α]),
    a = ((A+1) − (A−1)cos + 2√A α, 2[(A−1) − (A+1)cos], (A+1) − (A−1)cos − 2√A α).
  Coefficients are divided by a0. These are the bilinear transforms (prewarped at f0) of the cookbook's
  analog prototypes, which the tests use as the independent reference:
  `1/(s² + s/Q + 1)`, `s²/(s² + s/Q + 1)`, `(s² + s A/Q + 1)/(s² + s/(AQ) + 1)`,
  `A (s² + (√A/Q) s + A)/(A s² + (√A/Q) s + 1)`, `A (A s² + (√A/Q) s + 1)/(s² + (√A/Q) s + A)`,
  evaluated at `s = j tan(π f / fs) / tan(π f0 / fs)` (checked in Python before writing this: digital
  and warped analog responses agree within 1.2 × 10⁻¹⁰ relative over 450 cases).
- **Arithmetic.** cos, sin and the powers of 10 from DetMath (`cos w0 = sinQuarter(π/2 − w0)`,
  `A = dbToGain(gain/2)`, `√A = dbToGain(gain/4)`). Each band is a Direct Form I biquad in double,
  `y = b0 x + b1 x₁ + b2 x₂ − a1 y₁ − a2 y₂` left to right, zero initial state; the bands run in their
  array order; each channel is filtered on its own. An empty band list changes nothing. **A peak or
  shelf band with gain 0 dB is skipped** (it is the identity in exact arithmetic). *Amended after the
  first measurement, disclosed:* as first written, (Ea) failed: Direct Form I evaluation of a 0 dB band
  (equal numerator and denominator) differed from its input by up to 1.6 × 10⁻¹² (−236 dB) in 91 % of
  the samples (18 bands, 540,000 samples), because the intermediate sums round before the feedback terms
  cancel them. The definition now skips such bands, so (Ea) holds as written; no tolerance was changed.
- **Place.** Stage 6, in the effects array's order, after stage 5 and before stage 7 (doc 09 §2).
  Bypassed effects are skipped (as now).
- **Refused** (no decision is made for them):
  - `phase: "linear"` (`unsupported_stage`: needs an FIR design);
  - a band with `freq_hz ≥ fs / 2` (`unsupported_stage`: the cookbook's w0 must lie below π);
  - a `highpass` or `lowpass` band with `gain_db ≠ 0` (`invalid_effect`: the cookbook's have no gain);
  - an algorithm other than `tg.eq.biquad/1` (`unsupported_algorithm`).
  All are known from the recipe, so `keyFor()` raises them too.
- **Targets** (written before measuring):
  - (Ea) a band with gain 0 dB (peak or shelf) is the identity, bit for bit;
  - (Eb) for every band kind at 44.1, 48 and 96 kHz and a set of (f0, gain, Q), the steady-state level
    and phase of double-precision tones (2 s; four-parameter fit over 1.0–1.9 s) match the analog
    prototype at the warped frequency within **0.0001 dB** and **10⁻⁶ rad**, wherever the response is
    above −60 dB;
  - (Ec) a cascade of bands matches the product of the prototypes within the same bounds;
  - (Ed) DC: a `lowpass` passes DC at gain 1 and a `highpass` blocks it (the impulse response sums to 1
    and to 0 within 10⁻⁹); silence stays exactly 0;
  - (Ee) refusals give the same code and message from `render()` and `keyFor()`;
  - independent re-measurement: SciPy (`curve_fit` on dumped outputs, `scipy.signal.freqs` for the
    analog prototypes); golden cases added.

- **Measured** (2 December 2026, Linux x86-64, GCC 13.3; `sv_tests_editor "[eq]"`,
  `tests/streams/editor/test_effects.cpp`). All targets met:
  - (Ea) every 0 dB peak and shelf band is the identity, bit for bit, by the amended definition above;
  - (Eb) 1,108 tones (5 band kinds, f0 200 Hz / 2 kHz / 12 kHz, ±gain, Q 0.5 and 2, 44.1/48/96 kHz,
    where the response is above −60 dB): level within **2.7 × 10⁻¹¹ dB** and phase within
    **9.4 × 10⁻¹² rad** of the analog prototypes;
  - (Ec) the three-band cascade through `renderAudio` matches the product of the prototypes within the
    same bounds;
  - (Ed) the low-pass impulse response sums to 1 and the high-pass one to 0, within 10⁻⁹; silence stays
    exactly 0;
  - (Ee) the refusals give the same code and message from `render()` and `keyFor()`.
  **Independent check:** `tools/check_eq.py` (SciPy 1.18.1 `freqs` for the prototypes, `curve_fit` with
  the frequency free) on 185 dumped outputs (`SV_EQ_DUMP=<dir>`): within 1.3 × 10⁻¹¹ dB and
  5.9 × 10⁻¹² rad of the prototypes, and 1.1 × 10⁻¹³ dB of the C++ levels. Golden: "eq: low shelf 80 Hz
  +4 dB, peak 1 kHz −6 dB Q 2, high pass 30 Hz, 24-bit".

## 11. Effect `stereo_width`: `tg.width/1` — implemented and measured (eighth increment)

Chosen because the schema defines it ("0 = mono, 1 = unchanged, 2 = double side level") and the result
does not depend on the mid/side scaling question of §2: side scaling cancels on the way back.

- **Definition.** For two channels L, R and width w: `a = (1 + w)/2`, `b = (1 − w)/2`,
  `L' = a·L + b·R`, `R' = b·L + a·R` (double, per frame, products then sum). Equivalently
  `L' = M + w·S`, `R' = M − w·S` with `M = (L + R)/2`, `S = (L − R)/2`: the mid is kept and the side
  multiplied by w. **w = 1 leaves the audio unchanged** (the stage does nothing, so even the sign of a
  zero sample is kept). w = 0 gives `(L + R)/2` in both channels.
- **Place.** Stage 6, in the effects array's order.
- **Refused** (no decision is made for them): `bass_mono_hz > 0` (`unsupported_stage`: it needs a
  crossover design, a reviewer decision); fewer or more than two channels at stage 6
  (`channel_mode_mismatch`); an algorithm other than `tg.width/1` (`unsupported_algorithm`). All known
  from the recipe, so `keyFor()` raises them too.
- **Targets** (written before measuring):
  - (Wa) with dyadic widths (0, 0.5, 1.5, 2) and 16-bit material, every product and sum is exact: the
    output equals the formula bit for bit; a correlated signal (L = R) is unchanged for every w; an
    anti-correlated one (R = −L) comes out as w·L, −w·L; w = 0 gives `(L + R)/2` exactly;
  - (Wb) any w (e.g. 0.37, 1.73): the output equals the independent mid/side form `M ± w·S`, computed in
    long double, within **6** ulp of `m = max(|L|, |R|)`. *Changed after the first measurement,
    disclosed:* the target was first written as 2 ulp without an error analysis, and the first run
    measured 2.20 ulp (w = 1.73). The rigorous bound for 0 ≤ w ≤ 2, with ε = 2⁻⁵³ and `ε·m < ulp(m)`:
    rounding a and b contributes at most 1.5 ε m and 0.5 ε m, the two products 1.5 ε m and 0.5 ε m,
    the sum ε |L'| ≤ 2 ε m, together 6 ε m < 6 ulp(m). The test now checks 6 ulp; the measured value is
    reported with it;
  - (Wc) energy: for uncorrelated noise channels of equal power, the side power scales by w² and the
    mid power is unchanged, within 10⁻¹² relative;
  - (Wd) refusals give the same code and message from `render()` and `keyFor()`; golden cases added.
- **Measured** (`sv_tests_editor "[width]"`): (Wa) widths 0, 0.5, 1.5 and 2 are exact against integer
  arithmetic on 16-bit material through `renderAudio`; correlated material is unchanged and
  anti-correlated material is scaled by w; w = 1 renders the neutral bytes; (Wb) **2.20 ulp** at worst
  against the long-double mid/side form (bound 6 ulp, see above); (Wc) the side power scales by w² and
  the mid power is kept, within 10⁻¹²; (Wd) refusals identical from `render()` and `keyFor()`. Golden:
  "stereo width 1.6, then eq high shelf 8 kHz −3 dB, float".

## 12. Effect `vintage_sampler`: `tg.vintage/1`, "hardware-inspired" styles (F-10, D-41; 15 December 2026)

Written and committed before the implementation and its measurements (the lead's item of 15 December,
00:47; D-51; F-10 approved by D-20). A **character stage** (§8): its intended artefacts (quantisation, held
samples, aliasing, the drive's harmonics) are named characteristics; anything else is a defect. The style
names stay "SP-1200 style" and so on. **No claim of emulating any hardware is made** (D-41): the styles use
the machines' published nominal word length and sample rate, and every other choice below is ours.

- **Recipe.** The schema's `vintage_sampler` parameters, unchanged (no contract change): `machine`,
  `drive` (0 to 1), `mix` (0 to 1). The algorithm is `tg.vintage/1`. Any other algorithm (the gallery's
  `tg.eracrush/1`, for example) stays refused (`unsupported_algorithm`).
- **Styles** (nominal values from published sources, read 15 December 2026 through the session's
  web-fetch tool, which serves a stored copy; the copy's date in brackets):

  | `machine` | Style | Word length b | Rate fm | Anti-alias filter | Output filter | Source of b and fm |
  |---|---|---|---|---|---|---|
  | `sp1200` | SP-1200 style | 12 | 26,040 Hz | none | none | Wikipedia, "E-mu SP-1200" [4 Sep 2026]: "26.04 kHz", "12-bit"; "A reconstruction filter was deliberately omitted" |
  | `mpc60` | MPC60 style | 12 | 40,000 Hz | 4th-order Butterworth low-pass at 0.45 fm | the same | soundprogramming.net, "Akai MPC60" [14 Dec 2026]: "12-bit resolution and 40 kHz sample rate" |
  | `s1000` | S1000 style | 16 | 44,100 Hz | 4th-order Butterworth low-pass at 0.45 fm | the same | Wikipedia, "Akai S1000" [16 Nov 2026]: "a 16-bit, 44.1 kHz professional stereo digital sampler" |
  | `s950` | S950 style | — | — | — | — | refused: the machine samples at variable rates, and the recipe has no rate parameter (owner question C-16) |
  | `amiga` | Amiga style | — | — | — | — | refused: the same reason (Paula's rates depend on the period) |

  The filters of the MPC60 and S1000 styles are our choice (a common converter design ratio), not a
  description of those machines. The SP-1200 style has neither filter. The missing output filter follows
  the source above. The missing input filter is our choice, made so that its aliasing is audible.
- **Definition.** Per channel, in double, at the render's rate fs (the source's rate: repitch keeps it):
  1. **Drive.** g = 4 · drive. If g = 0 the stage passes the input unchanged. Otherwise
     y = tanh(g·x) / tanh(g), with tanh(z) = sign(z) · (1 − 2 / (exp(2|z|) + 1)) and exp from DetMath.
     Full scale stays full scale. The small-signal gain is g / tanh g (+12.05 dB at drive 1). Only odd
     harmonics are added.
  2. **Anti-alias filter** (MPC60 and S1000 styles). A 4th-order Butterworth low-pass at fc = 0.45 · fm:
     two cascaded `tg.eq.biquad/1` low-pass sections (§10) with Q = 1 / (2 cos(π/8)) = 0.5411961001461970
     and Q = 1 / (2 cos(3π/8)) = 1.3065629648763764. Their product is the analog Butterworth
     1 / (1 + Ω⁸)^½ at Ω = tan(π f / fs) / tan(π fc / fs). It is omitted when fc ≥ fs / 2.
  3. **Sample and hold** at fm, when fm < fs. Machine sample m covers the render frames n with
     ⌊n · fm / fs⌋ = m (exact integer arithmetic). Its value is the input at the first such frame, so the
     output holds it until the next machine sample starts. This is point sampling on the render's grid,
     and its timing is within one render frame of m / fm. When fm ≥ fs, this step is omitted.
  4. **Word length.** With L = 2^(b − 1): q(v) = clamp(nearbyint(v · L), −L, L − 1) / L. Round to nearest,
     ties to even. The clamp is the converter's full scale.
  5. **Output filter** (MPC60 and S1000 styles): as step 2, after the quantiser. *Amended before the first
     measurement, disclosed:* every sample whose magnitude is below 2⁻⁶⁴ after this filter becomes 0.
     *Changed after the first measurement, disclosed (15 December, for the reviewer):* the filter's output
     is then limited to [−1, 1], the render's full scale. The quantised signal never exceeds full scale, but
     the filter rang above it by up to 7.6 % on a full-scale sine, and (Vg) requires that the output never
     exceed full scale. The lead kept that target, so the processing changed instead. The limit is a hard
     clip and touches only that ringing.
     2⁻⁶⁴ is 2⁻⁴⁹ below the 16-bit step. Without it, the filter's decaying tail after the quantised signal
     ends would pass through denormals, and target (Vh) rules them out.
  6. **Mix.** out = dry + mix · (wet − dry). When mix = 1 the output is exactly the wet signal, and when
     mix = 0 it is exactly the dry one.
  Channels are processed independently and the length is unchanged. The stage sits in stage 6, in the
  effects array's order, and bypassed effects are skipped (as §10 and §11).
- **Refused** (all known from the recipe, so `keyFor()` raises them too):
  - the S950 and Amiga styles (`unsupported_stage`, with the reason above);
  - an algorithm other than `tg.vintage/1` (`unsupported_algorithm`).
- **Targets, written before measuring:**
  - (Va) **Independent reference.** The test re-implements steps 1 to 6 from this text in long double,
    with its own biquads and std::tanh. It does not use `sv_dsp`. The output agrees with the reference
    within 1e−9 of full scale at every sample where the reference's value before quantisation is more than
    1e−9 LSB away from a rounding boundary. At the others, the output is one of the two neighbouring
    levels. This is checked for every style at 44.1 and 48 kHz, with drive 0, 0.3 and 1 and mix 1 and
    0.5, on a sine sweep, noise and impulses.
  - (Vb) **Word length** (SP-1200 style, no filters, mix 1). Every output sample is k / 2048, with k an
    integer from −2048 to 2047. A full-scale ramp gives all 4,096 levels.
  - (Vc) **Effective rate** (SP-1200 style). The output changes value only at frames where a machine
    sample starts. N render frames hold exactly ⌊(N − 1) · fm / fs⌋ + 1 machine samples (26,040 in one
    second at 44.1 kHz).
  - (Vd) **Aliasing kept** (SP-1200 style). A sine at f between fm/2 and fm produces a component at
    fm − f. Its level is measured and recorded (C++ sine fit, and SciPy on the dumped outputs). It is a
    characteristic, so there is no target beyond "present, above −40 dB re the input" at f = 0.75 fm.
  - (Ve) **Anti-alias behaviour** (MPC60 and S1000 styles at 96 kHz, f = 30 kHz). The alias amplitude
    with the filter, divided by the same without it, equals the analog Butterworth magnitude at the
    warped frequency within 0.05 dB: −28.02 dB for the MPC60 style and −23.59 dB for the S1000 style. The
    alias without the filter is above −40 dB re the input. Quantisation is the only non-linear step after
    the filter, at −74 dB or less for these levels.
    *Changed after the first measurement, disclosed (15 December, for the reviewer):* the stimulus is now
    30,050 Hz, and the expected values are −28.15 dB (MPC60 style) and −23.72 dB (S1000 style). The
    tolerance is unchanged.
    - **What failed at 30,000 Hz:** the MPC60 style measured −27.9945 dB against −28.0240 dB (met). The
      S1000 style measured −23.3489 dB against −23.5946 dB, which is 0.246 dB off: **failed**.
    - **Why:** the target assumed the alias has one path. For the S1000 style at 96 kHz the hold's pattern
      repeats every 320 frames (300 Hz), so the hold's output components lie at ±f + k · 300 Hz. At
      f = 30,000 Hz, 2f − fm = 15,900 Hz is a multiple of 300 Hz, so the alias at fm − f is also reached
      from +f. The two contributions carry the filter's phase with opposite signs, so their sum is not
      scaled by |H| alone.
    - **The new stimulus:** at 30,050 Hz the alias has one path for both styles. The MPC60 style's pattern
      is 12 frames (8 kHz), and 2f − fm is a multiple of neither 300 Hz nor 8 kHz.
    - The implementation was not changed.
  - (Vf) **Filter response** (S1000 style at 44.1 kHz, where fm = fs and there is no hold; drive 0,
    mix 1). The level of −6 dBFS tones from 100 Hz to 19 kHz equals |H|² of the 4th-order Butterworth at
    19,845 Hz (both filters) within 0.01 dB, wherever |H|² is above −40 dB.
  - (Vg) **Drive.** At drive d, a −40 dBFS 1 kHz tone through the S1000 style at 44.1 kHz comes out
    20 · log10(g / tanh g) dB louder than at drive 0, within 0.01 dB (g = 4d; d = 0.25, 0.5, 1). A
    full-scale sine never exceeds full scale.
    *First measurement, disclosed (15 December):* "a full-scale sine never exceeds full scale" failed for
    the two styles with an output filter. The peaks measured (drive 1, full-scale 1 kHz sine, 44.1 kHz)
    were:

    | Style | Peak |
    |---|---|
    | SP-1200 style | 1.000000 (met) |
    | MPC60 style | 1.076046 (failed) |
    | S1000 style | 1.015548 (failed) |

    The output filter rang above the quantised signal. For a short time the test was changed to check only
    the converter's full scale (fdcd0162). The lead kept the target as written, so that change was undone.
    The target is unchanged. The processing changed instead: step 5 now limits the output filter's
    ringing to full scale.
  - (Vh) **Defects** (§8). Silence gives exact zeros. There is no NaN, infinity or denormal on noise,
    impulses, full-scale squares or +6 dBFS overs. Two renders give the same bytes. The length is
    unchanged. mix 0 returns the input bit for bit.
  - (Vi) **Nothing else changes.** The golden renders stay identical (17 of 17), and no existing recipe's
    render key changes. Recipes that rendered before still do not contain this stage.
  - (Vj) Refusals give the same code and message from `render()` and `keyFor()`.
- **Measured** (15 December 2026)
  - **Environment:** Linux x86-64 cloud workspace, GCC 13.3, RelWithDebInfo. The tests are
    `sv_tests_editor "[vintage]"` (`tests/streams/editor/test_vintage.cpp`), run in the shared slot. Final
    run at fdcd0162: all 4 vintage cases pass (with the 8 parameter cases, 1,254 assertions in 12 cases).
  - **Independent check:** `tools/check_vintage.py` (SciPy 1.18.1 `curve_fit` with the frequency free,
    `signal.butter` and `freqs` for the analog prototype) on the outputs dumped with `SV_VINTAGE_DUMP`.
  - **Results:**

    | Target | Result |
    |---|---|
    | (Va) | **Met.** 108 stereo renders (2 rates × 3 styles × 3 drives × 2 mixes × 3 signals) agree with the long-double reference within **4.8e−15** of full scale. 20 samples lie at a rounding boundary, all in the SP-1200 style, and each is one of the two neighbouring levels. There are none in the filtered styles. |
    | (Vb) | **Met.** Every sample is k / 2048, and the ramp gives all 4,096 levels. |
    | (Vc) | **Met.** No change off the machine-sample grid; 26,040 machine samples in one second at 44.1 kHz. |
    | (Vd) | **Met, and recorded.** A 19,530 Hz input gives a 6,510 Hz alias at **−4.42 dB** re the input (SciPy −4.4236 dB). |
    | (Ve) as first written, 30,000 Hz, first run | MPC60 style −27.9945 dB against −28.0240 dB (met, 0.030 dB). S1000 style −23.3489 dB against −23.5946 dB: **0.246 dB, failed**. The reason is above. |
    | (Ve) as changed, 30,050 Hz, for the reviewer | MPC60 style **−28.1479** dB against −28.1470 dB (0.0009 dB). S1000 style **−23.7173** dB against −23.7172 dB (0.0001 dB). Without the filter the alias was −2.52 and −3.81 dB re the input. SciPy agrees: −28.1479 and −23.7173 dB against `freqs` −28.1470 and −23.7172 dB. **Not accepted:** the stimulus was changed after a failure, and the original 30,000 Hz result stands beside it for independent review. |
    | (Vf) | **Met.** 9 tones from 100 Hz to 21 kHz (where \|H\|² > −40 dB): within **0.00006 dB** of the Butterworth. |
    | (Vg) drive | **Met.** +2.3651 / +6.3376 / +12.0433 dB against g / tanh g = +2.3655 / +6.3388 / +12.0470 dB at drive 0.25 / 0.5 / 1, largest difference **0.0037 dB**. |
    | (Vg) peak as first written | **Failed** for the MPC60 style (1.076046) and the S1000 style (1.015548). The SP-1200 style met it (1.000000). |
    | (Vg) peak after the processing change (step 5's limit, 2a5da159) | **Met as written.** The peak is 1.000000 in every style, and before the output filter it is also 1.000000. Samples at full scale on that sine at drive 1: 3,900 (SP-1200 style), 9,998 (MPC60 style), 3,802 (S1000 style) of 44,100. These counts include the quantiser's negative full scale, so they are not the limiter's own count. The limit is a processing change made after the measurement, and it waits for independent review. |
    | (Vh) | **Met** for all three styles. Silence gives exact zeros. No NaN, infinity or denormal on sweep, noise, impulses, squares or +6 dBFS overs. Two renders are identical, the length is unchanged, and mix 0 is bit for bit. |
    | (Vi) | **Met.** The golden renders and keys are unchanged: the editor suite at 0e242e51, which includes this stage, passed the golden test. No existing recipe contains `tg.vintage/1`. |
    | (Vj) | **Met.** S950 style, Amiga style and `tg.eracrush/1` are refused, with the same code and message from `render()` and `keyFor()`. An accepted style's `keyFor()` equals its render's key, and the methods list names `tg.vintage/1`. |

  - **Status:** measured, not accepted (D-16). Two changes were made after measurement, and both wait for
    the independent reviewer, with both results kept here:
    - (Ve)'s stimulus (30,000 → 30,050 Hz);
    - step 5's limit, which makes (Vg)'s full-scale peak target, unchanged, hold.
    The rerun at 2a5da159 (merged as cdaacc5e on integration-work/C-d51) passes all 12 vintage and parameter
    cases (1,256 assertions), and SciPy agrees as above. The styles are
    "hardware-inspired"; nothing here is a statement about the machines (D-41).

  - **Cross-platform golden case (the lead's item of 15 December, 05:27).** One vintage render is in the
    golden table (`tests/streams/editor/data/render_golden.json`, b40835f7): "vintage: MPC60 style, drive
    0.3, mix 0.7, 24-bit". It was recorded on linux-x86_64 (GCC 13.3) at b010a18b.
    - Render SHA-256 `11cd3416fb3d83b1011d5b51bccce19379fc7b59a5683fac7c012dca6aabba01`.
    - Key digest `e968ae648357d89f43591a552734e83952c87e0925a35af5ad4fac7441c0ec73`.
    - CI at 3726b34a (PR run 49480464423, 15 December 06:35 to 06:58 UTC) printed the same hash and key on
      all three platforms, each with 18 of 18 renders and 18 of 18 keys identical to the recording:

      | platform | job | vintage render | vintage key |
      |---|---|---|---|
      | linux-x86_64 (GCC, sanitizers) | 152322405991 | identical | identical |
      | macos-arm64 (Apple clang) | 152322406151 | identical | identical |
      | windows-x86_64 (MSVC) | 152322405689 | identical | identical |

    - No platform differs, so there is no finding. Nothing was loosened.
    - Limit of this record: it is stream CI on the phase-3 pull request, not yet the integration CI the item
      names. The integration run is the lead's, after C-d51b is merged.
    - The case is rendered with step 5's limit in place, so it fixes the processing as changed after
      measurement. It does not settle the two reviewer items above ((Ve)'s stimulus and step 5's limit);
      if the reviewer rejects the limit, the case's hash changes and is recorded again.

## 13. Stage 5b, the Classic Akai style: `tg.akai.classic/1`, `tg.akai.revised/1`, `tg.akai.hard/1` (F-11, D-67; 29 December 2026)

A **character stage** (§8), ported from Twisted Genetics' own `cyclicStretch` (Paula's Revenge, commit `e9348ec2`; D-19). The name says a
style; **no emulation of any hardware is claimed** (D-41). That file's fourth mode, AKAIZER, is not ported: its licence is not cleared.

- **Recipe 1.0, unchanged.** `time.algorithm` = `akai_classic`, `akai_revised` or `akai_hard`; `time.akai.cycle_length` L, 20 to 2,000
  samples at 44.1 kHz. `time.mode` = `ratio`, `bpm_sync` or `fit_frames`.
- **Length** (doc 09 §3), rounded once, half to even: n region frames, pitch ratio ρ, `ratio`: n · r / ρ; `bpm_sync`: n · source / target;
  `fit_frames`: exactly the frames asked for. The stretch ratio T of the stage itself is r, source · ρ / target, or frames / round(n / ρ).
- **Definition**, in double precision, for the frames x of stage 5a, silent outside it, read between two frames on a straight line:
  - cycle C = max (4, round (L · fs / 44,100)) frames; output cycle k starts at frame kC;
  - its source position is s_k = kC / T; its frames are x (s_k + j), j = 0 … C − 1;
  - every cycle but the first is cross-faded with what the last one would have gone on to read, over its first F frames, with the
    weight (j + 1) / (F + 1): **Classic** F = round (2C / 3); **Revised** F = round (0.3 C); **Hard** F = 0;
  - **Revised** moves s_k by a whole number of frames d, |d| ≤ max (1, ⌊C / 20⌋), to the greatest normalised correlation between the two over
    max (32, F) frames, every second one, on the mean of all channels. The first of equal ones wins. (That settles exact ties, a period repeated bit for bit. A sound
    that is periodic but for its last bits has *near*-ties, and there rounding decides: D-70, [D70-A.md](D70-A.md) section 2);
  - a cycle that goes on exactly where the last one stopped is not cross-faded with itself.
- All channels share the joins. Only +, −, ×, ÷, √ and rounding are used, so the bytes do not depend on the platform,
  **as long as the compiler does not fuse × and +** (`-ffp-contract=off`; added 30 December 2026, D-70 and D-71).
- **T = 1 exactly**: the renderer does not run the stage; the audio stays bit for bit.
- **Named characteristics (V3):** the cycle rate fs / C is heard as a tone; hits repeat (T > 1) or are skipped (T < 1); Classic's long
  cross-fades comb; Hard clicks at joins. At T > 1 the last cycles run past the end of the source, so they hold parts of silence: at most
  (C + F + R)(T − 1) + R frames before the end, R being Revised's search range (measured in D-69, [D69-A.md](D69-A.md)). The pitch of the whole is not guaranteed. A steady tone keeps its pitch inside each cycle, but the cycles' phases jump (see A4 in [D67-A.md](D67-A.md)).
- **Refused, with the reason:** `transparent` (also when `algorithm` is absent), `akaizer`, `cycle_freq` other than 0, no `cycle_length`,
  T outside 0.25 to 4, an output of no frames.
- Criteria: V1 to V6 ([S5-CRITERIA.md](S5-CRITERIA.md)) and A1 to A9 ([package D-66](https://github.com/TwistedGenetics/SONIC-VAULT/blob/develop/docs/parallel/package-d66/README.md)).

## 14. Effect `filter`: `tg.svf/1` (D-69; 30 December 2026)

Definition, limits and criteria: [SPEC-SVF-1.md](SPEC-SVF-1.md), with its addendum. Decision: [ADR-0043](../../adr/ADR-0043-filter-in-stage-6.md). Measured: [D69-D.md](D69-D.md).
Slopes 12 and 24, cut-off 20 Hz to 0.45 of the rate (at most 30 kHz). Everything else is refused, nothing is limited.

## 15. Effect `transient_shaper`: `tg.transient/1` (D-69; 30 December 2026)

Definition, limits and criteria: [SPEC-TRANSIENT-1.md](SPEC-TRANSIENT-1.md), with its addendum. Decision: [ADR-0044](../../adr/ADR-0044-transient-shaper-in-stage-6.md). Measured: [D69-D.md](D69-D.md).
Attack and Sustain -12 to +12 dB. More is refused. Quiet material just before and after a loud hit is changed with it.
