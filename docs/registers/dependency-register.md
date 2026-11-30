# Dependency register

## In use from Phase 1 (pinned in `cmake/SvDependencies.cmake`)

| Dependency | Purpose | Pin | Licence | Where | macOS 13 |
|---|---|---|---|---|---|
| JUCE 8.0.15 | App shell, GUI, audio device, MIDI | `91ad83ae34a81e0833b1a2b0866f54846370ae53` | JUCE 8 Starter (D-02) / AGPLv3 | `app/` only | Yes (deployment target 13.0) |
| SQLite 3.50.4 amalgamation | Database, FTS5, JSON1 | sqlite.org 2025 zip; SHA-256 recorded from CI | Public domain | `sv_db` | Bundled, so independent of the OS copy (macOS 13 ships 3.39, too old for `contentless_delete`) |
| xxHash 0.8.3 | xxh3-128 content and audio hashes | `e626a72bc2321cd320e953a0ccf1584cad60f363` | BSD-2-Clause | `sv_core` | Yes |
| dr_libs (dr_wav 0.14.7, dr_flac 0.13.5, dr_mp3 0.7.5) | WAV/AIFF/RF64/W64, FLAC, MP3 decoding | `dfbebc36e7a17a0f9511798c1bd77d96f0e74413` | Public domain or MIT-0 | `sv_audio_io` | Yes |
| stb_vorbis 1.25 (stb) | Ogg Vorbis decoding | `6b5799bae8a1fe3792691ef4b72ae26434c3e799` | Public domain or MIT | `sv_audio_io` | Yes |
| Core Audio (ExtAudioFile) | AAC, ALAC, M4A, CAF on macOS | macOS SDK | Apple platform | `sv_audio_io` (macOS) | Yes |
| libebur128 1.2.6 | BS.1770-4 loudness, true peak, LRA | `67b33abe1558160ed76ada1322329b0e9e058b02` | MIT | `sv_analysis` | Yes |
| r8brain-free-src 7.7 | Sample-rate conversion for audition clips | `5792291ad66b04e87fd61a3d92606214632c6cfc` | MIT | `sv_engine` | Yes |
| Catch2 3.8.1 | Unit and integration tests | `2b60af89e23d28eefc081bc930831ee9d45ea58b` | BSL-1.0 | tests only | Yes |
| DM Sans (static cuts at opsz 14, weights 400–700) | Interface font (Concept 2) | Google Fonts variable font, instanced with fontTools | SIL OFL 1.1 (`resources/fonts/OFL.txt`) | `app/` | n/a |
| Pillow | Screenshot comparison in CI | CI runner package | HPND | `tools/gui` only | n/a |
| FFmpeg (tool, not linked) | Generated the encoded test tones once | 6.1.1 | LGPL/GPL tool use only; no code shipped | `tools/fixtures` | n/a |

No networking library is linked into the application (ADR-0007, AP-11).

## Phase 0 proposals

Status key: **Proposed** (Phase 0 recommendation, not yet added), **In use**, **Rejected**. Licences marked ✔ were checked against the publisher's pages in Nov 2026; others must be re-checked when the dependency is added.

| Dependency | Purpose | Version pin | Licence | Status | Notes |
|---|---|---|---|---|---|
| JUCE | App shell, GUI, audio device, MIDI | 8.0.x (as Paula's Revenge: 8.0.4) | AGPLv3 or JUCE 8 EULA (Starter/Indie/Pro) ✔ | Proposed | Tier decision D-02 |
| SQLite | Database, FTS5, JSON1 | ≥ 3.43 | Public domain | Proposed | `tools/phase0` checks run on 3.53.1 |
| USearch | ANN vector index | latest 2.x | Apache-2.0 ✔ | Proposed | Alternatives: hnswlib, sqlite-vec (MIT/Apache-2.0 ✔) |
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
