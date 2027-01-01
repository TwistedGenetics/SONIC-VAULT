# Development roadmap (updated 31 December 2026)

This updates the Phase 0 roadmap ([doc 12](../phase-0/12-development-roadmap.md), kept unchanged as the approved baseline) with the owner's second approval set: decisions D-09 to D-19, the 22 approved features (D-20, [feature register](feature-register.md)) the review findings SV-R01 to SV-R12 and the owner's testing findings SV-R13 to SV-R22 ([engineering issue register](engineering-issues.md)), and the round 4 decisions D-21 to D-26. Nothing approved earlier has been removed or deferred. The phase gate is unchanged: a phase starts only after the owner has reviewed the previous phase's exit evidence.

## Where the work is now (28 December 2026, D-66)

**What is built and what the owner accepted, feature by feature: [feature-status.md](feature-status.md).** In short: library, search, Groups, editing, width and packs are built and accepted.
Behind the plan are processing, time and breaks: no time stretch, no filter, compressor, saturation or transient shaper, no tempo fit, no groove export. The next cycle is proposed for that gap:
[package D-66](../parallel/package-d66/README.md), reviewed in Review 08 and accepted by the owner (D-67). No approved feature is dropped.

| Package | State, 31 December 2026 (Review 12, D-73) |
|---|---|
| A Classic Akai style stretch | **built, auto tested, in the diagnostic Mac build** as a character effect; owner's listening pending. Original A4 and A6, L1 and L3 stay failed. After a pitch change a Mac may join elsewhere: SV-ENG-053, corrected on Linux with a new render key |
| B Break to tempo by slices | **built, switched off twice.** `tg.slicefit/2` with gap: natural sounds pass, stress sounds **fail**; two of its new rules fail too (G4, G6). Real breaks not run. Repeat is research only |
| C Break workflow | **in the joint candidate** `0986cfb9`: Break view and Break Out, as approved (D-75); no Mac yet, Ableton not tried |
| D Filter, transient shaper | filter, Peak and Output lines, loudness question **in the joint candidate**; shaper with its controls too (criterion 2 of Review 14 passed; 48 of 672 stays FAIL as the first wording) |
| D SV-ENG-018 | **corrected**, in the diagnostic build; needs a real device |
| E Transparent stretch | separate research, not started, holds up nothing |

**Next:** one joint candidate from `480edb50`, its full Linux checks, [package 13](../parallel/review-13/README.md). Then the owner is asked about a Mac build. No phase is accepted by this table. Reviews that wait without blocking: [queue](../parallel/REVIEW-QUEUE.md).

Rulings: [Review 12](../parallel/review-12/REQUIREMENTS.md), [Review 11](../parallel/review-11/REQUIREMENTS.md), [Review 10](../parallel/review-10/REQUIREMENTS.md). All gates: [Review 09](../parallel/review-09/REQUIREMENTS.md), [Review 08](../parallel/review-08/REQUIREMENTS.md).

## The cycles before (25 December 2026, D-64)

1. **Done and owner-tested (48 of 49):** 0.2.0 Integrated Beta Test 1 at `3e40c8d6`. Stereo width is the open check.
2. **Built in this cycle, for the owner's retest (D-59 to D-61):** Libraries above and Groups below with one bar; dividers, nested folders and own PNG icons;
   Save & Add in the sample editor, docked beside the folders where it fits; waveforms of edited samples; the pack's name in the export window; folders
   dropped from Finder; width heard while the control moves; a clear way to edit an original. Next: owner's retest, then the choice of the next cycle.
   Owner's retest of it, 24 December: 20 of 24; stereo width failed.
3. **Built since (D-62, D-63), tested on Linux only:** + on dividers and folders, pack export from them, the destination tree, the way to the original,
   storage, Space and the Window menu, the question about unsaved changes read from the library, mono output, the notice for little stereo, and what is
   heard under the editor (width). Review 07 passed it on Linux evidence; its narrow checks are done (D-64). Next: the owner's yes for one Mac build, his retest with width first.
