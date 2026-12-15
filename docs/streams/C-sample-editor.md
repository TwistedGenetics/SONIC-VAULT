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

*14 December 2026, twelfth increment (Stream A's review of the editor in the app fixed; before it: the
editor in the app, E-6, and the S-5 candidates measured, E-9),
branch `phase-3/sample-editor`. Nothing is integrated into `develop`. Review 03 evidence, with the
recovery record: [docs/parallel/review-03/stream-C.md](../parallel/review-03/stream-C.md).*

**Twelfth increment (14 December, Stream A's review of the editor in the app).**
- Opening no longer passes over the source on the message thread: the decode worker makes the PCM hash
  and Phase 1's waveform levels (waveform/2) once (`EditorDocument::DecodedSource`).
- Long sources are drawn from those levels (ADR-0009): a paint of a 10-minute stereo source reads no
  sample zoomed out, and at most columns × finest block per lane zoomed in. Message thread, measured at
  the GUI code of 5a3b3ab: opening 107 ms → 0.04 ms; a zoomed-out window paint 284 ms → 24 ms (Review 03
  package, section "Stream A's ownership review"). Short sources draw exactly as before.
- No detached threads: decoding and auditions run as the model's background jobs, which the app waits
  for on exit, and their callbacks check that the app and the window still exist.
- Quitting asks about each editor's unsaved changes (Cancel keeps the app open).
- Saved versions carry their recipe hash; the unavailable reasons are true in the integrated app too;
  a chosen Mid, L or R lane is no longer reset by each recipe change.

**Eleventh increment (14 December, continued).**
- **The editor in the app (E-6, for the lead's review: `app/` is not this stream's path):** Edit › Open
  in Sample Editor (⌘E) on the browser's selected sample opens the variant A window in its own window
  (`app/gui/EditorHost.*`), with the system title bar as the mockup's (GUI-DEVIATIONS I-1). The original
  is read from the library database and decoded through C1 on a worker; the editor opens its newest
  virtual sample or a new one. Save, Save as new variation and opening a saved version write the
  library's `recipes` (insert only), `virtual_samples` and `virtual_recipe_history` (`RecipeStore`,
  `EditorDocument` in `sv_editor`; no schema change). A · Processed, B · Original and Play slice are
  rendered on a worker and played by the app's `AuditionEngine`; the audio thread only reads the clips.
  Render to store, Export, the WAV tile and collections are unavailable with their reasons (Streams F
  and B).
- **The keyboard (P-11, 14 December 2026).** The on-screen keys, the computer keyboard (A W S E D F T G
  Y H U J K O L P ;, Z and X for the octave) and MIDI (the app's input, polled) play the sample: Keys
  play Sample, the processed render at 2^((note − root)/12) inside the zone (root ± 12); Keys play
  Slices, key root + i plays slice i. Each note's clip is made on a worker (the render once per recipe,
  r8brain per note; `sv/editor/KeyboardAudition.h`), cached and played by the app's `AuditionEngine`,
  which only reads it. Monophonic, velocity shown and not applied (the engine is unchanged):
  GUI-DEVIATIONS I-5, K-1 to K-7.
