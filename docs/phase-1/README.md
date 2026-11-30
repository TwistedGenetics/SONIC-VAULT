# Phase 1 review package: core library manager

Prepared for the owner and the independent engineering reviewer (decision P-01). Branch `phase-1/core-library`, pull request #2 (stacked on PR #1). Everything below was produced by the commits listed in §2. Measurements state where they were taken; the reference-Mac measurements are still to be done (§8, §13).

## 1. Implementation summary

Phase 1 builds the core library manager on the approved architecture (C++20, CMake, JUCE 8 for the app only) and the approved Concept 2 "Modular" design.

- **Headless libraries** (no JUCE, build and test on macOS, Windows and Linux):
  - `sv_core`: hashing (xxh3-128, SHA-256), JSON with canonical output, UUIDv7, wait-free SPSC queue, real-time instrumentation, thread pool, logging.
  - `sv_db`: SQLite wrapper, migration runner (checksums, refuses databases newer than the build, backs up before every upgrade), integrity and foreign-key checks, online backup, taxonomy seeding. Migration 0002 adds named groups, collapsible state and icons (built-in and custom PNG).
  - `sv_audio_io`: decoders for WAV/AIFF/RF64/W64 (with smpl, inst and acid metadata), FLAC, MP3 and Ogg Vorbis on every platform, plus AAC, ALAC, M4A and CAF through Core Audio on macOS; overview peaks.
  - `sv_analysis`: peak, RMS, crest factor, DC offset, clipping runs, leading and trailing silence, BS.1770-4 loudness (integrated, max momentary, LRA) and true peak, and a YIN pitch estimate ported from Paula's Revenge with confidence and stability gates.
  - `sv_platform`: volume identity, data and cache folders outside the app bundle, FSEvents watcher on macOS.
  - `sv_library`: library registration, three-stage background scan (discover; decode, hash, peaks and measure; resolve), pause, resume, cancel, ETA, incremental rescans, missing and offline handling, health report, filename and folder parser, evidence resolution that never overwrites user, locked or rejected values, and user edits.
  - `sv_search`: query parser (taxonomy words, tempo ranges, notes) and indexed search.
  - `sv_engine`: real-time audition engine and clip loader.
- **`svault` command-line tool**: add-library, scan, query, info, health, integrity, backup, synthetic data, and search and scan benchmarks.
- **Application**: the Concept 2 main window. It has a top bar (tabs, search with filter chips, status), the section rail and a sidebar showing groups, projects, folders, smart folders and the physical library tree. The browser has list, compact, waveform, grid and card views with keyboard navigation, click-to-audition and drag-out. The inspector shows evidence and measurements and lets you edit category, root note, tempo, key, rating, favourite, tags and notes. Below sit the rack area and the audition strip (transport, keyboard display, MIDI activity, volume). Menus cover adding a library, rescanning, pausing analysis, the health report, database backup, audio and MIDI settings, and the C3/C4 note-naming preference.
- **Theme**: every colour, font and size comes from `design/tokens/modular-dark.json`. A ctest check rejects colour literals outside `Theme.cpp`.
- **Screenshot regression**: a headless mode renders every view at the mockup's 1600 × 1000. Linux baselines are committed and checked in CI; macOS renderings are produced in CI and await owner approval as baselines.

## 2. Commits

