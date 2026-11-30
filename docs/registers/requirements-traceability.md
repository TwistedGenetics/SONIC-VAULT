# Requirements traceability matrix

Maps each requirement to its source, design, delivery phase, implementing modules and verification. Sources: **§n** = master specification section; **AP-n** = owner approvals of 30 November 2026. Status is changed only with evidence in a phase review package.

Statuses updated at the end of Phase 1 (2026-11-30); what each Partial covers is in [docs/phase-1/README.md](../phase-1/README.md) §13. Status key: **Planned**, **In progress**, **Implemented** (code merged, tests named), **Verified** (exit evidence accepted by the owner), **Done** (Phase 0 documents), **Partial** (part of the requirement delivered; the row says which).

## Core principles (§2)

| ID | Requirement | Source | Design | Phase | Modules | Verification | Status |
|---|---|---|---|---|---|---|---|
| R-2.1 | Original samples never modified except by an explicit file operation | §2.1, I-1 | 01, 05 | 1 → | sv_library (read-only), sv_files | INV-01 fixture hash before/after every test | Implemented |
| R-2.2 | Editing non-destructive | §2.2, I-2 | 09, ADR-0003 | 3 | sv_recipe, sv_render | Recipe immutability trigger; render determinism | Planned |
| R-2.3 | Virtual folders reference originals | §2.3, I-3 | 10 | 2 | sv_virtual | Collection tests; delete-folder keeps audio | Planned |
| R-2.4 | Multiple independent edited versions | §2.4, I-4 | 09, 10 | 2–3 | sv_virtual, sv_recipe | Seven-Reese scenario | Planned |
| R-2.5 | Identification uses filename and signal | §2.5, I-5 | 07 | 1 (parser + basic DSP), 4 | sv_library, sv_analysis, sv_ml | Parser and measurement tests; Phase 4 evaluation | Partial |
| R-2.6 | AI classifications editable | §2.6, I-6 | 08 | 1 (metadata edit), 4 | sv_db, sv_gui | Edit round-trip tests | Implemented |
| R-2.7 | Manual values survive rescans | §2.7, I-7 | 08 triggers | 1 → | sv_db, sv_library | Rescan-after-edit test; trigger tests | Implemented |
| R-2.8 | UI responsive during large scans | §2.8, I-8 | 05 | 1 | sv_library, app | Message-thread stall measurement (< 50 ms) | Partial |
| R-2.9 | 100k samples now, 1M target | §2.9, §26, I-9 | 08 | 1 (100k), 5 (1M) | sv_db, sv_search | Search benchmark at 100k; 1M in Phase 5 | Partial |
| R-2.10 | Local processing first | §2.10, I-10, AP-11 | 05, ADR-0007 | all | all | No network code (dependency register review) | Implemented |
| R-2.11 | Professional playback and rendering | §2.11, §24, AP-13 | 11, ADR-0004 | 1 (audition), 3 | sv_engine, sv_dsp, sv_render | Declick and RT-safety tests; DSP-Lab profiles | Partial |
| R-2.12 | Audio processing independently testable | §2.12, I-12 | 05, 15 | 1 → | headless libs, `svault` CLI | Libraries build and test without the GUI | Implemented |
| R-2.13 | GUI designed and approved first | §2.13, §12, I-13 | 14 | 0 | design/ | Concept 2 approved (D-03) | Done |
| R-2.14 | Modular, maintainable components | §2.14, I-14, AP-01 | 05, 13 | 1 → | all | CMake target dependency rules | Implemented |

## Feature areas

