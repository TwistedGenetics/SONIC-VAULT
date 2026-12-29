# Additional feature register

The additional features the owner approved on 30 November 2026 (D-20), with the deferred and out-of-scope items kept for the record. Proposed originally in [Phase 0 doc 03](../phase-0/03-recommended-additional-features.md); the owner's approval text is the requirement. Phase allocation follows the [roadmap](roadmap.md); requirement IDs (R-F…) are the rows in the [traceability matrix](requirements-traceability.md).

Status key: **Planned** (scheduled, no code), **Partial** (some of it exists; the entry says what), **Implemented** (code and named tests on the branch), **Verified** (evidence accepted by the owner or reviewer). No feature is Verified.

## Phase allocation at a glance

| Feature | Title | Phase | Status |
|---|---|---|---|
**The Status column below was not kept up to date. The state as checked in the code on 28 December 2026 is in [feature-status.md](feature-status.md).**

| F-01 | Rapid AI classification review | 4 | Planned |
| F-02 | Quick-tag keyboard shortcuts | 2 (approval keys for AI suggestions in 4) | Planned |
| F-03 | Sample lineage | 3b (packs and exports added in 6) | Planned |
| F-04 | Global command palette | 2 | Planned |
| F-05 | Sample usage tracking | 2 (audition, collections, drag-out), 3a (variations), 6 (packs, exports) | Planned |
| F-06 | Undo journal | 2 (recipes added in 3a) | Planned |
| F-10 | Vintage sampler processing | 3b | Planned |
| F-11 | Classic Akai time stretching | 3b | Built, awaiting review (D-68) |
| F-12 | Automatic breakbeat slicing | 3b (drum-hit confidence improved in 4) | Planned |
| F-13 | REX2 import | 3b | Planned |
| F-14 | Spectrum-coloured waveforms | 3a | Planned |
| F-15 | External hardware resampling | 8 | Planned |
| F-20 | Hardware sampler kit builder | 6 | Planned |
| F-21 | Sample pack quality assurance | 6 | Planned |
| F-22 | Sample pack preview renders | 6 | Planned |
| F-23 | Sample source and licence metadata | 2 | Planned |
| F-31 | Audition against a reference track | 5 (tempo system from 3a) | Planned |
| F-32 | Duplicate-aware searching | 2 (exact and audio-identical), 5 (near-duplicates) | Partial |
| F-40 | Command-line tools | 1 → 4 (grows each phase) | Partial |
| F-41 | Read-only safe mode | 2 | Planned |
| F-42 | Restorable library snapshots | 2 | Planned |
| F-43 | Finder tag synchronisation | 8 | Planned |
| F-30 | Search by humming or tapping | Deferred | Not scheduled |

Not in scope: hosting third-party AU/VST plug-ins, and cloud database synchronisation.

---

## F-01 Rapid AI classification review

| Field | Content |
|---|---|
| Requirement ID | R-F01 (with R-7 review queue, D-14) |
| Description | Keyboard-driven review of uncertain classifications: automatic audition, suggested categories, confidence, accept, reject and correct, skip, lock, automatic progression. Also the tool for building the ~500-sample reference set (D-14). |
| Phase | 4 |
| Dependencies | AI suggestions and calibrated confidence (D-13), review queue (R-7), audition engine (Phase 1), undo journal (F-06), quick-tag keys (F-02) |
| Status | Planned. Phase 1 has the Review tab, which lists samples with conflicting or weak evidence. |
| Source components | `sv_ml`, `sv_db` (assertions, labels), `app/gui` review view (mockup `screen-analysis`) |
| Acceptance criteria | Every action reachable from the keyboard; the next sample plays within the audition latency target; each decision is stored as a user assertion that rescans and model upgrades never overwrite; the reviewer can process the D-14 set without the mouse. |
| Planned tests | UI tests for each key; persistence of accept, reject, correct and lock across a rescan and a model change; timing of review throughput on the reference set. |
| Known limitations | Suggestions are only as good as D-13's models; Phase 4 evaluation decides the thresholds. |
| Validation evidence | None yet. |

