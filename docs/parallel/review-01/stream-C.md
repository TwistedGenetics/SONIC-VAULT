# Stream C: non-destructive sample editor

**Branch:** `phase-3/sample-editor`, head `7b1aa9f`. Pull request into `develop`: see the dashboard (draft until this review).

The stream's documents (on its branch, under `docs/research/editor/`):
- `ARCHITECTURE.md`;
- `DSP-SPECIFICATIONS.md`, the Review 01 definitions;
- `MOCKUP-ENGINE-GAPS.md`;
- `S5-EVALUATION-PLAN.md`;
- `ADR-PROPOSALS.md` (P-1 to P-11).

## Delivered (stream-reported unless marked)

- **Recipes and session.**
  - `sv_recipe`: a strict reader, canonical form and SHA-256 identity.
  - `sv_editor` session: markers, loops, zero-crossing snapping, crop, trim silence, pitch capture, history labels, and undo or redo to exact recipe states.
- **`sv_render` 0.3.0.** A float64 core, deterministic WAV output, and a render key. It refuses any stage it does not implement. Recipes for 0.1.0 and 0.2.0 render to the same bytes. The stages:
  - region, reverse and loop mapping;
  - five fade curves and gain;
  - peak and true-peak normalisation (`tg.truepeak/1`, a BS.1770-4 Annex 2 method with its own 97-tap 4× interpolator);
  - repitch with r8brain;
  - baked loop crossfade;
  - TPDF dither.
- **Spectrum data** (`tg.spectrum/1`): bounded by columns × bands, deterministic.
- **Breakbeat slicing** (`tg.onset.flux/1`) and virtual slices.
- **Paula's Revenge reuse.** The loop crossfade is ported with a full provenance header (lead-checked):
  - repository, `Source/engine/SampleTools.cpp` `prv::crossfadeLoop`, commit `e9348ec`;
  - the D-19 approval;
  - what changed.
  Paula's Revenge itself was not modified (lead-checked: `git status` clean at `e9348ec`).
- **Review 01 definitions** in `DSP-SPECIFICATIONS.md`, each with its maths and a test plan:
  - DC removal;
  - channel modes and mid/side;
  - clipping;
  - normalisation (peak, true peak, 0 dBFS, loudness specified only);
  - output quantisation;
  - resampling quality (r8brain `CDSPResampler24`, 2 % transition, 180.15 dB attenuation);
  - TPDF dither;
  - vintage character versus defect.
- **DC removal and channel modes** (`tg.dc-remove/1`, `tg.channels/1`):
  - implemented exactly to the specification;
  - **refused in the default render path** until review; they render only with `enableProposedMethods`.
- **Cross-platform determinism.** A golden test renders 8 fixed cases and records each SHA-256 with its platform.
  - The 6 cases built only from deterministic arithmetic must match everywhere.
  - The 2 repitch cases call r8brain, whose filter design uses the C library. A mismatch there is reported, not failed.
  - A missing recording is an error.
- **S-5 harness.**
  - It measures length, pitch, onsets, attack, pre-echo and log-spectral distance against analytic references.
  - It uses an in-house WSOLA evaluation baseline that lives in the test tree only and is not a product choice. No third-party stretcher was added.
- **Mockup checklist** for variants A, B and C: each capability is marked ready, proposed or missing.

## Tests (stream-reported)

- **GCC 13.3:** 42/42 ctest; 183,712 assertions.
- **clang 18:** 42/42; golden hashes 8/8 identical to GCC's, including repitch (same glibc).
- **GCC ASan and UBSan:** 42/42, no reports.
- **Measured references:**
  - true peak within +0.0005 dB of tone amplitude, and within 0.1 dB of libebur128 up to fs/4;
  - after true-peak normalisation, the true peak equals the target to 1e-12.
- **CI stream checks at `7b1aa9f`:** passed (run 46788902975, lead-checked).
- **macOS and Windows golden identity:** not yet measured. The PR's CI matrix is the first measurement.

## Test expectations changed after measurement (disclosed by the stream)

- **S-5 log-spectral guard:** a 3.0 dB guess was written before any measurement. The baseline measured 3.40 dB at ×0.5, and the guard is now 4.0 dB. It is a sanity bound on an evaluation baseline, not an acceptance criterion. The commit and plan §7 record this.
- **True-peak tests:**
  - the interpolator was enlarged from 49 to 97 taps after a first failure against libebur128;
  - the tone tests now use tapered signals, because an abrupt start overshoots on reconstruction in both meters;
  - an explicit abrupt-start test is kept.

## Since this package was written (fourth increment, `3de7216`)

Stream-reported unless marked.
- **Contracts adopted.** All 8 golden output hashes and all 8 render-key digests are unchanged, with GCC and with clang.
- **The repitch resampler is measured** against targets written beforehand:
  - passband within 1.0e-7 dB;
  - alias rejection ≤ −155.5 dB;
  - frequency within 6.6e-9 cents;
  - THD+N at the float32 analysis floor.
  
  An independent SciPy re-measurement agrees.
- **`tg.spectrum/2`** fixes the low bands, and the 60 Hz case is restored.
- **S-5 guard.** The spectrum change moved the S-5 metric, and the guard was raised again, to 6.0 dB. The lead decided to undo that the right way (E-103): the harness gets its own instrument and the guard returns to 4.0 dB. That is in progress.

## Findings and limitations

- **True peak on noise** reads 0.29 dB above libebur128. There is no analytic reference, so neither meter can be called right.
- **Spectrum bands narrower than one FFT bin** misread: a 60 Hz tone reads −2.85 dB at fftSize 4096. That case was taken out of the calibration check; it is being fixed in the next increment, and the case restored.
- **Specified but not measured yet:** the resampling passband sweep and THD+N (next increment), loudness normalisation, `tg.dc-highpass/1`.
- **No clang ASan run:** the runtime is not installed in the sandbox.

## For the independent engineering authority

From `DSP-SPECIFICATIONS.md`:
- DC removal: region mean, or a 5 Hz high-pass;
- mid/side scaling: 1/2, or 1/√2;
- loudness for material shorter than 400 ms;
- `tg.truepeak/1`.

## Owner decisions

- Editor variant A, B or C, and proposals P-1 to P-12.
- Default peak-normalise target (−0.3 dBFS proposed); TPDF dither by default for 16-bit export.
- AKAIZER licence terms.
- S-5 candidates.
