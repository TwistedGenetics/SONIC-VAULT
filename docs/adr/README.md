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
