# Dependency register

## In use from Phase 1 (pinned in `cmake/SvDependencies.cmake`)

| Dependency | Purpose | Pin | Licence | Where | macOS 13 |
|---|---|---|---|---|---|
| JUCE 8.0.15 | App shell, GUI, audio device, MIDI | `91ad83ae34a81e0833b1a2b0866f54846370ae53` | JUCE 8 Starter (D-02) / AGPLv3 | `app/` only | Yes (deployment target 13.0) |
| SQLite 3.55.0 amalgamation | Database, FTS5, JSON1 | sqlite.org zip, SHA3-256 `d1ae05ff…4214` (download page); `sqlite3.c` SHA3-256 `0ec0baba…3156` (release log) | Public domain | `sv_db` | Bundled, so independent of the OS copy (macOS 13 ships 3.39, too old for `contentless_delete`). At least 3.51.3: the WAL-reset fix (KI-73); at least 3.51.0: the KI-71 workaround. ADR-0029 (proposed); was 3.50.4 |
| xxHash 0.8.3 | xxh3-128 content and audio hashes | `e626a72bc2321cd320e953a0ccf1584cad60f363` | BSD-2-Clause | `sv_core` | Yes |
| dr_libs (dr_wav 0.14.7, dr_flac 0.13.5, dr_mp3 0.7.5) | WAV/AIFF/RF64/W64, FLAC, MP3 decoding | `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` | Public domain or MIT-0 | `sv_audio_io` | Yes |
| stb_vorbis 1.25 (stb) | Ogg Vorbis decoding | `6b5799bae8a1fe3792691ef4b72ae26434c3e799` | Public domain or MIT | `sv_audio_io` | Yes |
| Core Audio (ExtAudioFile) | AAC, ALAC, M4A, CAF on macOS | macOS SDK | Apple platform | `sv_audio_io` (macOS) | Yes |
| libebur128 1.2.6 | BS.1770-4 loudness, true peak, LRA | `67b33abe1558160ed76ada1322329b0e9e058b02` | MIT | `sv_analysis` | Yes |
| r8brain-free-src 7.7 | Sample-rate conversion: audition clips; on stream branches also the renderer's repitch and export conversion (Stream C, `sv_render`) and pitch-variant restoration (Stream E, `sv_similarity`, private, header-only) | `5792291ad66b04e87fd61a3d92606214632c6cfc` | MIT | `sv_engine`; `sv_render` and `sv_similarity` on their stream branches | Yes |
| Catch2 3.8.1 | Unit and integration tests | `2b60af89e23d28eefc081bc930831ee9d45ea58b` | BSL-1.0 | tests only | Yes |
| DM Sans (static cuts at opsz 14, weights 400–700) | Interface font (Concept 2) | Google Fonts variable font, instanced with fontTools | SIL OFL 1.1 (`resources/fonts/OFL.txt`) | `app/` | n/a |
| Pillow | Screenshot comparison in CI | CI runner package | HPND | `tools/gui` only | n/a |
| FFmpeg (tool, not linked) | Generated the encoded test tones once; Stream E's prototype re-encodes test variants (MP3, AAC) with it | 6.1.1 | LGPL/GPL tool use only; no code shipped | `tools/fixtures`; `prototypes/similarity` (skipped where FFmpeg is absent) | n/a |

No networking library is linked into the application (ADR-0007, AP-11).

## Reported by streams, not yet integrated (recorded 2 December 2026)

Rows from the streams' first-increment reports. "To verify" means the licence was not checked against
the publisher's current terms (the sandbox has no network); it must be before the stream's work is
merged into `develop` (licences first).

