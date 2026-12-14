# Stream C: non-destructive sample editor (Review 03 evidence)

Stream-reported unless marked otherwise. Written by the stream on its branch for the independent
reviewer; nothing here is a self-approval of a gate (CLAUDE.md).

**Branch:** `phase-3/sample-editor`. **Head of this evidence:** see section 1 (the commit that adds this
file and every commit before it). Pull request into `develop`: #5 (draft). Nothing is merged into
`develop` or `main`; the stable beta is untouched.

## 1. Exact commit and source paths

- Reviewed head: **3c61516** (the last code push of this increment; CI run 49199297685); this file and
  the documents of the session are committed after it with `[skip ci]`.
- Base: `origin/develop` 8778ee1 (merged at b36593b: C1 pcm-access/1.2, C2 embedding/1.2, D-43 to D-48).
  Review 01 package head: 7b1aa9f.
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
| **49199297685** | Build and test (PR #5, full matrix) | **3c61516** (reviewed code head) | Only the intended S-5 test fails, in every job: macOS arm64 app + tests 257 of 258; macOS ThreadSanitizer 254 of 255, no TSan report; Windows x64 241 of 242; Linux x64 ASan/UBSan 249 of 250, sanitizer-report step passed; Linux GUI build and screenshot regression passed. Golden table 17 of 17 renders, keys and keys-before-rendering identical on macos-arm64, windows-x86_64, linux-x86_64. Read by the stream from the job logs. |
| 49199293112 | Stream checks (push) | 3c61516 | 249 of 250, S-5 only; sanitizer-report step passed. |
| 49197603845 | Build and test (PR #5, full matrix) | 46cb610 | Windows 241 of 242, S-5 only (the concurrent-render fix confirmed); Linux GUI passed; both macOS jobs failed to build (a test check Catch2 cannot print on libc++; fixed in 3c61516); Linux sanitizer job cancelled by the next push. |
| **49190494666** | Build and test (PR #5, full matrix) | 0b02cba | macOS arm64 app + tests: 245 of 246; macOS ThreadSanitizer: 242 of 243; Linux x64 with ASan/UBSan: 237 of 238; Linux GUI build and screenshot regression: passed. In those jobs the one failure is the intended S-5 test. **Windows x64: 228 of 230**: the S-5 test and **"renders are deterministic: same key, same bytes, across runs and threads"** (`threaded[1]` empty: one of two concurrent renders of one key failed), a real defect, fixed in bd779ce (section 5b). Golden table: 17 of 17 renders, 17 of 17 keys and 17 of 17 keys given before rendering identical on macos-arm64, windows-x86_64 and linux-x86_64. Read by the stream (and the lead) from the job logs. |
| 49190486305 | Stream checks (push) | 0b02cba | 237 of 238; the one failure is the S-5 test; the sanitizer-report step passed. |
| 49190494731 | Phase 0 checks | 0b02cba | passed. |
| 46895056042 | Build and test (PR #5, full matrix) | 46b276d | macOS 244 of 245, macOS TSan 241 of 242, Windows 228 of 229, Linux ASan/UBSan 236 of 237: the S-5 test only (the Windows determinism test passed there, and at 3000b09: the race is intermittent). |
| 46895041888 | Stream checks (push) | 46b276d | 236 of 237; S-5 only. |
| **46887062043** | Build and test (PR #5, full matrix) | 3000b09 | macOS arm64 app + tests: 244 of 245 passed (the app preset also compiles the GUI gallery); macOS ThreadSanitizer: 241 of 242, no TSan report; Windows x64: 228 of 229; Linux x64 with ASan/UBSan: 236 of 237; Linux GUI build and screenshot regression: passed. In every job the one failure is the intended S-5 test (section 3). Golden table: 17 of 17 renders and 17 of 17 keys identical to the recording on macos-arm64, windows-x86_64 and linux-x86_64. Read by the stream from the job logs. |
| 46887046978 | Stream checks (push) | 3000b09 | 236 of 237; the one failure is the S-5 test. |
| 46883266494 | Stream checks (push) | 51c1504 | 236 of 237; the one failure is the S-5 test. |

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
- **Real failure found by CI, fixed:** `editor: renders are deterministic: same key, same bytes, across
  runs and threads` failed once on Windows (run 49190494666 at 0b02cba; passed at 3000b09 and 46b276d).
  Fixed in product code (bd779ce); the test's demand is unchanged. Confirmed on Windows in run
  49197603845 (241 of 242, S-5 only).
- **Found by CI, fixed (test only):** the new check "a render already in place is not rewritten" did not
  compile on macOS (run 49197603845; libc++'s file time cannot be printed by Catch2). Fixed in 3c61516
  (the same equality, checked as a bool).
- **Exclusions:** none by this stream. (CI's macOS TSan job excludes three Stream A tests by name; not
  this stream's.)
- **Skips:** none. No editor test is tagged hidden, may-fail or skipped.
- **Not in ctest:** the GUI gallery (`sv_editor_gui_gallery`) needs `SV_BUILD_APP=ON` and the mockup's
  audio, so it is run by hand (section 5). On macOS CI the app preset builds it (compile only).

## 4. Contract and format versions

| Item | Version |
|---|---|
| C1 PCM access (`sv::audio::PcmReader`) | pcm-access/1.2 (merged at b36593b; `MemoryPcmSource` gives no decoder, as 1.2 allows for a source without a file) |
| C4 render (`FileRenderer`, `keyFor`, `conversionKeyFor`) | render/1.2 |
| `sv::Result` / `sv::Error` | sv_core (unchanged) |
| Recipe schema / canonical form | recipe 1.0.0 / recipe-canonical/1 (unchanged) |
| Renderer | 0.3.0 (unchanged: no golden output or key changed; see E-7 for the ping-pong refusal) |
| Methods used | tg.fade/1, tg.loop-xfade/1, tg.onset.flux/1, tg.truepeak/1, tg.spectrum/2, tg.eq.biquad/1, tg.width/1, tg.tpdf/1; proposed: tg.dc-remove/1, tg.channels/1, tg.loudness/1 |
| Evaluation instruments (test tree only) | tg.eval.lsd/1, tg.eval.onset/1 |

## 4a. FileRenderer: the C4 provider's interface (for Stream F and the integration rehearsal)

Stream F (export, previews, the C6 render store) and the integration rehearsal's render-key conformance
check need C's provider. It is complete for render/1.2 and its interface is **stable**: `Renderer.h` is
unchanged since `7e27b98` (convert(), seventh increment), the contract header render/1.2 since `afd70ad`,
and nothing is planned to change. (The 14 December fix for concurrent renders of one key on Windows,
section 5b, is inside `Renderer.cpp`; no signature changed.) A change to any
signature below would be a contract change, which is the lead's (render/1.3); the compile-time checks in
`tests/streams/editor/test_render_interface.cpp` fail if one changes.

- **Header and library:** `modules/sv_render/include/sv/render/Renderer.h`, `namespace sv::render`,
  CMake target `sv_render` (links `sv_core`, `sv_contracts`, `sv_recipe`, `sv_dsp`; r8brain privately).
  Files are opened by the caller through C1 (`sv::audio::PcmReader`, `sv_audio_io`). Headless: no JUCE,
  no database, no GUI.
- **Type:** `class FileRenderer : public sv::contracts::Renderer` (`modules/sv_contracts/.../Render.h`).
  Consumers hold it as `contracts::Renderer&` (as F's `renderToCache` and `RenderingItemSource` do).
- **Construction:** `FileRenderer (std::vector<std::filesystem::path> protectedRoots = {}, RenderOptions options = {})`.
  `protectedRoots` are the registered library roots: the renderer refuses to write inside them
  (`output_in_library`). `RenderOptions { acceptVersionMismatch = false, enableProposedMethods = false }`:
  the application passes the defaults; `enableProposedMethods` renders the not-yet-reviewed methods
  (DC removal, channel modes, loudness) and is for tests and the reviewer only.
- **Entry points (render/1.2):**

  | Call | Reads audio | Writes | Returns |
  |---|---|---|---|
  | `keyFor (const PcmInfo&, const recipe::Recipe&, const RenderSettings&) const` | no | nothing | the `RenderKey` render() will give, or render()'s own recipe, source (by PcmInfo) and settings error |
  | `conversionKeyFor (const PcmInfo&, const RenderSettings&) const` | no | nothing | the key convert() will give (`recipeHash = "sv-conversion-only/1"`) |
  | `render (const PcmSource&, const Recipe&, const RenderSettings&, const path& outputDirectory, const CancelToken&)` | the recipe's region only (C1 random access) | one file in `outputDirectory` | `RenderResult { key, file, outputSha256, frames, loop, clippedSamples, overSamples }` |
  | `convert (const PcmSource&, const RenderSettings&, const path&, const CancelToken&)` | the whole source | one file | as render(); export conversion only (rates 44.1/48/96 kHz, word length, TPDF) |
  | `renderWithReport (...)` (not in the contract) | as render() | as render() | `RenderReport { result, truePeak, methods }` (the measured true peak and the method versions used) |

- **Guarantees (tested):** `render()` takes its key from `keyFor()`, so the two are equal by construction
  and checked again after rendering (`internal_error` if not); the file name is
  `renderKeyDigest(key) + "." + format`; the file is written under a temporary name in the same folder and
  renamed into place, so a refused, failed or cancelled render leaves nothing; a file already in place
  under the key that holds exactly the render's bytes is kept as it is (same key, same bytes), so renders
  of one key may run at the same time (8 threads × 4 rounds tested); sources are never written;
  the same key gives byte-identical output (17 golden cases identical on Linux, macOS and Windows, run
  46887062043). Settings: `sampleRate` and `channels` 0 mean "as rendered"; `render()` does no rate or
  channel conversion (`unsupported_settings`), `convert()` does; `bitDepth` 16/24/32 integer or 32 float;
  `ditherMode` `"none"` or `"tpdf"` (integer only); `format` `"wav"` only (RF64 not supported:
  `too_large_for_wav` above 4 GiB of data).
- **Error codes** (`sv::Error::code`): the contract's `invalid_recipe`, `source_mismatch`,
  `source_changed`, `source_unreadable`, `unsupported_stage`, `unsupported_settings`,
  `output_directory_missing`, `output_in_library`, `output_next_to_source`, `too_large_for_wav`,
  `write_failed`, `cancelled`; and from the renderer's checks: `render_version_mismatch`,
  `unsupported_algorithm`, `empty_output`, `channel_mode_mismatch`, `polarity_mismatch`,
  `invalid_effect`, `loop_crossfade_undefined`, `loop_crossfade_no_room`, `loop_crossfade_curve_missing`,
  `normalise_target_missing`, `loudness_too_short`, `fade_too_long`. When a recipe has several problems,
  the first one's code is returned and every message is joined into its text. `write_failed` is tested
  with a folder occupying the key's file name; not exercised by a test: `too_large_for_wav` (needs more
  than 4 GiB of output) and `write_failed` for the temporary file itself (needs an unwritable folder,
  which root in the test containers does not have).
- **Threading:** a worker thread per render; `FileRenderer` holds no mutable state, so one object may
  serve several workers; never the audio or message thread. Cancellation is checked between stages and
  per channel in the long stages (contract: at least every 64k frames).
- **What F still supplies at integration:** the `PcmOpener` (C1 `sv::audio::PcmReader::open`), the
  `RecipeLookup` (the recipe store; C's recipes are canonical JSON, `sv::recipe::parse` /
  `canonicalJson`), and the staging folder of the C6 store as `outputDirectory`.
- **Conformance in the rehearsal:** F's provider-neutral `checkRenderKeys`
  (`tests/streams/export/RenderKeyConformance.h`) over C's 17 golden cases is the rehearsal's test
  (`handover/2026-12-13/rehearsal`, uncommitted); `test_render_interface.cpp` runs the same kind of check
  through `contracts::Renderer&` in C's own suite.

## 5. Tests run (exact commands and results)

Session of 14 December 2026, worktree `/home/claude/sv-wt/C`, cloud workspace (Linux x86-64, 2 cores,
system SQLite 3.45; CI uses the pinned 3.50.4). Builds only with the lead's
`/home/claude/lead/svbuild.sh <worktree> <libs|asan|tsan|gui>` and tests only with
`/home/claude/lead/svtest.sh <worktree> <kind> -R "^editor: "` (one shared FIFO slot for all streams).
GCC 13.3 for every configuration (see the clang note below).

| Commit | Configuration | Command | Result |
|---|---|---|---|
| 0b02cba (handover head) | GCC 13.3 RelWithDebInfo (`libs`) | `svtest.sh … libs -R "^editor: "` | 66 of 67; the one failure is S-5 (8.50 / 5.95 / 5.14 / 7.28 dB, unchanged) |
| 0b02cba | GCC 13.3 ASan + UBSan (`asan`) | the same | 66 of 67, S-5 only; `LastTest.log`: 0 sanitizer reports |
| 0b02cba | GCC 13.3 ThreadSanitizer (`tsan`), `TSAN_OPTIONS="halt_on_error=1 second_deadlock_stack=1 history_size=4"` (CI's) | the same | 66 of 67, S-5 only; no TSan report |
| 0b02cba | GCC, dumps: `SV_RESAMPLE_DUMP`, `SV_CONVERT_DUMP`, `SV_S5_DUMP` | `-R "^editor: (resampling\|conversion\|S-5)"` | dumps for the checks below |
| 0b02cba | Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1 | `tools/check_lsd.py`, `tools/check_onsets.py` on the S-5 dump | LSD: SciPy equals the C++ instrument within 6.2e−15 dB at every ratio; onsets: lists identical |
| 0b02cba | DSP-Lab `main` 0195b44 (M1, read-only clone) | `validate-lab`; `tools/check_dsplab.py` on the resampling and conversion dumps | 65 of 65 lab self-tests; 186 outputs, 0 DSP-Lab ERRORs, all within the D-16 resampling targets (DSPLAB-VALIDATION.md) |
| 3ee2717 (controller, binding sources, interface test) | GCC `libs` | `svtest.sh … libs -R "^editor: "` | 76 of 77 (8 controller and 2 interface cases added); S-5 only |
| 3ee2717 | GCC ASan + UBSan | the same | 76 of 77, S-5 only; 0 sanitizer reports |
| 3ee2717 | GCC TSan (CI's options) | the same | 76 of 77, S-5 only; no TSan report |
| 3ee2717 plus the GUI changes then uncommitted (committed in 1acbf72 with the singular-wording fix) | GCC `gui` (JUCE) | `sv_editor_gui_gallery OUT Amen_Break_Chopped_170.wav` (by hand; not in ctest; audio from the 7bb705f mockup tree, `gen_editor_data.py --wav`, whose `editor-data.js` is byte-identical to the approved one) | 64 checks, 0 failed (52 before, 12 on the bound window); all 37 comparison images regenerate byte-identical (`gui_compare.py`) |
| bd779ce (concurrent-render fix) | GCC `libs` | `svtest.sh … libs -R "^editor: "` | 78 of 79 (2 render/1.2 cases added); S-5 only |
| bd779ce | GCC ASan + UBSan | the same | 78 of 79, S-5 only; 0 sanitizer reports; the 8-thread concurrent-render test passes |
| bd779ce | GCC TSan (CI's options) | the same | 78 of 79, S-5 only; no TSan report |
| 1acbf72 (GUI binding committed) | GCC `gui` | gallery as above | 64 checks, 0 failed; the 37 comparison images again byte-identical; `window-bound@1x.png` written |
| 3c61516 (macOS test-compile fix) | GCC `libs` | `svtest.sh … libs -R "^editor: "` | 78 of 79, S-5 only (the changed test passes) |

**Clang 18.1.3** (the third configuration of earlier increments) could not be built through the lead's
wrapper: it has no clang kind, and clang under the `tsan` kind
(`svbuild.sh … tsan -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`) fails to link `sv_tests`:
the shared `tests/unit/test_main.cpp` defines the global `operator new` and `delete` (the real-time
allocation hooks), and clang links its ThreadSanitizer runtime statically on Linux, which defines them
too ("multiple definition of operator delete[](void*)"). Not a Stream C defect, and no Linux shared
TSan runtime for clang is installed here. GCC's sanitizer runtimes are shared libraries, so the test
hooks interpose and the GCC TSan build links. Clang is still covered by CI (AppleClang on macOS, with
and without TSan).

## 5a. Feature completion (variant A editor, D-49)

| Area | State |
|---|---|
| Recipe model, canonical JSON, hashing (recipe 1.0.0) | complete, tested |
| Renderer 0.3.0: region, reverse, repitch, loop and crossfade, fades, gain, peak and true-peak normalise, eq, stereo width, dither, export conversion | complete, tested against independent references; golden identical on three platforms |
| Proposed methods (DC removal, channel modes, loudness normalise) | implemented and measured; refused by default until reviewed |
| Edit session: markers, crop, loops, fades, pitch, slices, undo/redo, audition clip | complete, tested |
| Variant A window and shared components | built to the mockup; 64 gallery checks; comparisons at 1x and 2x (regenerated byte-identical on 14 December); resizing, collapsing, minimum size |
| Window bound to the engine (`EditorController` + `EditorBinding`) | **done (14 December):** every window command applied to `EditSession` as one labelled undo step; the window shows the engine's history, rows, refusals, recipe id and render key; tested headless (10 cases) and in the gallery (12 checks) |
| Window opened from the app; library, saved versions, audition through the audio engine | **not done** (E-6; `renderForAudition()` and `makeAuditionClip` exist; no `app/` change from this stream) |
| Spectrogram view | **not built** (analysis exists) |
| Time stretch, pitch shift keeping length | **not built** (S-5 open; honest failure kept) |
| Vintage sampler, compressor, other effects | **not built** (F-10, reviewer decisions) |
| Slices to virtual samples | session side complete (`sliceRecipes`); storage proposed only (D-40, lead) |

## 5b. Outstanding defects, by severity

| Severity | Item |
|---|---|
| Critical | none known |
| **High (fixed, confirmed)** | Concurrent renders of one key: one could fail on Windows (run 49190494666), breaking the determinism guarantee for the C6 store and previews. Fixed in bd779ce; the new 8-thread test passes on Linux (GCC, ASan/UBSan, TSan) and on Windows (run 49197603845, where the original test passes too). |
| Major | The window is not yet opened from the app (library, saved versions, audio engine): integration work, section 10 E-6. It is bound to the engine (`EditSession`) since 14 December. |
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
14 December: regenerated from the approved mockups (`git show 7bb705f:design/editor/…`) and the gallery
built with the binding, all 37 images are byte-identical to the committed ones; new
`window/window-bound@1x.png` (the mockup beside the window bound to the engine, showing the mockup's
recipe as the engine shows it; its differences are GUI-DEVIATIONS §8, B-1 to B-6).

## 5d. Integration readiness (the stream's plain view; not an approval)

- **Ready for the integration branch:** `sv_recipe`, `sv_dsp`, `sv_render` (the C4 provider, section 4a),
  `sv_editor` (session, audition, controller) and their tests; the GUI library `sv_editor_gui` (window and
  binding) as a self-contained component (it builds on macOS in CI and changes nothing in the app until
  something links it).
- **Not ready, and why:** the editor as a user-facing feature (the window is not opened from the app);
  time stretch and pitch shift (S-5); vintage and other effects; slice storage (lead decision); a macOS
  visual comparison.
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
  events; `EditorBinding` applies them to the session through `EditorController` (14 December).
  Deviations: `docs/research/editor/GUI-DEVIATIONS.md`.
- **Not built (shown unavailable in the GUI):** pitch shift keeping the length or formants and time
  stretching (S-5), the vintage sampler (F-10), compressor and other effects (reviewer decisions), the
  spectrogram view, slices to virtual samples (D-40 storage, Stream B).
- **Dither default:** the "no dither on a bit-perfect copy" rule is a caller default
  (`exactAtWordLength`), not a renderer default; making it the renderer's would change existing render
  keys (renderer 0.4.0, a lead decision).
- **DSP-Lab:** on 14 December `main` holds M1 (0195b44, provisionally accepted, pending its own final
  review and the owner). Its analyzers were run read-only on 186 resampler outputs and agree with this
  repository's measurements on the D-16 resampling rows (DSPLAB-VALIDATION.md). M1 has no true-peak,
  loudness, dither or transfer-function analyzer, so those rows still rest on this repository's
  independent references (NumPy/SciPy, analytic, the 64x FFT true-peak reference). DSP-Lab M2 (release
  candidate, `development/m2-advanced`) was not used.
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
5. `sv_editor_gui_gallery OUT AMEN_WAV` exits 0 with 64 passing checks (12 on the window bound to the
   engine), and the images it writes match `design/editor/comparisons/` byte for byte when regenerated
   with `gui_compare.py --window` on Linux (plus `window-bound@1x.png`).
6. Every control listed by `EditorWindowA::unavailable()` has a non-empty reason and does nothing when
   clicked; the example recipe's two refusals are the renderer's own `checkRenderable` messages.
7. No layout fault (overlap or out-of-window component) at 1680 x 1050 and at 1360 x 860.
8. `check_slice_storage.py` passes on a fresh checkout.
9. `ctest -R "editor: controller"` passes in every configuration: every window command is one undo step,
   a drag is one step, a refused edit leaves no state and no step, host commands never change the recipe.
10. `editor: render/1.2: renders of one key at the same time …` passes on Windows (the defect of run
    49190494666).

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
- Tenth (14 December, this session): recovery and three-configuration runs; the window bound to the
  engine (`EditorController`, `EditorBinding`, `EditSession` additions); the C4 provider interface
  documented and pinned by a test; the Windows concurrent-render defect fixed; S-5 licence re-check;
  DSP-Lab numerical validation (first run through DSP-Lab).
- Test expectations changed after measurement in the tenth increment: **none**. One gallery check and one
  unit test were extended, not weakened: the gallery's region-drag check now also requires the new
  "region-done" event (the window reports a drag's end), and the determinism test now reports a failed
  render's error (its demand is unchanged).
- Test expectations changed after measurement in the ninth increment: **none**. (Earlier disclosed changes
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

- E-8: CI budget: the tenth increment used three CI pushes (0b02cba; 46cb610; 3c61516, the third
  approved by the lead for the macOS test fix); a further push needs the lead's approval.
- E-9: S-5 candidates: register Signalsmith Stretch (MIT) with Signalsmith Linear (MIT), and Bungee
  (MPL-2.0) with Eigen (MPL-2.0) and PFFFT (BSD-style), as evaluation-only test dependencies, so the
  preregistered S5-CRITERIA can be measured (S5-LICENCES.md, re-check of 14 December).
- E-10: `svbuild.sh` has no clang kind, and clang's static TSan runtime cannot link the shared
  `tests/unit/test_main.cpp` hooks on Linux; add a plain clang kind if a local clang run is wanted.
- E-11: The brief's `git pull --rebase` flattens an unpushed merge of `develop` (found on C's branch,
  reported to the lead 14 December; C's branch was restored to 0b02cba before any push; the brief now
  says fetch, ancestor check, `--rebase=merges`).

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

## Session of 14 December 2026

Recovery record (AGENT-BRIEF, D-50). Head of this evidence: the docs commit that adds this section;
the last code commit before it is **3c61516** (third push, approved by the lead).

**Recovered.** Worktree `/home/claude/sv-wt/C` on `phase-3/sample-editor` at the handover's local head
`0b02cba` (15 commits beyond the pushed `46b276d`: the merge of `develop` 8778ee1 at b36593b and the
D-16 proposal with the GUI deviations at 0b02cba), with the handover snapshot's two uncommitted files
restored (`docs/streams/C-sample-editor.md` changes and this file, draft). Both were reviewed and
completed here. The editor suites that were running in three configurations when the session of
2 to 3 December stopped were killed; they were re-run (below). An accidental flattening of the merge
by `git pull --rebase` before the first push (12 develop commits replayed with new SHAs) was undone
before anything was pushed (`git reset --soft 0b02cba`, identical tree); reported to the lead, whose
brief now prescribes fetch, ancestor check and `--rebase=merges`.

**Tested** (section 5 has every command): at 0b02cba GCC, GCC ASan/UBSan and GCC TSan 66 of 67 each,
the only failure the intended S-5 test with its four unchanged values; at 3ee2717 76 of 77 in each; at
bd779ce 78 of 79 in each (GCC, ASan/UBSan, TSan); at 3c61516 78 of 79 (GCC); the GUI gallery 64 of 64
checks; the S-5 instruments reproduced by SciPy and NumPy; DSP-Lab 65 of 65 self-tests and 186 resampler outputs within
the D-16 resampling targets. The clang configuration could not be built through the lead's wrapper
(section 5, note).

**Pushed.**

| Push | Commits | CI |
|---|---|---|
| 1 (code) | 0b02cba (the 15 recovered commits) | 49190494666 (full matrix): S-5 only on macOS, macOS TSan and Linux; Windows S-5 plus the concurrent-render defect; GUI job passed; 49190486305 (stream checks): 237 of 238, S-5 only; 49190494731 (Phase 0): passed |
| 2 (code) | 045b7a6, ff7ba1a, 3ee2717, bd779ce, 1acbf72, 46cb610 (0b02cba..46cb610) | 49197603845 (full matrix): **Windows x64 241 of 242, S-5 only**: the determinism test and the new 8-thread test pass, golden 17 of 17 (the concurrent-render fix confirmed on Windows); Linux GUI job passed; **both macOS jobs failed to build**: one check in the new `test_render_interface.cpp` made Catch2 print libc++'s `file_time_type` (`__int128`), which does not compile ("use of overloaded operator '<<' is ambiguous"); GCC and MSVC accept it. The Linux sanitizer job and the stream checks (49197597124) were cancelled by push 3 (`cancel-in-progress`). 49197603894 (Phase 0): passed. |
| 3 (code, approved by the lead) | 3c61516 (test-only: the comparison into a bool, the same demand) | 49199297685 (full matrix): **only the intended S-5 test fails, in every job**: macOS arm64 app + tests 257 of 258 (both macOS jobs build again, the gallery with the binding included), macOS ThreadSanitizer 254 of 255 (no TSan report), Windows x64 241 of 242, Linux x64 ASan/UBSan 249 of 250 (sanitizer-report step passed); Linux GUI build and screenshot regression passed; golden 17 of 17 on macos-arm64, windows-x86_64 and linux-x86_64. 49199293112 (stream checks): 249 of 250, S-5 only. 49199297723 (Phase 0): passed. |
| docs | this file, the stream document, research documents, `[skip ci]` | none (docs only) |

**Commits of this session** (code first, then docs):
- 045b7a6 EditSession: effects chain, time stretch off, pitch mode, normalise restore, slice replacement,
  gesture cancel, redo discard.
- ff7ba1a EditorController: the window's commands applied to EditSession; the engine's view; 8 tests.
- 3ee2717 render/1.2 interface test through `contracts::Renderer&` (section 4a).
- bd779ce FileRenderer: concurrent renders of one key (Windows defect of run 49190494666); 2 tests.
- 1acbf72 Editor GUI: EditorBinding, drag-end event, effect index, singular wording; gallery checks;
  `window-bound@1x.png`.
- 46cb610 tools/check_dsplab.py (DSP-Lab's analyzers on the dumped outputs).
- 3c61516 render/1.2 test: file times compared outside Catch2's decomposition (macOS build).
- the docs commit (`[skip ci]`): this file, `docs/streams/C-sample-editor.md`, `DSPLAB-VALIDATION.md` and
  its output, `S5-LICENCES.md` (re-check), `GUI-DEVIATIONS.md` (§8), `ARCHITECTURE.md` (modules).

**Open defects.**
- High, fixed and confirmed on Windows (run 49197603845): concurrent renders of one key (section 5b).
- Found by CI and fixed (test only): a new check did not compile on macOS (3c61516); both macOS jobs
  build and pass except S-5 in run 49199297685.
- Major (intended, kept): S-5 fails at four ratios; no stretcher shipped.
- Major: the window is not opened from the app (E-6).
- Minor: as section 5b.

**Next.** The lead: register rows for the S-5 candidates (E-9) so they can be measured; D-16 to the owner (the proposal, with DSPLAB-VALIDATION.md); E-1 to E-11. The
stream: measure the S-5 candidates once registered; the window into the app when the integration branch
exists (E-6); a macOS comparison of the GUI (G-1); DSP-Lab M2's analyzers once accepted.
