# D-16 acceptance criteria for the editor's processing: proposal for the owner (Stream C)

Asked for by the lead (14:05, independent engineering checkpoint). D-16 (approved 30 November): adopt
DSP-Lab's provisional standards with independent validation; targets reviewed against measurements;
independent references; production code never its own sole reference; transparent and character
processing separated; no hardware-accuracy claims without evidence.

**This is a proposal.** Nothing here is accepted until the owner approves it, and no stream approves its
own gate. Where something has not been measured, the verdict is **ERROR (not measured)**, never PASS
(DSP-Lab rule). "Meets proposed target" means a measurement exists and meets the target proposed here;
it is not an acceptance.

## Sources

- **DSP-Lab**, read-only from a separate clone (`/home/claude/scratch/dsp-lab-clone`, commit `beaf816`,
  "Status: specification only; no measurements or certification yet"). DSP-Lab was not modified. Its
  provisional transparent targets (`docs/ACCEPTANCE_CRITERIA.md`, "initial engineering proposals, owner
  approval required") that apply to the editor: gain ±0.01 dB over the passband; tuning ±0.1 cent;
  integer processing latency zero samples; transparent bypass bit-exact where contractual;
  deterministic null below −120 dBFS RMS; high-quality SRC passband ripple < 0.01 dB and stopband
  ≥ 100 dB; zero invalid samples; true peak and loudness by a verified BS.1770 method with conformance
  fixtures (`MEASUREMENT_MATHEMATICS.md`); character and vintage modes "use separate approved targets; no
  blanket THD threshold". DSP-Lab has **no code yet**, so no measurement here ran through DSP-Lab; the
  references below are this repository's independent ones, written from published definitions and kept
  apart from the production DSP (E-103).
- **Measurements:** `docs/research/editor/DSP-SPECIFICATIONS.md` (each target written before its
  measurement; changes after measurement disclosed there), `S5-EVALUATION-PLAN.md`, `S5-CRITERIA.md`.
- **Environment unless stated:** Linux x86-64, GCC 13.3, Python 3.13 with NumPy 2.5.3 and SciPy 1.18.1.
  Byte identity on macOS arm64, Windows x64 and Linux x64: CI run 46887062043 at `3000b09` (golden table
  17 of 17 renders and keys identical on all three).

## Table 1: transparent processing

| Process | Metric | Independent reference | DSP-Lab provisional target | Proposed target | Measured so far (commit, environment) | Still missing |
|---|---|---|---|---|---|---|
| Gain (stage 9) | output bytes; level error | NumPy renderer written from the stage text (`make_render_reference.py`), exact integer sources | ±0.01 dB over the passband | bit-identical to the reference | gain −6.02 dB 24-bit, +12 dB 16-bit with clip count, +6 dB float with overs: **byte-identical** (since `908e0e2`; current head, Linux; golden byte identity on three platforms) | none for the stage itself |
| Clipping and overs (§3) | clipped-sample and over counts | NumPy reference | zero invalid samples | exact counts; no hidden limiter | exact counts in the reference cases (since `908e0e2`) | **ERROR:** no systematic NaN/Inf injection test per stage |
| Peak normalise (stage 10) | output bytes; peak against target | NumPy reference | ±0.01 dB | bit-identical; default −0.3 dBFS stored in the recipe | −0.3 dBFS after −20 dB and 0 dBFS 32-bit: **byte-identical**; default tested (`588d2d9`) | none |
| True-peak normalise (stage 10) | measured TP − target | `tg.truepeak/1` (linear) plus the independent 64x FFT reference below | (via true peak) | equal to the target within 1e−12 | **within 1e−12** (`tg.truepeak/1`) | depends on the true-peak row |
| True peak `tg.truepeak/1` | dB against the ideal band-limited peak | `check_truepeak.py`: 64x FFT zero-padding, parabolic refinement (independent of `sv_dsp`); EBU Tech 3341 tests 15–19 | verified oversampled estimator, conformance fixtures | EBU 3341 tolerance +0.2/−0.4 dB; never below the sample peak; over-read ≤ +0.2 dB | EBU 15–19 within tolerance; worst over-read **+0.019 dB**; noise under-read down to **−0.256 dB** (libebur128 −0.509 dB on the same case) (`2b67833`) | **ERROR:** the other EBU Tech 3341/3342 cases; an owner decision whether a 4x meter's under-read on noise (−0.26 dB) is acceptable, or a higher oversampling is required |
| Loudness `tg.loudness/1` (proposed) | LUFS; coefficients | BS.1770-4 published coefficients; independent NumPy/SciPy meter (`check_loudness.py`); EBU Tech 3341 1–5 | BS.1770 method with conformance fixtures | EBU 3341 1–5 within ±0.1 LU at 44.1 and 48 kHz; coefficients within 1e−12; agreement with the independent meter within 1e−6 LU | all met: e.g. −22.993 / −32.993 / −23.014 / −23.014 / −22.979 LUFS at 48 kHz; meters agree within **1.3e−11 LU** (`a2486fa`) | **ERROR:** EBU 3341 tests beyond 1–5 and EBU 3342 (loudness range, not used by the stage); reviewer's acceptance of the method (still proposed) |
| Loudness too short | refusal | BS.1770 (one 400 ms block) | — | refused below one block (`loudness_too_short`) | refused at 19,199 frames, accepted at 19,200 at 48 kHz (`a2486fa`) | none |
| Fades `tg.fade/1` (stage 8) | output bytes; curve values | NumPy reference written from the curve definitions | — (envelope timing, DSP-017, no number) | bit-identical; first/last faded frame silent | linear, equal-power, s-curve, exponential, logarithmic and overlapping fades **byte-identical** (since `908e0e2`) | **ERROR:** click/discontinuity measure at fade ends against a stated threshold (DSP-018) |
| Loop crossfade `tg.loop-xfade/1` | values against the written formula | Paula's Revenge formula (ported, provenance header) re-derived in the test | — | formula equality; ping-pong with crossfade refused | equality tests; ping-pong refused (`588d2d9`) | **ERROR:** an independent (non-ported) reference implementation |
| DC removal `tg.dc-remove/1` (proposed, region mean) | output mean; change to a channel without offset | analytic (offset + sine) | DC offset (DSP-010), no number | output mean < 1e−15; sine returned within 1e−15 | met (`5dc389b`) | reviewer's acceptance (gate stays) |
| DC high-pass `tg.dc-highpass/1` | magnitude, phase | analytic `(f/fc)⁴/(1+(f/fc)⁴)`, zero phase | frequency and phase response (DSP-001/002) | as specified (§1) | **ERROR: not implemented** | everything |
| Channel modes and mid/side `tg.channels/1` (proposed) | bit equality with the formulas; inversion | exact arithmetic (float inputs make (L ± R)/2 exact) | stereo correlation, mono compatibility (DSP-013/014), no number | bit-exact; M + S = L, M − S = R exactly | met for every mode (`5dc389b`) | reviewer's choice of convention confirmed (amplitude-preserving stated, §2) |
| Stereo width `tg.width/1` | ulp error; energy | exact integer arithmetic; long-double M ± wS | — | dyadic widths bit-exact; any width within 6 ulp of max(|L|,|R|) (disclosed change from 2 ulp after the first measurement); side power × w² within 1e−12 | met; worst **2.20 ulp** (`fd7137d`) | none |
| EQ `tg.eq.biquad/1` | level and phase vs analog prototype | Audio EQ Cookbook analog prototypes at the warped frequency; SciPy `freqs` and `curve_fit` (`check_eq.py`) | frequency/phase response vs analytic biquad (DSP-001/002) | within 0.0001 dB and 1e−6 rad where above −60 dB; 0 dB bands identity (disclosed amendment: such bands are skipped) | level within **2.7e−11 dB**, phase **9.4e−12 rad**, 1,108 tones at 44.1/48/96 kHz (`fd7137d`) | none for minimum phase; linear phase **ERROR: not implemented** |
| Resampling and repitch (r8brain 7.7) | passband, stopband, frequency, latency, group delay, THD+N | four-parameter sine fit; SciPy re-measurement of dumped outputs (`check_resampling.py`) | ripple < 0.01 dB; stopband ≥ 100 dB; tuning ±0.1 cent; latency zero | ±0.01 dB to 0.9 × Nyquist; ≥ 100 dB above the new Nyquist; ±0.1 cent; zero latency and group delay ±0.01 sample; THD+N < −100 dB | passband **1.0e−7 dB**; stopband **−154.0 dB** (1.0–1.02 ×) and −155.5 dB beyond; frequency **6.6e−9 cent**; latency within **0.002 sample**; group delay **5.0e−7 sample**; THD+N at the float32 analysis floor (−152 to −178 dB) at 44.1/48/96 kHz (`a71db8f`, `7353de3`, `489abb4`) | **ERROR:** r8brain's own THD+N below the float32 floor (needs a float64 source); rates other than 44.1/48/96 kHz |
| Export conversion `convert()` | as resampling | as resampling; SciPy | as resampling | as resampling | all targets met at every rate pair; SciPy agrees on 320 outputs (`6cdbb57`) | as resampling |
| Dither `tg.tpdf/1` | error mean, variance, bound; determinism | analytic TPDF statistics | — | mean 0; variance 1/4 LSB² (1/6 + 1/12); \|error\| ≤ 1.5 LSB; same key, same bytes; none on a bit-perfect copy by default | met (`8a58c43`); bit-perfect default (`588d2d9`) | **ERROR:** a stated confidence interval for the variance test; owner's export default (TPDF for 16-bit) |
| Determinism (every render) | byte identity across platforms | recorded golden hashes | deterministic null < −120 dBFS RMS | byte-identical (stronger than the null) | 17 of 17 identical on macOS, Windows, Linux (run 46887062043) | none |
| Pitch shift keeping length (5a shift, shift-formant) | S-5 transparent criteria T1–T11 | S-5 harness with its own instruments (`tg.eval.lsd/1`, `tg.eval.onset/1`), SciPy-checked | tuning ±0.1 cent (DSP-Lab); else none | S5-CRITERIA.md T1–T11 (preregistered) | **ERROR: no candidate measured** (refused in renderer 0.3.0) | everything; candidate licences first |
| Time stretch, transparent (5b; percussive and tonal presets) | T1 duration exact; T2 pitch ±1 cent; T3–T6 onsets; T7 pre-echo ≤ −20 dB; T8 LSD < 4.0 dB; T9 stereo coherence; T10 determinism; T11 listening (MUSHRA median ≥ 70) | as above | — | S5-CRITERIA.md T1–T11 | only the in-house WSOLA evaluation baseline (not a product candidate): **FAIL** T8, LSD 8.50 / 5.95 / 5.14 / 7.28 dB at ×0.5 / ×0.8 / ×1.25 / ×2 (`69db0b0`, `2c17684`); onsets recall 1.0 | **ERROR:** every real candidate; T9 needs `tg.eval.stereo/1` defined first; T11 listening |

## Table 2: character and vintage processing (separate profile, D-16)

DSP-Lab: "Character/vintage modes use separate approved targets; no blanket THD threshold." Their
intended artefacts are not defects; everything else is (DSP-SPECIFICATIONS §8). No hardware-accuracy
claim without evidence (D-41): names stay "hardware-inspired" ("SP-1200 style") unless measured on
hardware.

| Process | Metric | Independent reference | DSP-Lab provisional target | Proposed target | Measured so far | Still missing |
|---|---|---|---|---|---|---|
| Classic Akai time stretch (own implementation) | V1 duration exact; V2 pitch ±1 cent; V3 named characteristics (cycle length, crossfade shape, join positions), each written before measuring; V4 defects (no click at a join outside the cycle rule, no level jump > 1 dB between cycles, no denormals, no crash); V5 determinism; V6 owner listening | the documented algorithm or recordings from hardware (F-10) | separate approved targets (none yet) | S5-CRITERIA.md V1–V6 (preregistered) | **ERROR: not implemented, not measured** | the algorithm's documentation or hardware recordings; implementation |
| AKAIZER-like mode | as V1–V6 | as above | — | as V1–V6 | **ERROR** | blocked by the owner's licence answer (S5-LICENCES.md) |
| Vintage sampler ("SP-1200 style", others) | per machine: effective sample rate, bit depth, filter response, drive curve as named characteristics; defects as V4 | published nominal word length and rate (cited in DSP-SPECIFICATIONS §12); a long-double reference written from §12 | separate approved targets (none yet) | §12 (Va) to (Vj), written before the implementation (5e249ad3) | `tg.vintage/1`, SP-1200, MPC60 and S1000 styles, 15 December: (Va) within 4.8e−15; (Vb), (Vc), (Vh), (Vi), (Vj) met; (Vd) alias −4.42 dB (recorded); (Vf) 0.00006 dB; (Vg) drive 0.0037 dB. **Two targets changed after measurement, for the independent reviewer:** (Ve) at 30 kHz failed for the S1000 style by 0.246 dB (two alias paths), and at 30,050 Hz is within 0.001 dB; (Vg)'s full-scale peak failed for the filtered styles (1.076, 1.016); the target was kept and the output filter's ringing is now limited to full scale (peak 1.000000) | the reviewer's view of the two changes; the S950 and Amiga styles' rate (owner question C-16); no hardware comparison (D-41: none claimed) |

## Proposed rules for the owner

1. Verdicts are recorded per row as DSP-Lab's report schema asks (product commit, environment,
   stimulus, metric, tolerance, reference, verdict); a row without a measurement is ERROR.
2. A target is written before its measurement; a change after measurement is disclosed with its reason
   (as done in DSP-SPECIFICATIONS §10 and §11) and needs the reviewer's agreement.
3. When DSP-Lab has code, its analyzer is validated against these rows' fixtures and our references
   (DSP-Lab protocol step 2) before any row's verdict moves to it.
4. Questions for the owner: the true-peak under-read on noise (row "True peak"); the dither export
   default; listening tests for T11 (who, which material, which software).
