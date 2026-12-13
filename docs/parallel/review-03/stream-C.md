# Stream C: non-destructive sample editor (Review 03 evidence)

Stream-reported unless marked otherwise. Written by the stream on its branch for the independent
reviewer; nothing here is a self-approval of a gate (CLAUDE.md).

**Branch:** `phase-3/sample-editor`. **Head of this evidence:** see section 1 (the commit that adds this
file and every commit before it). Pull request into `develop`: #5 (draft). Nothing is merged into
`develop` or `main`; the stable beta is untouched.

## 1. Exact commit and source paths

- Reviewed head: __HEAD__ (`git log -1` on `origin/phase-3/sample-editor` after the stream's last push
  of this increment).
- Base: `origin/develop` 138e046 (merged at de0d9d4). Review 01 package head: 7b1aa9f.
- Stream C's own paths:
  - `modules/sv_recipe/`, `modules/sv_render/`, `modules/sv_editor/` (including `gui/`), `modules/sv_dsp/`;
  - `tests/streams/editor.cmake`, `tests/streams/editor/` (unit tests, golden data, `gui/gallery.cpp`,
    `tools/`);
  - `design/editor/comparisons/` (comparison images, not baselines), `design/tokens/modular-dark.json`
    (the P-2 proposal commit afa1d10 only);
  - `docs/research/editor/`, `docs/streams/C-sample-editor.md`, `schema/proposed/C-slice-markers.sql`,
    this file.
- Not touched by the stream: shared CMake, CI, registers, `schema/migrations/`, `modules/sv_db`, `app/`,
  Phase 1 code, Paula's Revenge, DSP-Lab.

## 2. CI runs