## F-02 Quick-tag keyboard shortcuts

| Field | Content |
|---|---|
| Requirement ID | R-F02 |
| Description | Configurable keys for rating, favourite, genre, category, tags, collection assignment, and approving or rejecting a classification, usable while arrow-key auditioning. |
| Phase | 2 (approval and rejection of AI suggestions extended in 4) |
| Dependencies | Collections (Phase 2), undo journal (F-06), asynchronous edit queue (SV-R03) |
| Status | Planned. Phase 1 has arrow keys and Space for audition only. |
| Source components | `app/gui` key handling, shortcut preferences, `sv_library` edits |
| Acceptance criteria | Every listed action has a default key and can be reassigned; conflicts are refused with a message; each keypress is one undoable edit; auditioning continues while tagging. |
| Planned tests | Key map round-trip; conflict detection; each action changes exactly the intended field; undo restores it. |
| Known limitations | None known. |
| Validation evidence | None yet. |

## F-03 Sample lineage

| Field | Content |
|---|---|
| Requirement ID | R-F03 |
| Description | A view of the relationships between original audio, virtual samples, independent and linked variations, recipes, renders, collections, packs and exports, with navigation between them. |
| Phase | 3b (packs and exports added in 6) |
| Dependencies | Virtual samples and D-09 copy, move and link (Phase 2), recipes and render store (Phase 3a, D-10) |
| Status | Planned |
| Source components | `sv_virtual`, `sv_recipe`, `sv_render`, inspector panel |
| Acceptance criteria | From any node the user reaches every related node in one click; linked variations are marked as linked; the graph is built from the database, never inferred from names. |
| Planned tests | Graph built for the seven-Reese-variations scenario; link, copy and move reflected correctly. |
| Known limitations | Usage inside a DAW is not visible (F-05 rule). |
| Validation evidence | None yet. |

## F-04 Global command palette

| Field | Content |
|---|---|
| Requirement ID | R-F04 |
| Description | Searchable command palette (Command-K) covering navigation, search, filters, editing, collection management and export. |
| Phase | 2 |
| Dependencies | A command registry shared with menus and shortcuts (F-02) |
| Status | Planned |
| Source components | `app/gui` command registry and palette |
| Acceptance criteria | Every menu command is in the palette; fuzzy matching; recent commands first; opens and runs within one frame on the reference Mac. |
| Planned tests | Registry completeness test (every menu item registered); matching tests. |
| Known limitations | None known. |
| Validation evidence | None yet. |

## F-05 Sample usage tracking

| Field | Content |
|---|---|
| Requirement ID | R-F05 |
| Description | Local record of auditioning, collection assignments, pack inclusion, exports, drag-outs and variation creation, with privacy controls and clearing. Never claims to know what happens inside a DAW. |
| Phase | 2 (audition, collections, drag-out), 3a (variations), 6 (packs, exports) |
| Dependencies | Collections, export (Phase 2), pack builder (Phase 6) |
| Status | Planned |
| Source components | `sv_db` usage events table, `sv_library` |
| Acceptance criteria | Events recorded locally only; a preference turns recording off; "clear usage history" removes all of it; no event is written for actions that did not happen in SONIC-VAULT. |
| Planned tests | Event per action; off switch; clearing; no network code (dependency review). |
| Known limitations | Drag-out records that a drag happened, not whether the DAW kept the file. |
| Validation evidence | None yet. |

## F-06 Undo journal

| Field | Content |
|---|---|
| Requirement ID | R-F06 |
| Description | Persistent undo history for bulk tagging and classification, metadata edits, collection changes, virtual sample operations and recipe changes, with previews of large reversions; physical deletion is never shown as reversible unless it is. |
| Phase | 2 (recipe changes added in 3a) |
| Dependencies | Asynchronous edit queue (SV-R03), snapshots (F-42) for very large operations |
| Status | Planned |
| Source components | `sv_db` journal tables, `sv_library` edit layer |
| Acceptance criteria | Every edit is journalled in the same transaction as the change; undo and redo survive restart; reverting 10,000 edits shows a preview and runs as one transaction. |
| Planned tests | Undo/redo of each edit type; crash between edit and journal (must not happen: same transaction); large bulk revert timing. |
| Known limitations | File operations through `sv_files` are reversible only where the file still exists (Bin). |
| Validation evidence | None yet. |

