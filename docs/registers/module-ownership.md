# Module and file ownership register

Parallel development (D-29). One owner per path. An agent edits only paths its stream owns. For anything else it asks the owner of that path, or the lead for shared files, and does not edit it itself. New files go under the stream's own directories.

| Path | Owner | Notes |
|---|---|---|
| `CMakeLists.txt`, `CMakePresets.json`, `cmake/`, `modules/CMakeLists.txt`, `tests/CMakeLists.txt`, `tests/streams/README.md` | Lead | Streams never edit these: a stream's module is built from its own `modules/<name>/module.cmake`, and its tests from its own `tests/streams/<stream>.cmake` (hooks added for D-29) |
| `.github/workflows/`, `tools/dev/` | Lead | |
| `schema/sonic_vault.sql`, `schema/migrations/`, `modules/sv_db/` | Lead (single schema and migration owner) | Streams propose under `schema/proposed/` |
| `schema/proposed/B-*` | Stream B | |
| `schema/proposed/C-*` | Stream C | |
| `schema/proposed/D-*` | Stream D | |
| `schema/proposed/E-*` | Stream E | |
| `schema/proposed/F-*` | Stream F | |
| `docs/registers/` (all registers), `docs/parallel/`, `docs/architecture/`, `docs/adr/README.md`, `CLAUDE.md`, `AGENTS.md`, `README.md` | Lead | Streams send register rows in their stream report; the lead merges them. ADR files themselves are written by the stream that makes the decision |
| `docs/streams/<stream>.md` | that stream | its brief, status and limitations |
| `docs/phase-1/`, `docs/reviews/` | Stream A | |
| `modules/sv_core`, `sv_platform`, `sv_audio_io`, `sv_library`, `sv_engine`, `sv_waveform`, existing `sv_search` and `sv_analysis` files, `app/`, `tools/svault/`, `tests/unit/` (existing files), `tests/gui/`, `tests/fixtures/` | Stream A (fixes only) | Feature streams do not change Phase 1 code. They ask Stream A or the lead. Lead additions for the contracts: `sv_core`'s `sv/core/Result.h` and `sv_audio_io`'s C1 reader (`PcmReader.h`, `PcmReader.cpp`, `AudioReader::seek`) |
| `modules/sv_virtual/`, `modules/sv_search/src/Smart*`, `modules/sv_search/include/sv/search/Smart*`, `design/organisation/`, new icon files in `design/icons/` (existing icons stay Stream A's), `resources/icons/builtin/`, `tests/streams/organisation*` | Stream B | Checked 2 December 2026 against `61c6728`: the 29 new icons in `design/icons/` and the PNG fixtures in `tests/streams/organisation/fixtures/` fall under these patterns. `resources/icons/builtin/` (named in B's brief; the folder does not exist yet) was added to B on 2 December 2026 by the lead: it holds only the built-in collection icons B ships, and the existing `resources/icon/` app icon stays Stream A's |
| `modules/sv_recipe/`, `modules/sv_render/`, `modules/sv_editor/`, `modules/sv_dsp/`, `design/editor/`, `tests/streams/editor*`, `docs/research/editor/` | Stream C | `docs/phase-0/04` (the Paula's Revenge reuse assessment) is updated through the lead |
| `modules/sv_ml/`, `modules/sv_analysis/src/ml_*`, `modules/sv_analysis/include/sv/analysis/ml_*`, `tools/model-pipeline/`, `prototypes/ai-dsp/`, `docs/research/ai-dsp/`, `tests/dsp/ai-dsp/`, `tests/streams/ai-dsp*` | Stream D | |
| `modules/sv_similarity/`, `modules/sv_similarity_service/` (D-51), `app/gui/SimilarPanel.*`, `app/gui/SimilaritySelfTest.*` (D-51, in A's app tree), `prototypes/similarity/`, `docs/research/similarity/`, `tests/streams/similarity*` | Stream E | the app files are E's; hooks in A's other app files stay minimal and recorded |
| `modules/sv_export/` (including the `sv_export_app` target, D-51), `app/gui/ExportSheets.*` (D-51, in A's app tree), `prototypes/export/`, `docs/research/export/`, `schema/export-profiles/`, `tests/streams/export*` | Stream F | the app files are F's; hooks in A's other app files stay minimal and recorded |
| `tests/fixtures/shared/` | Lead | generators used by more than one stream |
| `modules/sv_contracts/`, `tests/contracts/` | Lead | the integration contract headers C1 to C7 and their tests ([INTEGRATION-CONTRACTS.md](../architecture/INTEGRATION-CONTRACTS.md)). Providers propose changes in their stream report; the lead edits the headers after the consumers' review |

**Each stream's tests** live in `tests/streams/<stream>/` with their own executable defined in `tests/streams/<stream>.cmake` (see `tests/streams/README.md`). Stream names: `organisation` (B), `editor` (C), `ai-dsp` (D), `similarity` (E), `export` (F). A new third-party dependency still goes through the lead (`cmake/SvDependencies.cmake`, `third_party/`) and the registers.