| Run | Workflow | Commit | Result |
|---|---|---|---|
| **46887062043** | Build and test (PR #5, full matrix) | 3000b09 | macOS arm64 app + tests: 244 of 245 passed (the app preset also compiles the GUI gallery); macOS ThreadSanitizer: 241 of 242, no TSan report; Windows x64: 228 of 229; Linux x64 with ASan/UBSan: 236 of 237; Linux GUI build and screenshot regression: passed. In every job the one failure is the intended S-5 test (section 3). Golden table: 17 of 17 renders and 17 of 17 keys identical to the recording on macos-arm64, windows-x86_64 and linux-x86_64. Read by the stream from the job logs. |
| 46887046978 | Stream checks (push) | 3000b09 | 236 of 237; the one failure is the S-5 test. |
| 46883266494 | Stream checks (push) | 51c1504 | 236 of 237; the one failure is the S-5 test. |
| (pending) | both | 46b276d and the commit adding this file | GUI fixes, comparison images and documents only; no non-GUI source changed since 51c1504. |

Earlier PR #5 matrix runs for reference: 46805947452 (at 0fc99e0) and 46794862902 (at 3de7216).

## 3. Failures, exclusions and skips

- **Intended failure, kept failing:** `editor: S-5 harness: length, pitch, transients and spectrum
  measured for a stretcher`. The in-house WSOLA evaluation baseline exceeds the 4.0 dB log-spectral guard
  (`tg.eval.lsd/1`) at every ratio, recorded one by one (S5-EVALUATION-PLAN.md §7):

  | Ratio | LSD (dB) | Guard |
  |---|---|---|
  | x0.5 | 8.50 | 4.0 |
  | x0.8 | 5.95 | 4.0 |
  | x1.25 | 5.14 | 4.0 |
  | x2 | 7.28 | 4.0 |

  The instrument and the guard are unchanged (E-103, Review 02). Criteria for any alternative were
  preregistered before measuring one (S5-CRITERIA.md); no alternative has been measured.
- **Exclusions:** none by this stream. (CI's macOS TSan job excludes three Stream A tests by name; not
  this stream's.)
- **Skips:** none. No editor test is tagged hidden, may-fail or skipped.
- **Not in ctest:** the GUI gallery (`sv_editor_gui_gallery`) needs `SV_BUILD_APP=ON` and the mockup's
  audio, so it is run by hand (section 5). On macOS CI the app preset builds it (compile only).

## 4. Contract and format versions

| Item | Version |
|---|---|
| C1 PCM access (`sv::audio::PcmReader`) | pcm-access/1.1 |
| C4 render (`FileRenderer`, `keyFor`, `conversionKeyFor`) | render/1.2 |
| `sv::Result` / `sv::Error` | sv_core (unchanged) |
| Recipe schema / canonical form | recipe 1.0.0 / recipe-canonical/1 (unchanged) |
| Renderer | 0.3.0 (unchanged: no golden output or key changed; see E-7 for the ping-pong refusal) |
| Methods used | tg.fade/1, tg.loop-xfade/1, tg.onset.flux/1, tg.truepeak/1, tg.spectrum/2, tg.eq.biquad/1, tg.width/1, tg.tpdf/1; proposed: tg.dc-remove/1, tg.channels/1, tg.loudness/1 |
| Evaluation instruments (test tree only) | tg.eval.lsd/1, tg.eval.onset/1 |

## 5. Tests run (exact commands and results)

All cmake/ctest commands ran under `tools/dev/locked-build.sh` in `/home/claude/sv-wt/c-editor`.

__TESTS__

## 5a. Feature completion (variant A editor, D-49)

| Area | State |
|---|---|
| Recipe model, canonical JSON, hashing (recipe 1.0.0) | complete, tested |
| Renderer 0.3.0: region, reverse, repitch, loop and crossfade, fades, gain, peak and true-peak normalise, eq, stereo width, dither, export conversion | complete, tested against independent references; golden identical on three platforms |
| Proposed methods (DC removal, channel modes, loudness normalise) | implemented and measured; refused by default until reviewed |
| Edit session: markers, crop, loops, fades, pitch, slices, undo/redo, audition clip | complete, tested |
| Variant A window and shared components | built to the mockup; 52 gallery checks; comparisons at 1x and 2x; resizing, collapsing, minimum size |
| Window wired to EditSession, audition and library inside the app | **not done** (the window reports events; no `app/` change from this stream) |
| Spectrogram view | **not built** (analysis exists) |
| Time stretch, pitch shift keeping length | **not built** (S-5 open; honest failure kept) |
| Vintage sampler, compressor, other effects | **not built** (F-10, reviewer decisions) |
| Slices to virtual samples | session side complete (`sliceRecipes`); storage proposed only (D-40, lead) |

## 5b. Outstanding defects, by severity

| Severity | Item |
|---|---|
| Critical | none known |
| Major | The window is not yet connected to the engine in the app: editing through the GUI changes view state and emits events only (integration work, section 10 E-6). |
| Major (intended, kept) | S-5 test fails: the evaluation baseline exceeds the 4.0 dB guard at four ratios. No stretcher is shipped; the stage is refused. |
| Minor | `tg.truepeak/1` under-reads noise by up to 0.26 dB against the ideal reference (a 4x meter's limit; D-16 proposal question). |
| Minor | E-7: a ping-pong loop with a crossfade rendered before and is now refused, without a renderer-version change. |
| Minor | GUI compared on Linux only; fallback-font symbol glyphs; child components up to 0.5 px from CSS positions (GUI-DEVIATIONS R-1 to R-3). |
| Minor | In a narrow dock the keyboard's "C2" labels lose their octave digit. |

## 5c. GUI against the design

`design/editor/comparisons/window/`: `window@1x.png`, `window@2x.png`, ten `crop-*@2x.png`,
`window-difference@1x.png`, `window-minimum@1x.png`, `window-collapsed@1x.png`; components in
`design/editor/comparisons/components/`. Every difference and its reason:
`docs/research/editor/GUI-DEVIATIONS.md`. No screenshot baseline was replaced.

## 5d. Integration readiness (the stream's plain view; not an approval)

- **Ready for the integration branch:** `sv_recipe`, `sv_dsp`, `sv_render`, `sv_editor` (session and
  audition) and their tests; the GUI library `sv_editor_gui` as a self-contained component (it builds on
  macOS in CI and changes nothing in the app until something links it).
- **Not ready, and why:** the editor as a user-facing feature (the window is not opened from the app or
  bound to EditSession); time stretch and pitch shift (S-5); vintage and other effects; slice storage
  (lead decision); a macOS visual comparison.
- **Carried into integration as it is:** the S-5 test fails on purpose and must stay failing; an
  integration CI needs to expect exactly that one failure rather than exclude or relabel it.

## 6. Migration compatibility

- **No migration and no `modules/sv_db` change.** Slice-marker storage for D-40 is a **proposal**:
  `schema/proposed/C-slice-markers.sql` (one new table `virtual_slices`; nothing existing altered).
  `tests/streams/editor/tools/check_slice_storage.py .` applies 0001 + 0002..0008 and then the proposal
  to a fresh database: 14 checks, 0 failed (Python SQLite 3.53.1). The lead assigns the number.
- Recipe schema unchanged (1.0.0): every stored recipe still parses and hashes the same; the canonical
  corpus test is unchanged.
- Renderer 0.3.0 unchanged: the 17 golden comparisons (8 renders, 6 conversions, 1 loudness,
  2 effects) all fail on any difference and all pass.

## 7. Limitations

- **GUI:** built and checked in the gallery on Linux (JUCE software renderer, FreeType); not yet opened
  from the app (integration) and not yet compared on macOS (CoreText). The window reports actions as
  events; it does not edit recipes itself. Deviations: `docs/research/editor/GUI-DEVIATIONS.md`.
- **Not built (shown unavailable in the GUI):** pitch shift keeping the length or formants and time
  stretching (S-5), the vintage sampler (F-10), compressor and other effects (reviewer decisions), the
  spectrogram view, slices to virtual samples (D-40 storage, Stream B).
- **Dither default:** the "no dither on a bit-perfect copy" rule is a caller default
  (`exactAtWordLength`), not a renderer default; making it the renderer's would change existing render
  keys (renderer 0.4.0, a lead decision).
- **DSP-Lab:** at beaf816 it is specification only ("no measurements or certification yet"); a
  read-only separate clone was checked; no adapter can run until it has code. Our independent
  references (NumPy/SciPy, analytic, the 64x FFT true-peak reference) follow its rule that production
  DSP is never its own reference.
- Repitched renders depend on the C library's `sin`, `cos`, `exp` (r8brain filter design); identical on
  three platforms so far.
- Slicing and stretch measures use synthetic material only. On the mockup's audio, `tg.onset.flux/1`
  at sensitivity 0.62 finds 20 slices where the mockup's generator drew 16 (recorded, not tuned).
- The editor session holds the whole source in memory (`readAll`).

## 8. Independent acceptance criteria (proposed for the reviewer)

Each can be checked without trusting the stream's reports:
1. On the reviewed head, `ctest -L editor` passes everything except the S-5 test, on Linux, macOS and
   Windows (CI), and the S-5 test fails with the four values in section 3.
2. The golden table (`print-on-pass`) shows 17 of 17 identical on all three platforms.
3. `test_measure` (true peak): every EBU Tech 3341 signal within +0.2 / −0.4 dB and no reading below the
   sample peak; with `SV_TP_DUMP` set, `tools/check_truepeak.py` reproduces the comparison table in
   DSP-SPECIFICATIONS §4 (over-read ≤ +0.019 dB, noise under-read ≥ −0.256 dB).
4. A ping-pong loop with a crossfade is refused with `loop_crossfade_undefined`; Normalise defaults to
   −0.3 dBFS; `exactAtWordLength` is true for a bit-perfect copy and the caller then asks for no dither.
5. `sv_editor_gui_gallery OUT AMEN_WAV` exits 0 with 52 passing checks, and the images it writes match
   `design/editor/comparisons/` when regenerated with `gui_compare.py --window`.
6. Every control listed by `EditorWindowA::unavailable()` has a non-empty reason and does nothing when
   clicked; the example recipe's two refusals are the renderer's own `checkRenderable` messages.
7. No layout fault (overlap or out-of-window component) at 1680 x 1050 and at 1360 x 860.
8. `check_slice_storage.py` passes on a fresh checkout.

## 9. Changes since Review 01 (7b1aa9f)

- Fourth to sixth increments: contracts adopted (C1, C4 render/1.1 then 1.2 with `keyFor` and
  `conversionKeyFor`); the repitch resampler measured (passband, alias rejection, frequency, group
  delay, 44.1/48/96 kHz) against targets written first; `tg.spectrum/2` low bands fixed; S-5's own
  instruments (`tg.eval.lsd/1`, `tg.eval.onset/1`) with the guard back to 4.0 dB and the known failure
  kept; canonical numbers platform-independent; repitch golden cases strict.
- Seventh: export conversion in `convert()` (rates 44.1/48/96 kHz, proposed channel changes);
  loudness normalisation `tg.loudness/1` (proposed).
- Eighth: refused stages listed; eq `tg.eq.biquad/1` and stereo width `tg.width/1` built against
  independent references; two golden cases added.
- Ninth (this increment): Review 02 DSP items (−0.3 dBFS default, dither rule, DC and mid/side
  conventions, ping-pong refusal, true peak against an independent reference, S-5 criteria and
  licences); the editor GUI to variant A with comparisons; D-40 storage proposal; D-41 checked.
- Test expectations changed after measurement in this increment: **none**. (Earlier disclosed changes
  are in Review 01 and DSP-SPECIFICATIONS §10, §11.) One test-design fix: the dither-default test first
  used 3 exact samples, for which TPDF produced the same bytes by chance (probability about 0.42); it
  now uses 1,000 samples. No tolerance changed.

## 10. Open questions

**Engineering (lead and reviewer):**
- E-1: Accept the `virtual_slices` proposal (SLICE-STORAGE.md), its lineage rule and which stream writes
  the rows.
- E-2: Make "no dither on a bit-perfect copy" a renderer default (renderer 0.4.0, new render keys) or
  keep it a caller default?
- E-3: Review the proposed methods (`tg.dc-remove/1`, `tg.dc-highpass/1` as specified, `tg.channels/1`,
  `tg.loudness/1`) so the gate can be lifted for each.
- E-4: S-5 candidates: licences first (S5-LICENCES.md: Signalsmith MIT and Bungee MPL-2.0 have no
  licence blocker; Rubber Band and élastique need purchases; AKAIZER blocked).
- E-5: The compressor, filter (`tg.svf/1`) and other effects need specifications and decisions before
  they are built (REFUSED-STAGES.md).
- E-6: Integration of the window into the app (EditSession, audition, library events) and a macOS
  comparison run.
- E-7: Review 02 asked for ping-pong crossfades to be refused, and they now are
  (`loop_crossfade_undefined`). Before, such a recipe rendered with the forward-loop crossfade (the
  REFUSED-STAGES.md finding), so a recipe that rendered under 0.3.0 is now refused under 0.3.0. No
  golden case covered it. Keep 0.3.0 (the earlier output was a defect), or bump the renderer version?

**Appearance and workflow (owner):**
- A-1: The word for a stage that cannot run: "Unavailable" with a hollow dot (P-4 has On, Off, Bypassed).
- A-2: A recipe that asks for a refused stage: show it as requested-but-refused in the warning colours
  (current), or open it with that stage switched off?
- A-3: Vector icons for ↶ ↷ ⌘ ⇧ ✕ → ✓ ▶ instead of fallback-font glyphs.
- A-4: Narrow windows: the order in which text is dropped (GUI-DEVIATIONS L-3) and the minimum size
  1360 x 860.
- A-5: Slices made into virtual samples: their names (proposed `<name>_s01` …) and which collection they
  go into.
- A-6: Recipe 1.1 (P-9) for the percussive and tonal presets, so the mockup's Percussive can be stored.