## F-10 Vintage sampler processing

| Field | Content |
|---|---|
| Requirement ID | R-F10 |
| Description | Non-destructive processing inspired by the Akai S950, S1000, E-mu SP-1200, MPC60 and Amiga: rate and bit-depth reduction, quantisation, reconstruction and anti-aliasing filter character, output filtering, pitch-dependent behaviour, noise, distortion, gain. Stored in the recipe. Called hardware-inspired unless measurements of real hardware support a stronger claim. |
| Phase | 3b |
| Dependencies | Recipe and renderer (3a), DSP-Lab validation (D-16), Paula's Revenge reuse review (D-19) |
| Status | Planned |
| Source components | `sv_dsp` character stages; candidates: EraCrush DSP and Paula's Revenge Akai output filter models (copied with provenance) |
| Acceptance criteria | Documented characteristics per mode; deterministic renders (hash-stable); DSP-Lab profile with character-mode targets separate from transparent targets; no claim of hardware accuracy without reference measurements. |
| Planned tests | Analytic tests (quantisation levels, rate reduction images where intended, filter responses against the documented curves); determinism; recipe round-trip. |
| Known limitations | No reference recordings of the original hardware exist in the project yet. |
| Validation evidence | None yet. |

## F-11 Classic Akai time stretching

| Field | Content |
|---|---|
| Requirement ID | R-F11 (with D-11) |
| Description | Validated cyclic time-stretch modes (CLASSIC, AKAIZER) for early jungle, with stretch amount, cycle length, mode, character, output duration and audition; separate from transparent stretching. |
| Phase | 3b |
| Dependencies | D-11 evaluation (S-5), renderer (3a), Paula's Revenge implementation and its golden tests (D-19) |
| Status | Planned |
| Source components | `sv_dsp` stretch stage, ported from Paula's Revenge with provenance |
| Acceptance criteria | Output duration exact to the sample; character acceptance criteria separate from transparent ones (artefacts expected); Paula's Revenge golden outputs reproduced. |
| Planned tests | Golden-file comparison with Paula's Revenge; duration accuracy; determinism. |
| Known limitations | Character modes are not judged by transparency metrics. |
| Validation evidence | None yet. |

## F-12 Automatic breakbeat slicing

| Field | Content |
|---|---|
| Requirement ID | R-F12 |
| Description | Transient markers with sensitivity, manual editing, minimum length, merge and split, per-slice audition, MIDI-triggered slices, suggested drum classes with confidence, automatic virtual slices that reference the original break, and harvesting hits from several breaks. |
| Phase | 3b (drum-hit classification improved with Phase 4 models) |
| Dependencies | Virtual samples (Phase 2), editor and MIDI playback (3a), Choppage detector and classifier review (D-19) |
| Status | Planned |
| Source components | `sv_analysis` onset detection (SuperFlux-style, from Choppage), `sv_virtual` |
| Acceptance criteria | Onset F-measure on an annotated break set agreed under D-16; slices are recipes on the original (no audio duplicated); classification shows confidence and never overrides a user label. |
| Planned tests | Annotated onset fixtures; slice-to-recipe round-trip; INV-01 on slicing. |
| Known limitations | Needs an annotated break set (part of D-14). |
| Validation evidence | None yet. |

## F-13 REX2 import

