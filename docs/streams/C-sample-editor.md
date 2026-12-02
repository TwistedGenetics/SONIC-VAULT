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

## Status

*1 December 2026, first increment, branch `phase-3/sample-editor` (from `develop` `b4693c3`). Not
reviewed yet; nothing integrated.*

**Done and tested** (order of work items 1–4, part of 5 and 6, item 7 draft):
- Architecture and Paula's Revenge review: [ARCHITECTURE.md](../research/editor/ARCHITECTURE.md),
  [PAULAS-REVENGE-REVIEW.md](../research/editor/PAULAS-REVENGE-REVIEW.md),
  [ADR-PROPOSALS.md](../research/editor/ADR-PROPOSALS.md). Nothing copied from Paula's Revenge.
- `sv_recipe` (`recipe/1.0.0`, canonical form `recipe-canonical/1`): model, strict reading,
  validation (schema + doc 09 §4), canonical JSON, SHA-256, schema versions.
- `sv_dsp`: deterministic maths, fade curves `tg.fade/1`, zero crossings `tg.zero-crossing/1`, the
  stretch adapter interface (no library).
- `sv_render` 0.1.0: stages 1, 2, 4, 7 (points only), 8, 9, 10 (peak); WAV 16/24/32-bit integer and
  32-bit float; render key; contract `render/1.0` file renderer. Other stages are refused.
- `sv_editor`: edit session (markers, crop, silence trim, reverse, loops, fades, gain, normalise,
  zero-crossing snap, undo/redo with gestures) and audition of the processed render.
- [S-5 evaluation plan](../research/editor/S5-EVALUATION-PLAN.md); [mockup draft 1](../../design/editor/README.md).

**Tests:** `sv_tests_editor`, 24 test cases, 92,302 assertions: GCC 13.3 (passed), clang 18.1.3
(passed), GCC 13.3 with ASan + UBSan (passed, no reports). Independent references: CPython `repr` and
`json.dumps`, jsonschema 4.26.0 plus the Phase 0 semantic rules, a NumPy renderer (16 cases
byte-identical), analytic expectations.

**Not done:** breakbeat slicing prototype; true-peak and loudness normalisation; DC, channel modes,
pitch, stretch, effects, loop crossfade; dither, SRC and other formats; GUI code; macOS and Windows
runs; any schema proposal (none needed yet).

**Limitations:** sources are decoded whole into memory until the C1 random-access reader exists;
cross-platform byte identity is expected but measured on Linux x86-64 only.

### Editor mockups (D-31)

*2 December 2026, branch `phase-3/editor-mockups`.* Three GUI directions for the pop-up editor, for
the owner's choice before the editor GUI is built: A Studio, B Modular rack, C Break workstation, all in
Modular Dark (D-03). Pages, PNGs at 1x and 2x, the generator and the render tool are in `design/editor/`;
the comparison, proposals P-1 to P-12 (larger text, extra colours, stage colours, slicing as a tool,
per-slice recipes, stretch-mode mapping to schema 1.0.0, Save / Render to store / Export…, the MIDI
input line), the checklist against the independent reviewer's Review 01 and the rebuild steps are in
[design/editor/README.md](../../design/editor/README.md). Waveforms are drawn from synthesised audio. No
product code changed.
