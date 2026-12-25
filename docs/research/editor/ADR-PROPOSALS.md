# Decisions proposed for ADRs (Stream C)

Each is implemented on `phase-3/sample-editor` and needs review before integration. The lead assigns
ADR numbers (docs/adr/README.md is lead-owned); the text below can become the ADR files.

## P-1 Canonical recipe form `recipe-canonical/1`

**Context.** ADR-0003 makes a recipe's identity the SHA-256 of its canonical serialisation; doc 09
§1.2 says "sorted keys, no whitespace, UTF-8, shortest round-trip number formatting". Two details were
open: how numbers are typed, and whether absent optional members are filled in.

**Decision.**
- Keys sorted by code point; no whitespace; strings escaped as Python's
  `json.dumps(ensure_ascii=False)` does (`"`, `\`, and U+0000–U+001F only).
- Numbers are written by **schema type**: "integer" members as integers (`88200`, also when read as
  `88200.0`); "number" members as the shortest round-trip decimal in CPython `repr` layout (`0.0`,
  `136.0`, `1e-05`). So `"fine_cents": 0` and `"fine_cents": 0.0` are the same recipe. `-0.0` is
  written `0.0`.
- **Absent and null are kept apart**, and absent optional members are not filled with defaults: a
  stored recipe always re-serialises to its stored bytes, even after a minor schema version adds
  optional members. Recipes made by this build are complete (`makeNeutral`): every member the
  renderer reads is explicit (doc 09 §1.3).
- Strict reading: duplicate keys, invalid UTF-8 and unknown members are errors.

**Consequences.** The Python Phase 0 tools reproduce canonical recipes byte for byte
(`json.dumps(sort_keys=True, separators=(",", ":"), ensure_ascii=False)` of the parsed canonical form
is the identity; tested). Hand-written recipes with integer literals in "number" members hash
differently in the Phase 0 checker until it applies the same typing (finding for the lead).

## P-2 Render key and deterministic arithmetic

**Decision.**
- Render key = (verified `source.audio_hash`, recipe hash, settings hash, renderer version); file
  name = SHA-256 of `sv-render-key/1\n` + the four fields each followed by `\n`. Settings are hashed
  with every value explicit (`sv-render-settings/1:` + canonical JSON).
- Hashed render paths use only IEEE-754 `+ − × ÷`, exact power-of-two scaling and round-to-nearest;
  `exp`, `sin` and dB-to-gain are computed by `sv::dsp::det` series, not the C library.
- Stream C targets build with `-ffp-contract=off`; no fast-math anywhere (already a project rule).

**Why.** doc 11 §2.1 forbids C-library maths whose results differ between platforms in hashed paths
without a documented tolerance. Computing them from correctly rounded operations removes the
difference instead of documenting it. Cost: a few ulp of accuracy against the C library (measured:
≤ 1 ulp exp, ≤ 3 ulp sin, ≤ 20 ulp dB gain).

**Still to measure:** the golden hashes on macOS arm64 and Windows (CI).

## P-3 Fade curves `tg.fade/1` and their placement

**Decision** (for review by the DSP authority).
- Curves on x ∈ [0, 1], g(0) = 0, g(1) = 1, non-decreasing: linear `x`; equal power `sin(πx/2)`;
  S-curve `sin²(πx/2)`; exponential `(e^(kx) − 1)/(e^k − 1)` with `k = 5 · 4^shape` (shape −1…1,
  default 0: −22 dB at the midpoint); logarithmic `1 − expo(1 − x)`.
- Fade-in over N output frames: frame k gets g(k/N), so the first frame is silent and the frame after
  the fade has gain 1. Fade-out: the k-th frame from the end gets g(k/N), so the last frame is silent.
  The fade-out is the time-reverse of the fade-in. Overlapping fades multiply.
- A fade longer than the output is an error (proposed semantic rule); the editor shortens fades when
  the region shrinks.

**Alternatives.** Paula's Revenge's linear fades (`t` and `1 − t`, the fade-out never reaching zero)
were not kept. Exponential defined as dB-linear ramps would need a floor and a step at zero.

## P-4 Word-length conversion convention

**Decision.** `q = round-half-even(x · 2^(b−1))`, clipped to `[−2^(b−1), 2^(b−1) − 1]` with clipped
samples counted; float output keeps values above 1.0 and counts them. This is the inverse of the
decoders' `q / 2^(b−1)`, so unchanged 16-bit material round-trips exactly. No dither in renderer
0.1.0; TPDF dither seeded by the render key comes with export work.

**Consequence.** +1.0 (peak normalisation to 0 dBFS) clips by one step in integer formats; the editor
should default to a lower target (owner decision).

## P-5 Unimplemented stages are refused

**Decision.** A renderer refuses (`unsupported_stage`) a recipe that uses a stage it does not
implement, and refuses a recipe pinned to a renderer version it does not reproduce exactly unless the
caller has warned the user (`acceptVersionMismatch`). Nothing is rendered approximately. This keeps
"the same render key gives the same bytes" true across renderer versions.

## P-6 Repitch with r8brain (`r8brain.24/7.7`), amending ADR-0004

**Context.** ADR-0004 (proposed) plans an own polyphase windowed-sinc for the repitch stage. The lead
asked for repitch on the already registered r8brain-free-src dependency (MIT, used by audition).

**Decision.** Stage 5a repitch resamples each channel from R to R / ratio with
`r8b::CDSPResampler24::oneshot` (latency removed), ratio `2^((st + ct/100)/12)` from deterministic
arithmetic, output length `round-half-even(n / ratio)`. The algorithm id `r8brain.24/7.7` is pinned in
`engine.algorithms.resampler`; recipes pinning another resampler are refused for repitch unless the
user is warned.

**Consequences.** Measured: frequency within 2e-5 of the analytic ratio, level within 0.01 dB, a
tone pushed above Nyquist below −100 dBFS. Byte-identical per build and platform; not across C
libraries (r8brain's filter design uses `sin`/`cos`/`exp`). The real-time voices can use the same
library for audition, so audition and export of a repitch agree.

## P-7 Slices are session state; virtual slices are recipes

**Decision.** Slice points are not a recipe member (the schema has none): the session holds them,
with undo. "Create virtual slices" makes one complete recipe per slice (region = the slice, loop off,
fades fitted, every other stage as the sliced recipe), so each slice is an ordinary virtual sample.
Onsets come from `tg.onset.flux/1` (an analysis method, recorded with its version) and are snapped back
to a zero crossing within 0.3 ms.

**Alternative.** A `slices` member in the recipe would change the hash of the sliced sample whenever
a slice moves, though the audio does not change; the schema would need a minor version.

## P-8 Storing slice points (and per-slice overrides) across sessions

**Context.** Slices are session state (P-7); the lead routes their storage with Stream B's schema.

**Proposal.** A small table, not a JSON field, because slices are edited one by one, can be many
(64+), and per-slice overrides (mockup C) belong to them:

```sql
CREATE TABLE virtual_slices (                 -- slice points of a virtual sample (not render input)
    virtual_id      INTEGER NOT NULL REFERENCES virtual_samples(id) ON DELETE CASCADE,
    seq             INTEGER NOT NULL,         -- 0-based order
    start_frame     INTEGER NOT NULL CHECK (start_frame >= 0),   -- source frames
    detector        TEXT,                     -- 'tg.onset.flux/1', 'grid', 'equal', 'user'
    strength        REAL,                     -- onset strength 0..1 when detected
    transpose_semitones INTEGER, fine_cents REAL, gain_db REAL, reverse INTEGER CHECK (reverse IN (0,1)),
    PRIMARY KEY (virtual_id, seq)
) WITHOUT ROWID;
```

Overrides (NULL = as the sliced sample) are copied into each slice's own recipe when virtual slices
are created; they never change the sliced sample's recipe or hash. Alternative: a `slices` array in
the virtual sample's view-state JSON (simpler; no per-slice queries; overrides harder to validate).

## P-9 Recipe 1.1: percussive and tonal stretch modes

**Context.** D-11 lists the modes transparent, percussive, tonal, Classic Akai and repitch; recipe
1.0.0's `time.algorithm` has `transparent` and the Akai modes only. The mockups show all five.

**Proposed schema change (lead-owned files; minor version 1.1.0).**
- `time.algorithm` gains `"percussive"` and `"tonal"`. They are presets of the transparent stretcher
  chosen by S-5 (for example window length and transient handling), pinned by
  `engine.algorithms.stretcher`; a 1.0 reader rejects them, which is correct (it cannot render them).
- "Repitch" as a mode in the interface is not a time algorithm: it maps to `pitch.mode = repitch`,
  `time.mode = none` (or `bpm_sync` with the derived ratio of doc 09 §3), so no schema value is added.
- AKAIZER stays in the enum but is not offered while its licence question is open.
- Migration 1.0 → 1.1: none (additions only); `schema_version` becomes `1.1.0` only in recipes that use
  a new value, so existing hashes do not change.

## P-10 Doc 09 §4.5, crossfade room in rendered order (wording for the lead)

Replace the last clause of §4.5 with:

> 5. Enabled loop: `region.start ≤ loop.start < loop.end ≤ region.end`. The crossfade, converted to
> output frames (`round-half-even(crossfade_frames / pitch ratio)`), must fit in the rendered order:
> it may not be longer than the output frames before the mapped loop start, nor half the mapped loop.
> Without reverse or repitch this is the source-order rule; with reverse, the audio before the loop in
> the output is the audio after the loop in the source.

`check_schemas.py`'s rule stays as a necessary condition; the renderer checks the full rule
(`loop_crossfade_no_room`).

## P-11 Keyboard and MIDI audition of processed samples

**Plan (engine; nothing on the audio thread allocates).**
1. The session renders the recipe once (worker, render key K) and hands the clip to the engine.
2. A note-on for MIDI note k plays that clip at rate `2^((k − root)/12)` through the real-time voice
   resampler (`sv_engine`, Phase 3a; the polyphase design of ADR-0004 or r8brain-backed
   pre-computation), from pre-allocated voices; a key press needs no render. The capture command
   (`captureTargetNote`) is the only way a played note reaches the recipe.
3. "Keep length" modes cannot be played by rate change: notes are rendered on a worker per distinct
   note (render keys with the note's transpose), cached (C6), and played when ready; the first press
   of a new note waits for its render, which the interface shows.
4. Session API sketch: `KeyboardPlan keyboardNote (int midi) const` returning
   `{ renderKey, playbackRate, needsRender }`; the engine side is `AuditionEngine::play (clip, loop,
   startFrame)` plus a per-voice rate (to add in `sv_engine`, owner Stream A / lead).

**Status (14 December 2026, for the beta; the lead's request).** Built without the per-voice rate:
the render is made once per recipe on a worker, and each note's clip is that render resampled with
r8brain at the note's rate (the "r8brain-backed pre-computation" of step 2), made on a worker when the
note is first pressed and cached (256 MB). The engine is unchanged, so the keyboard is monophonic and
velocity is not applied; "Keep length" modes do not render yet (renderer 0.3.0), so step 3 does not
arise. `sv/editor/KeyboardAudition.h` (`planKey`, `noteClip`, the computer keyboard),
`app/gui/EditorHost.cpp` (the clips, MIDI), GUI-DEVIATIONS I-5 and K-1 to K-7. The session API of
step 4 was not needed: the host plans the key from the recipe's root and the window's mode.