| ID | Requirement | Source | Design | Phase | Modules | Verification | Status |
|---|---|---|---|---|---|---|---|
| R-3 | Reuse Paula's Revenge code read-only with provenance; strip tracker/sequencer/DAW dependencies | §3, AP-12, D-19 | 04 | 1 (pitch detector), 3 | sv_analysis, sv_dsp | Provenance headers; ported tests | Partial |
| R-4.1 | Register multiple library locations (internal, external, USB, network, folders) | §4 | 05 | 1 | sv_library, sv_platform | Registration tests | Implemented |
| R-4.2 | Recursive scan preserving structure | §4 | 05 | 1 | sv_library | Scan tests on generated trees | Implemented |
| R-4.3 | Formats WAV, AIFF, FLAC, MP3, AAC, M4A, OGG, CAF; extensible decoders | §4 | 11 | 1 | sv_audio_io | Decoder tests per format and platform | Partial |
| R-4.4 | Background scan with progress, ETA, counts, failures, pause, resume, cancel | §4 | 05 | 1 | sv_library, app | Scan control tests | Implemented |
| R-4.5 | Incremental rescan; no reanalysis unless audio or algorithm changes | §4 | 05, 08 | 1 | sv_library | Rescan tests (unchanged, changed, algorithm version) | Implemented |
| R-4.6 | Health report; automatic detection of new samples | §4 | 05 | 1 | sv_library, sv_platform (FSEvents) | Watcher tests on macOS CI | Partial |
| R-5 | Intelligent identification (filename, folder, embedded metadata, DSP, ML) | §5 | 07 | 1 (filename, folder, embedded, basic DSP), 4 | sv_library, sv_analysis, sv_ml | Parser tests; Phase 4 evaluation | Partial |
| R-6 | Classification hierarchy incl. jungle, DnB, UK garage, speed garage | §6, AP-10 | schema/taxonomy.json | 1 (seeded), 4 | sv_db | Taxonomy checks | Partial |
| R-7 | Confidence, provenance, manual edit, lock, review queue | §7 | 08 | 1 (provenance, edit, lock), 4 (review) | sv_db, sv_gui | Trigger and edit tests | Partial |
| R-8 | Database architecture, migrations, backup, integrity | §8, AP-07 | 08, ADR-0002 | 1 | sv_db | Migration, backup and integrity tests | Implemented |
| R-9 | Search: text, filters, combined queries, fast at scale | §9 | 08 | 1 (FTS + filters), 5 (natural language) | sv_search | Query tests; 100k benchmark | Partial |
| R-10 | Audio similarity | §10 | 07 | 5 | sv_ml, sv_search | Recall@10 | Planned |
| R-11.1 | Sidebar: libraries, locations, collections, nested folders, projects, smart folders, favourites, recent, unclassified, review, duplicates, missing; resizable and collapsible | §11 | 14 | 1 (libraries, locations, favourites, recent, missing), 2 (collections), 4–5 | sv_gui | Screenshot baselines; UI tests | Partial |
| R-11.2 | Browser views: detailed list, compact list, waveform list, waveform grid, cards | §11 | 14 | 1 | sv_gui | Screenshot per view | Implemented |
| R-11.3 | Per-sample display: icon, name, waveform, category, BPM, key/root, duration, format, rating, favourite, confidence; colour never the only cue | §11 | 14 | 1 | sv_gui | Screenshot review | Partial |
| R-11.4 | Inspector: metadata, analysis, AI, editable metadata, tags, frequency, pack, location, similarity, recipe | §11 | 14 | 1 (metadata, location, edit, tags), 3–5 | sv_gui | UI tests | Partial |
| R-11.5 | Bottom audition section: transport, waveform, playhead, volume, loop, pitch, tempo, keyboard, MIDI activity, mode, open editor | §11 | 14 | 1 (transport, waveform, playhead, volume, loop, keyboard display), 3 | sv_gui, sv_engine | UI tests | Partial |
| R-11.6 | Adjustable panels and saved workspace layouts | §11 | 14 | 1 (adjustable), 7 (saved layouts) | sv_gui | UI tests | Planned |
| R-12 | GUI approval; implemented design must match the approved concept | §12, AP-03 | 14, ADR-0008 | 1 → | sv_gui, design/tokens | Screenshot baselines and side-by-side comparison with the mockup | Partial |
| R-13.1 | Click, auto, space, arrows, restart, stop, loop, one-shot, volume; no clicks when switching | §13 | 11 | 1 | sv_engine | Declick tests; RT-safety hooks | Implemented |
| R-13.2 | Hold-to-play, scrub, from cursor, selection, reverse, loudness-matched, BPM-synced audition | §13 | 11 | 3 | sv_engine | Engine tests | Planned |
| R-14 | Virtual keyboard and MIDI: devices, velocity, pitch bend, poly/mono, root notes, pitch capture | §14, AP-10 | 11 | 3 (Phase 1: keyboard display and MIDI device activity only) | sv_engine, sv_gui | MIDI timing tests | Planned |
| R-15 | Non-destructive sample editor | §15 | 09, 11 | 3 | sv_recipe, sv_dsp, sv_render | DSP-Lab profiles | Planned |
| R-16 | Virtual sample architecture | §16 | 09, 10 | 2–3 | sv_virtual | Scenario tests | Planned |
| R-17 | Virtual folders and collections | §17 | 10 | 2 | sv_virtual | Collection tests | Planned |
| R-18 | Sample pack builder | §18 | 10 | 6 | sv_export | Pack round-trip | Planned |
| R-19 | Export engine, ZIP and uncompressed folder | §19, AP-05 | 10 | 2 (basic), 6 | sv_export | Failure-injection tests | Planned |
| R-20 | Drag and drop into external apps | §20, AP-07 | 11 | 1 (originals, if spike passes), 6 | sv_platform | DAW compatibility matrix (S-4) | Partial |
| R-21 | Duplicate detection | §21 | 08 | 5 (hashes stored from Phase 1) | sv_library, sv_search | Duplicate tests | Partial |
| R-22 | Original file-management operations | §22 | 05 | Not yet scheduled (proposed Phase 6) | sv_files | Confirmation and journal tests | Planned |
| R-23 | Missing files and external storage | §23 | 05 | 1 (offline volumes), 2 (relink) | sv_library | Offline-volume tests | Partial |
| R-24 | Audio quality and DSP engineering | §24, AP-13 | 11 | 1 (measurements, audition), 3 | sv_dsp, sv_analysis | Analytic fixtures; DSP-Lab | Partial |
| R-25 | Technology research | §25 | 06, 07 | 0 | docs | Phase 0 documents | Done |
| R-26 | Performance: virtualised lists, caches, worker threads, CPU limits, pause analysis, benchmarks | §26 | 05, 08 | 1 → | all | Benchmarks recorded with commit and environment | Partial |
| R-27 | Preferences: audio device, rate, buffer, MIDI, shortcuts, audition, volume, waveform, themes, scaling, export, naming, analysis, CPU, monitoring, cache, backup, temp files; Retina; high-contrast option | §27, AP-04 | 14 | 1 (audio, MIDI, volume, CPU, scaling, backup), later | sv_gui | UI tests | Partial |
| R-28 | Backup and restore; portable collection export | §28, AP-07 | 08, 10 | 1 (database backup), 2 (portable export) | sv_db, sv_export | Backup/restore tests | Partial |
| R-29 | Testing and QA | §29 | 15 | all | tests/ | CI | Partial |
| R-31 | Repository structure and documentation | §31 | 13 | 1 → | repo | Review | Partial |
| R-32 | Initial deliverables | §32 | 00–16 | 0 | docs | PR #1 | Done |

