# DSP-Lab numerical validation of the editor's renderer (Stream C, session of 14 December 2026)

D-16 proposal rule 3 (`D-16-ACCEPTANCE-CRITERIA-PROPOSAL.md`): "When DSP-Lab has code, its analyzer is
validated against these rows' fixtures and our references (DSP-Lab protocol step 2) before any row's
verdict moves to it." On 2 December DSP-Lab was specification only. On 14 December its `main` holds M1
(v0.2.0, merged 30 November), so this is the first numerical validation that runs **through DSP-Lab**.

**Status of what follows: measurements, not acceptances.** DSP-Lab M1 is itself "provisionally accepted,
pending final M1 review and product-owner approval" (its README), so every agreement below is with a
provisional instrument. No D-16 row's verdict is moved to DSP-Lab by this document; that is the owner's
decision together with the D-16 proposal.

## 1. What was run, exactly

- **DSP-Lab:** `TwistedGenetics/dsp-lab` `main` at `0195b443905586cc323fb379f30aa9e3769931aa` (v0.2.0),
  read-only clone in the cloud workspace (`/home/claude/dsp-lab`), never modified, not part of any build;
  measurement configuration 1.0.0 (its default). Imported from its `src/` by the script; nothing installed.
- **Environment:** Linux x86-64 cloud workspace, CPython 3.13.18 (DSP-Lab's reference is 3.13.17), NumPy
  2.5.3 and SciPy 1.18.1 (DSP-Lab's locked versions).
- **Step 1, the lab validates itself here:** `python3 -m dsp_lab validate-lab` (with `PYTHONPATH` at its
  `src/`): **65 of 65 PASS**, exit 0, in 33 s.
- **Product:** SONIC-VAULT `phase-3/sample-editor` at `0b02cba` (renderer 0.3.0, r8brain.24/7.7), built
  with GCC 13.3 (`svbuild.sh … libs`, RelWithDebInfo).
- **Outputs measured:** the raw float64 outputs that the editor suite writes with
  `SV_RESAMPLE_DUMP` (repitch, `test_resampling.cpp`) and `SV_CONVERT_DUMP` (export conversion,
  `test_convert.cpp`):
  `SV_RESAMPLE_DUMP=… SV_CONVERT_DUMP=… SV_S5_DUMP=… svtest.sh … libs -R "^editor: (resampling|conversion|S-5)"`.
- **Script:** `tests/streams/editor/tools/check_dsplab.py --dsp-lab <clone> <resample dump> <convert dump>`.
  Each output is cut to its middle 80 % (the window this repository's sine fit uses), written as a
  64-bit float WAV (lossless), read with DSP-Lab's reader and measured with DSP-Lab's
  `analyse_audio` (groups `frequency`, and `distortion` for the 1 kHz tones). The script only tabulates.
  Full output: `DSPLAB-VALIDATION-0b02cba.txt` beside this file.

## 2. Results (186 outputs, 0 DSP-Lab ERRORs)

| Outputs | Stimulus | DSP-Lab metric | Expected (independent of both) | DSP-Lab result | D-16 proposed target | This repository's own result (same outputs) |
|---|---|---|---|---|---|---|
| 33 repitch outputs: 44.1, 48, 96 kHz × 11 transpositions (−24 st … +24 st, −37 ct, +12 ct, 19 st −50 ct) | 1 kHz sine, −1 dBFS peak, float32 source | dominant frequency | 1000 × 2^((st + ct/100)/12) Hz | worst **3.2e−11 cent** | ±0.1 cent | sine fit: within 6.6e−9 cent (DSP-SPECIFICATIONS §6) |
| the same | the same | dominant amplitude | the input amplitude | worst **1.3e−7 dB** | ±0.01 dB | within 1.0e−7 dB |
| the same, plus 6 conversions (every export rate pair) | the same | THD+N (DSP-Lab, 20 Hz–20 kHz) | — | worst **−152.7 dB** | < −100 dB | worst −152.7 dB (residual of the sine fit, full band) |
| 144 conversion outputs: 6 rate pairs × 24 tones, 20 Hz to 0.9 × the lower Nyquist | sine, 0.5 peak | dominant frequency and amplitude | the input frequency and amplitude | worst **6.9e−9 cent**, **1.0e−7 dB** | ±0.1 cent, ±0.01 dB | level within 1.0e−7 dB (the test's sine fit) |
| 3 unprocessed float32 tones (44.1, 48, 96 kHz) | 1 kHz, −1 dBFS | THD+N | — | −153.4, −159.2, −157.7 dB | (the analysis floor) | −153.0, −156.7, −152.4 dB |

**Reading.** On these synthetic tones DSP-Lab M1's analyzers and this repository's own measurements give
the same verdict for the resampling rows of D-16 (tuning, passband level, THD+N), by margins of many
orders of magnitude. The THD+N readings of both lie at the float32 source's floor (all below −150 dB).
There DSP-Lab never reads higher than this repository's fit, and reads up to 19.9 dB lower (the
96 kHz upward transpositions, `thdn_96000_19st-50ct`, `_24st0ct`, `_12st0ct`); the two methods differ
(DSP-Lab: harmonic fit, 20 Hz–20 kHz band; ours: residual of a four-parameter fit over the whole band).
That difference is recorded, not resolved: it lies more than 50 dB below the target, so it changes no
verdict.

## 3. What this does not cover

- **Real-world material:** none; synthetic tones only (rule 13). No claim beyond these stimuli.
- **D-16 rows without a DSP-Lab M1 analyzer:** true peak and loudness (M1 has neither; this repository's
  64x FFT and BS.1770 references stay the independent references), dither statistics, fades, eq and
  stereo width transfer functions, the S-5 stretch measures (onsets, log-spectral distance), latency of
  the renderer (zero by construction; DSP-Lab's `latency` needs a broadband stimulus pair, not run here).
- **DSP-Lab M2 (`development/m2-advanced`, V1.0 release candidate 1 at `206dab1`, committed 14 December
  00:43 UTC)** has resampling, aliasing and transfer-function analyzers that would cover more rows. It is
  a release candidate under active development and not accepted, so it was not used for any result here.
- The renders were not run on macOS or Windows in this check (byte identity across the three platforms is
  the golden test's, CI run 46887062043).

## 4. Next

1. The owner's decision on D-16 (the proposal) and on DSP-Lab M1's acceptance.
2. Once DSP-Lab M2 is accepted: its resampling and transfer analyzers over the same dumps, the eq and
   width outputs (`SV_EQ_DUMP`), and the loudness outputs (`SV_LOUDNESS_DUMP`) if M2 adds BS.1770.
