# 05 — Proposed software architecture

Recommendation in one line: **a set of headless C++20 libraries (engine, DSP, analysis, database, recipes, export) behind a JUCE 8 application shell, with a thin Objective-C++ platform layer for macOS-only services, and an out-of-process analysis worker for decoding untrusted files and running ML inference.** The reasons and rejected alternatives are in [06 — Technology comparison](06-technology-comparison.md) and [ADR-0001](../adr/ADR-0001-application-framework.md).

## 1. Layers

```mermaid
flowchart TB
  subgraph APP["Application (JUCE 8 shell)"]
    GUI["sv_gui<br/>design system, views, panels"]
    CTRL["sv_app<br/>commands, undo journal, workspace, preferences"]
  end
  subgraph DOMAIN["Domain libraries (C++20, no GUI)"]
    LIB["sv_library<br/>registration, scan, watch, relink"]
    SEARCH["sv_search<br/>query model, NL parser, ANN"]
    VIRT["sv_virtual<br/>virtual samples, collections, packs"]
    RECIPE["sv_recipe<br/>schema, validation, migration"]
    EXPORT["sv_export<br/>jobs, naming, zip, manifest"]
    FILES["sv_files<br/>confirmed physical file ops, Trash"]
  end
  subgraph AUDIO["Audio libraries (C++20, no GUI, real-time aware)"]
    ENGINE["sv_engine<br/>audition + sampler voices, MIDI"]
    RENDER["sv_render<br/>deterministic offline renderer"]
    DSP["sv_dsp<br/>SRC, filters, stretch, dither, loudness"]
    ANALYSIS["sv_analysis<br/>features, pitch, tempo, key, fingerprints"]
    ML["sv_ml<br/>runtime, models, heads, fusion"]
    IO["sv_audio_io<br/>decoders, encoders, peaks"]
  end
  subgraph FOUND["Foundation"]
    DB["sv_db<br/>SQLite, migrations, repositories, FTS5"]
    CORE["sv_core<br/>ids, results, logging, lock-free queues, threads"]
    PLAT["sv_platform<br/>macOS: bookmarks, FSEvents, Trash, Core ML, AudioToolbox<br/>Windows: later"]
  end
  GUI --> CTRL
  CTRL --> LIB & SEARCH & VIRT & EXPORT & FILES & ENGINE
  VIRT --> RECIPE
  EXPORT --> RENDER & IO & VIRT
  ENGINE --> DSP & IO & RECIPE
  RENDER --> DSP & IO & RECIPE
  LIB --> IO & ANALYSIS & ML & DB
  SEARCH --> DB & ML
  ANALYSIS --> DSP & IO
  ML --> ANALYSIS
  LIB & SEARCH & VIRT & EXPORT & FILES --> DB
  DB & DSP & IO & ENGINE --> CORE
  IO & LIB & FILES & ML --> PLAT
```

### Dependency rules (enforced by CMake target visibility and a CI check)
1. Nothing below the application layer may include JUCE GUI headers. Audio libraries may use only `juce_core`-free code or plain C++ (so DSP-Lab and the `svault` CLI can link them without a GUI).
2. `sv_dsp`, `sv_render` and `sv_engine` never include `sv_db`, file-system or ML headers. (The audio path cannot reach the database even by accident.)
3. Only `sv_files` may write inside a registered library location. A CI check greps for file-writing APIs outside `sv_files`, `sv_db`, `sv_export` and the cache manager.
4. Platform-specific code lives only in `sv_platform` (Objective-C++ on macOS), behind plain C++ interfaces, so Windows is an implementation of the same interfaces.

## 2. Processes and threads

```mermaid
flowchart LR
  subgraph MAIN["Sonic Vault.app (main process)"]
    UI["Message thread<br/>UI, commands"]
    AT["Audio thread (Core Audio)<br/>voices, previews"]
    RD["Disk readers<br/>1 per spinning volume, N per SSD"]
    HK["Housekeeping<br/>frees retired buffers, cache eviction"]
    DBW["DB writer<br/>single writer, batched transactions"]
    REN["Render pool<br/>preview renders, drag-out, export"]
  end
  subgraph WORK["sv-analysis-worker (helper process, 1..n)"]
    DEC["Decode untrusted files"]
    FEAT["DSP features, peaks, hashes"]
    INF["ML inference (ONNX Runtime / Core ML)"]
  end
  UI -- "SPSC commands" --> AT
  AT -- "SPSC events (playhead, meters)" --> UI
  RD -- "decoded blocks (lock-free ring)" --> AT
  AT -- "retired buffers" --> HK
  UI -- "jobs" --> REN
  UI -- "scan jobs" --> WORK
  WORK -- "results (batched)" --> DBW
  UI -- "snapshot reads (WAL)" --> DBW
```

