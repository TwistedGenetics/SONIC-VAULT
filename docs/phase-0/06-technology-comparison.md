# 06 — Technology comparison

The specification asks for a decision "not simply because it is convenient to generate code for". The comparison below weighs each option against Sonic Vault's actual hard problems: real-time audio, very large data, custom high-density GUI, local ML, macOS first with Windows later, and commercial licensing. Licence statements were checked against the projects' own pages in November 2026 where marked ✔; others are from the project's published licence and must be re-checked when the dependency is added (dependency register).

## 1. Application framework

Scores: 5 = best fit. Weighting reflects the specification's priorities.

| Criterion (weight) | **A. C++20 + JUCE 8** (+ Obj-C++ platform layer) | B. Swift + SwiftUI/AppKit UI, C++ audio core | C. Qt 6 (C++/QML) | D. Rust core + web UI (Tauri/Electron) | E. Pure Swift (AVFoundation, Accelerate) |
|---|---|---|---|---|---|
| Real-time audio and MIDI (×3) | 5 — mature Core Audio/Core MIDI wrappers, used across the Twisted Genetics code base | 4 — Core Audio directly via C++; Swift must stay off the audio thread | 3 — Qt Multimedia is not pro-audio; would add JUCE/RtAudio anyway | 3 — cpal/midir workable; web UI cannot touch audio | 3 — AVAudioEngine is fine for preview, weak for a custom sampler engine; Swift on the audio thread is risky |
| Custom, dense, non-native GUI (×3) | 4 — everything is custom-drawn already; CoreGraphics renderer on macOS, Direct2D on Windows; needs care for 200 animated waveform rows (rendering spike) | 3 — SwiftUI fights custom pro-audio looks and has known performance limits on huge lists; AppKit (NSTableView, CALayer, Metal) is excellent but slower to build | 4 — QML scene graph is GPU-accelerated and good for dense UIs | 3 — very flexible styling, but the spec explicitly warns against web-app styling; scrolling 1M-row virtual lists with waveforms is achievable but memory-heavy | 3 — as B |
| Windows later without rewrite (×3) | 5 — same code; only `sv_platform` differs | 1 — the whole UI must be rewritten for Windows | 5 | 5 | 0 |
| ML inference locally (×2) | 4 — ONNX Runtime (C++, CoreML execution provider on Mac) already integrated in Paula's Revenge | 5 — Core ML native + ONNX via C++ | 4 | 4 — `ort` crate | 5 on Mac only |
| Large database (×2) | 5 — SQLite C API | 5 | 5 | 5 | 5 (GRDB / SQLite) |
| Reuse of Twisted Genetics code (×2) | 5 — Paula, Helix, Choppage, EraCrush, Twisted Breaks are JUCE/C++ | 3 — C++ core reusable, UI not | 3 | 1 | 1 |
| macOS integration (bookmarks, FSEvents, Trash, Quick Look, drag-out) (×1) | 3 — needs an Objective-C++ layer (small, well understood) | 5 | 3 | 2 | 5 |
| Packaging, signing, notarisation (×1) | 5 — CI already proven in Paula's Revenge | 5 | 4 | 4 | 5 |
| Licensing for a closed commercial app (×2) | 3 — JUCE 8 commercial tier needed (Starter free ≤ US$20k revenue, Indie ≤ US$300k, Pro unlimited ✔) or AGPLv3 | 5 | 3 — LGPLv3 dynamic linking or commercial | 5 | 5 |
| Testability of DSP headless (×2) | 5 | 4 | 4 | 5 | 3 |
| **Weighted total (max 105)** | **94** | 78 | 81 | 79 | 66 |

Totals computed as Σ(score × weight); the arithmetic is reproducible from the table. Scores are judgements, so the ranking matters more than the exact numbers: A leads because it is the only option that scores 4–5 on all three ×3 criteria.

**Recommendation: A.** It is the only option that is simultaneously strong at real-time audio, custom GUI, Windows portability and reuse of existing Twisted Genetics code. Its two weaknesses are addressed explicitly: (1) a Phase 0b rendering spike measures waveform-list frame times on a real Apple Silicon Mac before the GUI build starts, with a Metal-backed waveform view as the fallback; (2) the JUCE licence tier is a business decision listed in [16](16-decisions-for-approval.md).

