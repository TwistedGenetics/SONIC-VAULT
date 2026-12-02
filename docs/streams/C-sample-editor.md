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

*2 December 2026, second increment, branch `phase-3/sample-editor`. The first increment (`7876afb`) is
pushed; stream checks run 46768059770 passed. Nothing is integrated into `develop` yet.*

**Done and tested.**
- Architecture, the Paula's Revenge review, ADR proposals P-1 to P-7:
  [ARCHITECTURE.md](../research/editor/ARCHITECTURE.md),
  [PAULAS-REVENGE-REVIEW.md](../research/editor/PAULAS-REVENGE-REVIEW.md),
  [ADR-PROPOSALS.md](../research/editor/ADR-PROPOSALS.md).
- `sv_recipe` (`recipe/1.0.0`, `recipe-canonical/1`): model, strict reading, validation, canonical
  JSON, SHA-256, schema versions. New recipes pin `render_version` 0.2.0 and resampler `r8brain.24/7.7`.
- `sv_dsp`:
  - deterministic maths;
  - fades `tg.fade/1`;
  - zero crossings `tg.zero-crossing/1`;
  - onsets `tg.onset.flux/1`;
  - loop crossfade `tg.loop-xfade/1`, ported from Paula's Revenge with a provenance header;
  - PCM column peaks;
  - the stretch adapter interface.
- `sv_render` 0.2.0:
  - stages 1, 2, 4, 5a repitch (r8brain), 7 (points and baked crossfade), 8, 9 and 10 (peak);
  - WAV 16/24/32-bit integer (no dither or TPDF `tg.tpdf/1`) and 32-bit float;
  - the render key and the `render/1.0` file renderer;
  - every 0.1.0 recipe renders to the same bytes as before.
- `sv_editor`:
  - markers, crop, silence trim, reverse, loops and loop crossfade, fades, gain, normalise;
  - transpose, root note and capture pitch;
  - zero-crossing snap, slices (detect, add, move, remove) and virtual slices;
  - undo/redo with gestures and a labelled history;
  - audition of the processed render.
- Breakbeat slicing evaluation: [SLICING-EVALUATION.md](../research/editor/SLICING-EVALUATION.md).
  - Held-out F 0.981 at ±10 ms, median timing error 0.36 ms.
  - Paula's Revenge's detector reached at most F 0.964 on the same breaks, so it was not ported.
- [S-5 evaluation plan](../research/editor/S5-EVALUATION-PLAN.md).
- [Mockup draft 1](../../design/editor/README.md). The three D-31 mockups come from the design agent
  on `phase-3/editor-mockups`.

**Tests.** `sv_tests_editor`, 34 test cases, 112,513 assertions, all passed on 2 December 2026 at
`9ad4cd8` in three builds:
- GCC 13.3;
- clang 18.1.3;
- GCC 13.3 with ASan + UBSan, with no sanitizer reports.

A repitched render has the same SHA-256 (`1d3aa7ea…`) from GCC and clang on Linux.

**Not done.**
- Pitch shift keeping the length, time stretching, effects, DC removal, channel modes, amplitude
  envelope, true-peak and loudness normalisation.
- Sample-rate conversion on export, AIFF/FLAC, `smpl`/`acid` chunks, RF64.
- The spectrogram data for the editor view.
- GUI code.
- macOS and Windows runs.
- A schema proposal (none needed).

**Limitations.**
- Sources are decoded whole until the C1 random-access reader exists.
- Repitched renders are byte-identical per build and platform but not across C libraries (r8brain's
  filter design).
- Slicing is validated on synthetic breaks only.