- **Slicing in the engine (D-40, 14 December 2026).** `EditSession` slices by onsets (`tg.onset.flux/1`),
  by beat grid (`beat_grid`: marker k at the nearest frame to k × 60 × fs / (bpm × per beat) from the region
  start, no drift) and equally (`equal`: the nearest frame to k × length / count). Each marker records
  what placed it (and an onset's sensitivity and strength) and the slice made from it (`SliceMarker`, one
  row of `virtual_slices`). Rule 4 (ADR-0031): detection never removes or moves a marker the user placed or
  one that has a slice, and drops a new marker within 30 ms of one (the onset detector's own minimum gap);
  a moved marker becomes the user's; Remove refuses a marker that has a slice, and Clear keeps them. The
  window's Transients, Beat grid and Equal now slice in the engine (the window's own computation is only
  shown unbound); Beat grid takes the recipe's tempo, else the library's `bpm` attribute, and is refused
  without one (until now the window fell back to equal slicing without saying so). "Slices → N" is
  dimmed until a host that stores slices enables it (only the integrated app's, ADR-0031).
- **The Spectrogram tab (S-6, 14 December, evening; the lead's item of 21:50; f572a3c).** The tab is
  available. Its lanes of `tg.spectrum/2` replace the waveform under the same view, marks, playhead and mouse.
  - The lanes are computed from PCM (C1, or the processed render) on the app's workers and cached per side,
    analysis version, view and size class.
  - They follow A and B (A on the source timeline) and the lane control.
  - The colour map runs from the well to the ink, built from design tokens.
  - The log frequency axis is labelled at 15 px.
  - The mockup draws the tab but not the view, so the view is listed for the owner in GUI-DEVIATIONS §5b
    (SG-1 to SG-8).
  - Checks:
    - `test_spectrogram_lanes.cpp`, 6 analytic cases: sines in their band and row; a chirp along its line;
      silence; channels and Mid; the processed side; keys and work;
    - the gallery, 11 checks;
    - in the integrated app, `--editor-selftest` switches to the tab.
- **Setting the values of fades, gain, the equaliser and stereo width (PB, 14 December, late evening; the
  lead's item of 22:45, from A's audit; 564bad51).** Before this the window could only switch these stages on and off.
  - A click on the Fades or Gain row, or on an equaliser or a stereo width, opens a body under it. In the body:
    - drag a box, or click it and type, to set the fade lengths, the gain in dB, the band values and the width;
    - choose the fade curves (the five `tg.fade/1` icons) and the tension;
    - add or remove bands and set each band's kind.
  - Each change is one undo step on the recipe's own stage. New controller commands: `fade-in`, `fade-out`,
    `gain`, `eq-band`, `eq-band-remove`, `width`; new session call `EditSession::setEffectParams`.
  - The ranges are the schema's (`ParameterRanges.h`, checked against the schema file and validation).
  - An edit the renderer would refuse for a new reason (a fade longer than the output, a band at Nyquist, gain
    on a pass band) is refused with the renderer's message.
  - Refusals are shown over the waveform; `EditorHost` now connects `EditorBinding::onRefused`.
  - Fix: a fade's bound in `EditSession` is the output's length (`render::outputFrames`), not the region's
    length in source frames. Before, a sample pitched down refused a valid fade, and one pitched up accepted a
    fade the renderer then refused. The regression test is in `test_editor_params.cpp`.
  - The mockup shows the values but not how to change them, so the choices are listed for the owner in
    GUI-DEVIATIONS §5c (PB-1 to PB-10).
  - Checks:
    - `test_editor_params.cpp`, 7 cases: the ranges against the schema and validation; each parameter's value
      in, stage out and Undo; refusals; the fade bound; rendered output of a fade (exponential and S-curve on
      a constant), a gain, three eq peak bands at their centre frequency (sine fit) and a width, against
      expectations written out from the method definitions;
    - the gallery, 22 checks (images `window-params-fades` and `window-params-refused`, not baselines);
    - in the integrated app, `--editor-selftest` sets a fade length and a gain, saves, reopens and reads
      them back.
  - Verified locally:
    - gui whole suite 277 of 278 (S-5 only, the intended failure);
    - gallery 116 of 116;
    - `--editor-selftest` 29 of 29.
- **Conversion from old source rates (14 December, evening; the lead's beta defect, DSP-SPECIFICATIONS
  §9.1).** `convert()` takes any whole-Hz source rate from 8 to 192 kHz to an export rate (44.1, 48 or
  96 kHz). Before this it changed rates only between those three, so Stream F's export of items from 8,
  11.025, 22.05 or 32 kHz sources failed at another rate. The r8brain configuration, the keys and the
  renderer version are unchanged; golden is 17 of 17 identical. Every §9 target was met for 33 new pairs
  (from 8,000, 8,363, 11,025, 16,000, 22,050, 26,040, 32,000, 40,000, 88,200, 176,400 and 192,000 Hz to each
  export rate), with SciPy's re-measurement agreeing. The numbers are in §9.1, reported against the
  proposed criteria; D-16 is the owner's.
- **Held keys (14 December, evening; the lead's follow-up 4, a89eaf8).** The keyboard lights every held key in
  the order pressed. Until now `playNote` set the held keys to the last one alone, so with the integrated app's
  polyphonic voices only one key was lit. The information line names the key pressed last of those still held,
  with its velocity. On this branch the engine still plays one sound (K-1 here). The gallery has 2 more
  checks (84). Follow-ups 1, 2, 3 and 5 are app changes and are on `integration-work/C-followups` only.
- **Follow-ups of 14 December, evening (lead's list of 20:04; `integration-work/C-followups`).**
  1. Edit > Undo or Redo of a marker save in the main window: the editor reads the library's markers again,
     whenever its window becomes active and before Save. If it has no marker changes of its own it takes them,
     so a later Save does not store the earlier set again.
  2. Stored markers outside the region without a slice are no longer dropped at Save without asking. Save
     asks "Keep markers outside the region?" (Keep Them, Remove Them, Cancel). "Make slices?" says that they
     are removed first, because no slice can be made from them.
  3. Any made slice whose region in the editor no longer matches its stored recipe gets a new version at
     Save, after the question: its own marker moved, or the marker ending it moved, was added or was removed,
     with a slice or not.
  4. Every held key is lit (a89eaf8, also on `phase-3/sample-editor`). The information line names the last
     key held, with its velocity.
  5. A change of the audio device's rate drops the note clips kept; each is made again at the new rate when
     its key is next played.

  App changes: `EditorHost` only (no `AppModel` or `sv_virtual` change). Checks: the gallery has 2 more
  (held keys). `--editor-selftest` has 4 more (both chord keys lit, one released; 44.1 to 48 kHz; the
  library's Undo, Redo and Undo of the marker save with a Save after). `--integration-selftest` has 12 more
  (S02 versioned when a marker without a slice is added inside it and then moved; "Keep markers outside the
  region?", Keep and Remove; Command-Z and Command-Shift-Z of the removal followed by the editor).
- **Checked (D-40 slicing):** `test_slice_detectors.cpp` (5 cases, analytic: equal slicing to the frame and
  its slices within one frame of each other; a one-minute 170 BPM grid at 44.1 kHz without drift; 120 BPM
  at 48 kHz every 12,000 frames; rule 4 with the user's marker and a marker with a slice, through beat grid,
  equal, Remove, Clear, Move and seven undo steps; onset provenance; loading saved markers without an undo
  step), the controller (Beat grid refused without a tempo, at the library's tempo otherwise), and a
  gallery check of "Slices → N".
- **Checked (P-11):** `test_editor_keyboard.cpp` (4 cases: which sound a key plays; the computer
  keyboard; each note clip's frequency by a four-parameter fit and its length, analytic; the clips
  played by the engine on its own audio thread with the real-time hooks, which the test first shows
  are live, also under ThreadSanitizer), the gallery's keyboard checks, and `--editor-selftest`: a
  computer key, a MIDI note and a slice key played through the app's engine, each clip's length equal
  to the render's at the note's rate within two device frames, released notes stopping.
- **Checked:** `test_editor_document.cpp` (3 cases: save, versions, reopen exactly, a variation, a
  changed source refused, recipes immutable, the source's bytes unchanged; the engine on its own audio
  thread with the real-time hooks while the message thread hands it clips, also under ThreadSanitizer);
  the gallery's in-app checks (the window without its own title bar is the same drawing 36 px higher,
  at 1680 x 1014 and at the in-app minimum 1360 x 824); and the app itself under a virtual display,
  `SonicVault --editor-selftest` (10 checks, all passing, at 0527cd8 under `xvfb-run`: opened through the app's path on the selected sample, Reverse as one undo step, Save in the library database, Play through the app's audio engine on the simulated device, Close, the source byte-identical).
- **S-5 candidates measured (E-9; evaluation only, never linked into the app):** Signalsmith Stretch
  1.4.0 and Bungee 2.4.43 Basic, fetched at pinned commits behind `SV_S5_CANDIDATES` (off by default),
  through the unchanged harness and criteria (`sv_s5_eval`). **Neither meets the transparent criteria:**
  each fails at least one of T1 to T8 and T10 in all 16 conditions (attack softening T6 and pre-echo T7
  almost everywhere; Signalsmith's pitch T2 in five, Bungee's onsets T3/T4 in several; LSD above 4 dB at
  ±12 semitones), while both keep the length exactly, are deterministic with fixed settings and read
  about 1 to 2.5 dB LSD when stretching (WSOLA 5.1 to 8.6). T9 and T11 are not measured (ERROR).
  Synthetic material only. The S-5 test keeps failing; no candidate is proposed for adoption
  (S5-EVALUATION-PLAN.md §8).
- **Found by CI and fixed:** a colour literal in `app/gui/EditorHost.cpp` failed the repository's theme
  check (AP-04) in every job of run 49230063588; fixed in f1f7dd1. Run 49241288066 at f1f7dd1: only the
  intended S-5 test fails, in every job (macOS 260 of 261, macOS TSan 257 of 258, Windows 244 of 245,
  Linux ASan/UBSan 252 of 253), the Linux GUI job passes and golden is 17 of 17 on three platforms.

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

**Tests.** `sv_tests_editor`, 82 test cases at 5848828 and f1f7dd1 (14 December). With GCC 13.3, GCC ASan/UBSan,
GCC ThreadSanitizer and clang 18.1.3 (the lead's new `clang` kind), 81 pass in each. One fails: the S-5
harness test, a known failure kept failing by the lead's decision (8.50 / 5.95 / 5.14 / 7.28 dB).
Sanitizers report nothing. The GUI gallery: 69 checks, all passing; the app's `--editor-selftest`:
10 checks, all passing. Exact commands and commits: Review 03 package, section 5.
At 3f9022b (P-11, 14 December): the whole gui-configuration suite 258 of 259 and the editor tests
(`-R "^editor: "`) under tsan and asan 87 of 88 locally (S-5 only, no sanitizer reports); the gallery 81
checks and `--editor-selftest` 29 checks, all passing; CI run 49335908330, S-5 only in every job
(review-03/stream-C.md, "P-11").

**Not done.**
- Pitch shift keeping the length and time stretching (waiting for S-5 candidates).
- Effects other than eq (minimum phase) and stereo width (without bass mono): each needs a decision.
- Loudness normalisation for more than two channels; its review (proposed).
- Real-time keyboard voices (P-11 step 2: polyphony, velocity, no wait on a note's first press): they
  need a per-voice rate and gain in Stream A's engine.
- The onset-curve output.
- Rate and channel changes in `render()` (only `convert()` has them); conversion targets other than
  44.1, 48 and 96 kHz (Stream F's and the owner's question) and sources outside 8 to 192 kHz; formats
  other than WAV.
- The spectrogram view; a macOS comparison of the GUI; opening
  a chosen virtual sample from a collection (Stream B); Render to store and Export from the window
  (Stream F).

**Limitations.**
- The editor's session still holds the whole source in memory (`readAll`), which its tools need; the
  renderer reads regions only.
- Repitched renders depend on the C library's `sin`, `cos` and `exp` (r8brain's filter design). They
  were identical on all three CI platforms, and the golden test now fails on any difference.
- Slicing and stretch measures use synthetic material only.
