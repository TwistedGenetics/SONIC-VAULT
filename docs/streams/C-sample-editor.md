# Stream C — Non-destructive sample editor

**Branch:** `phase-3/sample-editor` (from `develop`; PR into `develop`). **Owns:** `modules/sv_recipe/`, `sv_render/`, `sv_editor/`, `sv_dsp/`, `design/editor/`, `docs/research/editor/`, `schema/proposed/C-*`, `tests/streams/editor*`, this file.

## Scope (the owner's list)
High-resolution PCM waveform inspection; stereo and mono display; sample-accurate zoom; trim and crop; start and end markers; fade in and out; gain; normalisation; reverse; pitch adjustment; time stretching; loop points; zero-crossing tools; breakbeat slicing; undo and redo; non-destructive processing recipes; virtual sample variants; original-file protection; auditioning processed samples; deterministic rendering.

## Rules specific to this stream
- **Engine and GUI are separate.** `sv_recipe` (model, canonical JSON, hash, validation, migration; doc 09), `sv_render` (deterministic offline renderer), `sv_dsp` (processing), `sv_editor` (session: selection, markers, edit history, edits to recipe stages). No GUI code in any of them.
- **Never** use the quantised waveform overview cache as a source for editing; read PCM (contract C1).
- **Paula's Revenge is read only.** Review it for reusable algorithms, record the assessment, and copy only with a provenance header (repository, path, commit) after a licence and correctness check. Do not modify it.
- **Pitch and time stretching:** an adapter interface first; library choice by the S-5 evaluation (D-11) and the licence register (no GPL: Rubber Band only under a commercial licence, which needs owner approval).

## Order of work
1. Editor architecture document (engine/GUI split, data flow, precision, determinism, threading, undo model) and Paula's Revenge review notes.
2. `sv_recipe` per doc 09 and `schema/recipe.schema.json`.
3. `sv_render` with trim, crop, fades, gain, normalise and reverse; golden-hash determinism tests.
4. `sv_editor` session: markers, loop points, zero-crossing search, selection, undo and redo.
5. Breakbeat slicing (onset detection to virtual slices) prototype with an annotated synthetic break set.
6. Stretch and pitch adapter interfaces; S-5 evaluation plan.
7. Editor GUI mockups for owner approval.

## Acceptance criteria (draft, for review)
- Renders byte-identical for the same render key (contract C4) across repeated runs; cross-platform differences measured and documented.
- Every operation's output checked against an independent analytic expectation (not the implementation itself), sample-accurate at boundaries.
- Undo and redo restore exact recipe states.
- Sources hashed before and after every operation (unchanged).
- No new dependency without register rows.

## Integration dependencies
Phase 1 PCM access (C1). Provides C4 (to F and audition). Uses F's render cache (C6) when it exists.

## Status

*14 December 2026, tenth increment (session of 14 December: recovery, the window bound to the engine,
the C4 interface documented, a Windows defect fixed, DSP-Lab validation), branch `phase-3/sample-editor`.
Nothing is integrated into `develop`. Review 03 evidence, with the recovery record:
[docs/parallel/review-03/stream-C.md](../parallel/review-03/stream-C.md).*

**Tenth increment (14 December).**
- **Recovered** the handover state (local head `0b02cba`, 15 commits, and the draft Review 03 file);
  editor suite in three configurations (GCC 13.3, GCC ASan/UBSan, GCC TSan): 66 of 67, only the
  intended S-5 failure, no sanitizer report; pushed (first CI push, run 49190494666).
- **The variant A window works on the engine:** `EditorController` (sv_editor, no GUI code) applies the
  window's commands to `EditSession` (one labelled undo step each; a drag is one step; stages without a
  switch in the recipe restore their value; refused stages can only be switched off) and gives the
  engine's view (history, rows, refusals, recipe id, render key); `EditorBinding` (gui) connects the
  window to it. `EditSession` gained the effects chain, time stretch off, pitch mode, normalise
  restore, slice replacement and gesture cancel. The window's drawing is unchanged: all 37 comparison
  images regenerate byte-identical; `window-bound@1x.png` shows the engine's state beside the mockup
  ([GUI-DEVIATIONS §8](../research/editor/GUI-DEVIATIONS.md)).
- **C4 provider interface** documented for Stream F and the rehearsal (Review 03 package §4a) and
  pinned by a compile-time and behavioural test through `contracts::Renderer&`.
