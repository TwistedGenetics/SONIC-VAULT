# ADR-0003 — Immutable, versioned, deterministic recipes

Status: **Accepted** 2026-11-30 (owner authorised Phase 1 on the Phase 0 architecture).

## Context
Virtual samples must reproduce their edited audio exactly, years later, for export and for packs; several independent variations of one source must coexist; undo must be reliable; a crash must never leave a half-written edit.

## Decision
- A recipe is a JSON document validated by `schema/recipe.schema.json` (JSON Schema 2020-12). Its identity is the SHA-256 of its canonical serialisation (sorted keys, normalised numbers, UTF-8, no insignificant whitespace).
- Recipes are **immutable rows**. Editing produces a new recipe; a virtual sample points at its current recipe and keeps a history list. Packs and export manifests pin recipe hashes.
- Every recipe records `engine.render_version`. Each DSP stage has a versioned algorithm ID (e.g. `"resampler": "tg.sinc.kaiser/1"`). Old algorithm versions stay callable, or the user is told that a recipe will render differently and is shown a comparison.
- The offline renderer is a pure function of (source PCM, recipe, render settings). No fast-math, no unseeded randomness, no thread-order dependence. Same build + same platform ⇒ bit-identical output, enforced by hash-based regression tests.

## Consequences
+ Exact reproducibility, cheap duplication (copying a virtual sample copies a hash), safe undo. − Recipe rows accumulate; a background compactor removes unreferenced recipes older than the undo horizon (never ones referenced by packs or exports).
