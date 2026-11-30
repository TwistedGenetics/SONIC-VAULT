# Phase 0 — research, architecture and GUI concepts

Prepared 30 November 2026 for owner review. This folder answers §32 of the master specification ("Initial deliverables"). Nothing here is application code; implementation starts only after the architecture and a GUI direction are approved.

| # | Deliverable | Document |
|---|---|---|
| 1 | Interpretation of the specification | [01-specification-interpretation.md](01-specification-interpretation.md) |
| 2 | Ambiguities and technical challenges | [02-ambiguities-and-challenges.md](02-ambiguities-and-challenges.md) |
| 3 | Recommended additional features | [03-recommended-additional-features.md](03-recommended-additional-features.md) |
| 4 | Read-only assessment of Paula's Revenge | [04-paulas-revenge-reuse-assessment.md](04-paulas-revenge-reuse-assessment.md) |
| 5 | Proposed software architecture | [05-architecture-overview.md](05-architecture-overview.md) |
| 6 | Technology comparison | [06-technology-comparison.md](06-technology-comparison.md) and [ADRs](../adr/README.md) |
| 7 | AI model comparison | [07-ai-model-comparison.md](07-ai-model-comparison.md) |
| 8 | Database schema | [08-database-schema.md](08-database-schema.md), [`schema/sonic_vault.sql`](../../schema/sonic_vault.sql) |
| 9 | Non-destructive processing recipe schema | [09-processing-recipe-spec.md](09-processing-recipe-spec.md), [`schema/recipe.schema.json`](../../schema/recipe.schema.json) |
| 10 | Virtual folder architecture | [10-virtual-folder-architecture.md](10-virtual-folder-architecture.md) |
| 11 | Audio playback and rendering architecture | [11-audio-engine-and-rendering.md](11-audio-engine-and-rendering.md) |
| 12 | Phased development roadmap | [12-development-roadmap.md](12-development-roadmap.md) |
| 13 | GitHub repository structure | [13-repository-structure.md](13-repository-structure.md) |
| 14 | Eight GUI concepts + five screens | [14-gui-design-concepts.md](14-gui-design-concepts.md), [`design/mockups/`](../../design/mockups/index.html) |
| 15 | Testing strategy | [15-testing-strategy.md](15-testing-strategy.md) |
| 16 | Decisions requiring approval | [16-decisions-for-approval.md](16-decisions-for-approval.md) |

Registers: [dependencies](../registers/dependency-register.md), [licences](../registers/licence-register.md), [known issues](../registers/known-issues.md).

## Summary of the recommendation
- **Stack:** headless C++20 libraries + JUCE 8 shell + Objective-C++ platform layer; SQLite (WAL, FTS5); USearch ANN; ONNX Runtime with CoreML; out-of-process analysis worker.
- **Core model:** originals are read-only and never deleted from the database automatically; every classification is an assertion with source and confidence, and user values are protected by code *and* database triggers; virtual samples are (source + immutable, content-addressed recipe) and render deterministically.
- **Audio:** lock-free real-time engine with band-limited sinc voices and declicking; separate float64 deterministic offline renderer; DSP-Lab methodology for measurement.
- **AI:** hybrid — filename evidence + gated DSP features + CLAP embeddings + small trained heads + an on-device personal head trained only on request; no non-commercial models; accuracy claims only after evaluation on a labelled reference set.
- **Reuse from Paula's Revenge:** algorithms (YIN, transient detection, Akai/Akaizer stretch, oversampler, SVF, SPSC queue, WAV/AIFF/REX2 readers, ONNX/CI recipes) ported to float with new tests; not its int16 data model, editor component, playback engine or locking pattern.

## Evidence produced in Phase 0
- `python3 tools/phase0/check_schemas.py` — 44 checks pass: the schema loads; triggers protect recipes and user values; deleting folders never deletes samples; the §9 example searches use indexes (indicative times at 1M synthetic rows in [08 §5](08-database-schema.md)); 8 valid recipes accepted and 8 invalid ones rejected; canonical recipe hashes are stable and distinct.
- Paula's Revenge reviewed at commit `e9348ec` (read only); DSP-Lab reviewed at `beaf816` and `development/m1-core@1283e53` (read only).