- **Defect fixed (high):** on Windows one of two concurrent renders of the same key failed (CI run
  49190494666, test "renders are deterministic … across runs and threads"). The renderer now keeps a
  file already in place under its key that holds exactly its bytes, and retries a rename that Windows
  refuses; a concurrency test (8 threads × 4 rounds) and a blocked-destination test were added.
  Confirmed on Windows (run 49197603845: 241 of 242, S-5 only). One of the new checks did not compile on
  macOS (Catch2 cannot print libc++'s file time); fixed in 3c61516 (third CI push, approved by the lead).
- **S-5:** the four failures unchanged (8.50 / 5.95 / 5.14 / 7.28 dB), SciPy agrees within 6.2e−15 dB;
  licence re-check (S5-LICENCES.md, 14 December): Signalsmith Stretch (MIT, with Signalsmith Linear)
  and Bungee (MPL-2.0, with Eigen and PFFFT) have no licence blocker; measuring them waits for the
  lead's register rows.
- **DSP-Lab numerical validation** (first run through DSP-Lab, M1 at `0195b44`, provisional):
  65 of 65 lab self-tests; on 186 resampler outputs DSP-Lab and this repository agree on the D-16
  resampling rows (worst 6.9e−9 cent, 1.3e−7 dB, THD+N ≤ −152.7 dB)
  ([DSPLAB-VALIDATION.md](../research/editor/DSPLAB-VALIDATION.md)).

**Ninth increment.**
- **Develop merged** twice (3ef2a95: Review 02, D-34, D-35, E-115; 138e046: D-36 to D-42).
- **Review 02 DSP items (E-115):**
  - −0.3 dBFS default for Normalise (`EditSession::normaliseToDefaultPeak`); TPDF dither stays a
    setting of the render, and the default for callers is "dither only when reducing to integer PCM, never
    on a bit-perfect copy" (`exactAtWordLength`); a renderer-level default would change existing render
    keys (renderer 0.4.0 question for the lead, §7);
  - DC removal by region mean; the 5 Hz DC high-pass is a separate method with its frequency and phase
    response stated (§1); mid/side convention stated (amplitude-preserving, §2); loudness refused below
    400 ms (unchanged); the proposed-method gate kept; **ping-pong crossfades refused**
    (`loop_crossfade_undefined`);
  - **true peak** against an independent 64x FFT reference on EBU Tech 3341 signals 15–19, tones up to
    0.49 fs, impulses, a step and noise: `tg.truepeak/1` over-reads by at most +0.019 dB and under-reads
    noise by up to −0.256 dB; in Review 01's 0.29 dB noise case ours is −0.221 dB from the reference and
    libebur128 −0.509 dB (its 49-tap Hann interpolator rolls off above 0.38 fs). No threshold changed;
  - **S-5:** the instrument and the 4.0 dB guard unchanged, still failing; the four failures listed one by
    one; criteria **preregistered before measuring any alternative**, transparent (T1–T11) and vintage
    (V1–V6) apart ([S5-CRITERIA.md](../research/editor/S5-CRITERIA.md)); licence review continued
    ([S5-LICENCES.md](../research/editor/S5-LICENCES.md));
  - DSP-Lab (read-only, `beaf816`) is specification-only ("no measurements or certification yet"), so no
    numerical validation could run through it; our independent Python references follow its rules.
- **Editor GUI (D-34, D-42):** shared components in JUCE and the **variant A window**
  (`modules/sv_editor/gui/EditorWindowA.*`), with side-by-side comparisons at 1680 x 1050 and
  3360 x 2100 plus crops (`design/editor/comparisons/`), every deviation with its reason
  ([GUI-DEVIATIONS.md](../research/editor/GUI-DEVIATIONS.md)). Controls without an engine feature are
  shown unavailable with their reason. No screenshot baseline replaced.
- **D-40 slice-marker storage proposed** (no migration): `schema/proposed/C-slice-markers.sql`,
  [SLICE-STORAGE.md](../research/editor/SLICE-STORAGE.md), checked against 0001–0008.
- **D-41 checked:** no UI text or document of this stream claims hardware emulation; "SP-1200 style" is
  kept as a hardware-inspired name.
- **Token proposal:** the P-2 colours added to `design/tokens/modular-dark.json` as a proposal commit.

**Eighth increment.**
- **Develop merged** (PR #9: CI sanitizer checks, tags as labels). The whole suite ran under ASan and
  UBSan with `halt_on_error=1`: no report.
- **Refused stages listed** ([REFUSED-STAGES.md](../research/editor/REFUSED-STAGES.md)): for each doc 09
  stage still refused, whether it can be built without a decision, and which decision it needs.
  Finding: ping-pong loops get the forward loop crossfade (resolved in the ninth increment by refusal).
- **Two of the complete ones built**, each specified first and then implemented:
  - **eq** (minimum phase, `tg.eq.biquad/1`, W3C Audio EQ Cookbook);
  - **stereo width** (`tg.width/1`, without bass mono).
  - Both are checked against independent references (analog prototypes and SciPy; exact integer
    arithmetic; the mid/side form in long double). Two golden cases were added.
  - Two targets were amended after the first measurement, and the change is disclosed in
    [§10 and §11](../research/editor/DSP-SPECIFICATIONS.md).

**Seventh increment.**
- **Export conversion in `convert()`** ([DSP-SPECIFICATIONS §9](../research/editor/DSP-SPECIFICATIONS.md),
  written and committed before implementing):
  - sample-rate conversion between 44.1, 48 and 96 kHz in all six directions (r8brain, the repitch
    settings);
  - channel conversion C → 1 and 1 → 2 (proposed `tg.channels/1`, so only with proposed methods);
  - word length and dither as before; everything else refused.
  - All targets met at every rate pair. SciPy agrees on 320 outputs. `conversionKeyFor` stays exact.
    Six conversion cases were added to the golden test.
- **Loudness normalisation** `tg.loudness/1` (proposed; §4, defined before implementing): an own
  BS.1770-4 meter in DetMath.
  - It reads the EBU Tech 3341 signals 1–5 within ±0.1 LU, at 48 and 44.1 kHz.
  - It agrees with an independent NumPy meter within 1.3 × 10⁻¹¹ LU. The NumPy meter was first
    checked against BS.1770's published coefficients and the same EBU signals.
  - Normalising, the true-peak ceiling and the refusals are tested. One golden case was added.
  - Corrected a wrong value in the old §4 test plan.

**Sixth increment.**
- **S-5 harness has its own onset instrument** (completing E-103). `tg.eval.onset/1`, an energy-rise
  detector in the test tree, replaces the product's `tg.onset.flux/1` in the harness. Its definition and
  analytic tests were committed before measuring, and an independent NumPy implementation agrees
  sample for sample. Re-measured: recall 1.0 at every ratio, so no onset figure fails; the guard is
  unchanged. At ×2 WSOLA's attacks come 15 ms **early** (11 onsets for 7 bursts), which corrects the
  earlier "late" ([S5-EVALUATION-PLAN §7](../research/editor/S5-EVALUATION-PLAN.md)). The S-5 test's
  only failures are still the four LSD values (known failure).
- **C4 render/1.2:** `FileRenderer::keyFor` and `conversionKeyFor` give the render's key before
  rendering, reading no audio. `render()` and `convert()` take their keys from them, so the keys are
  equal by construction. The golden test checks all 8 cases; another test checks that 25 cases give
  the same key or error ([ARCHITECTURE §4](../research/editor/ARCHITECTURE.md)).
- **Golden renders:** the two r8brain repitch cases now fail on any difference too (lead decision
  after PR #5 run 46805947452: all 8 identical on Linux, macOS and Windows).
- **Resampler group delay** measured (§6 (j)–(l)), targets committed first: zero to within
  5 × 10⁻⁷ output sample at every frequency up into the transition band; SciPy agrees within
  10⁻⁸ sample ([DSP-SPECIFICATIONS §6](../research/editor/DSP-SPECIFICATIONS.md)).

**Fifth increment.**
- **S-5 harness has its own spectral instrument** (lead decision E-103). `tg.eval.lsd/1` lives in the
  test tree, shares no code with `sv_dsp`, and is checked against SciPy to 6e-15 dB.
- **KNOWN FAILURE, kept failing:** the guard is back to 4.0 dB. With the new instrument the WSOLA
  evaluation baseline measures 8.50 / 5.95 / 5.14 / 7.28 dB at ×0.5 / ×0.8 / ×1.25 / ×2, so the S-5
  test fails at four ratios. It goes to the independent reviewer
  ([S5-EVALUATION-PLAN §7](../research/editor/S5-EVALUATION-PLAN.md)).
- **Resampler measured at 44.1, 48 and 96 kHz and across the transition band:**
  - targets committed before measuring; all met;
  - −3 dB point at 0.97997 × the lower Nyquist, at every rate and transposition;
  - cross-checked with SciPy ([DSP-SPECIFICATIONS §6](../research/editor/DSP-SPECIFICATIONS.md)).
- **Fixes from the first full-matrix run** (PR #5, run 46794862902 at `3de7216`; the golden renders
  were already identical on macOS and Windows):
  - **canonical number text is platform-independent.** macOS wrote 17 digits for subnormal values
    (`5e-324` came out as `4.9406564584124654e-324`), because libc++'s stream extraction fails on
    them. `parseDouble` and `canonicalNumber` now use exact integer arithmetic only, with no C or C++
    library conversion. On Linux nothing changed: the 7,100 reference doubles, the corpus and example
    recipe hashes and the golden renders and keys are byte identical before and after. A new test
    names the subnormal cases explicitly;
  - **ASCII-only test names.** The four resampling tests had "§" in their names, which ctest's filter
    mangled on Windows, so they never ran there. All 49 names are now ASCII;
  - **the golden test prints a per-case table** with the platform and compiler, and is tagged
    `[print-on-pass]` (a ctest label through `ADD_TAGS_AS_LABELS`), so CI prints it on every platform.

**Fourth increment.**
- **Contracts adopted:**
  - sv::Result and sv::Error;
  - C1 `PcmSource`, with files opened through `sv::audio::PcmReader`; the file renderer reads only the
    recipe's region;
  - C4 render/1.1, including `convert()`.
  - No rendered byte and no render-key digest changed.
- **`tg.spectrum/2`:** correct low-frequency bands.

**Done and tested.**
- Architecture, Paula's Revenge review, ADR proposals P-1 to P-11
  ([ARCHITECTURE.md](../research/editor/ARCHITECTURE.md),
  [PAULAS-REVENGE-REVIEW.md](../research/editor/PAULAS-REVENGE-REVIEW.md),
  [ADR-PROPOSALS.md](../research/editor/ADR-PROPOSALS.md)).
- [DSP specifications](../research/editor/DSP-SPECIFICATIONS.md) for review: DC removal, channel
  modes and mid/side, clipping, normalisation, quantisation, resampling quality, dither, and character
  versus defect.
- `sv_recipe` (`recipe/1.0.0`, `recipe-canonical/1`). New recipes pin `render_version` 0.3.0 and
  resampler `r8brain.24/7.7`.
- `sv_dsp`:
  - deterministic maths, including a new `log`;
  - fades `tg.fade/1`, zero crossings, onsets `tg.onset.flux/1`, loop crossfade `tg.loop-xfade/1`
    (ported from Paula's Revenge);
  - true peak `tg.truepeak/1`;
  - spectrogram and spectrum `tg.spectrum/2`;
  - PCM column peaks and the stretch adapter interface.
- `sv_render` 0.3.0:
  - stages 1, 2, 4, 5a repitch, 7, 8, 9 and 10 (peak and **true peak**);
  - a true-peak reading on every render;
  - TPDF dither;
  - **proposed** DC removal (`tg.dc-remove/1`) and channel modes (`tg.channels/1`), refused unless
    `RenderOptions::enableProposedMethods` is set, until ChatGPT reviews them;
  - 0.3.0 renders every 0.1.0 and 0.2.0 recipe to the same bytes.
- `sv_editor`: markers, crop, silence trim, reverse, loops and crossfade, fades, gain, normalise,
  transpose, root note and capture, zero-crossing snap, slices and virtual slices, undo/redo with a
  labelled history, and audition of the processed render.
- Breakbeat slicing evaluation ([SLICING-EVALUATION.md](../research/editor/SLICING-EVALUATION.md)).
- The S-5 harness, with the in-house WSOLA **evaluation baseline** (test tree only, not a product
  choice). Results are in [S5-EVALUATION-PLAN.md §7](../research/editor/S5-EVALUATION-PLAN.md).
- Golden render hashes per platform (`test_golden.cpp`, `data/render_golden.json`) for the CI matrix.
- [What the D-31 mockups need from the engine](../research/editor/MOCKUP-ENGINE-GAPS.md).

**Tests.** `sv_tests_editor`, 79 test cases at bd779ce (14 December). With GCC 13.3, GCC ASan/UBSan and
GCC ThreadSanitizer, 78 pass in each. One fails: the S-5 harness test, a known failure kept failing by
the lead's decision. Sanitizers report nothing. (Clang 18.1.3, used until the ninth increment, cannot be
built through the lead's shared build wrapper in this workspace; CI covers clang on macOS. Details in the
Review 03 package, section 5.) The GUI gallery: 64 checks, all passing.

**Not done.**
- Pitch shift keeping the length and time stretching (waiting for S-5 candidates).
- Effects other than eq (minimum phase) and stereo width (without bass mono): each needs a decision.
- Loudness normalisation for more than two channels; its review (proposed).
- The keyboard voice resampler (plan P-11).
- Beat-grid and equal slicing in `EditSession` (the window computes them for display); the onset-curve
  output.
- Rate and channel changes in `render()` (only `convert()` has them); rates other than 44.1, 48 and
  96 kHz; formats other than WAV.
- The spectrogram view; the window opened from the app (the library, saving versions, audition through
  the audio engine; the window is bound to EditSession since the tenth increment); a macOS comparison of
  the GUI.

**Limitations.**
- The editor's session still holds the whole source in memory (`readAll`), which its tools need; the
  renderer reads regions only.
- Repitched renders depend on the C library's `sin`, `cos` and `exp` (r8brain's filter design). They
  were identical on all three CI platforms, and the golden test now fails on any difference.
- Slicing and stretch measures use synthetic material only.
