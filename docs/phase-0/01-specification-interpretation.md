# 01 — Interpretation of the specification

Status: Phase 0 proposal, awaiting owner review. Working name: **Sonic Vault** (repository `SONIC-VAULT`); the final product name is still to be decided.

This document restates the master specification in engineering terms, so that we agree on what is being built before anything is built. Where I have made an interpretation the specification leaves open, it is marked **[interpretation]** and repeated in [16 — Decisions requiring approval](16-decisions-for-approval.md).

## 1. What the product is

A macOS-first desktop application (Apple Silicon native, Windows later without a rewrite) that is three tools sharing one database and one audio engine:

1. **A library manager** for very large sample collections (100k samples efficiently, architected for 1M+): register locations on any storage, scan in the background, keep working when drives disappear, search instantly.
2. **An analysis and classification system** that combines three independent sources of evidence — file and folder names, signal measurements (DSP), and machine-learning inference — into one result per sample, with a confidence and a recorded provenance for every value, and with the user's corrections always winning.
3. **A non-destructive sound design and pack-building workstation**: audition anything at any pitch from the keyboard or MIDI, edit it in a waveform editor, save the edit as a *recipe* (not as audio), organise originals and recipes in virtual folders, and render everything to files only when exporting or dragging out.

It is a professional tool first. The specification is explicit that audio quality, data integrity and responsiveness come before visual polish, and that the approved GUI must then be implemented faithfully.

## 2. The non-negotiable invariants

These come from §2 of the specification and are restated as testable rules. Every module is designed around them.

| # | Invariant | How it is enforced |
|---|---|---|
| I-1 | Source audio files are never written to except by an explicit, confirmed file-management command. | All library access goes through a read-only file layer; the only write path to library locations is the `sv_files` module, which requires a user-confirmed command object. A test hashes every fixture file before and after every test run. |
| I-2 | Editing is non-destructive. | Edits are recipes (JSON) applied at render time. The editor never holds a writable handle to a source file. |
| I-3 | Virtual folders hold references, never copies. | Collection items store a sample ID or virtual-sample ID only. |
| I-4 | Any number of independent edited versions of one source. | Each virtual sample owns its own recipe row; recipes are immutable and versioned (copy-on-write). |
| I-5 | Classification uses names **and** the signal. | The fusion stage requires a DSP/ML result before a classification is marked "analysed"; filename-only values are shown as "unverified". |
| I-6 | AI results are editable. | Every attribute has an editable resolved value. |
| I-7 | Manual values survive rescans. | Values are stored as *assertions* with a source; automatic sources can never overwrite `user_confirmed` or `user_override`, and fields can be locked. |
| I-8 | The UI stays responsive during scans. | Scanning, decoding, analysis and inference run on worker pools with bounded queues; the UI reads from the database through snapshot queries; nothing on the message thread waits on I/O. |
| I-9 | 1M+ sample records. | Schema, indexes, caches and the vector index are sized for 1M; benchmarks at 100k and 1M are Phase 1 and Phase 5 exit criteria. |
| I-10 | Local first. | No cloud service is required for any feature. No telemetry by default. |
| I-11 | Professional playback and rendering. | Band-limited interpolation, float processing with headroom, deterministic offline rendering, DSP-Lab-style measurement in CI. |
| I-12 | Audio processing testable in isolation. | DSP and render code live in headless C++ libraries with no GUI dependency, driven by a command-line renderer that DSP-Lab can call. |
| I-13 | GUI approved before implementation. | Phase 0 ends with a chosen mockup direction and a formal design specification; Phase 1 UI work is checked against it by screenshot comparison. |
| I-14 | Modular. | One library per concern with a dependency rule (see [05 — Architecture](05-architecture-overview.md)). |

## 3. Interpretation of each feature area

### 3.1 Library management (§4)
- A *library* is a registered root folder. Several libraries can live on one volume; one library cannot span volumes. **[interpretation]** A whole external drive is registered as a library whose root is the volume root.
- The original folder hierarchy is mirrored in the database (a `folders` table) so it can be browsed exactly as on disk, even while the drive is offline.
- Scanning runs in three stages so the library becomes usable quickly: **discover** (directory walk, `stat` only — the file appears in the browser within seconds), **probe** (read the header: format, rate, depth, channels, length, embedded metadata), **analyse** (full decode, hashes, waveform peaks, DSP features, ML embeddings). Each stage has its own progress, ETA, pause, resume and cancel. Re-analysis happens only when the file's size/modification time/content hash changes, or when an analysis algorithm's version number goes up for the features it owns.
- "Automatic detection of new samples" uses FSEvents on local volumes and periodic re-walks on network volumes (FSEvents is not reliable on network shares).

