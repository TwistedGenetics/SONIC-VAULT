# Paula's Revenge: review for the sample editor (Stream C)

| | |
|---|---|
| Repository | `TwistedGenetics/Paula-s-Revenge`, local clone at commit `e9348ec2723df1138a1425829bb9d2944d6b3e27` |
| Method | Reading the source only. Nothing was built, run, copied or modified. Statements about behaviour come from the code; none is a measurement. |
| Builds on | [Phase 0 doc 04](../../phase-0/04-paulas-revenge-reuse-assessment.md) (the general reuse assessment). This note goes deeper on what the editor needs. Doc 04 itself is updated through the lead. |
| Copied | First increment: nothing. Second increment (2 December 2026): **the loop crossfade** (`prv::crossfadeLoop`, `Source/engine/SampleTools.cpp`) into `modules/sv_dsp/src/LoopCrossfade.cpp`, with a provenance header, after the correctness review below; its int16 behaviour is reproduced exactly in a test. The transient detector was **evaluated and not ported** (§5). |

## 1. What was reviewed

| File | Lines | What it holds |
|---|---|---|
| `Source/engine/SampleTools.{h,cpp}` | 35 + 240 | gain, DC removal, sound bounds, loop crossfade, remove/insert/crop with marker remapping, `pitchBy`, YIN, `tuneToC`, `suggestSyncLines` |
| `Source/ui/SampleEditor.cpp` | 1,914 | the editor's operations (`apply`: cut, crop, paste, silence, reverse, normalise, fades, gain), undo, slicing and stretch panels |
| `Source/engine/TimeStretch.{h,cpp}` | 49 + 211 | cyclic stretch CLASSIC / REVISED / HARD, AKAIZER |
| `third_party/choppage/src/Akaizer.cpp` | 143 | the AKAIZER routine (choppage copy) |
| `third_party/choppage/src/TransientDetector.cpp` and header | 270 | onset detection for break slicing |
| `Source/engine/Slicer.h`, `BreakTools.h` | | energy-jump slicer; slice classification and break re-edits |
| `README.md` (stretch sections), `third_party/choppage/PAULA-NOTES.md` | | provenance statements |

## 2. Findings per algorithm

| Algorithm | What the code does | Correctness notes | Proposal |
|---|---|---|---|
| **Fades** (`SampleEditor::apply`, `FadeIn`/`FadeOut`) | linear only; gain `t = (i − a) / n` for fade-in and `1 − t` for fade-out, in place on int16 | the fade-out never reaches silence: its last sample keeps gain `1/n`; the fade-in's last frame reaches `(n − 1)/n`. Fade-in and fade-out are not mirror images. | **Not ported.** `tg.fade/1` (sv_dsp) is written from its definition: the fade-out is the time-reverse of the fade-in, the first fade-in frame and the last fade-out frame are silent, five curves. |
| **Normalise** | peak over the selection (int16, at least 1), gain `32112 / peak` (−0.177 dBFS, fixed), clipped to 16 bits | target not configurable; result quantised and clipped at once | **Not ported.** The recipe's stage 10 normalises in float64 to a stated target; clipping happens only at the encoder and is counted. |
| **Gain** (`sampleGain`, ±3 dB buttons) | `pow(10, dB/20)`, clipped to 16 bits in place | destructive clipping on every step | **Not ported** (trivial; the recipe applies one gain in float64). |
| **Reverse** | `std::reverse` on the selection | correct | Not needed (trivial). |
| **Crop / remove / insert** with marker remapping (`removeFrames`, `cropTo`, `afterRemove`, `fixLoop`) | positions inside a removed range move to its start; loops shorter than 4 frames are dropped | sound bookkeeping for destructive edits | **Reference.** Non-destructive regions need no remapping for crop; the boundary mapping in `sv_render` (`sourceToOutputBoundary`) covers region and reverse. |
| **Sound bounds** (`findSoundBounds`) | first and last frame where either channel is above a dBFS floor | correct for int16 | **Not ported**; `EditSession::trimSilence` implements the same rule on float PCM (written independently, tested). |
| **DC removal** (`removeDc`) | subtracts the mean of the whole range | differs from the recipe schema, which describes stage 3 as "high-pass at 5 Hz, zero-phase in offline render" | **Decision needed** (which definition stage 3 uses). Renderer 0.1.0 refuses `dc_remove: true` meanwhile. |
| **Loop crossfade** (`crossfadeLoop`) | blends the `fade` frames before the loop end towards the frames before the loop start, linear, `t = (k + 1)/fade`, so the last frame before the loop end equals the frame before the loop start | correct alignment: the jump from loop end to loop start continues the pre-loop sound. Linear (equal-gain) suits correlated material; uncorrelated material dips in level | **Port** to float64 as stage 7 (`tg.loop-xfade/1`) with an equal-power option, keeping the alignment; test with analytic signals. The schema's crossfade limit (≤ pre-loop audio, ≤ half the loop) matches `std::min ({ fade, ls, loopLength / 2 })`. |
| **`pitchBy` marker mapping** | `p' = a + round((p − a) / f)` inside the range; positions after it shift by the length change | correct; rounding to the nearest frame | **Port the mapping idea** (doc 09 §1.5) into `sv_render`'s boundary mapping for stage 5a. The resampler under it (two RBJ biquads, then Hermite) is not suitable (doc 04: far from the ≥ 100 dB stop-band target) and is **not** ported. |
| **YIN** (`detectPitch`) | ported in Phase 1 (`sv_analysis/src/Pitch.cpp`, provenance recorded) | | Already done. |
| **`tuneToC`, `suggestSyncLines`** | note and cents from Hz; a "nice" line count for a length | correct | **Port** later when the editor gets "tune to C" and tempo helpers (trivial; provenance header). |
| **Cyclic stretch CLASSIC / REVISED / HARD** (`TimeStretch.cpp`) | fixed output cycles read from `output position / factor`, played at the pitch ratio; CLASSIC crossfades linearly over 2/3 of a cycle; REVISED lines joins up by correlation; HARD butts them | documented as measured against recordings of the real sampler (README: within 19–24 dB of the recordings); uses `std::sin`/`std::pow` (needs deterministic maths or a documented tolerance for render hashing) | **Port** as character modes (Phase 3b, F-11) behind the stretch adapter, with their golden tests and deterministic maths. |
| **AKAIZER** (`akaizerStretch`, choppage `Akaizer.cpp`) | half-sine grains of 2 × cycle samples, overlap-added and clipped to 16 bits per grain, VB6 rounding | README: "the method of Ben Burchett's Akaizer v1.2 (2006), rebuilt line for line"; code comments refer to "the literal typed into the VB source" | **Licence check before any port.** The routine is derived line for line from a third-party program, so it is not plainly Twisted Genetics code: the owner needs to confirm the terms under which Akaizer's source was used. Until then, AKAIZER is not ported. |
| **Transient detector** (choppage `TransientDetector.cpp`) | mono + high-passed copy; 24-band log spectrogram (N = 1024, hop 128); SuperFlux-style flux in three groups plus a burst detector; peak picking; refinement to the sample; snap to a zero crossing (≤ 0.3 ms); 40 ms flam merge | its comment reports F = 0.94 on 60 synthetic breaks (a claim in the source, not measured here); own radix-2 FFT in float; `std::cos`/`std::exp` | **Port** for break slicing (Phase 3b, F-12), after evaluating it on the stream's own annotated synthetic break set with an onset-tolerance metric. SuperFlux is a published method (Böck and Widmer); this is an independent implementation, not madmom code. |
| **Slicer** (`Slicer.h` `detectSlices`) | slice starts at jumps in loudness | simpler than the transient detector | **Reference** (baseline for the slicing evaluation). |
| **Slice classification** (`BreakTools` `classifySlices`, choppage `Analysis.cpp`) | kick / snare / hat from the first 60 ms band energies | heuristic | Phase 4 (drum-hit classification) baseline. |
| **Undo** (`SampleEditor::pushUndo`, `PluginUndo`) | whole-instrument copies per step | memory grows with sample length × steps | **Not ported.** The recipe model makes a step a few KB. |
| **Commit** (`SampleEditor::commit`) | swaps the edited instrument under `proc.withLock` (a spin lock shared with the audio thread); frees the old data off the audio thread | the lock is the pattern to avoid (doc 04 §3) | **Not ported.** Sonic Vault hands immutable clips over through queues. |