Rejected: **B** because the specification wants Windows without a rewrite and a non-native look; **C** because it adds a second large framework without improving audio, and its licensing is no simpler; **D** because the GUI would be web-styled and the audio/UI split adds IPC everywhere; **E** for the same reasons as B, plus weaker real-time control.

## 2. Component choices

### 2.1 Audio I/O, MIDI, decoding, encoding

| Need | Recommended | Alternatives considered | Licence | Notes |
|---|---|---|---|---|
| Audio device I/O | JUCE `AudioDeviceManager` → Core Audio (macOS), WASAPI/ASIO (Windows later) | Direct Core Audio HAL | JUCE | Buffer size and device selection in preferences (§27). |
| MIDI in | JUCE `MidiInput` → Core MIDI (USB, network, Bluetooth LE once paired) | Direct Core MIDI | JUCE | System pairing panel for BLE MIDI (B-17). |
| Decoding on macOS | **AudioToolbox `ExtAudioFile`** for WAV, AIFF, CAF, MP3, AAC/M4A, FLAC, ALAC | JUCE format readers; libsndfile (LGPL — avoid static linking) | Apple system | Hardware-accelerated, robust, already on every Mac. |
| Decoding, portable / fallback | dr_wav, dr_flac, dr_mp3 (single-header), Choppage WAV/AIFF reader (owned), velociloops (REX2) | libsndfile | public domain / MIT-0; owned; public domain | Used on Windows and in the analysis worker for deterministic decoding. |
| OGG Vorbis | stb_vorbis or libvorbis | — | public domain/MIT; BSD-3 | Core Audio does not decode Ogg Vorbis. |
| Encoding WAV/AIFF | own writer (small, fully tested; 16/24/32-bit int, 32-bit float, `smpl`/`inst`/`acid` chunks for loop points and root note) | JUCE writers | own | Writing loop and root-note metadata matters for samplers. |
| Encoding FLAC | libFLAC | JUCE FLAC writer (wraps libFLAC) | BSD-3 | |
| Extensible decoder architecture (§4) | `IDecoder` interface with probe/score/open/read-frames/seek; registry ordered by confidence | — | — | New formats are plug-ins to this interface. |

### 2.2 DSP building blocks

| Need | Recommended | Alternatives | Licence | Notes |
|---|---|---|---|---|
| FFT | Accelerate vDSP (macOS), PFFFT (portable) behind one interface | FFTW (GPL), KissFFT, JUCE FFT | Apple; BSD-like | Determinism: the offline renderer pins one FFT implementation per platform. |
| Sample-rate conversion / repitch | **Own polyphase windowed-sinc (Kaiser) interpolator** for real-time voices (variable ratio, fixed kernel tables), **r8brain-free-src** for offline fixed-ratio SRC | libsamplerate (BSD-2), soxr (LGPL-2.1), JUCE Lagrange | own; MIT | Must meet the DSP-Lab draft: < 0.01 dB passband ripple, ≥ 100 dB stop-band rejection (offline HQ). Real-time target documented separately. |
| Pitch shift / time stretch (transparent) | **Signalsmith Stretch** ✔ MIT | Bungee ✔ MPL-2.0 (file-level copyleft — acceptable if unmodified files stay MPL); Rubber Band ✔ GPL or paid commercial licence (R3 engine is excellent); zplane élastique (commercial) | MIT | Choose by listening test + DSP-Lab measurements on jungle breaks, Reese basses and vocals in Phase 3. Keep the stretcher behind an interface so a commercial engine can be added later. |
| Character stretch | Paula's Revenge Akai CLASSIC / AKAIZER (owned) | — | own | Named modes (F-11). |
| Filters | TPT SVF (owned, Helix), RBJ biquads in transposed direct form II, linear-phase FIR where needed | — | own | |
| Loudness / true peak | **libebur128** | own implementation | MIT | BS.1770 conformance fixtures in tests (DSP-Lab DSP-023/024). |
| Dither | own TPDF (seeded, deterministic) + optional noise shaping | — | own | |

### 2.3 Data

