# Requirements traceability matrix

Maps each requirement to its source, design, delivery phase, implementing modules and verification. Sources: **§n** = master specification section; **AP-n** = owner approvals of 30 November 2026. Status is changed only with evidence in a phase review package.

Statuses updated at the end of Phase 1 (2026-11-30) and after the second approval set (same day; new rows at the end); what each Partial covers is in [docs/phase-1/README.md](../phase-1/README.md) §13. Status key: **Planned**, **In progress**, **Implemented** (code merged, tests named), **Verified** (exit evidence accepted by the owner), **Done** (Phase 0 documents), **Partial** (part of the requirement delivered; the row says which).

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
| R-11.6 | Adjustable panels and saved workspace layouts | §11, SV-R08 | 14 | 1 (resizable, collapsible, sizes saved), 2 (named layouts, density) | sv_gui | `--layouts` renderings in CI; settings round-trip (manual) | Partial |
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

## Requirements added by the second approval set (30 November 2026)

Owner decisions D-09 to D-20 and confirmations C-01 to C-03. Feature details are in the [feature register](feature-register.md), phases in the [roadmap](roadmap.md), and the review findings in the [engineering issue register](engineering-issues.md).

### Decisions

| ID | Requirement | Source | Design | Phase | Modules | Verification | Status |
|---|---|---|---|---|---|---|---|
| R-D09 | Copy creates an independent virtual sample (own recipe, same original); Move keeps identity; Create linked reference shares identity with a link indicator, edit warning and convert-to-independent; deletion never deletes audio | D-09 | 10 | 2 | sv_virtual | Isolation tests between copies; link tests; INV-01 on delete | Planned |
| R-D10 | Drag-out renders kept until deleted by the user; render store with the listed tools; reuse identical renders by hash; warn before deleting; separate from caches | D-10 | 11 | 3a | sv_render, sv_files | Render-store tests; delete warning; cache separation | Planned |
| R-D11 | Evidence-based stretcher choice (S-5); transparent, percussive, tonal, Classic Akai and repitch modes; separate acceptance for character modes | D-11 | ADR-0004 | 3a (S-5), 3b | sv_dsp | S-5 report; DSP-Lab profiles; listening notes | Planned |
| R-D12 | C3 = MIDI 60 by default, C4 switchable; display never changes stored pitch, roots, maps, recipes, zones or exports; no invented octaves | D-12 | 11 | 1 (display, octave from measured pitch), 3a (keyboard, zones) | sv_library, app | Note-helper tests; octave-from-pitch test; display switch leaves the database unchanged (to add in 3a) | Partial |
| R-D13 | LAION-CLAP versus Microsoft CLAP evaluation with the listed metrics and filename-removed runs; combined evidence; modular inference | D-13 | 07, ADR-0005 | 4 | sv_ml | Comparison report | Planned |
| R-D14 | ~500-sample reference set via rapid review; leak-free, pack-grouped splits; listed evaluations | D-14 | 07 | 4 | sv_ml, app | Split audit (no duplicate or near-duplicate across splits); evaluation report | Planned |
| R-D15 | Optional local learning with controls; licensed material only; nothing uploaded | D-15 | 07 | 4 | sv_ml | Control tests; no network calls | Planned |
| R-D16 | DSP-Lab provisional standards reviewed against measurements; independent references; transparent and character separated; no unsupported hardware claims | D-16 | 15 | 1 → | tests/dsp, DSP-Lab adapter (3a) | `sv_dsp_report`; DSP-Lab profiles from 3a | Partial |
| R-D17 | User-initiated model downloads with checksums; model manager; manual install; no automatic updates; usable without models; manual labels preserved | D-17 | ADR-0005 | 4 | sv_ml, app | Checksum and offline tests; upgrade keeps user labels | Planned |
| R-D18 | Local project tempo system (original, detected, manual, project; half and double time; synced loops; repitch; stretch; metronome; reference sync); no Ableton Link | D-18 | 11 | 3a | sv_engine | Timing tests | Planned |
| R-D19 | Reuse Paula's Revenge components after review, with full provenance; strip tracker, sequencer and DAW dependencies; source repositories read-only | D-19, C-01 | 04 | 1 (pitch), 3a, 3b | sv_analysis, sv_dsp | Provenance headers (repository, file, commit, changes, reason, tests); ported tests | Partial |
| R-C02 | No commercial packs in the repository; no unauthorised training; no uploads without approval | C-02 | ADR-0007 | all | repo, sv_ml | Ignore rules; repository audit (§19, 30 Nov: no audio except generated test tones, no databases, no personal paths, no credentials) | Implemented |
| R-C03 | No telemetry, no mandatory cloud, no background network by default; user-initiated model downloads; works offline | C-03 | ADR-0007 | all | all | No networking code linked (`JUCE_WEB_BROWSER=0`, `JUCE_USE_CURL=0`); dependency review | Implemented |