| Field | Content |
|---|---|
| Requirement ID | R-F13 |
| Description | Import REX and REX2 files keeping slice markers, tempo, audio, loop and other metadata, using an existing decoder only after its licence and reliability are confirmed. |
| Phase | 3b |
| Dependencies | Slicing model (F-12); licence confirmation of the decoder Paula's Revenge vendors (recorded as "public domain" in Phase 0, to be verified) |
| Status | Planned |
| Source components | `sv_audio_io` REX reader |
| Acceptance criteria | Verified against a set of representative REX/REX2 files the owner owns (not committed); compatibility claimed only for what was verified. |
| Planned tests | Slice positions and tempo compared with values read in Propellerhead's own tools; malformed-file corpus (SV-R02). |
| Known limitations | The format is proprietary; full compatibility is not claimed until verified. |
| Validation evidence | None yet. |

## F-14 Spectrum-coloured waveforms

| Field | Content |
|---|---|
| Requirement ID | R-F14 |
| Description | Waveform colouring modes: standard, spectrum-coloured, category-coloured, user colour, monochrome; shapes readable without colour; from cached analysis. |
| Phase | 3a (with the editor's spectral views) |
| Dependencies | Per-column spectral centroid in the peaks cache (peaks format version 2) |
| Status | Planned |
| Source components | `sv_audio_io` peaks, `app/gui` waveform drawing, theme tokens |
| Acceptance criteria | No added render time per frame beyond S-1's budget; colour maps defined in the theme; monochrome mode passes the colour-independence review. |
| Planned tests | Peaks v2 cache migration; screenshot per mode (with owner-approved baselines). |
| Known limitations | Rebuilding the peaks cache for existing libraries takes one background pass. |
| Validation evidence | None yet. |

## F-15 External hardware resampling

| Field | Content |
|---|---|
| Requirement ID | R-F15 |
| Description | Send a sample through external hardware and capture the result: I/O selection, routing, levels, metering, clip warnings, latency measurement and compensation, automatic and manual recording, pre- and post-roll, silence trim, comparison and A/B; feedback prevention and safe starting levels. The capture becomes a new managed source linked to the original; the original is never overwritten. |
| Phase | 8 (advanced integrations) |
| Dependencies | Renderer, audio I/O, render store (D-10), lineage (F-03) |
| Status | Planned |
| Source components | `sv_engine` capture path, `sv_files` (new managed sources), app |
| Acceptance criteria | Loopback latency measured and compensated to within one sample on the reference interface; no output above the safe level on first use; captures carry provenance. |
| Planned tests | Loopback cable test; feedback guard; provenance records. |
| Known limitations | Hardware results are not reproducible from parameters, by nature. |
| Validation evidence | None yet. |

## F-20 Hardware sampler kit builder

| Field | Content |
|---|---|
| Requirement ID | R-F20 |
| Description | Kit and multisample creation for MPC Live 3 and other MPCs, Dirtywave M8, Polyend Tracker, Ableton Push 3, Roland P-6 and other samplers: pads, assignments, MIDI notes, root notes, zones, velocity layers, round robins, naming, kit audition, processing, device-specific validation. Formats investigated: MPC XPM, SFZ, Decent Sampler and other documented formats. |
| Phase | 6 |
| Dependencies | Renderer (3a), export engine (2 and 6), F-21 QA |
| Status | Planned |
| Source components | `sv_export` profiles per device |
| Acceptance criteria | Each profile cites its documentation; each exported kit loads on the real device or in the vendor's software (owner test); no format detail is invented: undocumented fields are left out or researched first. |
| Planned tests | Export validation per profile; round-trip where a reader exists; device tests by the owner. |
| Known limitations | Proprietary formats may only be partly documented. |
| Validation evidence | None yet. |

## F-21 Sample pack quality assurance

| Field | Content |
|---|---|
| Requirement ID | R-F21 |
| Description | Pre-export inspection: missing samples, clipping, true peak, DC, silence, wrong root or tempo metadata, unexpected lengths, duplicates, naming conflicts, mixed rates, bit depths and channel formats, problem loops; warnings and suggested fixes, never automatic changes. |
| Phase | 6 |
| Dependencies | Measurements (Phase 1), duplicate detection (F-32), pack builder |
| Status | Planned. Phase 1 already measures clipping, true peak, DC and silence per sample. |
| Source components | `sv_export` QA, `sv_analysis` |
| Acceptance criteria | Every seeded defect in a test pack is reported, with no false reports on a clean pack. |
| Planned tests | Seeded-defect pack. |
| Known limitations | "Problem loops" needs a definition agreed with the owner (seam discontinuity, length not a whole number of beats). |
| Validation evidence | None yet. |

## F-22 Sample pack preview renders

| Field | Content |
|---|---|
| Requirement ID | R-F22 |
| Description | Optional demo renders (per sample, per category, whole pack, kits, bass, loops) with configurable order, duration, gaps, pitch, tempo, loudness matching, fades, grouping and format; never alters pack files; loudness matching only in previews unless chosen for export. |
| Phase | 6 |
| Dependencies | Renderer, tempo system (D-18), pack builder |
| Status | Planned |
| Source components | `sv_render`, `sv_export` |
| Acceptance criteria | Pack files byte-identical before and after rendering previews; loudness matching within ±0.5 LU of target. |
| Planned tests | Hash check of pack files; loudness of each preview segment. |
| Known limitations | None known. |
| Validation evidence | None yet. |

## F-23 Sample source and licence metadata

| Field | Content |
|---|---|
| Requirement ID | R-F23 |
| Description | Record origin, original pack, manufacturer, sound designer, copyright, licence type and reference, ownership, redistribution restrictions and notes; warn when a pack contains material with unknown or restricted rights. |
| Phase | 2 |
| Dependencies | Pack identification (SV-R07) |
| Status | Planned |
| Source components | `sv_db` (sources and licences tables), inspector |
| Acceptance criteria | Values entered once per pack apply to its samples; export warns on unknown or restricted rights. |
| Planned tests | Inheritance from pack to sample; warning on export. |
| Known limitations | Rights are what the user records; the app cannot verify them. |
| Validation evidence | None yet. |

## F-31 Audition against a reference track

| Field | Content |
|---|---|
| Requirement ID | R-F31 |
| Description | Audition samples with an imported reference track, loop or unfinished production, with separate volumes, tempos, position, loop region, sample pitch and timing, solo and mute, synchronised where appropriate. |
| Phase | 5 |
| Dependencies | Project tempo system (D-18, Phase 3a), stretch and repitch (D-11), audio engine mixing |
| Status | Planned |
| Source components | `sv_engine` (second voice bus), app |
| Acceptance criteria | Sample triggered on the reference's beat grid within one block; tempo-synced loops stay in time over 32 bars. |
| Planned tests | Timing tests with click tracks; RT-safety tests for the added bus. |
| Known limitations | The reference track's tempo map is user-set or detected; detection accuracy is a Phase 4 measure. |
| Validation evidence | None yet. |

## F-32 Duplicate-aware searching

| Field | Content |
|---|---|
| Requirement ID | R-F32 (with R-21) |
| Description | Group exact and audio-identical duplicates in results: expand, compare locations and metadata, choose a preferred source, audition, hide, show counts. Near-duplicates clearly separated from confirmed duplicates. Never deletes source files. |
| Phase | 2 (exact and audio-identical), 5 (near-duplicates from embeddings) |
| Dependencies | Content and audio hashes (Phase 1), similarity index (Phase 5) |
| Status | Partial: both hashes are stored for every file and the Duplicates sidebar item lists byte-identical files. On the integration branch (D-51, Stream E): the inspector's Similar tab shows Identical file, Same audio and Near duplicate (experimental; precision on generated tonal one-shots 0.238, owner question Q50) with pair decisions. Grouping in results is not built. |
| Source components | `sv_search`, `sv_library` |
| Acceptance criteria | Groups computed from hashes only; near duplicates labelled "Near duplicate" (wording settled by D-43: "Identical file", "Same audio", "Near duplicate") with their score; no delete action offered for sources. |
| Planned tests | Duplicate fixtures (identical bytes, same audio with different metadata, re-encoded). |
| Known limitations | Audio-identical depends on the decoder for lossy formats (E-03). |
| Validation evidence | Phase 1: hash tests on the branch (implementation-generated). |

## F-40 Command-line tools

| Field | Content |
|---|---|
| Requirement ID | R-F40 |
| Description | `svault` for registration, scanning, analysis, integrity, search, metadata, backup, restore, benchmarks, recipe rendering, sample and collection export and DSP-Lab integration, with the same original-file protection as the app. |
| Phase | 1 (current commands) → 2 (restore, sample and collection export) → 3a (render, DSP-Lab adapter) → 4 (analysis and models) |
| Dependencies | The libraries the commands call |
| Status | Partial: `add-library`, `libraries`, `scan`, `query`, `info`, `health`, `integrity`, `backup`, `bench-search`, `bench-scan` and synthetic-data commands exist. |
| Source components | `tools/svault` |
| Acceptance criteria | Every command uses the libraries, never its own file access; INV-01 holds for every command. |
| Planned tests | CLI integration tests per command; INV-01 fixture per command. |
| Known limitations | No restore command yet (backups restore by copying the file while the app is closed). |
| Validation evidence | Phase 1 commands run in CI (benchmarks and screenshots use them); implementation-generated. |

## F-41 Read-only safe mode

| Field | Content |
|---|---|
| Requirement ID | R-F41 |
| Description | Opens the database read-only and disables file operations, metadata changes, model updates and Finder tag sync; browsing and audition still work; temporary data kept separately; clearly shown. |
| Phase | 2 |
| Dependencies | Read-only database open (exists), separate cache location (exists) |
| Status | Planned. The app's performance check already opens a read-only connection. |
| Source components | `app`, `sv_db`, every write path |
| Acceptance criteria | In safe mode no write reaches the library database or any source file (checked by hashing both); a banner shows the mode. |
| Planned tests | Every edit path refused in safe mode; database and INV-01 hashes unchanged after a session. |
| Known limitations | None known. |
| Validation evidence | None yet. |

## F-42 Restorable library snapshots

| Field | Content |
|---|---|
| Requirement ID | R-F42 |
| Description | Named snapshots of metadata, collections and editing recipes before bulk reclassification, model changes, migrations, large edits, major collection changes and bulk recipe changes; descriptions, dates, comparison, restore, integrity checks, management. Clearly labelled as metadata snapshots, distinct from backups that contain audio; restoring never touches audio. |
| Phase | 2 |
| Dependencies | Online backup (Phase 1), undo journal (F-06) |
| Status | Planned. Phase 1 takes an automatic backup before every schema upgrade. |
| Source components | `sv_db` |
| Acceptance criteria | Snapshot and restore round-trip every user table; integrity check before restore; source files untouched. |
| Planned tests | Round-trip of every user table; corrupted snapshot refused; INV-01. |
| Known limitations | Snapshots grow with the database; management shows their size. |
| Validation evidence | None yet. |

## F-43 Finder tag synchronisation

| Field | Content |
|---|---|
| Requirement ID | R-F43 |
| Description | Optional, off by default: sync genre, category, rating, favourite, colour labels and tags with Finder tags, with global, per-library and per-folder switches, preview, confirmation, conflict detection, preservation of existing tags, one-way or controlled two-way sync, restoration, error reporting and an activity log. Never in safe mode; never during ordinary scanning without explicit permission. A narrowly defined exception to the source-file policy. |
| Phase | 8 (advanced integrations) |
| Dependencies | `sv_files` as the only writer, F-41 safe mode, undo journal |
| Status | Planned |
| Source components | `sv_files` (Finder tag writer), `sv_platform` |
| Acceptance criteria | Audio hashes identical after sync; only the tag attribute changes; unrelated Finder metadata untouched; every write previewed and confirmed. |
| Planned tests | Separate Finder-tag test suite (SV-R11): hash and extended-attribute comparison before and after, conflict cases, restore. |
| Known limitations | Other apps may rewrite Finder tags; conflicts are reported, not resolved silently. |
| Validation evidence | None yet. |

## F-30 Search by humming or tapping (deferred)

Kept in the register; no development time allocated (owner instruction §15).
