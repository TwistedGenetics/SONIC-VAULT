# Shared architecture specification

This is the single authoritative architecture reference for parallel development (D-29).
- **Base.** It does not replace the Phase 0 architecture. That is still the approved design, and this document indexes it.
- **Additions.** It adds the module boundaries and rules that let streams A to F work at the same time.
- **Precedence.** Where a stream's design document disagrees with this file or with Phase 0, this file and Phase 0 win, until the lead changes them through a reviewed pull request.

## 1. Authoritative sources

| Topic | Document |
|---|---|
| Layers, dependency rules, processes and threads, data flows, identity | [Phase 0 doc 05](../phase-0/05-architecture-overview.md) |
| AI models and classification design | [doc 07](../phase-0/07-ai-model-comparison.md) |
| Database schema (all tables, including recipes, virtual samples, collections, saved queries, pack projects, export jobs, embeddings, ANN indexes) | [doc 08](../phase-0/08-database-schema.md), `schema/sonic_vault.sql` and `schema/migrations/` |
| Processing recipes (fixed stage order, pitch model, versioning) | [doc 09](../phase-0/09-processing-recipe-spec.md), `schema/recipe.schema.json` |
| Virtual samples, virtual folders, song and pack projects, portability | [doc 10](../phase-0/10-virtual-folder-architecture.md) |
| Real-time engine, offline renderer, export conversion, drag-out | [doc 11](../phase-0/11-audio-engine-and-rendering.md) |
| Repository layout | [doc 13](../phase-0/13-repository-structure.md) |
| Testing strategy | [doc 15](../phase-0/15-testing-strategy.md) |
| Decisions | [decision register](../registers/decision-register.md), [ADRs](../adr/) |
| Contracts between streams | [INTEGRATION-CONTRACTS.md](INTEGRATION-CONTRACTS.md) |

## 2. Modules and owners

The modules follow doc 13. New modules are created by the stream that owns them, inside its own directory. The full path list is in the [module ownership register](../registers/module-ownership.md).

| Module | Layer | Owner | Status |
|---|---|---|---|
| `sv_core`, `sv_platform`, `sv_audio_io`, `sv_db`, `sv_library`, `sv_search`, `sv_analysis` (existing parts), `sv_engine`, `sv_waveform`, `app/`, `tools/svault` | foundation, domain, audio | Lead / Stream A (Phase 1 code: fixes only) | Phase 1 |
| `sv_virtual` | domain | Stream B | new |
| `sv_search` smart-folder and saved-search additions (new files only) | domain | Stream B | new files beside Phase 1 code |
| `sv_recipe`, `sv_render`, `sv_editor`, `sv_dsp` | domain, audio | Stream C | new |
| `sv_ml`, `sv_analysis` additions (new files only), `tools/model-pipeline` | audio, tools | Stream D | new |
| `sv_similarity` | domain | Stream E | new |
| `sv_export` | domain | Stream F | new |
| `sv_files` | domain | Lead (only writer inside libraries; confirmed operations only) | not started |
| `sv_contracts` | foundation (header-only) | Lead | new: the integration contracts C1 to C7 ([INTEGRATION-CONTRACTS.md](INTEGRATION-CONTRACTS.md)); depends on `sv_core` only |

`sv_editor` is new to doc 13. It holds the editing session: selection, markers, edit history (undo/redo), and the mapping from edits to recipe stages. It has no GUI code, so the editor's engine and its interface stay separate, as the owner asked.

## 3. Rules every stream follows

These rules hold in addition to doc 05's dependency rules.
1. **Libraries stay GUI-free.** Domain and audio libraries never include JUCE GUI headers. `sv_dsp`, `sv_render` and `sv_engine` never include `sv_db`, file-system or ML headers.
   - **`sv_render` has two parts.** Its pure render core has no file-system header and no file I/O: the recipe check, the stages and the encoding to bytes (`renderAudio`, `encodeWav`, the render key).
   - **Only its file-output adapter writes files.** That is the C4 `Renderer` implementation (`FileRenderer`).
   - **And only into the render store.** It writes only into the output directory it is given, which in the application is the C6 render store's staging area. That directory is never inside a library or next to the source.
   - **Keep the adapter in its own source files,** so the rule stays checkable.
   - **C1 access is allowed in the core.** The core may read PCM through the C1 `PcmSource` interface (`sv/contracts/PcmAccess.h`), which includes no file-system header. (Lead's clarification, 2 December 2026, of Stream C's finding.)
2. **Source audio is read-only.** Nothing writes inside a registered library except `sv_files`, for a user-confirmed command. Tests hash every fixture before and after.
3. **Precise editing reads PCM.** The sample editor and renderer read PCM through `sv_audio_io`. The waveform overview cache (`sv_waveform`, quantised levels) is for drawing only, and is never a source for editing, analysis or rendering.
4. **Rendering is deterministic.** A render is a pure function of (source content hash, recipe hash, render settings, renderer version). The same inputs give byte-identical output on the same build and platform. Floating-point differences between platforms are measured and documented, not assumed away.
5. **Recipes are immutable and content-addressed** (doc 09). An edit creates a new recipe; history records the sequence.
6. **Provenance.** Every automatic value records the method and version that produced it ([method-version register](../registers/method-version-register.md)). User-confirmed, overridden, locked or rejected values are never overwritten by automatic ones.
7. **Local only.** No network at run time, no telemetry, no mandatory cloud. Models are user-installed files with checksums. Inference runs on the Mac (Core ML or another local runtime, subject to the licence register).
8. **Schema through the lead.** Streams propose schema under `schema/proposed/`. Only the lead adds files to `schema/migrations/` and registers them in `modules/sv_db` (see the [migration register](../registers/migration-register.md)).
9. **Licences first.** A dependency or model is recorded in the dependency and licence registers before it is merged. GPL, AGPL and non-commercial code or weights are excluded without an approved commercial licence.
10. **Threading.** The audio thread never locks, allocates, frees or touches disk, database, network or ML. Interface-thread work stays within the SV-R26 rules: no disk or database waits, and no I/O inside write transactions.

## 4. Shared data

| Data | Owner | Readers |
|---|---|---|
| Library catalogue (`sample_files`, `sample_features`, attributes, labels, tags) | Lead (Phase 1) | everyone |
| Collections, virtual folders, groups, smart folders, saved queries (`collection_nodes`, `collection_items`, `saved_queries`, 0002's groups and icons) | Stream B | A (GUI), F |
| Recipes, virtual samples, recipe history (`recipes`, `virtual_samples`, `virtual_recipe_history`) | Stream C | B, F |
| Model registry, embeddings, feature vectors (`ml_models`, `embeddings`, `feature_vectors`) | Stream D | E |
| ANN indexes, near-duplicate groups (`ann_indexes`, `duplicate_groups` for near duplicates) | Stream E | B (smart folders), GUI |
| Pack projects, export jobs and items, rendered-audio cache (`pack_projects`, `export_jobs`, `export_items`, `cache_entries` for renders) | Stream F | B |

These tables already exist in schema 1 (doc 08). Changes to them follow rule 8.
