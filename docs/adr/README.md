# Engineering decision records

Format: one file per decision, `ADR-NNNN-title.md`, with Status (Proposed / Accepted / Superseded), Context, Decision, Consequences, Alternatives. A decision becomes **Accepted** only after owner approval; later changes supersede it with a new ADR rather than editing it.

| ADR | Title | Status |
|---|---|---|
| [0001](ADR-0001-application-framework.md) | Application framework: C++20 + JUCE 8 + Objective-C++ platform layer | Proposed |
| [0002](ADR-0002-database.md) | SQLite (WAL, FTS5) as the single embedded database; derived data in a rebuildable cache | Proposed |
| [0003](ADR-0003-immutable-recipes.md) | Recipes are immutable, versioned, content-addressed JSON; deterministic rendering | Proposed |
| [0004](ADR-0004-resampling-and-stretch.md) | Own polyphase sinc for voices, r8brain for offline SRC, Signalsmith Stretch as default stretcher behind an interface | Proposed |
| [0005](ADR-0005-ml-runtime-and-models.md) | ONNX Runtime (+ CoreML EP); hybrid DSP + embedding + trained heads; no non-commercial models | Proposed |
| [0006](ADR-0006-analysis-worker-process.md) | Decode untrusted files and run inference in a helper process | Proposed |