| Commit | Content |
|---|---|
| `be24dec` (PR #1 branch) | Owner approvals recorded: decision register, traceability matrix, ADR-0007, ADR-0008 |
| `d0c6a69` | CMake skeleton, pinned dependencies, `sv_core`, `sv_db`, CI |
| `cf0c4b9` | Audio decoding, overview peaks, basic measurements |
| `cfad101` | macOS 13 and Windows CI fixes (locale-independent JSON numbers) |
| `d9a01ac` | Library scanning, filename parser, search, `svault` |
| `cac5f16` | Real-time audition engine and clip loader |
| `2f823d7` | Concept 2 Modular interface, theme, screenshot baselines |
| `f9beac4` | libc++ `to_string` fix |
| `8f2b33a` | Exit-criteria instrumentation in the app; FSEvents test |
| `88ad6f5` | macOS firmlink library-root fix; DSP validation report; registers |
| `4ee1122` | GUI resources released before JUCE shutdown (macOS exit abort); SQLite archive pinned by SHA-256 |
| `e392803` | Faster broad and pitch-class searches; proposed macOS screenshot baselines |
| `020ddcf` | CI: macOS screenshot comparison in a virtual environment |
| next commit | This review package, registers, README |

## 3. Architectural decisions

ADR-0001, 0002, 0003 and 0006 were accepted with the owner's approvals; ADR-0007 (personal-use posture) and ADR-0008 (GUI direction and theme architecture) were added. The Phase 1 engineering decisions E-01 to E-13 are in the [decision register](../registers/decision-register.md). The ones a reviewer should look at first:

- **E-01**: portable C decoders instead of JUCE's audio formats, so no headless library depends on JUCE.
- **E-05**: analysis runs in-process in Phase 1; the helper process (ADR-0006) is deferred to Phase 4 (KI-10).
- **E-06**: interface edits use a second SQLite connection.
- **E-09**: audition clips are converted to the device rate off the audio thread; the real-time interpolator comes in Phase 3.
- **E-10**: later-phase features are shown as placeholders, never simulated.

Interim defaults applied to unanswered owner decisions: D-12 (C3 = MIDI 60, switchable) and D-18 (no Ableton Link).

## 4. Source files added or modified

| Area | Files | Lines |
|---|---|---|
| `modules/sv_core` | 14 | 861 |
| `modules/sv_db` (+ `schema/migrations/0002`) | 3 (+1) | 450 |
| `modules/sv_audio_io` | 5 | 571 |
| `modules/sv_analysis` | 3 | 295 |
| `modules/sv_platform` | 3 | 281 |
| `modules/sv_library` | 7 | 1,435 |
| `modules/sv_search` | 2 | 337 |
| `modules/sv_engine` | 3 | 364 |
| `app/` (shell and interface) | 15 | 3,167 |
| `tools/svault` | 3 | 585 |
| `tests/` (unit, DSP report, GUI) | 10 | 1,319 |
| Build, CI, tokens, icons, fonts, scripts, docs | | |

Paula's Revenge and DSP-Lab were not modified. `Pitch.cpp` carries a provenance header (Paula's Revenge `Source/engine/SampleTools.cpp`, commit `e9348ec`).

## 5. Dependencies introduced

All pinned by commit hash (SQLite by SHA-256) in `cmake/SvDependencies.cmake`, with licences in the [dependency register](../registers/dependency-register.md):

- JUCE 8.0.15
- SQLite 3.50.4
- xxHash 0.8.3
- dr_libs
- stb_vorbis 1.25
- libebur128 1.2.6
- r8brain-free-src 7.7
- Catch2 3.8.1 (tests only)
- DM Sans (OFL)

None is used under GPL, AGPL or non-commercial terms (JUCE under the Starter licence). No networking library is linked.

## 6. Automated test results

| Platform | What runs | Result |
|---|---|---|
| macOS arm64 (GitHub `macos-latest`, macOS 26.7, Xcode 26.6) | 48 ctest entries (incl. Core Audio decoding and FSEvents): unit, integration and invariant tests, theme lint, DSP report; app build; benchmarks; 7 screenshots against the proposed macOS baselines | 48/48 pass; 7/7 screenshots PASS against the proposed macOS baselines (run 46475381221) |
| Windows x64 (GitHub `windows-latest`, MSVC) | the same headless tests (no app; D-08) | 46/46 pass |
| Linux x64 (Ubuntu 24.04) with AddressSanitizer + UBSan | headless tests | 46/46 pass, no sanitizer findings |
| Linux GUI (Ubuntu 24.04, Xvfb) | app build, 7 screenshots against the Linux baselines | 7/7 PASS (mean difference 0.0) |
| Local (Linux sandbox, GCC 13) | `sv_tests`: 44 test cases, 20,733 assertions | all pass |

Tests that carry the phase's invariants:

- `Scanning a library … originals untouched (INV-01)`: SHA-256 and modification time of every source file are identical after a scan, a full rescan and user edits.
- `Upgrading an existing database takes a backup and keeps collection items (AP-07)`.
- `Triggers protect user values, rejected labels and recipes (I-7)`.
- User values surviving a full rescan (in the INV-01 test).
- `process() never allocates, frees or locks` (rule 3). It counts allocator calls inside the audio callback while another thread sends commands: zero allocations and zero frees.
- `The stored location is exactly the folder registered` (macOS firmlink regression).

