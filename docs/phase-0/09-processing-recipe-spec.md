# 09 — Non-destructive processing recipe specification (v1.0.0, proposal; 1.1.0 in section 5.1)

Machine-readable schema: [`schema/recipe.schema.json`](../../schema/recipe.schema.json) (JSON Schema 2020-12). Examples: [`schema/examples/`](../../schema/examples/) — the seven Reese variations from §16 of the master specification plus a break stretched from 136 to 170 BPM with the Akai CLASSIC character stretch; [`schema/examples/invalid/`](../../schema/examples/invalid/) holds eight recipes that must be rejected. All are checked by `tools/phase0/check_schemas.py`.

## 1. Principles
1. A recipe contains **everything that affects the rendered audio and nothing else** (no zoom level, selection, window position — UI state is stored beside the virtual sample, not in the recipe, so it never changes the hash).
2. Recipes are **immutable**; editing creates a new recipe. Identity = SHA-256 of the canonical JSON (sorted keys, no whitespace, UTF-8, shortest round-trip number formatting, NaN/Infinity forbidden).
3. The renderer uses only explicit values. There are no hidden defaults that could change between versions: every stage is present, with neutral values when unused.
4. Every algorithm is named and versioned (`tg.sinc.kaiser/1`, `signalsmith.stretch/1.1`, `tg.svf/1`). A renderer that cannot reproduce a pinned version must warn before rendering.
5. Positions in the source are in **source frames**; the renderer maps them through every stage to output frames (the marker-remapping idea from Paula's Revenge `pitchBy`, generalised).

## 2. Fixed stage order

Only the effects block (stage 6) is reorderable; everything else has a fixed place so that results are predictable and comparable.

| # | Stage | Recipe field | Notes |
|---|---|---|---|
| 1 | Decode source to float64, verify `audio_hash` | `source` | Refuses to render a changed source (offer relink/accept). |
| 2 | Region (trim/crop; "remove leading/trailing silence" sets these) | `region.start_frame/end_frame` | |
| 3 | DC removal | `region.dc_remove` | |
| 3b | Channel configuration | `channels` | preserve, mono sum, left, right, swap, mid, side, mono→stereo; per-channel polarity. |
| 4 | Reverse | `region.reverse` | |
| 5a | Pitch | `pitch` | `repitch` (sampler-style, band-limited sinc, duration ÷ ratio) or `shift`/`shift_formant` (stretcher, duration kept). |
| 5b | Time | `time` | none / ratio / bpm_sync / fit_frames; transparent or Akai/Akaizer character algorithms. |
| 6 | Effects chain | `effects[]` | filter, EQ, compressor, saturation, soft clip, transient shaper, stereo width, vintage sampler. Each with `id`, `bypass`, `algorithm`, `params`. |
| 7 | Loop crossfade (baked) | `loop` | Loop points mapped to output frames and written to `smpl`/`acid` chunks on export. |
| 8 | Fades and amplitude envelope | `envelope` | Fade lengths in output frames; curves linear / equal-power / exponential / logarithmic / S-curve. |
| 9 | Gain | `level.gain_db` | |
| 10 | Normalisation | `level.normalise` | none / peak / true peak / loudness (with true-peak ceiling). |
| — | Export conversion (not part of the recipe) | export settings | Sample-rate conversion, channel format, word length with dither, encoder, optional silence removal. |

## 3. Pitch model (spec §14)

| Quantity | Where it lives | Saved in the recipe? |
|---|---|---|
| Original detected pitch | `sample_features.f0_hz/detected_midi` (+ confidence, gate) | No — analysis data, may be recomputed |
| Assigned root note | `pitch.root_note {midi, source}` | Yes |
| Auditioned MIDI note | engine state only | **Never implicitly** — only via the explicit "Capture pitch" command |
| Semitone transposition | `pitch.transpose_semitones` | Yes — used by the renderer |
| Fine tuning | `pitch.fine_cents` | Yes — used by the renderer |
| Selected/captured pitch | `pitch.target_note` | Yes — must equal `root_note + transpose` (semantic check) |
| Final rendered pitch | derived: `root_note + transpose + cents/100` | No (shown in the inspector) |
| Pitch mode | `pitch.mode`: `repitch` (changes duration) / `shift` / `shift_formant` (keep duration) | Yes |

Pitch ratio `ρ = 2^((transpose_semitones + fine_cents/100) / 12)`. Output duration `= region_length × (1/ρ if mode = repitch, else 1) × time_ratio`. For `bpm_sync`, `time_ratio = (source_bpm × ρ_repitch) / target_bpm` where `ρ_repitch = ρ` in repitch mode and 1 otherwise — so a repitched loop still lands on the target tempo.

## 4. Semantic rules (enforced in addition to the JSON Schema)
1. `0 ≤ region.start_frame < region.end_frame ≤ source.frames`.
2. If both `root_note` and `target_note` are present: `target_note − root_note.midi = transpose_semitones`. `target_note` requires `root_note`.
3. `time.mode` requires its parameters (`ratio`; `source_bpm` + `target_bpm`; `target_frames`).
4. Effect stage `id`s are unique (UUIDs; they keep UI selection and automation stable across reorders).
5. Enabled loop: `region.start ≤ loop.start < loop.end ≤ region.end`; crossfade not longer than the audio before the loop start or half the loop.
6. Unknown fields are rejected (`additionalProperties: false`), so a typo can never be silently ignored.

## 5. Versioning and migration
- `schema_version` follows semantic versioning. Minor versions may add optional fields with neutral defaults; a major version requires a migration function `v1 → v2` that is itself tested on every stored example.
- `engine.render_version` pins the renderer behaviour; the render regression suite keeps a golden output hash for every example recipe per platform.

### 5.1 Schema 1.1.0 (ADR-0041, 29 December 2026; proposed, switched off in the app)
Break to tempo by slices. A recipe has version 1.1.0 exactly when it uses it; every other recipe stays 1.0.0 with the same bytes and hash.

| Member | Rule |
|---|---|
| `time.algorithm` = `slices` | with `time.mode` `ratio` or `bpm_sync`; without `akai`, `transient_preserve`, `target_frames` and the unused one of ratio and tempos |
| `time.slice_points` | 2 to 4,096 source frames at `source.sample_rate`, strictly ascending, inside the region, the first equal to `region.start_frame` |
| `time.tail` | `gap` or `repeat`, required |
| `engine.algorithms.stretcher` | `tg.slicefit/1`, or `tg.slicefit/2` with `tail` = `gap` only; required |

Meaning: [SLICEFIT-SPEC.md](../research/editor/SLICEFIT-SPEC.md), [SLICEFIT2-SPEC.md](../research/editor/SLICEFIT2-SPEC.md). Examples: `schema/examples/v1_1/`. The 1.0 schema, kept beside them, refuses each of them.

## 6. Example: the seven Reese variations of §16
All reference the same source (`Dark_Jungle_Reese_Bass_F#_174.wav`, 2.0 s, 44.1 kHz stereo, root F#1 = MIDI 30 in the C4 = 60 convention):

| Example file | What differs from `reese_fsharp.json` |
|---|---|
| `reese_f.json` | `target_note` 29, `transpose_semitones` −1 (repitch) |
| `reese_g.json` | `target_note` 31, `transpose_semitones` +1 |
| `reese_reverse.json` | `region.reverse = true`, exponential fade-in |
| `reese_distorted.json` | tape saturation (18 dB drive, 4× oversampling) → soft clip; true-peak normalise to −1 dBTP |
| `reese_short.json` | region shortened to 0.6 s, 100 ms equal-power fade-out |
| `reese_filtered.json` | 24 dB/oct low-pass at 900 Hz; a bypassed low-shelf EQ stage (shows bypass) |

Each has a distinct canonical hash; editing one creates a new recipe row and never touches the others (spec §16).