## Requirements added by the owner approvals (30 November 2026)

| ID | Requirement | Source | Design | Phase | Modules | Verification | Status |
|---|---|---|---|---|---|---|---|
| AP-01 | C++20, CMake, pinned dependency versions; separate GUI, engine, DSP, AI, database, search, collections, export | D-01 | 05, 13 | 1 → | all | CMake targets; dependency register | Implemented |
| AP-02 | No licensing, activation, accounts, payments, trials, analytics, telemetry, mandatory cloud, DRM or feature tiers; all features unrestricted | D-02, D-04 | ADR-0007 | all | all | Code review; no network code | Implemented |
| AP-03 | App closely resembles Concept 2 Modular: palette, typography, panel layout, sidebar, controls, waveforms, icons, identity, density | D-03 | 14, ADR-0008 | 1 → | sv_gui | Screenshot baselines plus side-by-side with the mockup; deviations listed for owner | Partial |
| AP-04 | Centralised theme and styling architecture; future themes, accent colours and skins possible, not prioritised | D-03 | ADR-0008 | 1 | sv_gui, design/tokens | No hard-coded colours or fonts outside the theme (lint) | Implemented |
| AP-05a | Named virtual groups, collapsible groups, nested sample folders | D-03 | 10 | 1 (schema and sidebar rendering), 2 (editing) | sv_db, sv_virtual, sv_gui | Schema tests; UI tests | Partial |
| AP-05b | Custom PNG icons for folders and groups; built-in genre and sample-category icons; custom group and folder colours | D-03 | 10, 14 | 1 (schema, built-in icons, rendering), 2 (user import) | sv_db, sv_gui | Icon store tests; screenshots | Partial |
| AP-05c | Design accommodates waveform browsing, search and filtering, AI information, metadata editing, keyboard, MIDI audition, pop-up editor, non-destructive processing, similar sounds, pack creation, ZIP and folder export | D-03 | 14 | 1 → 6 | sv_gui | Screenshots per phase | Partial |
| AP-06 | macOS 13 minimum; Apple Silicon first; Intel where practical; never raised silently | D-05 | ADR-0001 | 1 → | build | CMake deployment target; CI | Implemented |
| AP-07 | Standalone app, local builds, optional DMG; user data outside the bundle and preserved across updates | D-06 | ADR-0007, 08 | 1 (data location, migrations with backup), 7 (DMG) | sv_db, app | Upgrade test: migrate a populated database and check every user table | Partial |
| AP-08 | Branding configurable | D-07 | ADR-0007 | 1 | build, app | Rename test build | Implemented |
| AP-09 | Core libraries tested on Windows from Phase 1; platform code behind abstractions | D-08 | 05 | 1 | sv_platform, CI | Windows CI job | Implemented |
| AP-10 | Workflow priorities: identification, accurate audio classification, fast search, similar sounds, jungle/DnB and UK garage/speed garage classification, breakbeat analysis and slicing, bass pitch detection, MIDI audition, non-destructive editing, virtual variations, groups and folders, custom icons, pack creation, high-quality rendering, hardware sampler export, original file protection | Approvals | 07, 12 | 1–6 | all | Per phase | Planned |
| AP-11 | No upload of samples, filenames or metadata without explicit permission | Approvals | ADR-0007 | all | all | No network code; review | Implemented |
| AP-12 | Paula's Revenge: reuse editor components, remove tracker/sequencer/DAW dependencies, never modify the original repository | Approvals, D-19 | 04 | 1, 3 | sv_analysis, sv_dsp | Provenance headers | Partial |
| AP-13 | Pitch, resampling, stretching, filtering, playback and offline rendering meet engineering quality requirements; DSP-Lab where appropriate | Approvals | 11, 15 | 1 (playback), 3 | sv_engine, sv_dsp, sv_render | Analytic and DSP-Lab tests | Partial |
| AP-14 | Phase-end review package for the independent reviewer | Approvals, P-01 | 12 | every phase | docs | Package present in the PR | Implemented |
| AP-15 | No fabricated results; incomplete work reported as incomplete | Approvals, rule 5 | AGENTS.md | all | all | Review | Implemented |
