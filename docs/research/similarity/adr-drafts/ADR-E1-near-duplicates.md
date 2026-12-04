# ADR draft E1: near duplicates by own fine-structure fingerprint, kept apart from exact duplicates

Status: **Draft** by Stream E, 1 December 2026, for review. The lead assigns the ADR number when it moves to `docs/adr/`. It becomes Accepted only with owner approval.

## Context
F-32 and R-21 ask for near duplicates, clearly separate from exact and audio-identical duplicates. They must survive gain, trims, sample-rate conversion, lossy re-encoding, moderate noise and mild EQ, including on short one-shots.

The Phase 0 notes named Chromaprint, as "LGPL". Its packaged 1.5.1 copyright file says its own code is MIT, with a bundled LGPL-2.1+ resampler. It is designed for identifying music, not one-shots.

## Decision (proposed)
- **Method.** An own spectral fine-structure fingerprint (`fingerprint/0.1-proto` → `1.0` at integration), described in ARCHITECTURE.md §4.2.
  - **Pipeline.** Candidates come from nearest neighbours (C2 embedding, or a 66-d summary vector), then fingerprint verification, then star groups with no chaining.
  - **Shown as** "Near duplicate" (proposed), with a score and a likely relation. F-32's text says "similar", which would collide with musically similar samples; changing that wording is an owner decision.
- **Four kinds, never blurred** (Independent Review 01; ARCHITECTURE.md §3).
  - `exact` comes from `content_hash`, `audio` from `audio_hash`, `near` from fingerprint verification.
  - **Musically similar** samples (embeddings) are never a duplicate kind.
  - Each pair gets the most specific kind only (`classifyPair`), so a pair in an exact or audio group is not listed as near.
- **Invariant.** Nothing is deleted, moved or merged automatically. No duplicate kind offers a delete action; groups are suggestions (tested in `test_kinds.cpp` and `test_schema_proposal.py`).
- **User decisions** about pairs are stored per `audio_hash` pair, as history, and every recomputation honours them (`schema/proposed/E-near-duplicates.sql`).
- **Fingerprint storage.** Fingerprints are a rebuildable cache keyed by `(audio_hash, method_version)`, computed in the scan's decode stage and bounded by a byte budget.

## Consequences
- **Measured on generated audio** (sandbox; RESULTS.md §1), TEST recall at the DEV-chosen operating points:
  - at FPR ≤ 1 %: 0.958, against 0.818 for the band-difference baseline;
  - at FPR ≤ 0.1 %: 0.813.
- **Known false positives.** Same-note tonal synth sounds (L1). "Near duplicate" means practically indistinguishable spectral content, not proven common origin.
- **Not covered.** Pitch-shifted variants need B-13's separate verification.
- **Size.** About 10 kB per fingerprinted second (measured, packed). A cache budget is needed.
- **Integration.** A scanner hook (Phase 1 code, the lead's or Stream A's) is needed to avoid a second decode.

## Alternatives
- **Chromaprint:** music identification; licence of a build depends on its FFT and resampler.
- **Haitsma–Kalker band differences:** measured weaker under noise and lossy coding on stationary sounds.
- **Waveform cross-correlation only:** needs both files decoded for every pair.
- **Embedding distance only:** cannot tell "same source" from "similar sound".