## 7. DSP validation results

Output of `sv_dsp_report` as measured in the Linux sandbox; ctest runs the same report on macOS, Windows and Linux in CI, and it passes on all three. Every production measurement is compared with an independent analytic reference, following DSP-Lab's methodology (production code is never its own reference; missing data is ERROR). The DSP-Lab harness itself is not used yet: Phase 1 has measurements and an audition path, not a renderer. The DSP-Lab adapter (`svault render`) arrives with the renderer in Phase 3.

| ID | Quantity | Reference | Measured | Tolerance | Status |
|---|---|---|---|---|---|
| DSP-P1-01 | Peak of 997 Hz sine, A = 0.5 | −6.0206 dBFS | −6.0206 dBFS | ±0.01 dB | PASS |
| DSP-P1-02 | RMS of the same sine (A/√2) | −9.0309 dBFS | −9.0309 dBFS | ±0.01 dB | PASS |
| DSP-P1-03 | Integrated loudness, EBU Tech 3341 case 1 (1 kHz, −23 dBFS, stereo, 20 s) | −23.0 LUFS | −22.993 LUFS | ±0.1 LU | PASS |
| DSP-P1-04 | Same tone in a mono file (measured as dual mono) | −23.0 LUFS | −22.993 LUFS | ±0.1 LU | PASS |
| DSP-P1-05 | True peak, fs/4 sine at 45° (samples at −9.03 dBFS) | −6.021 dBTP | −5.917 dBTP | ±0.3 dB | PASS |
| DSP-P1-06 | DC offset of sine + 0.1 | 0.1000 | 0.1000 | ±0.001 | PASS |
| DSP-P1-P* | Pitch error for 46.25, 55, 110, 220.5 (off-bin), 440, 1046.5 Hz | 0 cents | 0.0003 to 0.476 cents | ±5 cents | PASS |
| DSP-P1-07 | Resampler 44.1 → 48 kHz, residual below a 1 kHz sine | ≥ 100 dB | 150.8 dB | minimum | PASS |
| DSP-P1-08 | Resampler amplitude | 0.5 | 0.5000 | ±0.0001 | PASS |
| DSP-P1-09 | Largest sample step when switching sounds mid-waveform (hard cut: 0.69) | < 0.25 | 0.181 | maximum | PASS |

Unit tests also cover clipping runs, silence boundaries (±0.1 ms), the sawtooth pitch, noise and silence gating, pitch-glide instability, stop fades, loop seams and volume ramps.

## 8. Performance measurements

| Measurement | Environment | Result | Phase 1 target |
|---|---|---|---|
| Search at 100k synthetic rows, p95 over 30 runs (count + first page of 200, as the app does) | Linux sandbox, 2 vCPU, SQLite 3.45.1 | browse 5.8 ms; drum loops 165–180 BPM 49.2 ms; dark reese F# 26.7 ms; short kicks 15.4 ms; text "amen" 18.4 ms; jungle bass & breaks ~170 48.4 ms; favourites 7.4 ms | < 100 ms on the reference Mac |
| Same benchmark, 50 runs | GitHub macOS VM (Apple M1 virtual, 3 vCPU), SQLite 3.50.4, run 46473694234 | browse 7.7 ms; drum loops 51.6 ms; dark reese F# 29.8 ms; short kicks 18.4 ms; text "amen" 17.4 ms; jungle bass & breaks ~170 38.1 ms; favourites 8.7 ms (before E-08's last changes the worst was 118 ms) | as above |
| First scan of 5,000 generated WAV files (382 MB): discovery, decode, hashes, peaks, measurements, parsing, database writes | GitHub macOS VM, 2 analysis threads | 61.7 s: 81 files/s, 6.2 MB/s (run 46473694234) | none set (KI-18) |
| UI message-thread gaps while scanning; selection-to-play latency | Reference Mac (owner) | not yet measured: the app records both (health report and log) | gaps < 50 ms; latency recorded |

The benchmarks are reproducible: `svault --db /tmp/b/lib.sqlite gen-rows --count 100000 && svault --db /tmp/b/lib.sqlite bench-search --runs 50 --out search.json`, and `svault gen-library DIR --count 5000 && svault --db /tmp/s/lib.sqlite bench-scan DIR --out scan.json`. CI uploads the JSON files with the commit hash.

