# Engineering decision records

Format: one file per decision, `ADR-NNNN-title.md`, with Status (Proposed / Accepted / Superseded), Context, Decision, Consequences, Alternatives. A decision becomes **Accepted** only after owner approval; later changes supersede it with a new ADR rather than editing it.

| ADR | Title | Status |
|---|---|---|
| [0001](ADR-0001-application-framework.md) | Application framework: C++20 + JUCE 8 + Objective-C++ platform layer | Accepted 2026-11-30 (D-01) |
| [0002](ADR-0002-database.md) | SQLite (WAL, FTS5) as the single embedded database; derived data in a rebuildable cache | Accepted 2026-11-30 (Phase 1 authorised) |
| [0003](ADR-0003-immutable-recipes.md) | Recipes are immutable, versioned, content-addressed JSON; deterministic rendering | Accepted 2026-11-30 (Phase 1 authorised) |
| [0004](ADR-0004-resampling-and-stretch.md) | Own polyphase sinc for voices, r8brain for offline SRC, Signalsmith Stretch as default stretcher behind an interface | Proposed |
| [0005](ADR-0005-ml-runtime-and-models.md) | ONNX Runtime (+ CoreML EP); hybrid DSP + embedding + trained heads; no non-commercial models | Proposed |
| [0006](ADR-0006-analysis-worker-process.md) | Decode untrusted files and run inference in a helper process | Accepted 2026-11-30 (Phase 1 authorised) |
| [0007](ADR-0007-personal-use-posture.md) | Personal-use licensing and distribution posture (D-02, D-04, D-06, D-07) | Accepted 2026-11-30 |
| [0008](ADR-0008-gui-design-system.md) | GUI direction (Concept 2 Modular) and centralised theme architecture | Accepted 2026-11-30 (D-03) |
| [0009](ADR-0009-multiresolution-waveforms.md) | Multiresolution waveform engine: signed per-channel min/max levels, device-pixel drawing, on-demand service with bounded caches (supersedes the waveform paragraph of 0008) | Accepted 2026-12-01 (D-28; SV-R32, SV-R37, SV-R39, SV-R40) |
| [0010](ADR-0010-sample-path-resolution.md) | Central sample-path resolution (SamplePaths, database only) and the Finder aliases and folder links recorded per library (migration 0008); background re-resolution when volumes change; discovery/3 alias guards | Proposed 2026-12-02 (D-30; SV-R44) |

## Reserved for stream proposals (2 December 2026)

Numbers reserved by the lead for the ADR drafts in the streams' first-increment reports (D-29). The content is the stream's. When a stream moves its draft into `docs/adr/` it uses the number below. The first reservations (0010–0026) were moved up by one on 2 December 2026 before any stream used them, because Stream A had already written ADR-0010 for SV-R44. Each one stays **Proposed** until the owner approves it. A reserved number that is withdrawn is marked "withdrawn", never reused.

