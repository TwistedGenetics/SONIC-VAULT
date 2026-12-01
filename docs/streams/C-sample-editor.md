# Stream C — Non-destructive sample editor

**Branch:** `phase-3/sample-editor` (from `develop`; PR into `develop`). **Owns:** `modules/sv_recipe/`, `sv_render/`, `sv_editor/`, `sv_dsp/`, `design/editor/`, `docs/research/editor/`, `schema/proposed/C-*`, `tests/streams/editor*`, this file.

## Scope (the owner's list)
High-resolution PCM waveform inspection; stereo and mono display; sample-accurate zoom; trim and crop; start and end markers; fade in and out; gain; normalisation; reverse; pitch adjustment; time stretching; loop points; zero-crossing tools; breakbeat slicing; undo and redo; non-destructive processing recipes; virtual sample variants; original-file protection; auditioning processed samples; deterministic rendering.

## Rules specific to this stream
- **Engine and GUI are separate.** `sv_recipe` (model, canonical JSON, hash, validation, migration; doc 09), `sv_render` (deterministic offline renderer), `sv_dsp` (processing), `sv_editor` (session: selection, markers, edit history, edits to recipe stages). No GUI code in any of them.
- **Never** use the quantised waveform overview cache as a source for editing; read PCM (contract C1).
- **Paula's Revenge is read only.** Review it for reusable algorithms, record the assessment, and copy only with a provenance header (repository, path, commit) after a licence and correctness check. Do not modify it.
- **Pitch and time stretching:** an adapter interface first; library choice by the S-5 evaluation (D-11) and the licence register (no GPL: Rubber Band only under a commercial licence, which needs owner approval).

## Order of work
1. Editor architecture document (engine/GUI split, data flow, precision, determinism, threading, undo model) and Paula's Revenge review notes.
2. `sv_recipe` per doc 09 and `schema/recipe.schema.json`.
3. `sv_render` with trim, crop, fades, gain, normalise and reverse; golden-hash determinism tests.
4. `sv_editor` session: markers, loop points, zero-crossing search, selection, undo and redo.
5. Breakbeat slicing (onset detection to virtual slices) prototype with an annotated synthetic break set.
6. Stretch and pitch adapter interfaces; S-5 evaluation plan.
7. Editor GUI mockups for owner approval.

## Acceptance criteria (draft, for review)
- Renders byte-identical for the same render key (contract C4) across repeated runs; cross-platform differences measured and documented.
- Every operation's output checked against an independent analytic expectation (not the implementation itself), sample-accurate at boundaries.
- Undo and redo restore exact recipe states.
- Sources hashed before and after every operation (unchanged).
- No new dependency without register rows.

## Integration dependencies
Phase 1 PCM access (C1). Provides C4 (to F and audition). Uses F's render cache (C6) when it exists.
