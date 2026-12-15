# Phase 1 review package: core library manager

Prepared for the owner and the independent engineering reviewer (P-01, extended to fifteen items by the owner's instructions of 30 November 2026, §23). Branch `phase-1/core-library`, pull request #2, stacked on pull request #1 (Phase 0).

**Status (Phase 1 engineering closeout, 1 December 2026).**

- **Owner acceptance.** The owner completed the final manual acceptance checks of build `862e9c3d77d9` (report of 21:06:48 UTC, schema 7): 10,264 samples in seven libraries, all folder walks complete, search p95 9.1 ms, 41 auditions with p95 18.9 ms and 0 underruns, 180 waveforms with 0 failures, 0 intervals over 83 ms while scanning. The owner accepted the owner testing and the final waveform appearance, approved D-28, and recorded SV-R38's volume detection as passed. Earlier: acceptance testing of `c7b7b5f7` (A-02 accepted by the reviewer), round 10 (`8a1adc45b0ef`), SV-R42 closed for owner acceptance.
- **The closeout** addresses the audition storage evidence: all 41 auditions were attributed to internal storage although both drives were auditioned. The owner's report establishes correct physical-volume classification but not why all auditions were attributed to internal storage: three explanations fit it, and which applied to that session is not established (SV-R38 closeout, step 1). Each audition is now attributed to its file's own volume, every request is counted, and the report states its session period. Database schema 7 (unchanged).
- **SV-R44 corrected (owner decision D-30)**: files found through a Finder alias were found and analysed but could not be opened (audition, waveform, drag, Reveal). One resolver now opens every file by its real path. Aliases are recorded per library (migration 0008, schema 8) and found again in the background when a drive is ejected or reconnected, with no rescan. Every released schema (2 to 7) upgrades to 8 with a backup, keeping all your data; a failed upgrade leaves the library file as it was. See [SV-R44](../registers/engineering-issues.md#sv-r44-files-found-through-a-finder-alias-are-opened-by-a-path-that-cannot-be-opened) and ADR-0010.
- **For independent engineering acceptance.** Phase 1 is **not** accepted. Phase 2 is developed in parallel under D-29 (1 December 2026); its acceptance, and anything reaching a beta, `main` or a release, stays gated on the owner's approval.
- **Where the rounds are described:** the [Phase 1 engineering closeout](../registers/engineering-issues.md#phase-1-engineering-closeout-1-december-2026), the [final corrective release](../reviews/final-corrective-release-package.md), [round 10](../reviews/review-10-package.md), [rounds 7 and 8](../reviews/review-7-8-package.md) and [round 6](../reviews/review-6-package.md) review packages. The build's commit, schema, CI run and DMG are in the pull request description.

Outstanding ([acceptance register](../registers/phase-1-acceptance.md)):
- the owner's check of SV-R44 (testing guide §20);
- two tables of the 21:06:48 report (Volumes; Folder walks), to settle which explanation of the audition storage applied; no new test;
- the reviewer's confirmation of how SV-R39 to SV-R41 were read;
- independent engineering acceptance.

Sections 1 to 15 below describe the implementation as of round 4; later corrections are in the review packages and the [engineering issue register](../registers/engineering-issues.md).

Everything below was produced by this implementation (its tests, its CI runs, its measurements). **None of it is independent verification.**

## 1. Implementation summary

Phase 1 builds the core library manager on the approved architecture (C++20, CMake, JUCE 8 for the app only) and the approved Concept 2 "Modular" design.

- **Headless libraries** (no JUCE; built and tested on macOS, Windows and Linux):
  - `sv_core`: hashing (xxh3-128, SHA-256), JSON with canonical output, UUIDv7, wait-free SPSC queue, real-time instrumentation (allocations, frees, locks, blocking waits, file I/O), thread pool, logging.
  - `sv_db`: SQLite wrapper, migration runner (checksums, refuses databases newer than the build, backs up before every upgrade), integrity and foreign-key checks, online backup, taxonomy seeding. Migration 0002 adds named groups, collapsible state and icons.
  - `sv_audio_io`: WAV/AIFF/RF64/W64 (with smpl, inst and acid metadata), FLAC, MP3 and Ogg Vorbis everywhere; AAC, ALAC, M4A and CAF through Core Audio on macOS; overview peaks.
  - `sv_analysis`: peak, RMS, crest factor, DC offset, clipping runs, leading and trailing silence, BS.1770-4 loudness (integrated, max momentary, LRA) and true peak, and a YIN pitch estimate from Paula's Revenge with confidence and stability gates.
  - `sv_platform`: volume identity, data and cache folders outside the bundle, FSEvents watcher.
  - `sv_library`: registration, three-stage background scan with pause, resume, cancel and ETA, resource limits, incremental rescans, missing and offline handling, health report, filename and folder parser, evidence resolution that never overwrites user, locked or rejected values, user edits.
  - `sv_search`: query parser (taxonomy words, tempo ranges, notes), indexed search, and the search benchmark shared by the CLI and the app.
  - `sv_engine`: real-time audition engine and clip loader.
- **`svault`**: add-library, libraries, scan, query, info, health, integrity, backup, synthetic data, search and scan benchmarks.
- **Application**: the Concept 2 window: top bar with tabs, search and status; rail; sidebar with groups, projects, folders, smart folders and the library tree; browser in list, compact, waveform, grid and card views with keyboard navigation, click-to-audition and drag-out; inspector with evidence, measurements and editing; module-rack area; audition strip with transport, keyboard display, MIDI activity and volume. Resizable and collapsible panels with saved sizes. Help menu with **What Works in This Build**, **Run Performance Check**, **Run 100,000-Sample Search Benchmark** and **Export Health and Engineering Report**.
- **Test build**: CI produces an ad-hoc signed DMG (artifact `SONIC-VAULT-macOS-test-build`), mounts it and runs the app from it.
- **Theme**: every colour, font and size comes from `design/tokens/modular-dark.json`; a ctest check rejects colour literals outside `Theme.cpp`.

### Corrective work after the independent review (this round)

| Finding | What was done |
|---|---|
| SV-R01 macOS 13 | Availability violations are build errors; CI checks `minos 13.0` and system-only linkage on all four binaries. Runtime on macOS 13 still outstanding. |
| SV-R02 malformed files | Format and duration limits; 20-file malformed corpus through every decoder; SIGKILL mid-scan test (database and collections intact). Helper process scheduled for Phase 2. |
| SV-R03 contention | Scanner transactions of at most 16 files; concurrent scan, edit, cancel and backup stress test. Asynchronous edits scheduled for Phase 2. |
| SV-R04 pitch | 15-case characterisation corpus (Reese, FM, sub, missing fundamental, distortion, supersaw, vibrato, short, pitch drop, chord, percussion, noise). |
| SV-R05 resampler | Seven ratios: passband, residual, stopband/aliasing, impulse, step, stereo. |
| SV-R06 real time | **Defect fixed**: frees on the audio thread when the interface stopped collecting. Blocking calls detected in Linux tests; new rapid-switching and device-restart tests. |
| SV-R07 packs | Design and Phase 2 schedule. |
| SV-R08 workspace | Resizable, collapsible panels with saved sizes; layouts and density in Phase 2. |
| SV-R09 DAWs | Test matrix in the testing guide. |
| SV-R10 profiling | The app measures and reports scan throughput, CPU, memory, interface gaps, search and audition latency, plus both benchmarks. |
| SV-R11 source protection | INV-01 now covers extended attributes and audition loading. |
| SV-R12 loudness | Convention documented and stored per sample; short sounds report "unavailable". |

Details, evidence and remaining work per finding: [engineering issue register](../registers/engineering-issues.md). The reviewer's package for this round, with what to check first and technical questions: [review-2-package.md](../reviews/review-2-package.md).

### Corrective work after the owner's real-world testing (round 3)

The owner tested build `85407a4` on his M2 Max with 10,255 files. Findings SV-R13 to SV-R19:

| Finding | What was done |
|---|---|
| SV-R13 tracks as instruments | **Defect corrected.** Content type per file (one-shot, loop, break, multisample, track, DJ mix, long recording); library purpose (samples, reference music, mixed); release words in folders ("EP", "LP", "Vinyl") are no longer instruments; music gets no labels from its title and is left out of sample searches; your type wins. Reproduced and fixed with generated files under the reported names. |
| SV-R14 decode failures | **Defect corrected (243).** All 243 "unsupported" were the one-hour limit; now 24 hours with a size check, and they are re-analysed. Format from content, cloud placeholders detected and not downloaded, Core Audio fallback for WAV and AIFF, a precise reason for each failure. The 26 unreadable files are diagnosed by the next scan. |
| SV-R15 health window | Resizable Library Health window: nine sections, searchable file lists, details, Reveal in Finder, Retry Analysis, export with counts and reasons only unless names are asked for. |
| SV-R16 clipping | **Defect corrected.** The old rule flagged normalised low-frequency samples. Flat-top method with documented thresholds and six classes; seven validation signals pass; warnings only. |
| SV-R17 usability | Tooltips with full names; optional list columns; waveform row height; large waveform in the rack; interface size 100–150 %. Defaults unchanged (baselines pass). Column reordering, layouts and density in Phase 2. |
| SV-R18 audition latency | Progressive loading, pre-emption of older loads, prefetch only for short files, bounded cache; every audition's stages recorded and reported by format, length and drive. |
| SV-R19 library management | Rename, purpose, rescan, re-analyse, reveal, change location, disable, remove (backup first, refused while referenced, audio never touched), cancel scan, overlap refused. |

Reviewer's package for this round: [review-3-package.md](../reviews/review-3-package.md).

### Corrective work after the owner's re-test (round 4)

The owner re-tested build `d57332e` on the same Mac and library and approved D-21 to D-26. The engineering answers Q1 to Q4 are recorded in the [decision register](../registers/decision-register.md).

| Finding | What was done |
|---|---|
| SV-R13 reopened | **Root cause reproduced** from a database written by the first build: re-resolution superseded only the current parser version's evidence, so the first build's labels stayed live through rescans. Now superseded by producer family; a metadata-only reclassification pass (no decoding, resumable, with progress); content type per Q3. |
| SV-R14 | The 26 `decode_open` failures were the first build's, not yet retried. Failures now record their decode version and the decoders tried; outdated failures are retried; **Retry All Failed**. |
| SV-R16 | The 9,009 "not set" were files the running scan had not yet reached. Per-stage states (not analysed, outdated, queued, complete, failed, unavailable). Clipping per Q1 (same-polarity plateaus, density, % affected, per channel); DC per Q2 (per channel, provisional configurable thresholds). |
| SV-R17 | Result text no longer runs under the percentage (layout test with long names); six distinct pitch explanations; D-23 to D-26 implemented. |
| SV-R18 | **Provisionally improved.** Underrun fade-down, hold and fade-up (Q4), counted in the report; loader tests across formats, rapid navigation and cache. |
| SV-R20 | Unknown durations read "pending" or "unreadable", not 0.00 s. |
| SV-R21 | The benchmark checks every query's count against the generator's ground truth; two search defects it exposed ("drum loops", "amen") corrected. |
| SV-R22 | Per-stage algorithm versions; only outdated stages redone; interrupted and cancelled migrations resume; user data preserved. |

Reviewer's package for this round: [review-4-package.md](../reviews/review-4-package.md).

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
| `4ee1122` | GUI resources released before JUCE shutdown; SQLite archive pinned by SHA-256 |
| `e392803` | Faster broad and pitch-class searches; proposed macOS screenshot baselines |
| `020ddcf` | CI: macOS screenshot comparison in a virtual environment |
| `0b6979c`, `88850ec` | First review package, registers, README |
| `aec9fc8` | Audio thread: blocking-call detection; no frees on the audio thread (SV-R06) |
| `d160425` | Scanner limits, short transactions, malformed, crash and contention tests; loudness convention (SV-R02, 03, 11, 12) |
| `7777656` | DSP report: resampler validation and pitch characterisation (SV-R04, 05) |
| `ff39b30` | macOS 13 availability errors; CI minos and linkage check (SV-R01) |
| `b3fdfd1` | Measurement hooks; shared search benchmark |
| `634263e` | App: evidence report, performance check, resizable panels, saved preferences (SV-R08, §21) |
| `fd0f0bc` | CI: evidence self-test; DMG test build launched from the image |
| `0d7003a` | Proposed visual refinements V-1 to V-4 behind a screenshot switch |
| `3d834bd` | App: 100,000-sample search benchmark from the Help menu |
| `4ddba73` | Visual comparison (§17) |
| `aeb1691`, `485d55b`, `72e0443` | Registers, roadmap, feature register, testing guide, this package; CI retry for `hdiutil` |
| next commit | Vibrato pitch case; About This Build; report renamed Health and Engineering Report; branch commit in CI builds; review-2 package |
| `a1e1373` | Round 4: per-stage versions and a metadata-only pass; stale classifications removed (SV-R13 reopened, SV-R22, SV-R20) |
| `8ce2c3d` | Clipping per Q1 and DC per Q2 |
| `65b2480` | Benchmark correctness from the generator's ground truth; phrase plurals and named synonyms (SV-R21) |
| `209931a` | Underrun fade-down, hold and fade-up, counted (Q4, SV-R18) |
| `3d0c19d`, `38b66d7` | Inspector, Library Health and preferences for round 4 (SV-R14, SV-R16, SV-R17, D-23 to D-26) |
| round 4 documentation commit | Registers, acceptance register, testing guide §14, review-4 package; SV-R20 browse check |

## 3. Architectural decisions

ADR-0001, 0002, 0003 and 0006 accepted with the owner's approvals; ADR-0007 (personal-use posture) and ADR-0008 (GUI direction and theme) added. The [decision register](../registers/decision-register.md) holds:

- Owner decisions D-01 to D-20, all **approved** (the second set on 30 November with conditions recorded per row), and C-01 to C-03 **confirmed**.
- Open owner decisions raised by this round: **D-21** repository visibility, **D-22** macOS 13 runtime evidence, **D-23** loudness rows in the inspector, **D-24** visual refinements.
- Engineering decisions E-01 to E-23. New this round: E-14 (16-file transactions), E-15 (retire overflow), E-16 (scan limits), E-17 (blocking-call interposition), E-18 (loudness convention stored), E-19 (in-app evidence, no names or paths), E-20 (panel limits, settings file), E-21 (DMG test builds), E-22 (availability errors), E-23 (refinements behind a switch until approved).

No architectural conflict or blocker was found. One schedule change is proposed in the [roadmap](../registers/roadmap.md): the isolated decoder process moves from Phase 4 to Phase 2.

## 4. Source files added or modified

| Area | Files | Lines (C++, scripts, SQL) |
|---|---|---|
| `modules/sv_core` | 14 | 870 |
| `modules/sv_db` (+ `schema/migrations/0002`) | 3 (+1) | 450 |
| `modules/sv_audio_io` | 5 | 571 |
| `modules/sv_analysis` | 3 | 295 |
| `modules/sv_platform` | 3 | 281 |
| `modules/sv_library` | 7 | 1,464 |
| `modules/sv_search` | 2 | 405 |
| `modules/sv_engine` | 3 | 392 |
| `app/` (shell, interface, evidence, settings) | 19 | 4,236 |
| `tools/svault` (+ `sv_synthetic`) | 4 | 555 |
| `tests/` (unit, DSP report, GUI) | 13 | 1,820 |
| `tools/ci`, `tools/package`, `tools/gui` | 6 | about 220 |
| Build, CI, tokens, icons, fonts, docs | | |

Paula's Revenge and DSP-Lab were not modified. `Pitch.cpp` carries a provenance header (Paula's Revenge `Source/engine/SampleTools.cpp`, commit `e9348ec`).

## 5. Dependency changes

None this round. The pinned set (commit hashes; SQLite by SHA-256) in `cmake/SvDependencies.cmake`, with licences in the [dependency register](../registers/dependency-register.md): JUCE 8.0.15, SQLite 3.50.4, xxHash 0.8.3, dr_libs, stb_vorbis 1.25, libebur128 1.2.6, r8brain-free-src 7.7, Catch2 3.8.1 (tests only), DM Sans (OFL). `sv_synthetic` is an internal library split out of `svault`.

## 6. Licensing considerations

- **JUCE** under the Starter licence (D-02), subject to its eligibility terms; personal use with no commercial licensing infrastructure (ADR-0007). To be reviewed if the project is ever commercialised.
- **Third-party code** in use: SQLite (public domain), xxHash (BSD-2), dr_libs (public domain or MIT-0), stb_vorbis (public domain or MIT), libebur128 (MIT), r8brain-free-src (MIT), Catch2 (BSL-1.0, tests only), DM Sans (SIL OFL 1.1). None under GPL, AGPL or non-commercial terms.
- **Reused Twisted Genetics code**: `Pitch.cpp` from Paula's Revenge with provenance ([licence register](../registers/licence-register.md)). Planned reuse (Phase 3): Paula's Revenge time-stretch and filters, helix-core, Choppage; the velociloops REX2 decoder is recorded as public domain (Unlicense) and will be re-verified before use (F-13).
- **Test data**: generated only (tones and synthetic libraries). No third-party or commercial audio in the repository (C-02); the repository audit of 30 November found no audio other than generated test tones, no databases, no personal paths and no credentials.
- **Models**: none shipped. Candidates and their licences are in the licence register (D-13, D-17).
- **Repository visibility**: the repository is **public**, which conflicts with the closed-source posture (D-04). Not changed; owner decision D-21.

## 7. Automated test results

| Platform | What runs | Result |
|---|---|---|
| macOS arm64 (GitHub `macos-latest`, macOS 26.7, Xcode 26.6) | ctest: unit, integration, invariant and real-time tests, theme lint, DSP report; minos and linkage check; app build; benchmarks; 7 screenshots against the proposed macOS baselines; evidence self-test with the 100k benchmark; DMG build, mount and launch | All pass (run 46492525063 and later; see the PR's Checks) |
| Windows x64 (`windows-latest`, MSVC) | the same headless tests | All pass |
| Linux x64 (Ubuntu 24.04), AddressSanitizer + UBSan | headless tests, including blocking-call hooks | All pass, no sanitizer findings |
| Linux GUI (Ubuntu 24.04, Xvfb) | app build, 7 screenshots against the Linux baselines, layout renderings, evidence self-test | 7/7 PASS (mean difference 0.0) |
| Local (Linux sandbox, GCC 13), round 4 | `sv_tests`: 72 test cases, 25,295 assertions | All pass |

Tests that carry the phase's invariants:

- `Scanning a library … originals untouched (INV-01)`: SHA-256, modification time and every extended attribute of every source file are unchanged after registration, scans, edits and audition loading.
- `Upgrading an existing database takes a backup and keeps collection items (AP-07)`.
- `Triggers protect user values, rejected labels and recipes (I-7)`, and user values surviving a full rescan.
- `process() never allocates, frees or locks` and the new SV-R06 tests (zero allocations, frees, locks, blocking waits and file I/O inside the audio callback on Linux; allocations and frees on macOS and Windows).
- `Malformed files fail cleanly in every decoder`, `Killing the process mid-scan leaves the database consistent and collections intact`, `Edits stay responsive while scanning, cancelling and backing up` (SV-R02, SV-R03).

## 8. DSP validation results

Output of `sv_dsp_report` (Linux sandbox; the same report runs and passes in CI on macOS, Windows and Linux). Every production measurement is compared with an independent analytic reference (DSP-Lab methodology: production code is never its own reference; missing data is ERROR). Limits marked provisional follow D-16 and are to be reviewed against measurements.

| ID | Quantity | Reference | Measured | Tolerance | Status |
|---|---|---|---|---|---|
| DSP-P1-01 | Peak of 997 Hz sine, A = 0.5 | −6.0206 dBFS | −6.0206 dBFS | ±0.01 dB | PASS |
| DSP-P1-02 | RMS of the same sine | −9.0309 dBFS | −9.0309 dBFS | ±0.01 dB | PASS |
| DSP-P1-03 | Integrated loudness, EBU Tech 3341 case 1 | −23.0 LUFS | −22.993 LUFS | ±0.1 LU | PASS |
| DSP-P1-04 | Same tone in a mono file (dual mono, SV-R12) | −23.0 LUFS | −22.993 LUFS | ±0.1 LU | PASS |
| DSP-P1-05 | True peak, fs/4 sine at 45° | −6.021 dBTP | −5.917 dBTP | ±0.3 dB | PASS |
| DSP-P1-06 | DC offset | 0.1000 | 0.1000 | ±0.001 | PASS |
| DSP-P1-P* | Pitch error at 46.25, 55, 110, 220.5, 440, 1046.5 Hz | 0 cents | 0.0003 to 0.476 cents | ±5 cents | PASS |
| DSP-P1-07/08 | Resampler 44.1 → 48 kHz: residual, amplitude | ≥ 100 dB; 0.5 | 150.8 dB; 0.5000 | | PASS |
| DSP-P1-09 | Largest step when switching sounds mid-waveform (hard cut 0.69) | < 0.25 | 0.181 | maximum | PASS |
| DSP-R05-PB | Passband ripple, seven ratios | ≤ 0.01 dB | 0.00000 dB | provisional | PASS |
| DSP-R05-RES | Worst residual (distortion, imaging, noise), seven ratios | ≤ −100 dB | −150.4 to −153.8 dB | provisional | PASS |
| DSP-R05-SB | Stopband (aliasing), three downsampling ratios | ≤ −100 dB | −154.4 to −157.1 dB | provisional | PASS |
| DSP-R05-IR | Impulse position after latency removal | ≤ 1 sample | 0.00 | | PASS |
| DSP-R05-STEP | Step overshoot | informative | 6.02 % | none | INFO |
| DSP-R05-ST | Stereo: identical channels stay identical | 0 | 0 | exact | PASS |

**Pitch characterisation (SV-R04), measured with no gate yet:** pitch class correct in 8 of 11 tonal cases, octave errors 0 of 11, false tonal results 1 of 4 non-tonal cases (a C–E–G chord reported as C2 with confidence 0.99). The three misses are refusals by the gates (46 Hz detuned Reese, 60 ms sine, 808 drop). Full table in the [engineering issue register](../registers/engineering-issues.md#sv-r04-pitch-detection-accuracy).

## 9. Performance measurements

| Measurement | Environment | Result | Phase 1 target |
|---|---|---|---|
| Search at 100k synthetic rows, p95, count + first page as the app does | Linux sandbox, 2 vCPU, in-app benchmark path (`--evidence-selftest --with-100k`) | browse 8.5 ms; drum loops 165–180 BPM 62.4 ms; dark reese F# 25.4 ms; short kicks 15.0 ms; "amen" 20.6 ms; jungle bass & breaks ~170 42.6 ms; favourites 7.0 ms | < 100 ms on the reference Mac |
| Same benchmark through the app (`--evidence-selftest --with-100k`), 50 runs | GitHub macOS VM (Apple M1 virtual, 3 vCPU), run 46496187803 | browse 11.0; drum loops 49.2; dark reese 30.1; short kicks 18.1; amen 29.2; jungle 49.5; favourites 12.3 ms (rows generated in 13.1 s) | as above |
| Same benchmark, `svault bench-search`, 50 runs | GitHub macOS VM (Apple M1 virtual, 3 vCPU), run 46473694234 | browse 7.7; drum loops 51.6; dark reese 29.8; short kicks 18.4; amen 17.4; jungle 38.1; favourites 8.7 ms | as above |
| First scan, 5,000 generated WAV files (382 MB) | GitHub macOS VM, 2 analysis threads | 61.7 s: 81 files/s, 6.2 MB/s | none set (KI-18) |
| User-edit wait while scanning, cancelling and backing up | Linux sandbox, 2 vCPU, 3 runs | median 0.05 ms; p99 33.6–53.6 ms; worst 58–80 ms | open risk (KI-20) |
| UI message-thread gaps while scanning; selection-to-sound; real-library scan; external SSD | **Reference Mac (owner)** | **Not yet measured.** The app now measures all of these and writes them with Help › Export Health and Engineering Report | gaps < 50 ms beyond the timer period; latency recorded |

The "jungle bass & breaks around 170" query matches no synthetic rows; it still measures the cost of the combined query. Reproducible by anyone: Help › Run 100,000-Sample Search Benchmark in the app, or `svault --db /tmp/b/lib.sqlite gen-rows --count 100000 && svault --db /tmp/b/lib.sqlite bench-search --runs 50`.

## 10. GUI screenshots

- `tests/gui/baselines/linux/` and `tests/gui/baselines/macos/`: seven views each. **Proposed baselines, awaiting owner approval.** CI compares against them to catch unintended changes; they say nothing about fidelity to the mockup by themselves.
- [Visual comparison](visual-comparison.md) with three-way images in `docs/phase-1/visual/`: approved mockup, current macOS build, macOS build with proposed refinements V-1 to V-4, with measurements by aspect.
- Layout renderings (resized and collapsed panels) are produced by CI under `screenshots/layouts/`; they are not baselines.

## 11. Known limitations

[Known-issues register](../registers/known-issues.md), KI-08 to KI-31. In short: reference-Mac measurements pending; no AAC/M4A/CAF on Windows; analysis in-process until Phase 2; no named layouts or density yet; "Recently added", "Recently played" and "Unclassified" missing; drag-out untested in DAWs; scan work list in memory; packs not detected; pitch unreliable on chords and refuses some basses; edits can wait up to ~80 ms under heavy contention in the sandbox; blocking-call detection Linux-only; JUCE links unused system frameworks; the test DMG needs Open Anyway once; searches run on the message thread; macOS 13 runtime untested; audition limited to the first 10 minutes of a file; soft clipping not detected; health lists capped at 5,000 entries per section; pause applies to all libraries; reasons for the owner's 26 unreadable files not yet known.

## 12. Outstanding engineering issues

The nineteen findings (SV-R01 to SV-R12 from the review, SV-R13 to SV-R19 from the owner's testing) with their class (confirmed defect, risk, unverified, limitation, proposed improvement) are in the [engineering issue register](../registers/engineering-issues.md). None is marked independently validated. The items that most need the reviewer's attention:

1. SV-R03: edits on the message thread can wait for the scanner's transaction (proposed fix: asynchronous edit queue in Phase 2).
2. SV-R02: decoder isolation in a helper process (proposed for Phase 2 instead of Phase 4).
3. SV-R04: false tonal results on chords; pitch thresholds still to be agreed.
4. SV-R01: no run on macOS 13 yet.
5. Scan throughput is untuned (KI-18): profile on the reference Mac first.

## 13. Deviations from the specification and the approved design

The ten deviations listed in the first package are accepted in principle by the owner, subject to visual inspection (§17):

1. "SONIC-VAULT" brand text (D-07). 2. Chevrons on sidebar groups. 3. Category evidence shows only Phase 1 evidence. 4. Module-rack placeholder until Phase 3a. 5. Keyboard labels follow C3 = 60 (D-12, now approved). 6. Audition volume slider under MIDI in. 7. Editable Info rows. 8. A dash when pitch and tempo are unknown. 9. Read-only search chips. 10. Phase 1 definition of the Review badge.

Round 4: the owner approved V-1 to V-4 and configurable scroll bars (D-24), the loudness rows (D-23), the large rack waveform by default (D-25) and the editable Type field (D-26); all are built. V-5 is approved for investigation only. The approved screenshot baselines are **unchanged** until the owner has reviewed the new renderings, so CI's screenshot comparison fails by design. The rest of the window is unchanged; resizable panels follow the specification (§11, SV-R08) and start at the mockup's sizes.

## 14. Requirements traceability

The [requirements traceability matrix](../registers/requirements-traceability.md) now includes rows for D-09 to D-19, C-02 and C-03 (R-D…, R-C…), the 22 approved features and the deferred F-30 (R-F…, details in the [feature register](../registers/feature-register.md)), and the twelve review findings (R-SV…). Phase allocation for every feature is in the feature register and the [updated roadmap](../registers/roadmap.md). Status changes this round: R-11.6 (adjustable panels) Planned → Partial; R-SV12 Implemented; others as listed.

## 15. Acceptance criteria and evidence

Round 4 moves this table to the [Phase 1 acceptance register](../registers/phase-1-acceptance.md), with the owner's reference-Mac measurements of `d57332e`:
- interface responsiveness while scanning: **met**;
- search p95 at 100k: **numerically met**, but three of seven result sets were wrong (SV-R21), so one run with the corrected benchmark is needed;
- search while scanning: **measured** (p95 3.6 ms);
- audition: **preliminary** (8 auditions);
- completed scan throughput: **outstanding**.

**Phase 1 is not complete** until the owner has run the round 4 re-test ([testing guide §14](TESTING-ON-YOUR-MAC.md#14-round-4-re-test-the-short-version)) and reviewed the renderings, and the reviewer has assessed the evidence.