| ADR | Title (from the stream's draft) | Stream, draft | Status |
|---|---|---|---|
| 0010 | Central sample-path resolution and the aliases and folder links recorded per library (migration 0008) | A, SV-R44: [ADR-0010](ADR-0010-sample-path-resolution.md), listed above | Proposed — written |
| 0011 | Organisation undo by row images | B, proposed decision 1 (`docs/streams/B-library-organisation.md`) | Proposed — reserved |
| 0012 | Organisation backup format and matching policy (C7) | B, proposed decision 2 | Proposed — reserved |
| 0013 | PNG decoder written in-house for icon checks | B, proposed decision 3 | Proposed — reserved |
| 0014 | `collection` as its own node kind | B, proposed decision 4 | Proposed — reserved |
| 0015 | Sort keys: base-62 fractional keys with rebalancing | B, proposed decision 5 | Proposed — reserved |
| 0016 | Canonical recipe form `recipe-canonical/1` | C, P-1 (`docs/research/editor/ADR-PROPOSALS.md`) | Proposed — reserved |
| 0017 | Render key and deterministic arithmetic | C, P-2 | Proposed — reserved |
| 0018 | Fade curves `tg.fade/1` and their placement | C, P-3 | Proposed — reserved |
| 0019 | Word-length conversion convention | C, P-4 | Proposed — reserved |
| 0020 | Unimplemented stages are refused | C, P-5 | Proposed — reserved |
| 0021 | Model registry, ML provenance and confidence | D, D1 (`docs/research/ai-dsp/adr/`) | Proposed — reserved |
| 0022 | Near duplicates by own fine-structure fingerprint, kept apart from exact duplicates | E, E1 (`docs/research/similarity/adr-drafts/`) | Proposed — reserved |
| 0023 | Vector search behind one interface: exact brute force, then an approximate index with exact re-ranking | E, E2 | Proposed — reserved |
| 0024 | (title from Stream F; ADR to write) | F, 1 of 4 | Proposed — reserved |
| 0025 | (title from Stream F; ADR to write) | F, 2 of 4 | Proposed — reserved |
| 0026 | (title from Stream F; ADR to write) | F, 3 of 4 | Proposed — reserved |
| 0027 | (title from Stream F; ADR to write) | F, 4 of 4 | Proposed — reserved |
| 0028 | Export renders in the render cache: kind `preview_render`, held by pins | Lead (schema owner), on F's migration 12 request, 14 Dec | Proposed — written ([ADR-0028](ADR-0028-export-renders-in-the-render-cache.md)) |
| 0029 | Pin SQLite 3.55.0 (WAL-reset fix KI-73, KI-71) | Lead, on stream A's proposal, 14 Dec | Proposed — written ([ADR-0029](ADR-0029-sqlite-3.55.0.md)); PR #14; integrated on `integration/2026-12-14` for the beta (D-51: prioritised for independent acceptance) |
| 0030 | Export at another sample rate: render at the source rate in float, then convert | Lead, on F's integration finding, 14 Dec | Proposed — written ([ADR-0030](ADR-0030-export-rate-conversion-two-stage.md)) |
| 0031 | Slice markers in `virtual_slices` (migration 13); slices are ordinary virtual samples | Lead (schema owner), on C's D-40 storage proposal, 14 Dec | Proposed — written ([ADR-0031](ADR-0031-slice-markers-table.md)), implemented on the integration branch |
| 0032 | Organisation undo records, version 2: row groups, created recipes, new recipe versions (extends 0011) | Lead, on B's D-40 draft, 14 Dec | Proposed — written ([ADR-0032](ADR-0032-organisation-undo-records-version-2.md)), implemented on the integration branch |
| 0033 | Audio-hash successions recorded by the scanner (migration 14) | Lead (schema owner), on A's proposal for E's D-46, 15 Dec | Proposed — written ([ADR-0033](ADR-0033-audio-hash-successions.md)), implemented on the integration branch |
| 0034 | The pre-migration backup is verified before anything is migrated; a failed backup is not left behind | Lead (schema owner), on Stream 1's change, 22 Dec | Proposed — written ([ADR-0034](ADR-0034-backup-verified-before-migration.md)); for Review 04 |
| 0035 | Stored searches keep how the text was meant (version 3, `textMode`), written only when needed; older definitions stay byte for byte | Stream C (SV-BETA-013), indexed by the lead, 22 Dec | Proposed — written ([ADR-0035](ADR-0035-stored-query-text-mode.md)) |
| 0036 | Ids of removed samples and virtual samples are never given out again (floors in `app_meta`, no schema change) | Stream A (SV-ENG-005), accepted by the lead as schema owner, 22 Dec | Proposed — written ([ADR-0036](ADR-0036-removed-ids-not-reused.md)) |
| 0037 | The source's root note travels in the render settings, never in a copy of the recipe (the dither is seeded from the recipe's hash) | Save & Add stream (D-59), mechanism accepted by the lead, 23 Dec | Proposed — written ([ADR-0037](ADR-0037-source-root-in-render-settings.md)), implemented on `integration-work/d59-save-add` |
| 0038 | An equal-gain cross-fade when the editor renders the playing sound again; the caller declares it | Lead and Width stream (D-59), 23 Dec | Proposed — written ([ADR-0038](ADR-0038-equal-gain-exchange-in-the-editor.md)); for the independent review |
| 0039 | An output with one channel gets (L + R) / 2 of the finished sound, as the engine's last step; two channels are unchanged bit for bit | Width stream (D-63), on Review 06 finding 2, 24 Dec | Proposed — written ([ADR-0039](ADR-0039-one-output-channel-gets-both-sides.md)); for Review 07 |
| 0040 | The Classic Akai style time stretch in stage 5b: a port of our own code, renderer 0.3.0 kept, lengths rounded once | Package A (D-67), 29 Dec | Proposed — written ([ADR-0040](ADR-0040-classic-akai-style-time-stretch.md)); for the independent review |
| 0041 | Break to tempo by slices (`tg.slicefit/1`) and recipe schema 1.1, written only when slices are used and switched off in the app | Package B of D-67, 29 Dec | Proposed — written ([ADR-0041](ADR-0041-slices-to-tempo-and-recipe-1-1.md)); for the independent review |
| 0042 | The audio thread keeps the place in the source when pitch, crop or A/B changes while a sound plays; each clip says which source frames it holds | Package D (D-67, SV-ENG-018), 29 Dec | Proposed — written ([ADR-0042](ADR-0042-place-in-the-source-kept-by-the-audio-thread.md)); for the independent review |
| 0043 | The filter `tg.svf/1` in stage 6: refused outside its limits, no limiter, renderer 0.3.0 kept | Processing (D-69), 30 Dec | Proposed — written ([ADR-0043](ADR-0043-filter-in-stage-6.md)); for the independent review |
| 0044 | The transient shaper `tg.transient/1` in stage 6: 12 dB at most, 1 ms of look-ahead without latency offline | Processing (D-69), 30 Dec | Proposed — written ([ADR-0044](ADR-0044-transient-shaper-in-stage-6.md)); for the independent review |
| 0045 | One arithmetic for r8brain in every module; renderer identity 0.3.1 only for renders that repitch or change the rate; older renders stay | Akai (D-73, SV-ENG-053), 31 Dec | Proposed — written ([ADR-0045](ADR-0045-resampler-arithmetic-and-renderer-0-3-1.md)); Review 13: may go into the next diagnostic Mac candidate; SV-ENG-053 open until real Apple Silicon has run it |
| 0046 | A question before a sound more than 6 dB over full scale, on every way of starting one; the peak travels in the clip; Turn Down to Fit is ordinary Gain | Processing (D-74, D-75), 31 Dec | Proposed — written ([ADR-0046](ADR-0046-question-before-a-very-loud-sound.md)); for the independent review |