| Need | Recommended | Alternatives | Licence | Notes |
|---|---|---|---|---|
| Embedded database | **SQLite 3 (WAL, FTS5, JSON1)** via a thin C++ wrapper (SQLiteCpp or own) | DuckDB (columnar analytics; weaker at many small transactional writes), LMDB (key-value only), RocksDB | public domain; MIT | See [ADR-0002](../adr/ADR-0002-database.md). |
| Full-text search | SQLite FTS5 with a custom tokenizer that splits `Dark_Jungle_Reese_F#_174` into words, notes and numbers | — | public domain | |
| Vector ANN index | **USearch** ✔ Apache-2.0 (HNSW, f16/i8 quantisation, single header, Swift/C++ bindings, memory-mapped index files) | hnswlib (Apache-2.0), FAISS (MIT, large), sqlite-vec ✔ MIT/Apache-2.0 (simple, inside SQLite, but brute-force/IVF rather than HNSW; pre-1.0) | Apache-2.0 | Index files live in the cache directory and are rebuildable from embeddings stored in the DB. Benchmark recall@10 and latency at 100k/1M. |
| Hashing | xxHash3-128 (file/PCM identity), SHA-256 (canonical recipe hash) | BLAKE3 | BSD-2; platform/own | xxHash is not cryptographic; identity only. |
| JSON | nlohmann/json (convenience) or simdjson (bulk) | — | MIT; Apache-2.0 | Canonical JSON writer for recipe hashing (sorted keys, fixed number formatting). |
| JSON Schema validation | valijson (C++) in the app; `jsonschema` (Python) in CI | — | BSD-2; MIT | The same schema file is used by both. |
| ZIP | minizip-ng | libzip (BSD-3), JUCE `ZipFile` | zlib | ZIP64 needed for large packs. |

### 2.4 Machine learning

| Need | Recommended | Alternatives | Licence | Notes |
|---|---|---|---|---|
| Inference runtime | **ONNX Runtime** with the CoreML execution provider on macOS, CPU elsewhere | Core ML directly (Mac only), MLX (Mac only, MIT), LiteRT/TFLite (Apache-2.0) | MIT | One model format for Mac and Windows; Paula's Revenge already builds ORT 1.20.1 universal binaries. Core ML direct remains an option for the biggest model if ORT+CoreML EP is slower in benchmarks. |
| Built-in sound classifier | Apple **SoundAnalysis** `version1` classifier (300+ everyday sound classes, on-device) ✔ | — | macOS system | Free extra evidence on Mac (e.g. "speech", "singing", "drum", "cymbal"); not available on Windows, so never the only evidence. |
| Models | see [07 — AI model comparison](07-ai-model-comparison.md) | | | |

### 2.5 Testing and tooling

| Need | Recommended | Licence |
|---|---|---|
| Unit/integration tests | Catch2 v3 | BSL-1.0 |
| Benchmarks | Google Benchmark + own scenario benchmarks (scan, search, audition latency) | Apache-2.0 |
| Fuzzing | libFuzzer (decoders, recipe parser, filename parser) | Apache-2.0 w/ LLVM exception |
| Sanitizers | ASan, UBSan, TSan builds in CI | — |
| DSP measurement | DSP-Lab (`dsp_lab` Python package) driving `svault render` | owned |
| GUI screenshot regression | JUCE `Component::createComponentSnapshot` at fixed scale + perceptual diff (e.g. pixelmatch algorithm) against approved baselines | own / ISC |
| Build | CMake ≥ 3.25 + presets, Ninja; GitHub Actions (macOS arm64 primary, Windows x64 for portable libs) | — |

## 3. Licence policy proposed for the project
- Allowed without discussion: public domain, CC0, MIT, MIT-0, BSD-2/3, ISC, zlib, BSL-1.0, Apache-2.0.
- Allowed with care: MPL-2.0 (keep MPL files unmodified or publish changes to those files), LGPL (dynamic linking only, avoid on macOS if possible), CC BY 4.0 for model weights (attribution in About box and docs), MS-PL for model weights (include licence text).
- Not allowed without a commercial licence: GPL, AGPL (including JUCE's AGPL option), any "NC" (non-commercial) or "ND" Creative Commons licence, model weights with unclear terms.
- Every dependency and model is recorded in `docs/registers/dependency-register.md` and `docs/registers/licence-register.md` before it is merged.