### Approved additional features

| ID | Feature | Phase | Status | Verification |
|---|---|---|---|---|
| R-F01 | Rapid AI classification review | 4 | Planned | Feature register F-01 |
| R-F02 | Quick-tag keyboard shortcuts | 2, 4 | Planned | F-02 |
| R-F03 | Sample lineage | 3b, 6 | Planned | F-03 |
| R-F04 | Global command palette | 2 | Planned | F-04 |
| R-F05 | Sample usage tracking | 2, 3a, 6 | Planned | F-05 |
| R-F06 | Undo journal | 2, 3a | Planned | F-06 |
| R-F10 | Vintage sampler processing | 3b | Planned | F-10 |
| R-F11 | Classic Akai time stretching | 3b | Planned | F-11 |
| R-F12 | Automatic breakbeat slicing | 3b, 4 | Planned | F-12 |
| R-F13 | REX2 import | 3b | Planned | F-13 |
| R-F14 | Spectrum-coloured waveforms | 3a | Planned | F-14 |
| R-F15 | External hardware resampling | 8 | Planned | F-15 |
| R-F20 | Hardware sampler kit builder | 6 | Planned | F-20 |
| R-F21 | Sample pack quality assurance | 6 | Planned | F-21 |
| R-F22 | Sample pack preview renders | 6 | Planned | F-22 |
| R-F23 | Sample source and licence metadata | 2 | Planned | F-23 |
| R-F31 | Audition against a reference track | 5 | Planned | F-31 |
| R-F32 | Duplicate-aware searching | 2, 5 | Partial (hashes stored; Duplicates item lists identical files) | F-32 |
| R-F40 | Command-line tools | 1 → 4 | Partial (Phase 1 commands) | F-40 |
| R-F41 | Read-only safe mode | 2 | Planned | F-41 |
| R-F42 | Restorable library snapshots | 2 | Planned | F-42 |
| R-F43 | Finder tag synchronisation (off by default) | 8 | Planned | F-43 |
| R-F30 | Search by humming or tapping | Deferred | Not scheduled | Kept in the register |

### Independent review findings