### 3.2 Identification (§5)
Three evidence sources produce *assertions*; a fusion step produces the resolved value and its confidence:

- **Name evidence** (filename, parent folders, pack folder, embedded tags such as `acid`/`smpl`/`inst` chunks, ID3, iTunes atoms). Produces candidate category, note, BPM, key, genre, pack, manufacturer, one-shot/loop, variation number, descriptors ("dark", "dry").
- **Signal evidence** (DSP): the measurements in §5.2, computed natively. Pitch, key and BPM are only asserted when a *meaningfulness gate* passes (e.g. key needs a tonal, sufficiently long, harmonically stable signal; BPM needs a loop-like signal of at least about one bar). Otherwise the value is stored as `unknown` with the reason ("too short", "atonal", "not periodic").
- **Learned evidence** (ML): embeddings plus classifier heads; zero-shot text matching for natural-language search.

Disagreement between sources is a first-class output ("filename says F#, signal says G, 0.82") shown in the inspector and listed in the review queue.

### 3.3 Taxonomy (§6)
An extensible tree of categories (Drums → Kick → 909 kick, Bass → Reese …), a separate flat vocabulary of *characteristics* (dark, punchy, analogue-style …), and a separate *genre* vocabulary. A sample can carry several of each. **[interpretation]** Genre is never inferred per hit from audio alone; it comes from pack/folder metadata, the user, or a clearly labelled "AI suggestion" for musical loops only.

### 3.4 Confidence and editing (§7)
Each assertion records: value, source (filename / folder / embedded / DSP / AI / user-confirmed / user-override), confidence 0–1 (calibrated where the source allows), algorithm/model version, timestamp. The UI shows the source as an icon plus text, never by colour alone. Bulk edits are single undoable commands. Locked fields are skipped by every automatic writer.

