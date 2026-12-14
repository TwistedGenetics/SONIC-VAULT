# Stream C: non-destructive sample editor (Review 03 evidence)

Stream-reported unless marked otherwise. Written by the stream on its branch for the independent
reviewer; nothing here is a self-approval of a gate (CLAUDE.md).

**Branch:** `phase-3/sample-editor`. **Head of this evidence:** see section 1 (the commit that adds this
file and every commit before it). Pull request into `develop`: #5 (draft). Nothing is merged into
`develop` or `main`; the stable beta is untouched.

## 1. Exact commit and source paths

- Reviewed head: **78eeab2** (the last code push, the seventh CI push of the session: the macOS exit
  abort fixed; CI run 49276569857); this file and the documents are committed after it with `[skip ci]`.
  Before it: 5a3b3ab (run 49254213457), f1f7dd1 (run 49241288066), 5848828 (run 49230063588) and 3c61516
  (run 49199297685).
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
- Outside the stream's own paths, **for the lead's review** (14 December, at the lead's direction):
  - `app/` (E-6, the editor in the app): new `app/gui/EditorHost.*`; `Main.cpp` (Edit › Open in Sample
    Editor, ⌘E, and the `--editor-selftest` mode); `MainComponent` (⌘E); `AppModel.h` (three one-line
    accessors for the audition engine; `startWorker` and `aliveFlag` for the editor's background jobs,
    review 03); `app/CMakeLists.txt` (the two sources, `sv_editor` and
    `sv_editor_gui` linked).
  - `docs/registers/dependency-register.md` and `licence-register.md`: the evaluation-only S-5 rows the
    lead asked for (E-9).
- Not touched by the stream: shared top-level CMake, CI, `schema/`, `modules/sv_db`, Phase 1 code,
  Paula's Revenge, DSP-Lab, TG-Development.

## 2. CI runs

| Run | Workflow | Commit | Result |
|---|---|---|---|
| **49276569857** | Build and test (PR #5, full matrix) | **78eeab2** (reviewed code head) | **Only the intended S-5 test fails, in every job:** macOS arm64 app + tests 262 of 263, macOS ThreadSanitizer 259 of 260 (no TSan report), Windows x64 246 of 247, Linux x64 ASan/UBSan 254 of 255 (no sanitizer reports in Sonic Vault code); Linux GUI build and screenshots passed; golden 17 of 17 on three platforms. |
| 49276560544 | Stream checks (push) | 78eeab2 | 254 of 255, S-5 only. |
| 49276569871 | Phase 0 checks | 78eeab2 | passed. |
| **49254213457** | Build and test (PR #5, full matrix) | 5a3b3ab | **Only the intended S-5 test fails, in every job:** macOS arm64 app + tests 262 of 263, macOS ThreadSanitizer 259 of 260 (no TSan report), Windows x64 246 of 247, Linux x64 ASan/UBSan 254 of 255 (no sanitizer reports in Sonic Vault code); Linux GUI build, screenshots and evidence self-test passed; golden 17 of 17 on three platforms. Read by the stream from the job logs. |
| 49254203671 | Stream checks (push) | 5a3b3ab | 254 of 255, S-5 only; Python prototypes passed. |
| 49254213488 | Phase 0 checks | 5a3b3ab | passed. |
| **49241288066** | Build and test (PR #5, full matrix) | f1f7dd1 | **Only the intended S-5 test fails, in every job:** macOS arm64 app + tests 260 of 261, macOS ThreadSanitizer 257 of 258 (no TSan report), Windows x64 244 of 245, Linux x64 ASan/UBSan 252 of 253 ("No sanitizer reports in Sonic Vault code"); Linux GUI build, screenshots, evidence self-test and baseline comparison passed; golden 17 of 17 on macos-arm64, windows-x86_64, linux-x86_64. The theme check passes everywhere. Read by the stream from the job logs. |
| 49241279820 | Stream checks (push) | f1f7dd1 | Linux 252 of 253, S-5 only, no sanitizer reports in Sonic Vault code; Python prototypes passed. |
| 49241288061 | Phase 0 checks | f1f7dd1 | passed. |
| **49230063588** | Build and test (PR #5, full matrix) | 5848828 | **Two failures in every test job: the intended S-5 test and `gui_theme_has_no_literal_colours`** (a colour literal in the new `app/gui/EditorHost.cpp`; a real defect, fixed in f1f7dd1): macOS arm64 app + tests 259 of 261, macOS ThreadSanitizer 256 of 258 (no TSan report), Windows x64 243 of 245, Linux x64 ASan/UBSan 251 of 253 (sanitizer step: no reports in Sonic Vault code; the known third-party SQLite UBSan report, KI-71). Linux GUI build, screenshots, evidence self-test and baseline comparison passed (the app with the editor builds on Linux and macOS). Golden 17 of 17 on macos-arm64, windows-x86_64, linux-x86_64. The macOS job's steps after the test step (screenshots, self-tests, DMG) did not run. Read by the stream from the job logs. |
| 49230054142 | Stream checks (push) | 5848828 | 251 of 253: S-5 and the same theme-literal check. |
| 49230063654 | Phase 0 checks | 5848828 | passed. |
| **49199297685** | Build and test (PR #5, full matrix) | **3c61516** (previous reviewed code head) | Only the intended S-5 test fails, in every job: macOS arm64 app + tests 257 of 258; macOS ThreadSanitizer 254 of 255, no TSan report; Windows x64 241 of 242; Linux x64 ASan/UBSan 249 of 250, sanitizer-report step passed; Linux GUI build and screenshot regression passed. Golden table 17 of 17 renders, keys and keys-before-rendering identical on macos-arm64, windows-x86_64, linux-x86_64. Read by the stream from the job logs. |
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
  preregistered before measuring one (S5-CRITERIA.md). On 14 December two candidates were measured
  against them (E-9, evaluation only): **neither meets them** (each fails in all 16 conditions; T9 and
  T11 not measured), so the test stays failing (S5-EVALUATION-PLAN.md §8).
- **Real failure found by CI, fixed:** `editor: renders are deterministic: same key, same bytes, across
  runs and threads` failed once on Windows (run 49190494666 at 0b02cba; passed at 3000b09 and 46b276d).
  Fixed in product code (bd779ce); the test's demand is unchanged. Confirmed on Windows in run
  49197603845 (241 of 242, S-5 only).
- **Found by CI, fixed (test only):** the new check "a render already in place is not rewritten" did not
  compile on macOS (run 49197603845; libc++'s file time cannot be printed by Catch2). Fixed in 3c61516
  (the same equality, checked as a bool).
- **Found by CI, fixed (product code):** `gui_theme_has_no_literal_colours` failed in every job of run
  49230063588 at 5848828: the new `app/gui/EditorHost.cpp` passed a colour literal to its window. Fixed
  in f1f7dd1 (the editor theme's colour); the check is unchanged; run 49241288066 confirms it.
- **Exclusions:** none by this stream. (CI's macOS TSan job excludes three Stream A tests by name; not
  this stream's.)
- **Skips:** none. No editor test is tagged hidden, may-fail or skipped.
- **Not in ctest:** the GUI gallery (`sv_editor_gui_gallery`) needs `SV_BUILD_APP=ON` and the mockup's
  audio, so it is run by hand (section 5). On macOS CI the app preset builds it (compile only). The
  app's `--editor-selftest` (E-6) is run by hand under `xvfb-run` here; CI does not run it yet (a
  workflow step is the lead's, section 10, E-12).
- **Changed after their first run (disclosed):** two of the gallery's new in-app checks (e4a1e1e) failed
  on their first run and were changed in 0d73e22: exact pixel equality became "at most one level apart,
  at most 100 pixels" (10 pixels differed by one level), and the layout walk now stops at a viewport as
  its comment always said (GUI-DEVIATIONS.md, I-1 and the note after §9). The S-5 evaluation tool's T2
  now uses the criterion's instrument and Signalsmith a fixed seed (5848828; S5-EVALUATION-PLAN.md §8).
  No unit-test expectation and no S-5 guard changed.

## 4. Contract and format versions

| Item | Version |
|---|---|
| C1 PCM access (`sv::audio::PcmReader`) | pcm-access/1.2 (merged at b36593b; `MemoryPcmSource` gives no decoder, as 1.2 allows for a source without a file) |
| C4 render (`FileRenderer`, `keyFor`, `conversionKeyFor`) | render/1.2 |
| `sv::Result` / `sv::Error` | sv_core (unchanged) |
| Recipe schema / canonical form | recipe 1.0.0 / recipe-canonical/1 (unchanged) |
| Renderer | 0.3.0 (unchanged: no golden output or key changed; see E-7 for the ping-pong refusal) |
| Methods used | tg.fade/1, tg.loop-xfade/1, tg.onset.flux/1, tg.truepeak/1, tg.spectrum/2, tg.eq.biquad/1, tg.width/1, tg.tpdf/1; proposed: tg.dc-remove/1, tg.channels/1, tg.loudness/1 |
| Evaluation instruments (test tree only) | tg.eval.lsd/1, tg.eval.onset/1; T2 of the S-5 criteria with the IEEE 1057 four-parameter fit (`SineFit.h`, the resampling tests' fit) |
| S-5 candidates (evaluation only, `-DSV_S5_CANDIDATES=ON`, off by default) | Signalsmith Stretch 1.4.0 (`a670068`) with Signalsmith Linear 0.6.4 (`de55e6a`); Bungee v2.4.43 Basic (`f52feaf`) with Eigen (`c29c800`) and PFFFT (`02fe771`) |
| Library tables written by the editor (doc 10 §2; no schema change) | `recipes` (insert only, immutable), `virtual_samples`, `virtual_recipe_history` |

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
`/home/claude/lead/svbuild.sh <worktree> <libs|asan|tsan|gui|clang>` and tests only with
`/home/claude/lead/svtest.sh <worktree> <kind> -R "^editor: "` (one shared FIFO slot for all streams).
GCC 13.3 for `libs`, `asan`, `tsan` and `gui`; clang 18.1.3 for `clang` (the lead's new kind, E-10).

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
| 8cf7e4a plus the audio-thread document test (committed as 9b26df3) | clang 18.1.3 (`clang`); GCC `libs`; GCC ASan + UBSan; GCC TSan (CI's options) | `svtest.sh … <kind> -R "^editor: "` | 81 of 82 in each (3 document cases added); S-5 only; 0 sanitizer reports; no TSan report |
| 8dfae09 code (evaluation files unchanged to 8cf7e4a) | clang `-DSV_S5_CANDIDATES=ON` | `svrun.sh … sv_s5_eval --tsv` (run 1) | rc 0; S5-CANDIDATES-run1.txt (two departures from the criteria found, section 3) |
| **5848828** | clang `-DSV_S5_CANDIDATES=ON` | `svrun.sh … sv_s5_eval --tsv` (run 2) | rc 0; S5-CANDIDATES-run2.txt: no candidate meets the criteria; verdicts re-derived from the TSV by a separate script (the same counts) |
| **5848828** | GCC `libs` | `svtest.sh … libs -R "^editor: "` | **81 of 82**, S-5 only (8.50 / 5.95 / 5.14 / 7.28 dB, unchanged) |
| **5848828** | GCC ASan + UBSan | the same | **81 of 82**, S-5 only; `LastTest.log`: 0 sanitizer reports |
| **5848828** | GCC TSan (CI's options) | the same | **81 of 82**, S-5 only; no TSan report (the document test drives the engine on its own audio thread) |
| **5848828** | clang 18.1.3 | the same | **81 of 82**, S-5 only |
| **f1f7dd1** | GCC `libs`, whole suite | `svtest.sh … libs` (no filter) | **252 of 253**, S-5 only; the theme check passes |
| **f1f7dd1** (the theme fix) | GCC `gui`, high-priority lane (lead) | `svtest.sh … gui -R "gui_theme_has_no_literal_colours\|^editor: "`; `--editor-selftest` again | 82 of 83: the theme check passes, S-5 the only failure; self-test 10 of 10 |
| 0d73e22 (= 5848828 for the GUI) | GCC `gui` (JUCE) | `sv_editor_gui_gallery OUT Amen_Break_Chopped_170.wav` (by hand, as before) | **69 checks, 0 failed** (5 in-app checks added; "10 pixels differ … by at most 1 level"); `gui_compare.py --window`: the 38 existing images byte-identical, `window-in-app@1x.png` new |
| 0527cd8 (= 5848828 for the app) | GCC `gui`, `xvfb-run -a -s "-screen 0 1920x1200x24"` | `svault gen-showcase`, `add-library`, `scan --threads 2`, `seed-showcase`; `SonicVault --editor-selftest OUT --db … --peaks … --select Amen_Break` | **10 checks, 0 failed**: opened on the selected sample (title "Sample Editor — Amen_Break_Chopped_170 (new virtual sample, not saved)"), Reverse one undo step, Save wrote `virtual_samples` and `virtual_recipe_history`, Play rendered and played by the app's engine (position 0.95 s on the simulated device), window rendered 1680 x 1014, Close, source byte-identical |

**Clang 18.1.3**, until the lead added the `clang` kind (E-10, the rows above), could not be built
through the lead's wrapper: it had no clang kind, and clang under the `tsan` kind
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
| Variant A window and shared components | built to the mockup; 69 gallery checks (64 until the in-app checks of 14 December); comparisons at 1x and 2x (regenerated byte-identical on 14 December); resizing, collapsing, minimum size |
| Window bound to the engine (`EditorController` + `EditorBinding`) | **done (14 December):** every window command applied to `EditSession` as one labelled undo step; the window shows the engine's history, rows, refusals, recipe id and render key; tested headless (10 cases) and in the gallery (12 checks) |
| Window opened from the app; library, saved versions, audition through the audio engine | **done (14 December, E-6), for the lead's review:** Edit › Open in Sample Editor (⌘E) on the browser's selected sample opens the variant A window in its own app window (`app/gui/EditorHost.*`) with the system title bar as the mockup's; the original decoded on a worker (C1); its newest virtual sample or a new one; Save, Save as new variation and opening a saved version, written to `recipes`, `virtual_samples` and `virtual_recipe_history` (`RecipeStore`, `EditorDocument`; no schema change); A · Processed, B · Original and Play slice rendered on a worker and played by the app's `AuditionEngine`, which only reads the clips on the audio thread; a save prompt on close. Render to store, Export, the WAV tile and collections are unavailable with their reasons (Streams F and B); the keyboard plays nothing yet (P-11). Deviations GUI-DEVIATIONS §9. |
| Spectrogram view | **not built** (analysis exists) |
| Time stretch, pitch shift keeping length | **not built** (S-5 open; honest failure kept). Candidates measured 14 December (E-9): none meets the criteria (section 3) |
| Vintage sampler, compressor, other effects | **not built** (F-10, reviewer decisions) |
| Slices to virtual samples | session side complete (`sliceRecipes`); storage proposed only (D-40, lead) |

## 5b. Outstanding defects, by severity

| Severity | Item |
|---|---|
| Critical | none known |
| **High (fixed, confirmed)** | Concurrent renders of one key: one could fail on Windows (run 49190494666), breaking the determinism guarantee for the C6 store and previews. Fixed in bd779ce; the new 8-thread test passes on Linux (GCC, ASan/UBSan, TSan) and on Windows (run 49197603845, where the original test passes too). |
| Major (resolved on this branch, awaiting the lead's review) | The window was not opened from the app: done in the eleventh increment (E-6, `app/` changes for the lead's review). |
| Minor (fixed before push) | 8cf7e4a alone does not compile the app (JUCE 8's `userBounds` is a float rectangle); fixed in 1381d67, pushed together. |
| Medium (Stream A's review, fixed, confirmed by CI 49254213457) | Opening hashed the source twice on the message thread; waveforms scanned every frame per paint; detached threads; quitting discarded unsaved editor changes (section "Stream A's ownership review"). |
| Minor (found by CI, fixed, confirmed) | `EditorHost.cpp` used a colour literal, failing `gui_theme_has_no_literal_colours` (AP-04) in every job of run 49230063588; fixed in f1f7dd1 (the theme's colour); run 49241288066 passes it everywhere. |
| Major (intended, kept) | S-5 test fails: the evaluation baseline exceeds the 4.0 dB guard at four ratios. No stretcher is shipped; the stage is refused. Neither measured candidate meets the criteria (section 3). |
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
14 December, E-6: `window/window-in-app@1x.png`, the mockup below its 36 px title bar beside the window
as the app shows it under the system title bar (1680 x 1014; GUI-DEVIATIONS §9, I-1 to I-6); regenerated
at 0d73e22, the other 38 images byte-identical. The real app window from the self-test
(`editor-in-app.png`, the showcase library's sample) was looked at and is not committed.

## 5d. Integration readiness (the stream's plain view; not an approval)

- **Ready for the integration branch:** `sv_recipe`, `sv_dsp`, `sv_render` (the C4 provider, section 4a),
  `sv_editor` (session, audition, controller) and their tests; the GUI library `sv_editor_gui` (window and
  binding) as a self-contained component (it builds on macOS in CI and changes nothing in the app until
  something links it).
- **Ready for the lead's review (outside the stream's paths):** the editor in the app (E-6): `app/`
  changes listed in section 1; it opens, saves to the library and auditions through the app's engine,
  checked by `--editor-selftest` under a virtual display on Linux.
- **Not ready, and why:** time stretch and pitch shift (S-5: no candidate meets the criteria); vintage
  and other effects; slice storage (lead decision); a macOS visual comparison and a macOS run of the
  self-test; the keyboard playing the sample (P-11).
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

- **GUI:** built and checked in the gallery on Linux (JUCE software renderer, FreeType); opened from the
  app and run there under a virtual display on Linux only (`--editor-selftest`); not yet compared or run
  on macOS (CoreText, the native title bar).
- **Rule 3 in the app:** the audio thread's part is checked at the engine (`AuditionEngine` driven on
  its own thread with the real-time hooks while another thread hands it clips, and under GCC TSan); the
  app's only addition is `AppModel::playEditorClip`, the same `engine.play` call the browser's playback
  uses. The app itself is not built with TSan (the wrapper's `tsan` kind and CI's TSan job build no
  app). The window reports actions as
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
5. `sv_editor_gui_gallery OUT AMEN_WAV` exits 0 with 69 passing checks (12 on the window bound to the
   engine, 5 on the window in the app), and the images it writes match `design/editor/comparisons/` byte
   for byte when regenerated with `gui_compare.py --window` on Linux.
6. Every control listed by `EditorWindowA::unavailable()` has a non-empty reason and does nothing when
   clicked; the example recipe's two refusals are the renderer's own `checkRenderable` messages.
7. No layout fault (overlap or out-of-window component) at 1680 x 1050 and at 1360 x 860, and in the app
   at 1680 x 1014 and 1360 x 824.
8. `check_slice_storage.py` passes on a fresh checkout.
9. `ctest -R "editor: controller"` passes in every configuration: every window command is one undo step,
   a drag is one step, a refused edit leaves no state and no step, host commands never change the recipe.
10. `editor: render/1.2: renders of one key at the same time …` passes on Windows (the defect of run
    49190494666).
11. `SonicVault --editor-selftest OUT --db LIB --peaks PEAKS --select Amen_Break` on the showcase
    library (`svault gen-showcase`, `add-library`, `scan`, `seed-showcase`) exits 0 with 10 passing
    checks under a virtual display, and the sample file is byte-identical afterwards.
12. `ctest -R "editor: document"` passes in every configuration including ThreadSanitizer.
13. `sv_s5_eval` built with `-DSV_S5_CANDIDATES=ON` reproduces S5-CANDIDATES-run2.txt (every value
    is deterministic) and no shipped target links a candidate (`SV_S5_CANDIDATES` is off by default).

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
- Eleventh (14 December, continued): the editor in the app (E-6); the S-5 candidates measured (E-9).
  Changed after a first run: two gallery checks and the S-5 tool's T2 instrument and seed (section 3).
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
- E-6: **Done on this branch (14 December), for the lead's review**, since it changes `app/` (section 1).
  Still open: a macOS comparison and a macOS run of the self-test.
- E-7: Review 02 asked for ping-pong crossfades to be refused, and they now are
  (`loop_crossfade_undefined`). Before, such a recipe rendered with the forward-loop crossfade (the
  REFUSED-STAGES.md finding), so a recipe that rendered under 0.3.0 is now refused under 0.3.0. No
  golden case covered it. Keep 0.3.0 (the earlier output was a defect), or bump the renderer version?

- E-8: CI budget: three pushes in the tenth increment (the third approved), and two more approved on
  14 December (five in all); the eleventh increment uses them as recorded in the session section.
- E-9: **Approved and done:** registered as evaluation-only, pinned, off by default; measured (section 3).
- E-10: **Done by the lead** (`clang`, `clang-asan` kinds); the editor suite runs under `clang`.
- E-11: The brief's `git pull --rebase` flattens an unpushed merge of `develop` (found on C's branch,
  reported to the lead 14 December; C's branch was restored to 0b02cba before any push; the brief now
  says fetch, ancestor check, `--rebase=merges`).
- E-12: Add the app's `--editor-selftest` to CI (the macOS app job and the Linux GUI job, after the
  screenshots, on the showcase library they already build: one step each, no new job). CI is the
  lead's.
- E-13: Rule 3 in the app under TSan: neither the wrapper's `tsan` kind nor CI's TSan job builds the
  app. A TSan build of the app running `--editor-selftest` would cover the app's audio glue too.
- E-14: S-5 next steps (no candidate meets the criteria): define `tg.eval.stereo/1` for T9 before any
  use; whether to measure other settings of the two candidates (written down first, then one run); the
  remaining candidates are the owner's licence decisions (SoundTouch LGPL, élastique commercial,
  Rubber Band commercial, AKAIZER terms). Any adoption needs an ADR and the owner's decision. Note for
  the ADR register: ADR-0004 names Signalsmith Stretch as the provisional default; on these
  measurements it does not meet the preregistered criteria.
- E-15: Review of the `app/` changes (E-6) and the shared files touched for E-9 (registers), which are
  outside Stream C's paths.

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
- A-7: How the editor is opened. The approved designs show the window, not how it opens; it is
  Edit › Open in Sample Editor (⌘E) on the browser's selection (the app's menu pattern). Add a
  double-click or a context-menu item, and which?
- A-8: S-5: neither Signalsmith Stretch nor Bungee (open-source edition) meets the transparent criteria
  on synthetic material. Whether to buy an evaluation licence of a commercial stretcher (élastique,
  Rubber Band) or approve SoundTouch (LGPL) for evaluation; and when to run the listening test (T11).

## Session of 14 December 2026

Recovery record (AGENT-BRIEF, D-50). Head of this evidence: the docs commit that adds this section;
the last code commit before it is **5848828** (fourth push; the first part of this section ends at
3c61516, the third push, and the continuation below covers 5109fc5 to 5848828).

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

### Continued after the first report (lead's list of 14 December: E-6, then S-5, then this record)

Lead decisions received: E-10 done (`svbuild.sh` has `clang` and `clang-asan`); E-9 approved as
evaluation-only test dependencies (registered on this branch, pinned, behind an option that is off by
default; adoption is a separate ADR and the owner's decision); two more CI pushes, batched.

**Commits** (local order; code first, then this file `[skip ci]`):
- 5109fc5 E-6 engine: `EditorDocument` and `RecipeStore` (saved virtual samples and versions in the
  library database; no schema change); `EditSession::replaceRecipe`, `EditorController::openRecipe`;
  3 tests.
- 0de34b0 S-5 harness: `evaluateShift()` (pitch shift keeping the length), defined before any candidate
  was measured.
- 8dfae09 S-5 candidates, evaluation only: `SV_S5_CANDIDATES` (off), pinned FetchContent, adapters,
  `sv_s5_eval`; register rows (E-9).
- e4a1e1e Editor GUI for the app window: no own title bar under the system's; host features unavailable
  with the host's reason; fonts from memory; gallery in-app checks.
- 8cf7e4a E-6 app: `EditorHost`, Edit › Open in Sample Editor (⌘E), audition through the app's engine.
  **This commit alone does not compile the app** (JUCE 8's `userBounds` is a float rectangle); fixed
  in 1381d67 before any push.
- 9b26df3 E-6 test: the engine on its own audio thread while the message thread hands it clips.
- 1381d67 EditorHost: the display's user bounds as integers (the 8cf7e4a compile error).
- 0527cd8 E-6: `SonicVault --editor-selftest` (the editor run inside the app; 10 checks).
- 0d73e22 Editor gallery: the two in-app checks changed after their first run (disclosed);
  `window-in-app@1x.png`.
- 5848828 S-5 evaluation: T2 by the criterion's four-parameter fit; Signalsmith seeded; T10 over every
  output.
- f1f7dd1 EditorHost: the window's background from the editor theme (the colour literal CI found in run
  49230063588).
- the docs commit (`[skip ci]`): this file, `C-sample-editor.md` (eleventh increment),
  `S5-EVALUATION-PLAN.md` §8 with `S5-CANDIDATES-run1.txt` and `-run2.txt`, `GUI-DEVIATIONS.md` §9.

**Tests** (section 5 has the commands): at 5848828 the editor suite 81 of 82 with GCC, GCC ASan/UBSan
(0 reports) and GCC TSan (no report) and clang 18.1.3; the only failure is the S-5 test with its four unchanged
values. At f1f7dd1 the whole local suite (`libs`, no filter) 252 of 253, S-5 only, and the gui
configuration's editor tests plus the theme check 82 of 83, S-5 only. The gallery 69 of 69 checks; the
38 existing comparison images byte-identical. The app's `--editor-selftest` 10 of 10 under `xvfb-run`
(at 0527cd8 and again at f1f7dd1).

**S-5** (S5-EVALUATION-PLAN.md §8): Signalsmith Stretch 1.4.0 and Bungee 2.4.43 Basic measured against
the unchanged criteria in 16 conditions each; **neither meets them** (16 of 16 conditions fail for each;
T9 and T11 ERROR, not measured). Run 1 found that T2 used the harness's zero-crossing estimate instead of
the criterion's four-parameter fit and that Signalsmith's default constructor is not deterministic; both
corrected (5848828) and run 2 recorded; the verdict did not depend on either. The S-5 test stays
failing; nothing is proposed for adoption.

**Pushed.**

| Push | Commits | CI |
|---|---|---|
| 4 (code, the first of the two approved) | 5109fc5 … 5848828 (f6f52b4..5848828, ten commits) | 49230063588 (full matrix): S-5 and **`gui_theme_has_no_literal_colours`** fail in every test job (a colour literal in `EditorHost.cpp`, found by CI: the local runs covered only `-R "^editor: "`); everything else passes: macOS 259 of 261, macOS TSan 256 of 258, Windows 243 of 245, Linux ASan/UBSan 251 of 253; Linux GUI job passed; golden 17 of 17 on three platforms. 49230054142 (stream checks) 251 of 253, the same two. 49230063654 (Phase 0) passed. |
| 5 (code, the second approved; the lead asked for it first, for the integration run) | f1f7dd1 (the theme colour fix) | 49241288066 (full matrix): **only S-5 fails, in every job**: macOS 260 of 261, macOS TSan 257 of 258, Windows 244 of 245, Linux ASan/UBSan 252 of 253 (no sanitizer reports in Sonic Vault code); Linux GUI job passed; golden 17 of 17 on three platforms. 49241279820 (stream checks) 252 of 253, S-5 only. 49241288061 (Phase 0) passed. |
| 6 (code, approved by the lead for Stream A's review) | 0ea9eba, df789f8, 5a3b3ab | 49254213457 (full matrix): only S-5 fails, in every job: macOS 262 of 263, macOS TSan 259 of 260, Windows 246 of 247, Linux ASan/UBSan 254 of 255; Linux GUI job passed; golden 17 of 17 on three platforms. 49254203671 (stream checks) 254 of 255. 49254213488 (Phase 0) passed. |
| docs | this file and the documents above, `[skip ci]` | none (docs only) |

**Open defects.**
- Medium, fixed and confirmed by CI (run 49254213457): Stream A's review findings 1, 2, 6 and 7, and the
  low ones (section "Stream A's ownership review" below).
- Major (intended, kept): S-5 fails at four ratios; no candidate meets the criteria; no stretcher shipped.
- Minor (fixed before push): 8cf7e4a alone did not compile the app (1381d67).
- Minor, found by CI, fixed in f1f7dd1 and confirmed by CI (run 49241288066): a colour literal in
  `EditorHost.cpp` failed the repository's theme check (AP-04) in every job of run 49230063588. Lesson recorded: before a code push the stream
  now runs the whole local suite, not only the editor tests.
- Minor: as section 5b (true-peak noise under-read, E-7, Linux-only GUI comparison, keyboard labels).
- Limits, not defects: no macOS run of the editor in the app yet; the app is not built under TSan
  (E-13); the self-test is not in CI (E-12).

**Next.** The lead: the E-9 register rows (E-15; `app/` was reviewed by Stream A, and its findings are
fixed below); add the self-test to CI (E-12); E-13; on the integration branch, `startWorker` may be
replaced by B's `startBackgroundJob`; D-16 to the owner. The owner: A-7, A-8 and the earlier questions. The stream: a macOS
comparison of the GUI (G-1) and the editor in the app on macOS once CI runs the self-test; T9's
instrument if the lead wants S-5 continued (E-14); DSP-Lab M2's analyzers once accepted.

### Stream A's ownership review of the editor in the app (14 December, after the fifth push)

The lead passed on Stream A's review of C's `app/` changes (`docs/parallel/review-03/stream-A.md` on
`phase-1/final-closeout` d002974, "Ownership review of stream C's app/ changes and the B+C
integration"). Rule 3, the baselines and the merge with B hold. Four medium findings and two low ones
were to be fixed for the integrated beta, each with a regression test where feasible; one more CI push
approved (six in total).

| Finding (A's #) | Fix | Regression test |
|---|---|---|
| 1. Opening hashed the whole source twice on the message thread (medium) | 0ea9eba: `EditorDocument::decode` returns a `DecodedSource` (PCM, PCM hash, waveform levels) made by `prepare()` on the decode worker; `open()` uses the given hash and computes none; `EditorController` takes a known hash | `editor document: the decode worker makes the PCM hash and the waveform levels; opening makes neither` (a marker hash given to `open()` is what the recipe and the controller carry) |
| 2. Waveforms scanned every frame shown on each paint (medium, long files) | df789f8: a view of more than 524,288 frames that the levels resolve is drawn from Phase 1's waveform levels (waveform/2: `LevelBuilder` on the decode worker, `Levels::envelope` per column); a shorter view, or one zoomed in past the finest block, reads only the frames it shows (at most columns × finest block per lane, as ADR-0009 says a zoomed view must); short sources draw exactly as before | gallery: five checks on a minute of synthetic stereo (no PCM sample read zoomed out; the levels' columns hold every sample within a quantisation step and one finest block; the zoomed-in bound; the cost without levels) |
| 6. Detached threads; the open callback used the model before any check (medium) | 5a3b3ab: decoding and audition renders run as the model's background jobs (`AppModel::startWorker`: the futures the app waits for on exit, as Phase 1's jobs); the open callback returns when the app is closing (`AppModel::aliveFlag`), the play callback when the window has gone | `editor: the app's sample editor starts no thread of its own` (source check; fails on the old code) |
| 7. Quitting discarded unsaved editor changes (medium) | 5a3b3ab: Command-Q, the main window's close button and the system's quit go through `MainWindow::requestQuit`; each editor with unsaved changes asks "Save changes?" in turn (`EditorHost::askToSave`, `confirmQuit`); Cancel keeps the app open | `--editor-selftest`: Cancel (app stays, change unsaved), Don't Save (quits, nothing written), Save (a new version, then quits), nothing unsaved (no question) |
| 3. `showIdentity()` read and hashed every saved version on each recipe change (low) | 0ea9eba, 5a3b3ab: versions carry their recipe hash (one join in `RecipeStore::versions`); the window compares strings | document test: each version's `recipeHash` equals the stored recipe's |
| B+C, low: reasons said B's organisation was "not in this build" | 5a3b3ab: "… is not connected to … in the editor yet" (true on this branch and in the integrated app); also for F's render store and export screens; GUI-DEVIATIONS I-2, I-3 | — (text) |

Also fixed while there (minor, found by the stream): every content update of the same source (each
recipe change in the app) reset a chosen Mid, L or R lane to the stereo view while the lane control
still showed the choice (df789f8).

**Measured** (the message thread's cost on a long source; `sv_editor_gui_gallery --long 600` at the GUI
code of 5a3b3ab, through `svrun.sh`, alone in the slot; cloud workspace, Linux x86-64, Intel Xeon
2.1 GHz, 2 cores, GCC 13.3 RelWithDebInfo, JUCE's software renderer; a 600 s synthetic stereo source at
44.1 kHz, 26,460,000 frames; the window at the in-app size 1680 x 1014 painted with
`createComponentSnapshot` at 1x; median and minimum of 7 runs). "Before" is the same binary without
levels, which is the earlier drawing code unchanged, and for opening the two hashes the earlier code
made; it is not a build of the earlier commit.

| Message-thread work | Before | After |
|---|---|---|
| Opening (passes over the source: two PCM hashes, then none) | 106.96 ms (min 105.80) | 0.04 ms (min 0.04) |
| Window paint, zoomed out | 284.15 ms (min 281.22) | 24.37 ms (min 23.98) |
| Window paint, a sixteenth of the source shown | 207.52 ms (min 206.38) | 28.60 ms (min 27.70) |
| Window paint, zoomed in past the levels' detail (972,800 frames shown) | 206.07 ms (min 204.18) | 26.29 ms (min 25.39) |
| PCM samples read by one paint, zoomed out (waveform / overview) | 52,920,000 / 52,920,000 | 0 / 0 |

The decode worker's `prepare()` (hash and levels) took 300.91 ms for that source, off the message thread.
About 24 ms of every paint is the rest of the window (text, rack, controls), not the waveform.

**Limits that remain.** The Mid lane of a long source computes the mid signal and its levels once on
the message thread when chosen, and L or R copy the channel (both one pass, on that click only). A
zoomed-in view of a very long source still reads up to columns × finest block frames per lane per paint
(for 600 s: at most 3.9 million samples); a finer level for the editor would be an ADR-0009 follow-up.
Quitting while a long source is still decoding waits for the decode to finish (the job cannot be
cancelled). The app is still not built under TSan (E-13).

**Tests** (at 5a3b3ab, normal lane; the commands as in section 5):
- whole local suite (`libs`, no filter) 254 of 255;
- gui configuration (`-R "^editor: |gui_theme"`) 84 of 85;
- GCC ASan/UBSan 83 of 84, 0 reports;
- GCC TSan (CI's options) 83 of 84, no report;
- clang 18.1.3 83 of 84.

In each, the only failure is the intended S-5 test. Gallery 74 of 74 checks (5 new on the long
source); the 39 comparison images regenerate byte-identical. `--editor-selftest` 17 of 17 under
`xvfb-run` (7 new: the quit prompt three ways, nothing asked without changes). The new document test
first failed on its own design (the marker hash was not in the `xxh3-128:` form the recipe validates);
the marker was corrected, the check was not.

**CI** (sixth push, approved by the lead; 5a3b3ab):
- Run 49254213457 (full matrix): only the intended S-5 test fails, in every job.
  - macOS arm64 app + tests 262 of 263;
  - macOS ThreadSanitizer 259 of 260, no TSan report;
  - Windows x64 246 of 247;
  - Linux x64 ASan/UBSan 254 of 255.
  - The Linux GUI build, screenshots (PASS, mean difference 0.0) and evidence self-test passed.
  - Golden 17 of 17 on all three platforms.
- 49254203671 (stream checks): 254 of 255, S-5 only, no sanitizer reports in Sonic Vault code; Python
  prototypes passed.
- 49254213488 (Phase 0): passed.

### The macOS exit abort after the editor (integration CI run 49264623351)

**Found by the integration's CI.** Run 49264623351 was the first to run the app-level steps on macOS
(accb15f). The editor self-test printed all its checks "ok", then the app aborted on exit:
`libc++abi: terminating due to uncaught exception of type std::__1::system_error: mutex lock failed:
Invalid argument`, "Abort trap: 6". The evidence and interaction self-tests in the same job exited normally.

**Cause (Stream C's; severity high: any user who opened an editor and quit saw the abort on macOS).** The
editor GUI kept its four DM Sans faces in a file-scope static (`juce::Typeface::Ptr faces[4]`,
`EditorGui.cpp`), loaded from memory when an editor opens (since e4a1e1e) and never released. They were
therefore destroyed with the program's statics after JUCE had shut down. On macOS `~CoreTextTypeface`
removes itself from JUCE's CoreText registry, a function-local static holding a `std::mutex`
(`juce_Fonts_mac.mm`). That registry is constructed after `faces`, so it is destroyed before them, and its
mutex no longer locks. Linux passes silently: FreeType's destructor asks for its list with
`getInstanceWithoutCreating()`, which is null after JUCE's shutdown. The lead's other hypothesis (the
model's background futures waited for after its members) was checked: no worker was running at that exit,
and none of the editor's jobs touches the waveform service or the organiser. A hardens that order separately.

**Fix (78eeab2, the seventh CI push, approved).**
- `editor::gui::Theme::releaseFonts()` and `loadedFonts()`.
- The app's `shutdown()` releases the faces next to the app Theme's resources; the gallery does so
  before its JUCE initialiser ends; `EditorHost` reloads them only when they are not held.

**Regression check.** At start-up the app registers `checkNothingOutlivesJuce` with `atexit`. It runs after
JUCE has shut down and before the editor's statics are destroyed. If any editor typeface is still held, it
prints the reason and exits 70. That makes the editor self-test fail on Linux too when the release is
missing. Shown both ways on Linux in the integrated tree (`integration-work/C`, GCC `gui`, under
`xvfb-run`, through `svrun.sh`):
- with the check and without the release: the self-test's 17 checks pass, then "exit order: 4 editor
  typeface(s) still held after JUCE shut down", exit status 70;
- with the release: exit status 0.

**Tests and CI at 78eeab2** (the seventh push):
- Locally, high lane (lead): the whole gui-configuration suite 254 of 255, S-5 only; the gallery 74 of 74,
  exit 0; `--editor-selftest` 17 of 17, exit 0.
- CI run 49276569857 (full matrix): only the intended S-5 test fails, in every job. macOS arm64 app +
  tests 262 of 263, macOS ThreadSanitizer 259 of 260 (no TSan report), Windows x64 246 of 247, Linux x64
  ASan/UBSan 254 of 255 (no sanitizer reports in Sonic Vault code). The Linux GUI job and its screenshots
  passed, and golden is 17 of 17 on three platforms.
- 49276560544 (stream checks): 254 of 255, S-5 only. 49276569871 (Phase 0): passed.
- This branch's workflow has no macOS editor self-test step (it came with accb15f on `develop`), so the
  macOS proof is the next integration run after 78eeab2 is merged.

**Afterwards (integration work for the lead, `integration-work/C` 6613f1c, not pushed; record in
`docs/parallel/integration/GUI-2026-12-14.md` there):**
- b644896 (`[skip ci]`, pushed by the fetch-and-ancestor procedure; not a CI push). The editor
  self-test now waits for the quit prompt's answer. Under an ASan build of the integrated app, five
  quit-prompt checks had read the state before the asynchronous answer arrived. The checks are unchanged,
  and with the wait 17 of 17 pass under ASan and TSan.
- The integrated app's sanitizer record (E-13), runs under ASan/UBSan and under TSan:
  - the editor, evidence and integration self-tests;
  - B's organisation screenshots;
  - the Phase 1 screenshots run.

  All exit 0, with 0 reports, ours or third-party.
- Open, minor (C): on the macOS CI runner's smaller display the editor's content rendered at 1360 × 792,
  below the 1360 × 824 minimum the gallery checks the layout at.

### P-11, keyboard playback in the editor (lead's request, 14 December; the eighth CI push)

**What.** 3f9022b. The on-screen keys, the computer keyboard and MIDI play the sample through the app's
`AuditionEngine`, per the approved variant A design and P-11:
- Keys play Sample: a note inside the zone plays the processed render (A · Processed; B · Original, or a
  recipe that does not render, plays the original) at rate 2^((note − root)/12).
- Keys play Slices: key root + i plays slice i.
- Each note's clip is made on a worker and kept in a cache of at most 256 MB. The render is made once per
  recipe; each note is then that render resampled with r8brain (P-11's "r8brain-backed
  pre-computation").
- The audio thread only reads the clips (rule 3).
- `sv/editor/KeyboardAudition.h` holds the headless part. `EditorHost` holds the clips and MIDI.
  `EditorWindowA` holds the three note sources and the information line.
- `AppModel` gains one accessor, `noteVelocity` (Stream A's file, next to `noteHeld`).

**Deviations, recorded** (GUI-DEVIATIONS I-5 and K-1 to K-7; no approved design changed):
- Monophonic, and velocity is shown but not applied. The engine is unchanged: it has no per-voice rate
  or gain.
- The root is the recipe's, or MIDI 60 shown as "default". The zone is the root ± 12.
- The computer-keyboard layout is not drawn in the mockup.
- The first press of a note waits for its clip. This wait is not measured.
- MIDI is polled every 10 ms from the app's note state (any channel; the line says "all ch").
- The information line names the slice in Slices mode, and says when a key is outside the zone.

**Found and fixed on the way.** The transport timer took "not playing yet" for the end of a clip just
started: the engine takes a new clip at its next audio block. In the self-test's first run this made the
slice key's note lose its key, and 2 of 29 checks failed. The timer now waits until the engine has been
seen playing (up to a second). The next three runs passed 29 of 29.

**Tests at 3f9022b** (GCC 13.3, `svbuild.sh`/`svtest.sh`/`svrun.sh`, normal lane):
- `test_editor_keyboard.cpp`, 4 cases:
  - which sound a key plays;
  - the computer keyboard;
  - each note clip's frequency (four-parameter fit, within 0.01 cent) and length (within one frame), analytic;
  - 7 note clips × 3 rounds played by the engine on its own audio thread with the real-time hooks: no
    allocation or free, and no lock or I/O where the test build intercepts them (Linux). The test first
    shows that the hooks count an allocation in this binary.
- Locally:
  - the whole gui-configuration suite 258 of 259, and the libs suite 258 of 259;
  - the editor tests under tsan and under asan 87 of 88;
  - in every run only S-5 fails (the intended failure), with no ThreadSanitizer or AddressSanitizer report.
- The gallery: 81 of 81. New checks:
  - the computer keyboard (6 checks);
  - the layout at the macOS runner's 1360 × 792: no fault. This closes the minor finding.
- `--editor-selftest` under `xvfb-run`: 29 of 29. 12 checks are new:
  - a computer key (+4 st), a MIDI note (67, velocity 90, +7 st) and a slice key (slice 2), each through
    the app's engine;
  - each clip's length equals the render's at the note's rate, within two device frames (4.4844 s, 3.7709 s
    and 3.7667 s against slice 1's 1.8833 s);
  - releases stop the note.
- CI 49335908330 (the eighth push): only S-5 fails, in every job:
  - Windows x64 250 of 251;
  - Linux x64 ASan/UBSan 258 of 259 (one UBSan line inside SQLite's own source, third-party);
  - macOS arm64 266 of 267;
  - macOS ThreadSanitizer 263 of 264, with no TSan report;
  - the Linux GUI job passed, and its editor self-test ran 29 checks with 0 failed.

  Stream checks 49335893888: 258 of 259, S-5 only. Phase 0 checks 49335916711: passed.

**Into the integration** (`integration-work/C-p11`, from `origin/integration/2026-12-14` at 90ca30d; not
pushed): `phase-3/sample-editor` merged. Main.cpp's conflict was the self-test's step numbers only. Results
in the lead's report.

### D-40, breakbeat slices for the beta (lead's request of 17:20; ADR-0031)

**(a) Slicing in the engine, on this branch (9c063d8, the stream-branch CI push).**
- **Slicing.** `EditSession` slices three ways, each with an analytic expectation:
  - onsets (`tg.onset.flux/1`, as before);
  - beat grid (`beat_grid`): marker k is the nearest frame to k × 60 × fs / (bpm × per beat) from the region
    start, computed from k each time, so the grid does not drift;
  - equal: marker k is the nearest frame to k × length / count, in exact integer arithmetic.
- **Markers.** Each marker carries what placed it (with an onset's sensitivity and strength) and the slice
  made from it, mirroring one row of `virtual_slices`.
- **Rule 4.**
  - Detection keeps every marker the user placed and every marker that has a slice.
  - A new marker closer than 30 ms to a kept one is dropped. 30 ms is the onset detector's own minimum gap.
  - A moved marker becomes the user's.
  - Remove refuses a marker that has a slice, and Clear keeps such markers.
- **The window.** Transients, Beat grid and Equal now slice in the engine.
  - Beat grid uses the recipe's tempo, otherwise the library's `bpm` attribute. Without either it is
    refused with the reason. Until now the window fell back to equal slicing and did not say so.
  - "Slices → N" stays dimmed with the storage reason until a host that stores slices enables it.
- **Tests:**
  - `test_slice_detectors.cpp`, 5 cases;
  - a gallery check of "Slices → N".
- **Locally (normal lane, high lane for the pre-push run):**
  - libs whole suite 263 of 264;
  - gui whole suite 263 of 264 (pre-push);
  - editor tests under tsan and asan 92 of 93, with no sanitizer reports;
  - gallery 82 of 82;
  - `--editor-selftest` 29 of 29.

  In every run only S-5 fails.
- **Found and fixed before the commit:** in one test, the last expectation was stale after a step was added
  (the first gui run had 262 of 264). The test was corrected; no other test changed.
- **CI.** Build and test 49362037340, by job:

  | Job | Result |
  |---|---|
  | Windows x64 | 255 of 256 |
  | macOS arm64 | 271 of 272; its editor self-test 0 failed |
  | Linux x64 ASan/UBSan | 263 of 264; UBSan lines only inside SQLite's source, third-party |
  | Linux GUI | passed; editor self-test 0 failed |
  | macOS ThreadSanitizer | (in the lead's report) |

  Only S-5 fails. Stream checks 49362025869: 263 of 264, S-5 only. Phase 0 checks 49362037167: passed.

**(b, c) Storing markers and making slices, on `integration-work/C-slices` only.** Stream B's
`sv/virtual/Slices.h` is needed there. The record is in GUI-DEVIATIONS V-1 to V-5 and the lead's report.

### Follow-ups of 14 December, evening (lead's list of 20:04)

**On this branch.** a89eaf8, follow-up 4: every held key is lit, and the information line names the last key
held, with its velocity.
- Locally, gui whole suite 263 of 264, gallery 84 of 84, `--editor-selftest` 29 of 29.
- CI 49381370510, by job:

  | Job | Result |
  |---|---|
  | Linux ASan/UBSan | 263 of 264 |
  | macOS ThreadSanitizer | 268 of 269, no report |
  | macOS arm64 | 271 of 272; editor self-test 0 failed |
  | Linux GUI | passed; editor self-test 0 failed |
  | Windows x64 | 254 of 256 |

  S-5 fails in every job. On Windows, Stream A's timing test SV-R03 "Edits stay responsive while scanning,
  cancelling and backing up concurrently" also failed, on the runner's timing (p99 296 ms against 250, worst
  1,198 ms against 1,000). That test does not use the editor's module, and it was not run again.
- Stream checks 49381355401: 263 of 264, S-5 only.

**On `integration-work/C-followups`.** Follow-ups 1, 2, 3 and 5 are app changes. The record is in the lead's
report and GUI-DEVIATIONS on that branch.