4. **Stays on the roadmap, not in this cycle:** pack metadata editor, artwork, naming templates and batch variations; length-preserving stretch and
   formants; mono export; short-loop tempo (after review); reviewed vintage models; command palette, safe mode, snapshots and the rest of the
   [feature register](feature-register.md); Phases 7 and 8.

## What changed from doc 12

- **Phase 1 is not expanded.** Features that Phase 0 suggested for Phase 1 (F-02 quick-tag keys, F-04 command palette, F-13 REX2, F-14 spectrum waveforms, F-41 safe mode) move to Phases 2 and 3. Phase 1 gains only the corrective work the review asked for.
- **Isolated decoding moves from Phase 4 to Phase 2** (SV-R02), because it does not depend on machine learning.
- **Phase 3 is split into 3a and 3b**, each with its own exit review. 3a is the editor and renderer that everything else needs; 3b is the character processing and breakbeat work. Without the split, Phase 3 would be the largest phase by far and its review would cover too much at once.
- **Phase 8 is added** for the two advanced integrations the owner approved as "future" or "optional": external hardware resampling (F-15) and Finder tag synchronisation (F-43).
- Adjustable panels moved from "Phase 7, saved layouts" to: resizable and collapsible panels in Phase 1 (done), named layouts and density in Phase 2 (SV-R08).

## Core workflows in the owner's priority order

| # | Workflow | Where it is delivered |
|---|---|---|
| 1 | Reliable sample library management | Phase 1 (scanning, measurements, health, backup); Phase 2 (isolated decoding, safe mode, snapshots, undo, pack detection) |
| 2 | Fast searching and auditioning | Phase 1 (search, audition); Phase 2 (asynchronous edits, duplicate grouping, quick-tag keys); Phase 3a (tempo-synced audition) |
| 3 | Virtual groups and nested folders | Phase 2 |
| 4 | Independent virtual sample recipes | Phase 2 (records, copy, move and link, D-09); Phase 3a (editing them) |
| 5 | Non-destructive waveform editing | Phase 3a |
| 6 | MIDI keyboard auditioning | Phase 3a |
| 7 | Professional audio processing | Phase 3a (transparent processing, D-16 validation); Phase 3b (stretch modes D-11, vintage F-10, Akai F-11) |
| 8 | Local AI sample identification | Phase 4 |
| 9 | Breakbeat analysis and slicing | Phase 3b (F-12, F-13); Phase 4 (drum-hit classification) |
| 10 | Audio similarity searching | Phase 5 |
| 11 | Sample pack creation and export | Phase 2 (ZIP and folder export of originals and virtual samples); Phase 6 (pack builder, QA, previews) |
| 12 | Hardware sampler compatibility | Phase 6 (F-20) |

## Parallel development (D-29, 1 December 2026)

Phases 2 to 6 no longer wait for the previous phase to be accepted: they run as parallel streams B to F
([plan](../parallel/PLAN.md), [dashboard](../parallel/DASHBOARD.md)), while Stream A completes Phase 1.
Acceptance stays per phase, and nothing reaches a beta or `main` without the owner's approval. The phase
tables below remain the scope of each stream.

## Phases

### Phase 1: core library manager (corrective review; not accepted)