## 3. Licence status

| Code | Licence | Status for reuse |
|---|---|---|
| Paula's Revenge `Source/` | no LICENSE file (all rights reserved by Twisted Genetics) | owned; reuse approved by D-19 with provenance headers |
| choppage (TransientDetector, Analysis) | Twisted Genetics | owned |
| AKAIZER routine | derived line for line from Akaizer v1.2 (Ben Burchett, 2006) | **unclear**: needs the owner's confirmation before porting |
| helix-core `dnfx` files | GPL-derived code stubbed or rewritten | do not import without re-checking (doc 04) |

## 4. Proposed port order for the editor

1. Loop crossfade (stage 7), float64, equal-power option, analytic tests.
2. Marker mapping for repitch, together with the new resampler (ADR-0004).
3. Transient detector, evaluated on an annotated synthetic break set, for slicing to virtual slices.
4. CLASSIC / REVISED / HARD cyclic stretch with golden tests, as character modes behind the stretch adapter.
5. AKAIZER only after the licence question is answered.

Each port follows doc 04 §5: provenance header (repository, path, commit, licence), float conversion,
no globals, tests written first against an independent reference, DSP-Lab-style measurements, a row in
the licence register.

## 5. Second increment: what was ported and what was compared

| Item | Outcome |
|---|---|
| `prv::crossfadeLoop` | **Ported** as `tg.loop-xfade/1` (`sv_dsp/LoopCrossfade.{h,cpp}`, header naming repository, path and commit). Kept: the alignment (`t = (k + 1)/fade`; the last frame before the loop end becomes the frame before the loop start) and the room rule. Changed: float64 planar, no 16-bit clipping, equal-power and the other curves added, refuses instead of shortening. A test runs a verbatim transcription of the original on int16 data and checks the port rounds to the same values. |
| choppage `TransientDetector` | **Compared, not ported.** Built unmodified from its source in a scratch folder outside both repositories and run on the same generated breaks with the same scoring: F at most 0.964 on the held-out set against 0.981 for `tg.onset.flux/1`, but a better median timing (0.09 ms against 0.36 ms). Its last placement step is a candidate for a later version ([evaluation](SLICING-EVALUATION.md)). |
| AKAIZER | Still blocked on the owner's licence answer. |

Paula's Revenge was not modified: `git status` in its clone is clean at `e9348ec`.
