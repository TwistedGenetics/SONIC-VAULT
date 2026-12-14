# Sample editor architecture (Stream C)

Status: **proposal for review** (lead, ChatGPT as DSP authority, owner for the GUI). Branch
`phase-3/sample-editor`. This document describes what is built in this increment and how the rest of
the editor fits around it. Where it disagrees with Phase 0 (docs 05, 09, 10, 11) or with
[SHARED-ARCHITECTURE.md](../../architecture/SHARED-ARCHITECTURE.md), those win until the lead changes
them; the disagreements are listed in §11.

Companion documents: [Paula's Revenge review](PAULAS-REVENGE-REVIEW.md),
[decisions proposed for ADRs](ADR-PROPOSALS.md), [stretch and pitch plan (S-5)](S5-EVALUATION-PLAN.md),
[slicing evaluation](SLICING-EVALUATION.md), [DSP specifications](DSP-SPECIFICATIONS.md),
[what the D-31 mockups need](MOCKUP-ENGINE-GAPS.md).

**Fourth increment (2 December 2026):** the shared contracts adopted (sv::Result; C1 `PcmSource` and
`PcmReader`, with region-only reads; C4 render/1.1 including `convert()`), with no change to any
rendered byte or key digest; the repitch resampler measured against §6 of the DSP specifications and
cross-checked with SciPy; `tg.spectrum/2` for correct low-frequency bands.

**Third increment (2 December 2026):** renderer 0.3.0 with true peak (`tg.truepeak/1`) and true-peak
normalisation, a true-peak reading on every render, spectrogram and spectrum data (`tg.spectrum/1`),
written definitions of DC removal, channel modes, clipping, normalisation, quantisation, resampling
and dither, with DC removal and channel modes implemented behind `enableProposedMethods` (refused by
default until ChatGPT reviews them), the S-5 harness with an in-house WSOLA evaluation baseline, and
golden render hashes printed per platform for the CI matrix.

**Second increment (2 December 2026):** renderer 0.2.0 (repitch with r8brain, baked loop crossfade
ported from Paula's Revenge, TPDF dither), breakbeat slicing (`tg.onset.flux/1`, virtual slices),
pitch and loop-crossfade commands, the labelled history and PCM column peaks for zoomed drawing.
Lead decisions of 2 December applied: C4 takes a PCM source and C1 will carry both hashes (the
`sv_contracts` headers are adopted only once they are on `develop`); the pure render core has no
file-system code and only the file-output adapter writes, into the render store; DC removal and
mid/side scaling stay refused until defined.

## 1. Modules and the engine/GUI split

The editor's engine is four headless libraries. None includes a JUCE GUI header, and none touches the
database. The interface (in `app/`, not part of this increment) only calls them.

| Module | Holds | Depends on | Never includes |
|---|---|---|---|
| `sv_recipe` | the recipe model (doc 09), strict reading, validation (schema + semantic rules), canonical JSON, SHA-256 identity, schema versions | `sv_core` | audio, files, database, GUI |
| `sv_dsp` | processing: deterministic maths for hashed paths, fade curves, zero-crossing search; later filters, resampler, stretch adapters, onset detection | `sv_core` | recipe, files, database, ML, GUI |
| `sv_render` | the offline renderer: a pure core (`renderAudio`, `renderSource`, `checkSource`, `encodeWav`) and the contract `render/1.2` file-output adapter (`FileRenderer`: `render`, `convert`, `keyFor`, `conversionKeyFor`) | `sv_recipe`, `sv_dsp`, `sv_contracts`, `sv_core` | database, ML, GUI, decoders (sources come in through C1) |
| `sv_editor` | the edit session (selection, markers, loops, snapping, edit history, edits mapped to recipe stages), the audition adapter, and the controller (`EditorController`: the window's commands applied to the session; the engine's view for the window) | `sv_recipe`, `sv_dsp`, `sv_render`, `sv_engine` | database, files, GUI |
| `sv_editor_gui` (`modules/sv_editor/gui/`, JUCE, only where the app is built) | the shared components, the variant A window (`EditorWindowA`), and `EditorBinding`, which passes the window's Events to `EditorController` and shows its view | `sv_editor`, `sv_render`, JUCE | database, files |

```mermaid
flowchart LR
  core[sv_core] --> recipe[sv_recipe]
  core --> dsp[sv_dsp]
  recipe --> render[sv_render]
  dsp --> render
  audio[sv_audio_io] --> render
  render --> editor[sv_editor]
  engine[sv_engine] --> editor
  editor --> gui["sv_editor_gui: EditorWindowA + EditorBinding (JUCE)"]
  gui --> app["app/ (opens the window; integration, E-6)"]
  db[(sv_db)] -. "recipes, virtual_samples, history (through the lead / Stream B)" .- app
```

`sv_render` is split inside the module: `Render.cpp` and `Encode.cpp` have no file-system code;
`Renderer.cpp` (the contract's file renderer and the PCM sources) is the only file holding it. See
§11 for the rule this touches.

## 2. Data flow from PCM to render

```mermaid
flowchart TB
  F["source file (read-only)"] -->|"worker: sv::audio::PcmReader (C1) + readAll"| P["SourcePcm: planar float32, immutable, shared"]
  P -->|"zero crossings, silence"| S["EditSession (message thread): current recipe, history, selection"]
  W["waveform overview cache (sv_waveform)"] -.->|"drawing only, never editing"| G["editor view (GUI)"]
  P -.->|"zoomed-in drawing reads PCM"| G
  S -->|"copy of recipe()"| R["worker: renderAudio (float64, pure)"]
  P --> R
  R --> A["makeAuditionClip -> AuditionEngine (audio thread reads only)"]
  R --> E["encodeWav -> FileRenderer -> render store (C4 / C6)"]
  E --> X["export, drag-out, packs (Stream F)"]
```

1. **Open.** A worker opens the source with the lead's C1 provider `sv::audio::PcmReader` (read-only,
   never the overview cache). It gives exact frames by random access and, from its one decode at
   open, the canonical PCM hash. The editor reads the whole source into an immutable `SourcePcm` with
   `readAll` (its tools need every frame); the file renderer does not.
2. **Verify.** The file renderer checks the C1 source's info (rate, channels, frames, `pcmHash`, which
   C1 guarantees describes exactly what `read()` returns) against `recipe.source` and refuses a
   mismatch (`source_mismatch`, `source_changed`), as doc 09 stage 1 asks; then it reads only the
   recipe's region (`renderSource`). `renderAudio` on a `SourcePcm` in memory recomputes the hash
   itself. Both give the same bytes (tested).
3. **Edit.** The session turns commands into new recipes (§6). The selection, zoom and view are
   interface state and never enter the recipe or its hash (doc 09 §1.1).
4. **Render.** A worker renders a copy of the recipe: region, reverse, fades, gain and peak
   normalisation in float64 (§3, §4).
5. **Use.** The render becomes an audition clip (§8) or, through `encodeWav` and the file renderer,
   a file named by its render key in the folder the caller gives (the render store, contract C6).

## 3. Precision

| Where | Format | Why |
|---|---|---|
| Decoded source | float32 planar | the decoder's output; also what `audio_hash` is computed over |
| Render (every stage) | float64 | doc 11 §2: float64 throughout, float32 only at the encoder |
| Gains, curves | float64, deterministic maths (§4) | bit-identical across C libraries |
| Integer output | `q = round-half-even(x · 2^(b−1))`, clipped to `[−2^(b−1), 2^(b−1) − 1]`, clips counted | the inverse of the decoders' `q / 2^(b−1)`, so a 16-bit source rendered unchanged to 16 bits is reproduced exactly (tested) |
| Float output | float32, values above 1.0 kept and counted ("overs") | no silent limiting (doc 11 §2.3) |
| Audition clip | float32 interleaved at the device rate | the engine's format |

Consequence worth knowing: peak normalisation to exactly 0 dBFS gives samples of +1.0, which integer
formats cannot hold, so those samples clip by one step and are counted (`clippedSamples`; the
reference case "peak normalise 0 dBFS, 32-bit integer" shows 1,300 of them). The editor should
default to a target below 0 dBFS (for example −0.3 dBFS) and show the count. Owner decision in the
report.

## 4. Determinism

**Render key** (contract `render/1.2`, `contracts::RenderKey`): `sourcePcmHash` (the verified C1
`pcmHash`, equal to the recipe's `source.audio_hash`), `recipeHash` (SHA-256 of the canonical recipe,
or `sv-conversion-only/1` for `convert()`), `settingsHash` (SHA-256 of `sv-render-settings/1:` +
canonical settings JSON with every value explicit, including `format`, resolved to lower case) and
`rendererVersion` (`0.3.0`; it renders every 0.1.0 and 0.2.0 recipe to the same bytes). The file name
is `contracts::renderKeyDigest(key)` (SHA-256 of `sv-render-key/1\n` and the four fields, each
followed by a newline) + "." + format. Adopting the contracts changed no rendered byte and no key
digest (golden test before and after, fourth increment).

**The key before rendering** (render/1.2, sixth increment, for Stream F's render store).
`FileRenderer::keyFor (PcmInfo, Recipe, RenderSettings)` and `conversionKeyFor (PcmInfo,
RenderSettings)` read no audio and write nothing.
- `keyFor` runs `checkSource` (the recipe checks and stage 1 by `PcmInfo`, the code `renderSource`
  itself uses), then resolves the settings for the format the render will have: the source's sample
  rate (repitch keeps it) and `channelsOut(recipe)`.
- `render()` takes its key from `keyFor()`, after the output-folder check, so the two are equal by
  construction and its recipe, source and settings errors are the same, in the same order (recipe,
  then source, then settings). After rendering, `render()` checks that the rendered format gives the
  same settings hash (`internal_error` otherwise; never seen).
- `convert()` takes its key from `conversionKeyFor()` in the same way.
- Changes this made to `render()` and `convert()`, disclosed:
  - settings errors now come before any frame is read (before, after rendering), so a source that
    cannot be read and bad settings now report the settings error;
  - with several recipe problems `render()` now returns them combined in one message, as
    `renderSource` always did (before: only the first message; the code is unchanged);
  - `conversionKeyFor`, and so `convert()`, refuses a source whose `PcmInfo` claims 0 Hz as
    `source_unreadable` before reading (before, the same code came from `readAll`).
- Tested: for each of the 8 golden cases the key before rendering equals the render's key (printed in
  the golden table, column `keyFor`); 17 render cases and 8 conversion cases give the same key, or the
  same error code and message, from the key function and from the render.

**How the output stays byte-identical:**
- The core is a pure function: no globals, clock, randomness or thread-order dependence; one render
  is one thread.
- Arithmetic is IEEE-754 double with a fixed order. `sv_recipe`, `sv_dsp`, `sv_render` and the tests
  build with `-ffp-contract=off` (no fused multiply-adds; clang contracts by default on arm64) and no
  fast-math.
- No C-library maths in hashed paths: `sv::dsp::det::exp`, `sinQuarter` and `dbToGain` use only
  `+ − × ÷`, exact power-of-two scaling and round-to-nearest, which IEEE-754 defines exactly. They agree
  with glibc to ≤ 1 ulp (exp), ≤ 3 ulp (sin) and ≤ 20 ulp (dB gain, where the rounding of
  `dB · ln10/20` is amplified), measured over 200,000 random arguments in
  `test_dsp.cpp` on this sandbox (GCC 13.3, x86-64).
- The WAV writer has no time stamps or optional chunks.

**Measured so far** (this sandbox, Linux x86-64):
- 16 render cases are byte-identical to an independent NumPy implementation
  (`tests/streams/editor/tools/make_render_reference.py`, NumPy 2.5.3, its own `sin`/`exp`/`**`) built
  with GCC 13.3 — so the output does not depend on the C++ maths or on the build's compiler for these
  cases;
- repeated and concurrent renders give the same bytes and key;
- the same 24 tests pass with clang 18.1.3 (libstdc++, no sanitizers), so GCC and clang builds give
  byte-identical renders for the 16 reference cases, and with GCC 13.3 under ASan and UBSan with no
  sanitizer report (1 December 2026, branch commit `056c271`). A clang sanitizer build was not
  possible here: the clang ASan runtime is not installed in the sandbox.

**Cross-platform check (third increment).** `test_golden.cpp` renders eight fixed cases (neutral;
region, reverse, fades, gain and peak normalisation; true-peak normalisation; TPDF dither; equal-power
loop crossfade; the proposed DC removal and mid; two repitch cases) and prints each SHA-256 with the
platform. The recording is `data/render_golden.json` (Linux x86-64, GCC 13.3, 2 December 2026).
- Six cases use only the deterministic arithmetic of this section.
- The two repitch cases use r8brain, whose filter design calls the C library's `sin`, `cos` and `exp`.
- A different hash for **any** case, the repitch ones included, **fails** the test (sixth increment, lead
  decision). Until then a repitch difference was only reported.
- A case with no recording is an error, never a pass.

**Measured** (PR #5, CI run 46805947452 at `0fc99e0`, the test's printed table): all 8 renders and all
8 render keys identical to the Linux recording on linux-x86_64, macos-arm64 and windows-x86_64,
including both r8brain repitch cases. A difference after a C library or compiler change is therefore
a finding to investigate.

**Recipe identity** is SHA-256 of the canonical JSON `recipe-canonical/1` (ADR proposal P-1): sorted
keys, no whitespace, `json.dumps` string escaping, integers as integers, numbers in CPython `repr`
form, absent and null kept apart. Checked against CPython on 7,100 doubles and against the Phase 0
tool's `canonical_json` for 8 examples and 62 valid mutated recipes.

## 5. Threading

| Thread | Does | Never |
|---|---|---|
| Message thread | `EditSession` (edits, undo/redo, selection), starts and cancels jobs, hands clips to the engine | decode, render, disk or database waits (SV-R26) |
| Worker (one per render) | C1 reads (`PcmReader`), `renderSource` / `renderAudio`, `encodeWav`, file write, `makeAuditionClip` (sample-rate conversion) | touch the session (it gets a copy of the recipe) |
| Audio thread | `AuditionEngine::process` reads an immutable clip | lock, allocate, free, file, database, ML (rule 3) |

- Cancellation: `CancelToken` is checked between stages and in the per-channel loops; a cancelled
  file render leaves no file (temporary file in the target folder, renamed into place only when
  complete). Tested.
- The session's PCM is a `shared_ptr<const SourcePcm>`: shared read-only by the session (zero
  crossings, silence) and render workers.
- Audition hand-over uses the existing engine path (SPSC command queue, retire queue freed off the
  audio thread). The test plays a processed clip inside `RealtimeScope` with zero allocations, frees,
  locks and file calls (Linux interposition hooks).

## 6. Edit model, undo and redo

**Edits map to recipe stages:**

| Command | Stage and field | Notes |
|---|---|---|
| Start / end marker, crop to selection, reset region | 2 `region.start_frame/end_frame` | source frames; optional zero-crossing snap |
| Trim silence (threshold dBFS) | 2 `region` | first and last frame where any channel exceeds the threshold, from PCM |
| Reverse | 4 `region.reverse` | |
| Loop points, loop selection, clear loop | 7 `loop` | source frames inside the region; snap with slope (rising for seamless loops) |
| Loop crossfade | 7 `loop.crossfade_frames/curve` | source frames; refused when it does not fit in the rendered order |
| Transpose, root note, capture pitch | 5a `pitch` | target note kept equal to root + transpose; the played note is stored only by "capture" |
| Detect / add / move / remove slices | session state (not in a recipe) | onsets snapped back to a zero crossing; in the undo history; `sliceRecipes()` makes one recipe per slice (virtual slices) |
| Fade in / out | 8 `envelope.fade_in/out` | output frames; curve and tension |
| Gain | 9 `level.gain_db` | |
| Normalise (peak) | 10 `level.normalise` | target required (no hidden default) |

**Rules.**
- Every edit builds a new recipe and validates it (`sv_recipe::validate`); an invalid one is refused
  with the reasons and nothing changes (e.g. a start marker past the loop start).
- An edit to the value already there makes no new state and no history entry.
- When the region shrinks below a fade, the fade is shortened in the same edit (one undo step), with
  a note, so the recipe stays renderable.
- Undo and redo restore exact recipe states: the same canonical bytes and hash (tested over a seeded
  sequence of 120 edits, undone and redone completely).
- A drag is a gesture: `beginGesture`/`endGesture` make one undo step; a drag that ends where it
  started leaves none. Undo during a drag ends it first.
- The in-session history holds up to 500 recipe snapshots (a recipe is about 1–2 KB).

**Across sessions** (doc 10 §2, through the lead and Stream B): *Save* writes the recipe (a new
`recipes` row only if its hash is new), points the virtual sample at it and appends the previous
recipe to `virtual_recipe_history`. Reopening restores the recipe exactly; view state is stored beside
the virtual sample, not in the recipe. No schema change is needed for this (§9).

## 7. Virtual sample variants and original-file protection

- A variant is a virtual sample (source + recipe). "Save as new variation" creates a new virtual
  sample with `variation_of_id`; "update everywhere" gives the same virtual sample a new recipe (doc 10
  §2). Identical edits share one recipe row because the hash is the identity.
- The source is opened read-only (`sv_audio_io` readers never write). The file renderer refuses an
  output folder that is a protected root (registered library folders, passed by the caller) or lies
  inside one, and refuses the source's own folder or anything below it. Tests hash every source and
  snapshot its folder before and after each render.
- A changed source (different `audio_hash`) is refused, never rendered: the user relinks or accepts
  (doc 10 §6).

## 8. Audition of processed samples

What is auditioned is the offline render itself, converted to the device rate (r8brain, as the
engine's loader does) and played by the existing `AuditionEngine`. So audition and export of the same
render key are the same audio before word-length conversion, and doc 11 §4's real-time/offline
difference is zero for the stages built so far. Renders of these stages take milliseconds for typical
samples; for heavy future stages (stretch, oversampled effects) the plan is: render the visible part
first, or play a cached preview render (C6), and keep the real-time graph only for parameters being
dragged, with the difference measured and documented (doc 11 §4).

**Keyboard and MIDI audition** ([P-11](ADR-PROPOSALS.md); built for the beta on 14 December 2026
without real-time voices: each note's clip is the render resampled with r8brain on a worker and cached,
played by the unchanged, monophonic engine; see P-11's status). The plan: the processed render is made once,
and each note plays it at rate `2^((note − root)/12)` through `sv_engine`'s real-time voices
(pre-allocated; no render and no allocation per key press). Modes that keep the length are rendered
per note on a worker and cached by render key. A played note reaches the recipe only through "capture
pitch".

## 9. Schema

The schema 1 tables (`recipes`, `virtual_samples`, `virtual_recipe_history`) already hold what this
increment needs: `recipes.hash` (32-byte SHA-256 of the canonical form), `schema_version`,
`render_version`, `json`. **No schema change is proposed** in this increment, so there is no
`schema/proposed/C-*.sql` yet. Two notes for the lead:
- `recipes.json` should store exactly `canonicalJson(recipe)`, so the stored bytes hash to
  `recipes.hash` (a check the lead could add as a trigger or a test).
- `virtual_samples.out_duration_ms` etc. are derived; for renderer 0.2.0 `out_frames = round-half-even(region length / pitch ratio)` (`sv::render::outputFrames`).
- Virtual slices need no new table: each slice is a virtual sample with its own recipe (region = the slice), with `variation_of_id` pointing at the sliced sample's virtual sample if there is one.

## 10. What the renderer does now, and what comes next

| Stage | 0.3.0 | Next |
|---|---|---|
| 1 source verification | yes (rate, channels, frames, PCM hash) | C1 random-access reader for long files |
| 2 region | yes | |
| 3 DC removal | **proposed** `tg.dc-remove/1` (region mean; [spec §1](DSP-SPECIFICATIONS.md)); refused unless `enableProposedMethods` | review by ChatGPT; `tg.dc-highpass/1` specified for long material |
| 3b channels, polarity | `preserve`; other modes and polarity **proposed** `tg.channels/1` (scaling 1/2; [spec §2](DSP-SPECIFICATIONS.md)), refused by default | review by ChatGPT |
| 4 reverse | yes | |
| 5a pitch | **repitch** with r8brain-free-src 7.7, 24-bit profile (`r8brain.24/7.7`); length round-half-even(n / ratio); markers mapped. Shift modes refused | shift / shift_formant through the stretch adapter after S-5 |
| 5b time | refused unless `none` | adapter interface and S-5 ([plan](S5-EVALUATION-PLAN.md)) |
| 6 effects | **eq** minimum phase (`tg.eq.biquad/1`, cookbook biquads) and **stereo width** (`tg.width/1`, without bass mono) ([spec §10, §11](DSP-SPECIFICATIONS.md)); every other type refused unless bypassed | filter, compressor, saturation, soft clip, transient shaper, vintage sampler, linear-phase eq, bass mono: each needs a decision ([REFUSED-STAGES.md](REFUSED-STAGES.md)) |
| 7 loop | points mapped; **baked crossfade** `tg.loop-xfade/1` (ported, linear / equal power / other curves) | |
| 8 fades | yes, five curves (`tg.fade/1`) | amplitude envelope |
| 9 gain | yes | |
| 10 normalise | peak; **true peak** (`tg.truepeak/1`, own 4× interpolator); every render reports its true peak; loudness **proposed** `tg.loudness/1` (BS.1770-4, own DetMath meter, true-peak ceiling; [spec §4](DSP-SPECIFICATIONS.md)), refused by default | review by ChatGPT; more than two channels |
| export conversion | WAV; 16/24/32-bit integer, no dither or **TPDF** (`tg.tpdf/1`, seeded from the render key); 32-bit float; in `convert()` only: **sample-rate conversion** between 44.1, 48 and 96 kHz (r8brain) and **channel conversion** C → 1, 1 → 2 (proposed `tg.channels/1`) ([spec §9](DSP-SPECIFICATIONS.md)) | rate and channel changes in `render()`, other rates, AIFF/FLAC, `smpl`/`acid` chunks, RF64 |

**Repitch and determinism.** r8brain designs its filters with the C library's `sin`, `cos` and `exp`,
so repitched renders were not expected to be identical across C libraries; they were, on all three CI
platforms (PR #5 run 46805947452), and the golden test now fails on any difference. GCC 13.3
and clang 18.1.3 on Linux (same glibc) gave the same SHA-256 for the test's repitched render
(`1d3aa7ea8752877b…`, 2 December 2026). The test
prints the SHA-256 of one repitched render so CI logs can be compared across platforms. Everything
else in the render path keeps the deterministic arithmetic of §4.

**Repitch algorithm and ADR-0004.** ADR-0004 (proposed) names an own polyphase windowed-sinc for the
repitch stage; on the lead's instruction this increment uses the registered r8brain dependency
instead, pinned as `r8brain.24/7.7`. A recipe that pins another resampler (the Phase 0 examples pin
`tg.sinc.kaiser/1`) is refused for repitch (`unsupported_algorithm`) unless the user has been warned,
and new recipes name `r8brain.24/7.7`. ADR-0004 needs updating (proposal P-6).

A stage that is not implemented is refused with `unsupported_stage`; nothing is ever rendered
approximately.

## 11. Disagreements and questions for the lead

Resolved (lead decisions of 2 December, and the contracts merged in PR #3, `develop` 35f3c33):
1. **C4 signature:** C4 render/1.1 takes a C1 `PcmSource`. Adopted (fourth increment).
2. **Which hash keys a render:** C1 carries both `contentHash` and `pcmHash`; the key is
   `sourcePcmHash`. Adopted.
3. **File-system rule:** the pure core (Render.cpp, Encode.cpp) has no file-system header, also not
   through contract headers (cancellation reaches it as a `CancelCheck`); only `Renderer.cpp` writes,
   into the directory it is given.

Open:
4. **Phase 0 hashes.** The Phase 0 checker hashes the examples as parsed, where `"fine_cents": 0` is
   an integer, so its hashes differ from the canonical form's (which writes `0.0` for every
   "number" member). Proposal: `check_schemas.py` coerces schema-typed numbers as
   `make_recipe_vectors.py` does, or the examples write `0.0`.
5. **Semantic rules to add** (doc 09 §4): peak, true-peak and loudness normalisation need `target`;
   `fade_in.frames` and `fade_out.frames` must not exceed the output length; the loop crossfade room in
   rendered order (P-10, the lead's to apply after review). The renderer enforces all three today.