| Dependency | Purpose | Version | Licence | Status | Notes |
|---|---|---|---|---|---|
| Unicode Character Database (data) | Tables generated into `sv_export` for NFC/NFD, case folding and ASCII transliteration of export names (Stream F, `modules/sv_export/tools/gen_unicode_tables.py`) | 15.1.0 (as shipped in Python 3.13's `unicodedata`) | Unicode License v3 — to verify | Proposed; on branch `phase-6/export` | Data compiled into the app, so it also has a [licence-register](licence-register.md) row. The check includes what notice the licence requires the app to carry |
| NumPy | Prototypes and their CI (Streams D, E) | 2.5.3 | BSD-3-Clause (bundled parts 0BSD, MIT, Zlib, CC0-1.0), read from the installed package's metadata on 1 December 2026 | In use (prototypes and CI only; never shipped) | `prototypes/ai-dsp/requirements.txt`, `prototypes/similarity/requirements.txt`, `tests/dsp/width/requirements.txt` |
| SciPy | Prototypes and their CI (Streams D, E) | 1.18.1 | BSD-3-Clause, from installed metadata | In use (prototypes and CI only; never shipped) | as above |
| scikit-learn | Prototypes and their CI (Streams D, E) | 1.9.1 | BSD-3-Clause, from installed metadata | In use (prototypes and CI only; never shipped) | as above |
| Python `jsonschema` | Optional, test-only: Stream F's profile tests (skipped when absent); Stream C's recipe corpus check (an independent reference, run in the sandbox) | 4.26.0 where installed; not required | MIT | Optional, test-only (as the Phase 0 row below) | Not installed by CI for F; F's tests report the skip |
| libFuzzer (LLVM compiler-rt, tool, not linked into the app) | Coverage-guided fuzzing of Stream B's PNG, organisation-backup and portable-collection readers (`tests/streams/organisation/fuzz/`, CMake option `SV_ORG_LIBFUZZER`, `run.sh` with `ENGINE=libfuzzer`); off by default, never in a shipped build | LLVM 18.1.3 (Ubuntu 24.04 package `libclang-rt-18-dev` 1:18.1.3-1ubuntu1, installed in the cloud workspace on 14 December 2026) | Apache-2.0 WITH LLVM-exception, read from the package's `/usr/share/doc/libclang-rt-18-dev/copyright` (offline); upstream terms to verify | In use (fuzzing builds only; test tool, never shipped) | Reported by Stream B. Phase 0 named libFuzzer for fuzzing (doc 06 and doc 15); this row records the runtime actually used. Not added to CI |
| Chromaprint | Audio fingerprinting (considered by Stream E) | 1.5.1 (Debian package checked) | **Correction (Stream E):** its own code is MIT ("Expat"); the bundled `src/avresample/*` (FFmpeg resampler) is LGPL-2.1+; KissFFT and googletest are BSD-3-Clause. A built binary's licence also depends on the FFT back end (FFmpeg LGPL or GPL, FFTW GPL, KissFFT BSD, or vDSP). Checked offline from `/usr/share/doc/libchromaprint1/copyright` (1.5.1-5); upstream terms to verify | **Not proposed** | Designed for identifying music recordings, not one-shots. Earlier notes said "LGPL"; that is only true of the bundled resampler. Stream E's own fingerprint is preferred (ADR draft E1) |

## Evaluation only: S-5 stretcher candidates (approved by the lead, 14 December 2026, E-9)

**Evaluation only: S-5 measurement, not linked into the app or any shipped target.** Fetched at the pinned
commits by `tests/streams/editor.cmake` only when `-DSV_S5_CANDIDATES=ON` (off by default; CI never sets
it) and compiled into the evaluation tool `sv_s5_eval` (Stream C, branch `phase-3/sample-editor`).
Choosing one for the product is a separate ADR and an owner decision (S5-CRITERIA.md, S5-LICENCES.md).
Licences read from the files at these commits on 14 December 2026 unless marked.

| Dependency | Purpose | Pin | Licence | Status | Notes |
|---|---|---|---|---|---|
| Signalsmith Stretch 1.4.0 | Time stretch and pitch shift candidate (S-5) | `a670068d9aeb64913331d5cc29337b19a457a7df` (tag 1.4.0) | MIT, "Copyright (c) 2022 Geraint Luff / Signalsmith Audio Ltd." (`LICENSE.txt`) | Evaluation only | Header-only; its release pins Signalsmith Linear 0.6.4 |
| Signalsmith Linear 0.6.4 | FFT and STFT for Signalsmith Stretch | `de55e6a50ffcf6f8f43f649692d94691c7025151` (tag 0.6.4) | MIT, "Copyright (c) 2025 Signalsmith Audio" (`LICENSE.txt`) | Evaluation only | Header-only; no optional back end enabled (no Accelerate, IPP, PFFFT, xsimd) |
| Bungee 2.4.43 (open-source edition "Basic") | Time stretch and pitch shift candidate (S-5) | `f52feafedd8e7423982daba1a9a48f7ddfd76f85` (tag v2.4.43) | MPL-2.0 (`LICENSE`; SPDX headers in the sources) | Evaluation only | Compiled from its sources by our CMake, unmodified (MPL-2.0 is file-level: changes to its files would have to be published) |
| Eigen (Bungee submodule) | Linear algebra inside Bungee | `c29c800126982c561e8d0b9255dc65474cd98de3` | MPL-2.0; built with `EIGEN_MPL2_ONLY`, so any non-MPL-2.0 Eigen code fails the build | Evaluation only | Header-only |
| PFFFT, Bungee's fork (Bungee submodule) | FFT inside Bungee | `02fe7715a5bf8bfd914681c53429600f94e0f536` | FFTPACKv5 licence (BSD-style, UCAR) with Julien Pommier's changes under the same terms (`pffft.c` header) | Evaluation only | Compiled without the library's `-ffast-math` (no fast-math anywhere in this project) |

## Phase 0 proposals

Status key: **Proposed** (Phase 0 recommendation, not yet added), **In use**, **Rejected**. Licences marked ✔ were checked against the publisher's pages in Nov 2026; others must be re-checked when the dependency is added.

| Dependency | Purpose | Version pin | Licence | Status | Notes |
|---|---|---|---|---|---|
| JUCE | App shell, GUI, audio device, MIDI | 8.0.x (as Paula's Revenge: 8.0.4) | AGPLv3 or JUCE 8 EULA (Starter/Indie/Pro) ✔ | Proposed | Tier decision D-02 |
| SQLite | Database, FTS5, JSON1 | ≥ 3.43 | Public domain | Proposed | `tools/phase0` checks run on 3.53.1 |
| USearch | ANN vector index | latest 2.x | Apache-2.0 ✔ | Proposed (candidate, not fetched) | Alternatives: hnswlib (Apache-2.0, to verify), FAISS (MIT, to verify), sqlite-vec (MIT/Apache-2.0 ✔). None fetched or installed (Review 02: no dependency approved by being named; E `57807a4`, LICENCES.md §3.1). Stream E's own HNSW is used for the trade-off study; its patent status is to verify |
| ONNX Runtime | ML inference (CoreML EP on macOS) | 1.20.x+ | MIT | Proposed | Build recipe exists in Paula's Revenge |
| Signalsmith Stretch | Transparent pitch/time | 1.x | MIT ✔ | Proposed | Confirm by spike S-5 |
| Bungee | Alternative stretcher | 2.x | MPL-2.0 ✔ | Candidate | Keep MPL files unmodified |
| Rubber Band | Alternative stretcher | 4.x | GPL or commercial ✔ | Not without commercial licence | |
| r8brain-free-src | Offline SRC | latest | MIT | Proposed | |
| libebur128 | Loudness / true peak | 1.2.x | MIT | Proposed | |
| libFLAC | FLAC encode/decode | 1.4.x | BSD-3 | Proposed | |
| dr_libs (dr_wav, dr_flac, dr_mp3) | Portable decoders | latest | Public domain / MIT-0 | Proposed | |
| stb_vorbis or libvorbis | OGG Vorbis | latest | Public domain/MIT; BSD-3 | Proposed | Core Audio has no Vorbis |
| xxHash | File and PCM identity hashes | 0.8.x | BSD-2 | Proposed | |
| nlohmann/json | JSON | 3.x | MIT | Proposed | |
| valijson | JSON Schema validation in C++ | latest | BSD-2 | Proposed | |
| minizip-ng | ZIP64 export | 4.x | zlib | Proposed | |
| PFFFT | Portable FFT | latest | BSD-like | Proposed | vDSP on macOS |
| Catch2 | Tests | 3.x | BSL-1.0 | Proposed | |
| Google Benchmark | Benchmarks | 1.8.x | Apache-2.0 | Proposed | |
| Python `jsonschema` | Phase 0 schema checks | 4.26.0 | MIT | In use (tools only) | `tools/phase0/requirements.txt` |
| Fonts (Fira Sans, DM Sans, Montserrat, Space Grotesk, Barlow Condensed, Anton, JetBrains Mono, Archivo Black, Inter, Source Sans 3, Lora, Poppins) | Mockups | — | SIL OFL 1.1 | In use (mockups only) | See `design/mockups/shared/fonts/FONTS.md` |
| Ableton Link | Tempo sync | — | GPL-2.0 or proprietary | Rejected for now | D-18 |
| Essentia (library) | MIR | — | AGPLv3 | Rejected | |