| ID | Requirement | Phase | Verification | Status |
|---|---|---|---|---|
| R-SV01 | Runs on macOS 13 | 1 (static), 7 (runtime, D-22) | Availability errors; `check_macos_compat.sh` in CI | Partial (runtime deferred to Phase 7) |
| R-SV02 | Malformed files cannot crash the scan or damage the database or collections | 1 (limits, tests), 2 (helper process) | `[malformed]`, `[crash]` tests | Partial |
| R-SV03 | Scans, cancels and backups never block the interface for unacceptable periods | 1 (short transactions, test), 2 (asynchronous edits) | `[contention]` test; health and engineering report from the reference Mac | Partial |
| R-SV04 | Pitch validated on realistic material with octave, pitch-class, confidence and false-tonal figures | 1 (characterisation), 4 (thresholds, pYIN) | `sv_dsp_report` pitch table | Partial |
| R-SV05 | Resampler validated across ratios and properties | 1, 3a (transients) | `sv_dsp_report` DSP-R05 rows | Partial |
| R-SV06 | Audio thread never allocates, frees, locks, blocks or does I/O | 1 (Linux hooks, tests), 3a (TSan, macOS trace) | `[rt]` tests | Partial |
| R-SV07 | Sample packs identified from context, uncertain ones kept as suggestions | 2 | Pack-layout fixtures | Planned |
| R-SV08 | Resizable and collapsible panels, saved layouts, density | 1, 2 | See R-11.6 | Partial |
| R-SV09 | Drag-and-drop tested in real DAWs, copy versus reference recorded | 1 (owner, originals), 3a, 6 | Testing guide matrix | Planned |
| R-SV10 | Scan, CPU, memory, UI, search and audition measured on the reference Mac | 1 | Health and engineering report from the owner's Mac | Partial (measured on 1 December 2026: AR A-01 to A-05; not repeated since with database 14) |
| R-SV11 | No non-destructive operation changes source content, times or extended attributes | 1 → | INV-01 with extended attributes and audition | Partial (extends each phase) |
| R-SV12 | Loudness convention documented and recorded; short sounds report unavailable | 1 | `[scan]` test; engineering issue register; inspector rows (D-23) | Implemented |
| R-SV13 | Complete tracks and DJ mixes are not classified as instrument samples; library purpose; music left out of sample searches; the user's type wins; content type per Q3; upgraded libraries lose outdated classifications | 1 | `[content]` and `[upgrade]` tests from a database made by `85407a4`; reproduction tools | Implemented; passed for owner acceptance (`c7b7b5f7`); independent review outstanding |
| R-SV14 | Precise decode failure reasons, with the decoders tried; Core Audio fallback; long recordings analysed; stale failures retried; Retry All Failed | 1, 2 (helper process) | `[probe]` and `[upgrade]` tests, including macOS Core Audio | Implemented; **passed for owner acceptance** (1 December 2026: the six remaining files also fail in other applications; no SONIC-VAULT defect demonstrated) |
| R-SV15 | Resizable Library Health window with sections, search, details, reveal, retry, privacy-safe export | 1 | Evidence self-test privacy check; review screenshots | Implemented (owner review outstanding) |
| R-SV16 | Clipping as same-polarity plateaus with density, % affected, longest plateau, per channel (Q1); DC per channel with provisional thresholds (Q2); per-stage states; no automatic repair | 1 | `[clipping]`, `[dc]` and `[upgrade]` tests; DSP-R16-1 to -10, DSP-DC-1 to -5 | Implemented (owner verification outstanding) |
| R-SV17 | Full names readable; configurable columns; waveform sizing; rack waveform by default (D-25); Type field (D-26); no overlapping text; accurate pitch explanations | 1, 2 | `[layout]` test; renderings for visual review | Partial (baselines await review; Phase 2: column order and width, layouts, density) |
| R-SV18 | Audition latency instrumented by stage, format, length and storage; asynchronous, bounded, cancellable loading; underruns fade down and recover, and are counted (Q4) | 1, 3a (disk streaming) | `[engine]` and `[rt]` tests; report from the owner's Mac | Provisionally improved (8 auditions measured) |
| R-SV19 | Safe library management: rename, rescan, pause/resume, cancel, reveal, relocate, disable, remove (never deleting audio; protecting collections and recipes; no overlaps; confirmations) | 1, 2 (per-library pause) | `[manage]` test | Implemented (owner review outstanding) |
| R-SV20 | An unknown duration is never shown as zero | 1 | `[upgrade]` test (browse row reports -1) | Implemented (owner re-test outstanding) |
| R-SV21 | Search benchmarks verify results against deterministic expected counts; a wrong count fails | 1 | `[benchmark]` test; self-test `--with-100k` | Met on the reference Mac (round 5), subject to independent review |
| R-SV22 | Per-stage algorithm versions; only changed stages redone; metadata-only reclassification; interrupted and cancelled migrations resume; user data preserved; every released schema upgrades; failed upgrades roll back; newer schemas refused unchanged | 1 | `[upgrade]` and `[migration]` tests from fixtures of schemas 2, 3, 4 and 5; packaged-app check | Implemented; owner re-test of round 4 completed; independent review outstanding |
| R-SV24 | Every manually editable classification field has three states (automatic, set by you, none set by you) with distinct provenance and explicit Clear, Reset, Undo and Redo; "none" persists through restart, rescans, re-analysis, migration, backup and restore; batches follow the same rules | 1 | `[edits]`, `[persistence]`, `[migration]` tests; evidence self-test | Implemented; passed for owner acceptance (`c7b7b5f7`); independent review outstanding |
| R-SV25 | Scans never trigger themselves; each scan has a recorded reason, lifecycle and outcome (completed, cancelled, failed, offline, interrupted) | 1 | `[watch]`, `[lifecycle]` tests; interaction self-test (one record per scan) | Implemented; passed for owner acceptance (`c7b7b5f7`); independent review outstanding |
| R-SV26 | No message-thread interval over 83 ms while scanning, with every interval kept and long ones attributed; interface writes never wait for the scanner beyond one short transaction | 1 | `[responsiveness]`, `[contention]` tests; interaction stress self-test | Met on the reference Mac for the owner's session of `c7b7b5f7` (0 over 83 ms), accepted by the reviewer for that session; independent review outstanding |
| R-SV27 | End-to-end and analysis-stage throughput reported separately and summed over libraries; no rate for zero-file scans; CPU and memory labelled whole-app | 1 | `[scan]` timing test; lifecycle test | Implemented (owner report outstanding) |
| R-SV28 | Complete music shown as music, never given instrument categories, left out of sample searches by default; the reference purpose is evidence, not an override; unidentified content is not shown as a track | 1 | `[content]` tests (22-case collection, scanned search) | Implemented; passed for owner acceptance (`c7b7b5f7`); independent review outstanding |
| R-SV29 | Quality warnings can be acknowledged without changing measurements or audio; history kept with method version and source fingerprint; needs review when the file or finding changes (D-27) | 1 | `[edits]` acknowledgement test | Implemented; passed for owner acceptance (`c7b7b5f7`); independent review outstanding |
| R-SV30 | Manual notes and keys are never reported as missing; pitch detection, key detection and manual values are kept apart | 1 | `[edits]` pitch warning test; evidence self-test | Implemented; passed for owner acceptance (`c7b7b5f7`); independent review outstanding |
| R-SV31 | Third-party DSP libraries are used thread-safely; ThreadSanitizer reports are corrected, never suppressed | 1 | `[threads]` parallel-versus-serial loudness test under TSan; DSP report | Implemented (independent review outstanding) |
| R-SV32 | Waveforms show the audio accurately: signed per-channel min/max, resolution for the display width (Retina), stereo per channel, transients, asymmetry, silence and decay kept, no smoothing, levels of detail, on demand with bounded caches and version invalidation | 1, 3a (zoom, editor views) | `[waveform]` tests against PCM for nine signal types; before-and-after renderings | Implemented; **style approved (D-28, closeout)**; baselines replaced once the owner confirms the renderings |
| R-SV33 | Automatic category and content type agree; loop is never decided by length alone; uncertainty shown; your values (set or cleared) kept | 1, 4 (audio loop detection) | `[content]`, `[parser]` and scanned tests | Implemented (owner check outstanding) |
| R-SV34 | Pitch class, octave, absolute root, key, measured frequency, name evidence and your values kept apart; no octave without evidence; "Fm" is a key | 1 | `[pitch]` tests (16-case table, Fm/FM, scanned, upgrade) | Implemented (owner check outstanding) |
| R-SV35 | Every long foreground interface interval outside scanning is attributed (CPU, disk paging, input, system events and states) and reported apart from the scanning test | 1 | `[ui]` stall test; interaction self-test | Instrumented; cause open pending the owner's report |
| R-SV36 | One authoritative audition metric with stated boundaries; every span reported for the same events | 1 | Interaction self-test; report | Implemented |
| R-SV37 | Paint never reads the disk or decodes for waveforms; lookups, hits, misses, disk reads, generations and evictions counted | 1 | `[waveform][threads]` service tests; interaction self-test (0 on the interface thread) | Implemented |
| R-SV38 | Storage reported as internal, external, network or unknown from the system's own description; unknown never shown as internal; every reachable library's volume identified from its own folder (round 10); APFS volumes compared by physical disk, an external startup disk external (final release); each audition attributed to the volume holding its file, every request counted and the session period stated (closeout) | 1 | `[storage]` tests (rules, evidence, real volume, startup disk and Data volume on macOS, APFS disk image; refresh per library; schema 6 upgrade); "An audition is attributed to the volume holding its file…" (Linux second file system) and its macOS exFAT disk-image variant; interaction self-test check | Classification **passed on the reference Mac (closeout)**; audition attribution corrected, subject to independent review |
| R-MENU | Field actions (Clear, Reset, Undo, Redo) discoverable through a visible control as well as right-click (was R-SV39 until the final corrective release) | 1 | Renderings; `[edits]` tests | Implemented (owner check outstanding) |
| R-SV39 | The drawn waveform contains every sample of each column exactly and reaches beyond only within the finest block at its edges; non-finite samples never drawn as numbers | 1 | `[waveform][precision]` tests against the PCM; reproduction against `cd65325d` | Implemented (independent review outstanding) |
| R-SV40 | Nothing in the waveform cache (damaged, truncated, altered, foreign or hostile entries; a damaged file) crashes the app or is drawn; it is made again | 1 | `[waveform][cache]` tests (truncation, byte changes, random data, hostile headers, damaged file, read errors), under ASan and UBSan on CI | Implemented (independent review outstanding) |
| R-SV41 | Root note octaves only from explicit evidence or measurement; explicit evidence recorded and first; octave conventions recognised; every disagreement detected and described | 1 | `[pitch]` tests (SV-R34, SV-R41) | Implemented (owner check outstanding) |
| R-SV42 | Every visible audio file in a library is found at every depth, on any volume, through folder links and Finder aliases, and by content when it has no extension; every folder that cannot be read and every file left out is reported with its reason; a folder error never stops the walk; nothing not checked is marked missing; **a file found through a Finder alias is opened, auditioned, drawn, dragged and revealed by its real path, and is reported as unavailable (never missing) while its target's drive is away (SV-R44, D-30)** | 1 | `[discovery]` tests (multi-depth, injected errors, permissions, scan integration, exFAT disk image and aliases on macOS, open files); `sv_r42_discovery_repro.py` against `8a1adc45b0ef`; `[aliases]` tests (resolver, audition loader, waveform service, Reveal and drag paths, moved and renamed targets, unavailable and broken targets, deleted aliases, loops and duplicates, no I/O in transactions; disk images ejected, attached and remounted on macOS); migration 0008 tests in `[upgrade][migration]` | Implemented; SV-R42 closed for owner acceptance (the owner's folder holds only three audio files). SV-R44 **corrected** (migration 0008, ADR-0010), subject to the owner's check (testing guide §20) and independent review |
| R-SV43 | One search over every library on every drive, from a permanent All Samples entry and a visible scope selector (All libraries / This library / This folder), with the same filters, music rule, sorting, audition and editing; individual library search kept | 1 | `[search][scope]` test; renderings | Implemented (owner check outstanding) |
