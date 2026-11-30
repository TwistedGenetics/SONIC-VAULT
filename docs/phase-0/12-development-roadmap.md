# 12 — Phased development roadmap

Follows §30 of the master specification, with explicit exit criteria so each phase can be reviewed and approved before the next begins (the same discipline as DSP-Lab: plan → reviewable commits → tests → evidence → owner review). No phase starts until the previous one's exit criteria are reviewed.

## Phase 0 — Research and architecture (this branch)
Deliverables: the sixteen items of §32 (see [01 §4](01-specification-interpretation.md)). **Exit:** owner approves the architecture, the decisions in [16](16-decisions-for-approval.md), and selects one GUI direction.

## Phase 0b — Spikes that close open questions (short, throwaway code in `spikes/`)
| Spike | Question answered | Evidence |
|---|---|---|
| S-1 GUI rendering | Can JUCE draw 200 visible waveform rows + inspector at display refresh on a Retina Apple Silicon Mac? | Frame-time histogram (p50/p95/p99), CPU %, at 1× and 2× scale |
| S-2 Decode + hash throughput | Files/s and MB/s for AudioToolbox vs. dr_libs on SSD, HDD, SMB | Benchmark table per storage class |
| S-3 Embedding cost | CLAP audio-encoder latency and memory via ONNX Runtime CPU vs. CoreML EP | p50/p95 per 10 s clip, peak RSS |
| S-4 Drag-out compatibility | Which of Ableton Live, Bitwig, Logic accept file URLs vs. file promises; do they copy or reference? | Compatibility matrix |
| S-5 Stretcher shortlist | Signalsmith vs. Bungee on breaks, Reese, vocals | DSP-Lab measurements + blind listening notes |
**Exit:** ADR-0001 and ADR-0004 moved to Accepted (or revised) with the evidence attached.

## Phase 1 — Core library manager
Scope: repository skeleton and CI (macOS arm64 app + tests; Windows x64 portable libraries); `sv_core`, `sv_db` (schema 0001, migrations, backup, integrity), `sv_audio_io` (decoders, peaks), `sv_library` (register, three-stage scan, FSEvents, offline volumes, health report), filename/folder parser, basic DSP measurements (levels, loudness, duration, silence, DC, clipping, basic pitch), FTS + filter search, browser (list + waveform list views), inspector (read + edit metadata), favourites/ratings, audition (click, space, arrows, loop, one-shot, declick), `svault` CLI (scan/query).
**Exit:** 100k-sample synthetic + real test library scanned with UI responsive (no message-thread stall > 50 ms, measured); search p95 < 100 ms at 100k on the reference Mac; audition selection-to-sound p95 measured and recorded; zero source files modified (hash check); all tests green on CI; GUI matches approved design tokens (screenshot baselines established).

## Phase 2 — Virtual collections
Scope: collection tree (folders, song projects, pack-project shells, smart folders), drag and drop (single/multi), original references, virtual sample records (with recipe storage, even before the editor exists — recipes created from the CLI/tests), ZIP and folder export of originals and virtual samples (render path stubbed with trim/gain/fades), missing-file management and relink, app-wide undo journal.
**Exit:** collection operations covered by tests including "deleting folders never deletes audio"; export of 1,000 originals as ZIP and folder with manifest, collision handling and failure injection (missing source, full disk, cancelled) all reported correctly; portable collection export/import round-trip.

## Phase 3 — Sample editor
Scope: ports from Paula's Revenge (§6 of [04](04-paulas-revenge-reuse-assessment.md)); waveform/spectrogram/spectrum views; all §15 editing operations as recipe stages; resampler, stretcher(s), filters/EQ/dynamics/saturation; keyboard and MIDI playback with root note, capture pitch; draggable virtual-WAV tile; reopen/modify/save variation; full undo/redo; offline renderer with determinism tests; real-time vs. offline difference report.
**Exit:** every example recipe renders deterministically (hash-stable) on CI; DSP-Lab-style measurements for resampler/filters/stretch recorded against the approved targets; MIDI timing sample-accurate; seven-Reese-variations scenario passes end to end; no allocations/locks on the audio thread under the load test.

## Phase 4 — Intelligent audio analysis
Scope: full DSP feature set with gates; pitch (pYIN-style), key, BPM/beat grid; analysis worker process; ML runtime; CLAP embeddings; Twisted Genetics heads; fusion and calibration; review queue + rapid review mode; personal head (on request, versioned, rollback); background inference with CPU limits and pause.
**Exit:** evaluation on the labelled reference set recorded (accuracy, macro-F1, ECE, per-class confusion, latency); owner accepts goals or adjusted thresholds; manual values proven to survive rescans and model upgrades.

## Phase 5 — Advanced sample management
Scope: Find Similar Sounds (all modes, threshold, filters), ANN index at 1M, exact/audio/near-duplicate detection with side-by-side audition, natural-language search with editable filter chips, saved searches/smart folders polish, advanced tagging.
**Exit:** similarity recall@10 and NL-search precision@10 measured on owner-judged sets; 1M-record benchmark (search, ANN query, memory) recorded.

## Phase 6 — Professional sample-pack creation
Scope: pack builder workspace, naming templates and batch renaming, batch pitched variations (note ranges), pack metadata and artwork, pack QA report, advanced export options, drag-and-drop into DAWs (from spike S-4), sampler/hardware export profiles (SFZ first; others as approved).
**Exit:** a complete pack (e.g. "TG Jungle Vol. 1" test pack) built, exported and re-imported; manifest verified; QA report correct on seeded defects; DAW compatibility matrix.

## Phase 7 — Optimisation and commercial readiness
Scope: performance benchmarking and tuning, audio-quality validation against approved DSP-Lab profiles, GUI visual regression across themes/scales, crash recovery drills, installer/DMG, Developer ID signing, notarisation (CI already proven in Paula's Revenge), documentation and manual, licence compliance (About box, third-party notices), release testing, Windows build of the full app (if approved).
**Exit:** release checklist signed off by the owner; no critical issues open.

## Cross-cutting from Phase 1 onwards
CI on every push (build, unit/integration tests, sanitizer jobs nightly), schema checks, dependency/licence register updated with every new dependency, ADR for every significant decision, test results and benchmarks recorded with commit IDs, small reviewable commits on feature branches with PRs.