- **Audio thread**: only voice rendering. Receives commands through a bounded SPSC queue, reads sample data from immutable, reference-counted buffers or from lock-free streaming rings fed by disk readers. Never locks, allocates, logs, touches the database or runs inference (spec §24).
- **Analysis worker process**: decoding *untrusted* files (a malformed MP3 must not crash the app or interrupt audition) and running ML inference with its own memory budget. Communicates over a pipe/socket with length-prefixed messages; results are written by the main process's single DB writer. If the worker crashes, the file is marked `analysis_failed` with the reason and the worker restarts. On macOS this can be an XPC service later; a plain child process is enough to start.
- **Single DB writer thread**: all writes are batched transactions (e.g. every 250 ms or 500 rows); readers use WAL snapshots so the browser never waits on a scan.
- **Worker counts and CPU budget** are user-configurable (spec §26); analysis pauses automatically while the audio engine reports sustained load or when the user presses "Pause analysis".

## 3. Key data flows

### 3.1 Scan pipeline
```mermaid
flowchart LR
  A["Discover<br/>directory walk, stat"] --> B["Probe<br/>header, embedded metadata"] --> C["Name evidence<br/>filename/folder parser"]
  B --> D["Decode (worker)"] --> E["Hashes<br/>file xxh3-128, PCM hash"] --> F["Peaks<br/>overview waveform"]
  D --> G["DSP features"] --> H["Meaningfulness gates<br/>pitch / key / BPM"]
  D --> I["Embedding (ML)"] --> J["Classifier heads"]
  C & H & J --> K["Fusion<br/>resolved values + confidence"] --> L["DB writer"]
  I --> M["Vector index (ANN)"]
```
Each stage is idempotent and versioned: a stage reruns only if its inputs' hash or its algorithm version changed. Progress, ETA, failures, pause/resume/cancel are per stage and per library (spec §4).

### 3.2 Audition (selection → sound)
1. Selection changes on the message thread → `AuditionCommand{sampleId, recipe?, mode}`.
2. If the PCM is in the decoded-audio LRU → a pointer to the immutable buffer is sent to the audio thread at once.
3. If not → the first block is requested from the disk reader at high priority; the voice starts as soon as the first block arrives; the remainder streams.
4. The previously playing voice gets a short declick fade (default 5 ms equal-power) rather than a hard stop.
5. If a recipe needs processing that cannot run in real time, a background preview render starts; the voice plays the raw source (or a "processing…" indicator) until the render is ready, then crossfades.
See [11 — Audio engine](11-audio-engine-and-rendering.md).

### 3.3 Export
Export job → resolve items (originals / virtual samples) → validate sources (online, hash unchanged) → render with the offline renderer (or file copy) → convert → write to a temporary file in the destination → atomic rename → zip → manifest → report. Failures are per item and never abort the whole job unless the destination itself fails (spec §19).

## 4. Identity and storage model (summary)

| Concept | Identity | Stored in |
|---|---|---|
| Library | UUID | `libraries` |
| Volume | macOS volume UUID (+ name, capacity as hints) | `volumes` |
| Original sample | stable integer ID + UUID; located by bookmark, (volume, relative path), file ID; verified by size/mtime and content hash | `sample_files` |
| Decoded audio identity | hash of normalised PCM (for audio-duplicate detection and relink) | `sample_files.audio_hash` |
| Virtual sample | UUID; points to an original + a recipe | `virtual_samples` |
| Recipe | content hash (SHA-256 of canonical JSON); immutable | `recipes` |
| Collection node | UUID; tree via parent ID | `collection_nodes` |
| Derived data (peaks, spectrograms, embeddings, preview renders) | cache key = hash(source identity, algorithm version, parameters) | cache directory, referenced from the DB |

Full schema: [08 — Database schema](08-database-schema.md).

## 5. Cross-cutting concerns

- **Errors**: library functions return `Result<T, Error>` (no exceptions across module boundaries); every user-visible failure has a code, a message and a suggested action.
- **Logging**: structured log on a background thread; the audio thread writes only to a lock-free event ring.
- **Configuration**: preferences in a versioned JSON file; per-workspace layout files.
- **Undo**: one command journal (see A-14) — commands are reversible operations on the database; editor operations are recipe diffs.
- **Crash safety**: SQLite WAL + `synchronous=NORMAL` (FULL for checkpoints), automatic online backup on a schedule and before migrations, integrity check at start-up after an unclean exit, recipes stored as immutable rows (a crash can never half-write a recipe).
- **Security**: no network access by default; model files are verified by SHA-256 from a manifest before loading.
- **Accessibility**: high-contrast theme, scalable UI, keyboard access to every function, VoiceOver labels via JUCE accessibility handlers, nothing conveyed by colour alone.
- **Windows path**: every module except `sv_platform` and the GUI's platform glue is portable C++. CI builds and tests the portable libraries on Windows from Phase 1, so portability problems surface early even though the Windows app ships later.