Learning from corrections: user corrections are stored as labelled examples. A small *personal classifier head* (trained on the user's confirmed examples over frozen embeddings) is retrained **only on request or on a schedule the user enables**, versioned, and can be rolled back. The base model is never modified in place.

### 3.5 Database (§8)
SQLite in WAL mode, one file per user, with migrations, online backup, integrity checks and crash recovery designed in from the first commit. Audio never goes into the database. Original files, virtual samples, collections and recipes are separate tables. Large derived data (waveform peaks, spectrograms, embeddings' vector index, preview renders) lives in a managed cache directory referenced from the database and can always be regenerated.

### 3.6 Search (§9)
Instant structured search (filters + full-text over names/tags) backed by SQLite indexes and FTS5; semantic search ("dark atmospheric pad") backed by text→audio embedding similarity; the two combine. Natural-language input is parsed into visible filter chips ("category: pad", "character: dark", "stereo") plus a semantic remainder, which the user can edit. Saved searches and smart collections store the structured query, not the result.

### 3.7 Similarity (§10)
"Find Similar Sounds" uses an approximate-nearest-neighbour index over audio embeddings, plus mode-specific feature vectors (spectral, transient, envelope, tonal, rhythmic, timbre, pitch-independent), with filters and an adjustable threshold. Searching by external reference audio is designed in (the same pipeline, without a library record) and scheduled for later.

### 3.8 GUI (§11–12)
Sidebar / browser / inspector / audition-dock layout, resizable and collapsible, with saved workspaces; five browser view modes; a coherent design system. Phase 0 delivers eight visually distinct concepts plus the five secondary screens. After the owner chooses, a formal graphical specification is written, and the implementation is verified against it with screenshot regression tests.

### 3.9 Audition, keyboard, MIDI (§13–14)
Instant, click-free preview on selection, arrow-key navigation, loop/one-shot/hold/gate modes, scrubbing, reverse, loudness-matched audition, tempo-synced loops. A sampler voice engine plays the selected sample (or virtual sample) chromatically from the on-screen keyboard, the Mac keyboard and Core MIDI devices (USB and Bluetooth LE MIDI), with velocity, pitch bend, poly/mono, voice count and an optional envelope.

Pitch has seven distinct quantities which are never merged: detected pitch (analysis), assigned root note (user/analysis), auditioned MIDI note (transient, never saved implicitly), semitone transposition, fine tune in cents, final rendered pitch (derived), and pitch *mode* (sampler-style repitch that changes duration vs. pitch shift that preserves it). Capturing the auditioned note into a recipe is an explicit action ("Capture pitch").

### 3.10 Editor and recipes (§15–16)
A floating/docked/expanded/full-screen waveform editor with spectrogram and spectrum views. Everything the editor does becomes a step in a versioned, serialisable, deterministic recipe. A draggable "virtual WAV" tile in the editor represents *source + current recipe*; dropping it into a virtual folder creates a persistent virtual sample. Re-opening a virtual sample restores the exact editor state; saving creates a new recipe version or a new variation.

### 3.11 Collections, packs, export (§17–19)
Nested virtual folders (song projects, pack projects, plain folders, smart folders). A pack builder adds pack metadata, naming templates, batch renaming, batch pitched variations (e.g. chromatic C1–C3 from one recipe) and export settings. Export renders each item (direct file copy when an unedited original is exported in its own format), converts format/rate/depth with dither, writes the folder structure, optionally zips, and writes a manifest; every failure mode in §19 is reported per file.

### 3.12 Drag-out, duplicates, file operations, offline storage (§20–23)
Drag originals out as file references; drag virtual samples out as rendered files held in a managed render folder (see the drag-out discussion in [02](02-ambiguities-and-challenges.md) — some DAWs keep referencing the dragged file, so these renders must not be silently deleted). Duplicates at three levels (bytes, decoded audio, near-duplicates) are only ever suggestions. Physical file operations are a separate, clearly labelled menu with Trash-by-default deletion and impact reports. Offline drives keep everything in the database and come back automatically; relinking uses bookmarks, volume UUIDs, paths and audio fingerprints.

### 3.13 Quality, performance, testing (§24, §26, §29)
Separate real-time (audition) and offline (render/export) quality modes with documented, measured differences. The audio callback does no I/O, locking, allocation, database or inference work. Performance is demonstrated by benchmarks, never asserted. DSP tests follow the DSP-Lab methodology (analytic references, negative fixtures, explicit PASS/FAIL/SKIP/ERROR).

## 4. What Phase 0 delivers (this branch)

| # | Deliverable (§32) | Where |
|---|---|---|
| 1 | Interpretation | this document |
| 2 | Ambiguities and challenges | [02](02-ambiguities-and-challenges.md) |
| 3 | Recommended additional features | [03](03-recommended-additional-features.md) |
| 4 | Read-only Paula's Revenge assessment | [04](04-paulas-revenge-reuse-assessment.md) |
| 5 | Software architecture | [05](05-architecture-overview.md) |
| 6 | Technology comparison | [06](06-technology-comparison.md), [ADR-0001](../adr/ADR-0001-application-framework.md) |
| 7 | AI model comparison | [07](07-ai-model-comparison.md) |
| 8 | Database schema | [08](08-database-schema.md), [`schema/sonic_vault.sql`](../../schema/sonic_vault.sql) |
| 9 | Processing recipe schema | [09](09-processing-recipe-spec.md), [`schema/recipe.schema.json`](../../schema/recipe.schema.json) |
| 10 | Virtual folder architecture | [10](10-virtual-folder-architecture.md) |
| 11 | Audio playback and rendering architecture | [11](11-audio-engine-and-rendering.md) |
| 12 | Phased roadmap | [12](12-development-roadmap.md) |
| 13 | Repository structure | [13](13-repository-structure.md) |
| 14 | Eight GUI concepts + five secondary screens | [14](14-gui-design-concepts.md), [`design/mockups/`](../../design/mockups/index.html) |
| 15 | Testing strategy | [15](15-testing-strategy.md) |
| 16 | Decisions requiring approval | [16](16-decisions-for-approval.md) |

Nothing in this branch is application code. The only executable content is a schema check script (`tools/phase0/check_schemas.py`) that proves the SQL schema loads and the example recipes validate.
