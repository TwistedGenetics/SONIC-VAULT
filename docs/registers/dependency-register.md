# Dependency register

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
