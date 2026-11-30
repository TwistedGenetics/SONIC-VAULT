# 13 — Proposed repository structure

Phase 0 creates `docs/`, `schema/`, `design/` and `tools/phase0/` only. The rest is created in Phase 1, module by module.

```text
SONIC-VAULT/
├── README.md                      overview, status, build quick start
├── AGENTS.md / CLAUDE.md          engineering rules for AI-assisted work (from §2 of the spec)
├── CMakeLists.txt  CMakePresets.json  cmake/          build (Phase 1)
├── app/                           JUCE application shell: main, windows, menus, workspace layouts
├── modules/
│   ├── sv_core/                   ids, Result/Error, logging, threading, lock-free queues, memory hooks
│   ├── sv_platform/
│   │   ├── include/               plain C++ interfaces (bookmarks, volumes, watcher, trash, drag-out)
│   │   ├── mac/                   Objective-C++ implementations
│   │   └── win/                   (later)
│   ├── sv_audio_io/               decoder registry, decoders, encoders, peak files, REX2
│   ├── sv_dsp/                    resampler, filters, EQ, dynamics, saturation, stretch adapters, dither, loudness
│   ├── sv_analysis/               features, pitch, key, tempo, onsets, loop detection, fingerprints
│   ├── sv_ml/                     runtime wrapper, model registry, embeddings, heads, fusion, NL parser
│   ├── sv_db/                     connection pool, migrations, repositories, FTS tokenizer, backup
│   ├── sv_library/                registration, scan pipeline, watcher, relink, health report
│   ├── sv_search/                 query model, query builder, ANN index, smart folders
│   ├── sv_recipe/                 recipe model, canonical JSON + hash, validation, migrations
│   ├── sv_virtual/                virtual samples, collections, pack projects
│   ├── sv_render/                 deterministic offline renderer
│   ├── sv_engine/                 real-time audition/sampler engine, MIDI, keyboard
│   ├── sv_export/                 export jobs, naming templates, ZIP, manifests
│   ├── sv_files/                  confirmed physical file operations (the only writer to libraries)
│   └── sv_gui/                    design system (tokens, components), views, panels
├── workers/sv-analysis-worker/    helper process (decode untrusted files, features, inference)
├── tools/
│   ├── svault/                    command-line tool (scan, query, render, export) — DSP-Lab adapter
│   ├── phase0/                    schema checks (this branch)
│   └── model-pipeline/            Python: training heads, exporting ONNX, evaluation reports
├── tests/
│   ├── unit/                      Catch2, per module
│   ├── integration/               scan→search→collect→export scenarios, crash/recovery, offline drives
│   ├── dsp/                       DSP-Lab profiles + manifests, golden render hashes
│   ├── gui/                       screenshot baselines and layout assertions
│   ├── fuzz/                      libFuzzer targets (decoders, recipe parser, filename parser)
│   └── fixtures/                  GENERATED audio only (scripts, not proprietary samples); manifest of external test sets
├── benchmarks/                    scan, search, ANN, audition latency, render throughput
├── schema/                        SQL migrations, taxonomy, recipe JSON Schema, examples
├── models/                        model cards and download manifests (SHA-256, licence) — never weights
├── design/
│   ├── mockups/                   approved and candidate mockups (HTML), screenshots
│   ├── tokens/                    design tokens (JSON) exported to C++ by a generator
│   └── icons/                     SVG icon set
├── spikes/                        Phase 0b throwaway experiments (not shipped)
├── third_party/                   vendored sources with LICENSE files and provenance notes
├── docs/
│   ├── phase-0/                   these documents
│   ├── adr/                       engineering decision records
│   ├── registers/                 dependency register, licence register, known issues
│   ├── test-results/              recorded results with commit IDs and environments
│   ├── benchmarks/                recorded benchmark runs
│   └── release-notes/
└── .github/workflows/             CI
```

## Conventions
- **Branches:** `main` is protected; work on `phase-N/<topic>` or `feature/<topic>` branches; PRs for review. Phase 0 is `phase-0/architecture`.
- **Commits:** small, reviewable, one concern each; message says what and why; ends with attribution lines when AI-assisted.
- **No binaries in Git:** audio, model weights, build outputs and secrets are git-ignored; large test sets are fetched by manifest with SHA-256 checks.
- **Provenance:** any file copied from Paula's Revenge or another Twisted Genetics repository starts with a header naming the source repository, path and commit.
- **Releases:** GitHub Releases built by Actions (signed + notarised macOS builds), as with other Twisted Genetics projects.