Delivered as described in the [Phase 1 review package](../phase-1/README.md), plus the corrective work for SV-R01 to SV-R12 (resource limits, crash and contention tests, blocking-call detection, resampler and pitch characterisation, loudness convention, resizable panels, health and engineering report, DMG test build). Round 3 (SV-R13 to SV-R19): content type and library purpose, decode diagnosis with Core Audio fallback, 24-hour limit, flat-top clipping method, Library Health window, optional list columns and interface size, progressive audition loading with stage measurements, and library management. Round 4 (SV-R13 reopened, SV-R14 to SV-R18 updated, SV-R20 to SV-R22): stale classifications in upgraded libraries, per-stage analysis versions with a resumable metadata pass, Retry All Failed, clipping and DC per Q1 and Q2, underrun fades (Q4), benchmark correctness, and D-23 to D-26. Round 5 (SV-R24 to SV-R30): reset, clear and session undo for manual metadata; one record per scan, scan reasons and no re-decoding of unchanged failures; stall attribution with bounded, background-priority workers and Library Health off the message thread; corrected scan statistics; music shown as music; warning acknowledgements; the pitch warning; the long-MP3 load. Round 6: fair database locking between the interface and the scanner, no I/O inside transactions, and a combined stress test (SV-R26); acknowledgement history (D-27); explicit Clear, Reset, Undo and Redo; the reference purpose as evidence; scan lifecycle records; migration tests from every released schema; loader boundary and stress tests; a wider DSP corpus. Final corrective cycle (rounds 7 and 8, after the owner's acceptance testing of `c7b7b5f7`):
- SV-R31: libebur128 thread safety.
- SV-R32 and SV-R37: a multiresolution waveform engine with bounded caches and no disk access in paint (ADR-0009, proposed).
- SV-R33: loop and one-shot consistency.
- SV-R34: pitch class kept apart from the octave.
- SV-R35: stall attribution outside scanning.
- SV-R36: one audition metric.
- SV-R38: storage kind.
- A visible field-menu control.
- Migration 0006.

Round 10 (after the owner's testing of `8a1adc45b0ef`):
- SV-R42: a library walk that reads past any folder error, records every folder it could not read and every file it left out (Library Health › Folder walk), follows folder links and Finder aliases, and recognises audio files with no extension. Migration 0007.
- SV-R43: All Samples in the sidebar and a search-scope selector.
- SV-R38 follow-up: storage identified from each library's own folder.
- The owner's results for `8a1adc45b0ef` recorded (0 intervals over 83 ms, 52 auditions with 0 underruns, 327 waveforms with 0 failures).

Final corrective release (after the owner closed SV-R42 as an oversight):
- SV-R38: APFS internal storage identified by physical disk.
- SV-R39: waveform columns exact to their samples and to the finest block.
- SV-R40: a checksummed, validated waveform cache that survives damage.
- SV-R41: explicit octave evidence first, octave conventions recognised, octave conflicts detected and described.
- Waveform failures counted by reason; known-undecodable files not decoded again.

The owner's acceptance testing of `c7b7b5f7` is complete (1 December 2026):
- responsiveness while scanning is met for that session and accepted by the reviewer;
- throughput was measured;
- the checks of manual metadata, music, acknowledgements and the six unread files passed.

The owner completed the final manual acceptance checks of `862e9c3d77d9` (report of 21:06:48 UTC): the owner testing and the final waveform appearance are accepted, D-28 is approved, and SV-R38's volume detection passed on the reference Mac. The closeout reconciles the audition storage evidence (SV-R38 closeout).

Still needed before Phase 1 can be accepted ([acceptance register](phase-1-acceptance.md)):
- ~~**The owner's decision on SV-R44**~~: decided 1 December 2026, correct now with migration 0008 (D-30). Done on `phase-1/final-closeout` (`2e98254`…`67f5412`, run 46788238474 green on every job); the owner's check on his Mac is testing guide §20.
- **Two tables of the 21:06:48 report** (Volumes, Folder walks) to settle which explanation of the audition storage applied. No new test.
- **SV-R35** stays under monitoring (closeout: no interval over 83 ms while scanning; one idle interval of 111.3 ms during menu tracking).
- **Independent engineering acceptance** of the closeout, including the readings of SV-R39 to SV-R41.

**Phase 2 is developed in parallel** under the owner's authorisation of 1 December 2026 (D-29; [plan](../parallel/PLAN.md) on `develop`). Its acceptance stays gated: Phase 2 is not accepted, and nothing reaches a beta, `main` or a release, until Phase 1's independent acceptance and the owner's approval. (Until D-29 this read "Phase 2 is on hold"; corrected on 2 December 2026, as Independent Review 01 asked.) The asynchronous write queue stays in Phase 2 unless the reference Mac shows edits causing stalls (KI-42).

### Phase 2: virtual collections and library safety (developed in parallel, D-29; acceptance gated on Phase 1)

| Item | Source |
|---|---|
| Collection tree: groups, nested folders, song projects, pack-project shells, smart folders; custom PNG icons and colours (user import); drag and drop | R-17, AP-05 |
| Virtual sample records with recipe storage; Copy (independent, default), Move, Create linked reference with a link indicator, edit warning and convert-to-independent; deleting never deletes audio; isolation tests | D-09 |
| ZIP and folder export of originals and virtual samples (render path limited to trim, gain and fades until 3a), manifest, failure injection | R-19 |
| Missing files and relink | R-23 |
| Undo journal | F-06 |
| Restorable snapshots | F-42 |
| Read-only safe mode | F-41 |
| Quick-tag keys | F-02 |
| Command palette | F-04 |
| Source and licence metadata | F-23 |
| Usage tracking: audition, collections, drag-out | F-05 |
| Duplicate grouping in results (exact and audio-identical) | F-32 |
| `svault` restore, sample export and collection export | F-40 |
| Isolated decoder and analysis helper process with quarantine | SV-R02, ADR-0006 |
| Asynchronous edit queue (the message thread never waits on SQLite) | SV-R03 |
| Sample pack identification as evidence with suggestions | SV-R07 |
| Named workspace layouts and interface density; list column reordering and widths (the Type field, D-26, was done in Phase 1) | SV-R08, SV-R17 |
| Facet storage for genre and tempo searches, if the corrected 100k "jungle" query is close to 100 ms on the reference Mac (brought forward into Phase 1 if it fails) | SV-R21, KI-32 |
| Pause and resume per library; converting collection references when a library is removed | SV-R19 |
| "Recently added", "Recently played", "Unclassified" sidebar items | KI-12 |

**Exit:** doc 12's Phase 2 criteria, plus: D-09 isolation tests; the helper-process quarantine test; message-thread gaps during scans with edits measured on the reference Mac; safe-mode tests (database and sources unchanged); snapshot round-trip of every user table; INV-01 extended to every new operation.

### Phase 3a: sample editor, renderer and MIDI audition

| Item | Source |
|---|---|
| Editor ports from Paula's Revenge with provenance and review (DSP correctness, threads, RT, memory, precision, licence, dependencies) | D-19 |
| Waveform, spectrogram and spectrum views; editing operations as recipe stages; full undo | R-15 |
| Offline renderer with determinism tests; real-time versus offline difference report | R-15, ADR-0003 |
| Transparent processing: resampler, filters, EQ, dynamics, saturation, validated against DSP-Lab profiles (provisional targets reviewed against measurements) | D-16 |
| Virtual keyboard and MIDI playback; root notes; zones; C3/C4 display only (D-12: display never changes stored values) | R-14, D-12 |
| Local project tempo system: original, detected, manual and project tempo; half and double time; tempo-synced loops; repitch; pitch-preserving stretch; metronome; reference sync | D-18 |
| Rendered audio store kept until deleted: configurable location, Rendered Audio collection, Reveal in Finder, storage use, dates, source and recipe references, export history, cleanup, duplicate and missing reports, reuse by hash, delete warnings, separate from caches | D-10 |
| Drag-out of rendered virtual samples; DAW copy/reference matrix | SV-R09 |
| Spectrum-coloured waveforms (peaks format 2) | F-14 |
| Usage events for variation creation; undo for recipe changes | F-05, F-06 |
| `svault render` and the DSP-Lab adapter | F-40 |
| Real-time engine evidence on macOS: ThreadSanitizer job, Instruments system trace, per-callback timing | SV-R06 |
| Transient preservation of the resampler on real drums | SV-R05 |
| Disk streaming for audition beyond 10 minutes and for the editor; fade on loader under-run | SV-R18 |
| Spike S-5 stretcher evaluation (Signalsmith, Bungee, Rubber Band subject to licence and cost, others): objective measures and listening tests on the owner's list of material | D-11 |

**Exit:** doc 12's Phase 3 criteria for these items; S-5 report with an evidence-based choice for transparent, percussive and tonal modes.

### Phase 3b: character processing and breakbeats

| Item | Source |
|---|---|
| Stretch modes in the editor: transparent, percussive, tonal (from S-5), Classic Akai, repitch | D-11 |
| Classic Akai time stretching (CLASSIC, AKAIZER) from Paula's Revenge | F-11 |
| Vintage sampler processing, described as hardware-inspired unless measured | F-10 |
| Automatic breakbeat slicing to virtual slices; harvesting from several breaks | F-12 |
| REX2 import after licence and reliability checks | F-13 |
| Sample lineage view | F-03 |

**Exit:** character modes accepted against their own criteria (separate from transparent ones); slicing onset accuracy on an annotated break set; REX2 verified on representative files; lineage built for the seven-Reese scenario.

### Phase 4: intelligent audio analysis

| Item | Source |
|---|---|
| LAION-CLAP versus Microsoft CLAP head to head on production samples, including filename-removed and randomised runs; per-category precision, recall, F1, confusion, calibration, similarity relevance, latency, memory, size, offline operation | D-13 |
| Combined classification: filename, folder and pack evidence, DSP, AI, embeddings, user confirmations and corrections; modular inference | D-13 |
| Reference set of about 500 confirmed samples, expanded only if justified; train, validation and test splits without duplicate or near-duplicate leakage, grouped by pack or synthesis family | D-14 |
| Rapid review mode | F-01 |
| Optional personal learning from appropriately licensed material, with enable, review, reject, reset, backup, export, remove and revert; nothing uploaded | D-15 |
| Model manager: user-initiated downloads, checksums (and signed manifests where available), manual offline install, removal, no automatic updates; app usable without models; manual labels preserved | D-17 |
| Pitch: pYIN, chord detection, settled pitch after envelopes; acceptance thresholds | SV-R04 |
| Drum-hit classification for slices | F-12 |
| Quick-tag approval and rejection of AI suggestions | F-02 |

**Exit:** doc 12's Phase 4 criteria; the D-13 comparison report; pitch acceptance agreed and met.

### Phase 5: advanced sample management

| Item | Source |
|---|---|
| Find Similar Sounds; ANN index at 1M | R-10 |
| Near-duplicate detection, clearly separate from exact duplicates | F-32, R-21 |
| Natural-language search with editable chips | R-9 |
| Audition against a reference track | F-31 |
| Streaming scan work queue; 1M benchmark | SV-R10, KI-14 |

**Exit:** doc 12's Phase 5 criteria.

### Phase 6: sample pack creation and hardware samplers

| Item | Source |
|---|---|
| Pack builder, naming templates, batch variations, metadata and artwork | R-18 |
| Pack QA report | F-21 |
| Pack preview renders | F-22 |
| Kit builder and device export profiles (MPC Live 3 and other MPCs, M8, Polyend Tracker, Push 3, P-6; XPM, SFZ, Decent Sampler, other documented formats) | F-20 |
| Usage tracking for packs and exports; lineage to packs and exports | F-05, F-03 |
| DAW drag matrix for kits and packs | SV-R09 |
| Original file operations through `sv_files` with confirmation (if approved for this phase) | R-22 |

**Exit:** doc 12's Phase 6 criteria; each device profile loads on the device or vendor software (owner test).

### Phase 7: optimisation and release readiness

Doc 12's Phase 7 scope (benchmarks, DSP-Lab profile runs, visual regression across themes and scales, crash drills, DMG, documentation, licence notices). Signing and notarisation only if needed for reliable personal use (D-06). A macOS 13 runtime pass is part of release testing (D-22); macOS 13 stays the minimum target.

### Phase 8: advanced integrations

| Item | Source |
|---|---|
| External hardware resampling | F-15 |
| Finder tag synchronisation (off by default; own test suite) | F-43 |

### Not scheduled

F-30 (deferred), Ableton Link (deferred by D-18, may be reconsidered), third-party plug-in hosting and cloud database sync (out of scope).

## Cross-cutting, every phase

CI on every push (macOS app and tests, Windows libraries, Linux with sanitizers, GUI screenshots); INV-01 extended to each new operation (SV-R11); dependency and licence registers updated before merge; ADR for each significant decision; benchmarks recorded with commit and environment; health and engineering report from the app at each phase end; no network communication except user-initiated model downloads (C-03).