## 9. GUI screenshots

- `tests/gui/baselines/linux/`: `main-grid.png`, `main-list.png`, `main-compact.png`, `main-waveforms.png`, `main-cards.png`, `main-grid-analysis.png`, `main-grid-search.png`.
- `tests/gui/baselines/macos/`: the same seven views rendered by Core Graphics on the macOS CI runner. **Proposed baselines, awaiting owner approval**; CI already compares against them (7/7 PASS).
- `docs/phase-1/screenshots/compare-grid.png` and `compare-list.png`: the approved mockup next to the macOS build.

## 10. Known limitations

KI-08 to KI-18 in the [known-issues register](../registers/known-issues.md). In short:

- Reference-Mac measurements are pending.
- No AAC/M4A/CAF on Windows.
- Analysis runs in-process.
- Panels have fixed sizes, with no saved layouts.
- "Recently added", "Recently played" and "Unclassified" sidebar items are missing.
- Drag-out is untested in DAWs.
- The scan work list is held in memory.
- Source packs are not detected.
- YIN can make octave errors on detuned saws.
- Scan throughput is untuned.

## 11. Outstanding engineering issues

1. Scan throughput: YIN runs seven windows per file and true peak oversamples ×4. Profile on the reference Mac before optimising (KI-18).
2. Screenshot baselines (Linux and macOS) need the owner's approval; until then they are proposals.
3. Spike S-1 (rendering frame times on a Retina Apple Silicon Mac) has not been run; the Phase 1 interface paints from cached peaks only.
4. The helper process for untrusted decoding (ADR-0006) is not built (KI-10).

## 12. Deviations from the specification and the approved design

For the owner to accept or reject (rule 8):

1. The brand text reads "SONIC-VAULT" (D-07) rather than the mockup's "Sonic Vault".
2. Sidebar groups and folders have small chevrons, because the owner asked for collapsible groups. A "Libraries" group (the physical folder tree) follows the mockup's groups.
3. The category evidence box shows only the evidence that exists in Phase 1 (Name, Folder, You); the Signal and AI-model rows appear in Phase 4.
4. The module rack shows the sample overview and a placeholder in place of the module chain until Phase 3.
5. Keyboard octave labels follow D-12's interim C3 = 60 (C1 to C6); the mockup used C4 = 60 (C2 to C7). The preference switches between them.
6. An audition volume slider was added under "MIDI in" (§13 requires adjustable audition volume).
7. The inspector's Info tab adds editable rows below Format: Category, Root note, Tempo, Key, Rating, Favourite, Tags, Notes, Location (§11 requires metadata editing).
8. Grid tiles show the root note or the tempo, as in the mockup, and a dash when neither is known.
9. Search chips are read-only; editable chips come with natural-language search in Phase 5.
10. The Review badge counts samples with conflicting evidence or no confident category, which is Phase 1's definition until the Phase 4 review queue.

## 13. Exit criteria and evidence

| Phase 1 exit criterion (doc 12) | Status | Evidence |
|---|---|---|
| 100k-sample synthetic and real libraries scanned with the UI responsive (no message-thread stall > 50 ms, measured) | **Not yet measured** | Instrumentation in the app (health report and log); needs the reference Mac and a real library |
| Search p95 < 100 ms at 100k on the reference Mac | **Met on the macOS CI VM (worst 51.6 ms) and the sandbox; reference Mac pending** | §8 |
| Audition selection-to-sound p95 measured and recorded | **Not yet measured** | Instrumentation in the app; needs the reference Mac's audio device |
| Zero source files modified (hash check) | **Met** | INV-01 test on macOS, Windows and Linux |
| All tests green on CI | **Met** on macOS, Windows and Linux | §6 |
| GUI matches approved design tokens; screenshot baselines established | **Met, pending owner approval**: tokens implemented; Linux and macOS baselines committed and checked in CI; ten deviations listed for decision | §9, §12 |

What the owner needs to do on the reference Mac:

1. Build: `cmake --preset macos-arm64 && cmake --build --preset macos-arm64`.
2. Open the app and add a large real library with File › Add Library Folder.
3. Audition samples with the arrow keys while the scan runs.
4. Open Library › Library Health Report, which shows the UI gaps and audition latency.
5. Run `svault bench-search` on that database.

The results go into this package.
