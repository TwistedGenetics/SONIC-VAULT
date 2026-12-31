# Recipe stages renderer 0.3.0 still refuses (Stream C, eighth increment)

Asked for by the lead (eighth increment): every doc 09 stage, or part of one, that renderer 0.3.0 does
not render in the default path, and whether its specification is complete enough to implement
**without** an owner or reviewer decision. Where it is not, the decision is named. Only stages marked
"complete" may be implemented without a decision; this increment implements at most two of them
(§ "Chosen" below).

"Complete" means: the recipe schema, doc 09 and a published reference fix every number the renderer
needs, so the implementation makes no audible choice of its own. A conservative refusal of a parameter
value the references leave undefined is not a choice (nothing is rendered approximately).

| Stage (doc 09 §2) | Recipe field | Status in 0.3.0 | Complete? | Decision needed |
|---|---|---|---|---|
| 3 DC removal | `region.dc_remove` | proposed `tg.dc-remove/1` (§1), refused by default | no | reviewer: region mean vs a high-pass (§1) |
| 3b channel modes, polarity | `channels` | proposed `tg.channels/1` (§2), refused by default | no | reviewer: mid/side scaling 1/2 vs 1/√2 (§2) |
| 5a pitch shift keeping the length | `pitch.mode` = `shift`, `shift_formant` | refused | no | owner: the stretch/pitch-shift library (S-5 candidates, licences) |
| 5a repitch with another resampler | `engine.algorithms.resampler` ≠ `r8brain.24/7.7` (e.g. `tg.sinc.kaiser/1`) | refused (`unsupported_algorithm`) | no | lead/owner: ADR-0004 (own polyphase sinc or r8brain) |
| 5b time | `time.mode` = ratio, bpm_sync, fit_frames | **Classic Akai style rendered since 29 December** (`akai_classic`, `akai_revised`, `akai_hard`; D-67, DSP-SPECIFICATIONS §13); `transparent` and `akaizer` refused | no | owner: the transparent stretcher (S-5) and the Akai/AKAIZER licence (blocked) |
| 6 effect `filter` | `tg.svf/1` | **rendered since 30 December within its limits** (D-69, [SPEC-SVF-1](SPEC-SVF-1.md)): slopes 12 and 24, 20 Hz to 0.45 of the rate; 6, 18, 36 and 48 dB and other cut-offs refused; no controls in the window | — | owner: its controls (the approved design draws only the row) |
| 6 effect `eq`, minimum phase | `tg.eq.biquad/1` | refused | **yes** | none: the W3C Audio EQ Cookbook (R. Bristow-Johnson) gives every coefficient of the five band kinds from frequency, gain and Q. Refused without a decision: `phase` = `linear` (needs an FIR design), a band at or above Nyquist, a high- or low-pass band with a gain (the cookbook's have none) |
| 6 effect `eq`, linear phase | `phase: "linear"` | refused | no | reviewer: FIR length, design method and latency handling |
| 6 effect `compressor` | — | refused | no | reviewer: detector smoothing, the definition of attack and release times, the knee curve, the RMS window, lookahead alignment |
| 6 effect `saturation` | — | refused | no | owner/reviewer: the `tape`, `tube`, `diode` and `fold` curves; the oversampling filters |
| 6 effect `soft_clip` | — | refused | no | reviewer: the knee curve; the oversampling filters |
| 6 effect `transient_shaper` | `tg.transient/1` | **rendered since 30 December up to 12 dB** (D-69, [SPEC-TRANSIENT-1](SPEC-TRANSIENT-1.md)); more refused; no controls in the window | — | owner: its controls (the approved design draws none) |
| 6 effect `stereo_width` | `tg.width/1` | refused | **yes, without bass mono** | none for `width` on two channels: the schema defines it ("0 = mono, 1 = unchanged, 2 = double side level"), and side scaling cancels on the way back, so it does not depend on the §2 scaling question. Refused without a decision: `bass_mono_hz` > 0 (needs a crossover design: reviewer), and inputs that are not stereo |
| 6 effect `vintage_sampler` | `tg.vintage/1` | **implemented and measured for the SP-1200, MPC60 and S1000 styles** (15 December, DSP-SPECIFICATIONS §12); the S950 and Amiga styles and any other algorithm (e.g. `tg.eracrush/1`) refused | — | owner: the S950 and Amiga styles' rate (C-16); styles are hardware-inspired, no emulation claimed (D-41) |
| 8 amplitude envelope | `envelope.amp` | refused | no | reviewer: segment curves (linear or exponential), when release starts without `note_length_ms`, rounding of ms to frames, how it combines with the fades |
| 10 loudness | `level.normalise.mode` = `loudness` | proposed `tg.loudness/1` (§4), refused by default | no (definition complete, awaiting review) | reviewer: accept §4 |
| export: rate and channel changes in `render()` | `RenderSettings` | refused (only `convert()` converts) | yes for rates, no for channels | lead: whether `render()` should convert at all (Stream F renders then converts?); channels wait for §2 |
| export: `metadata_out` (`smpl`, `acid` chunks) | `metadata_out` | **loop points and root note written to `smpl` by every export since 22 December (SV-ENG-001, implementation-reported)**; `write_tempo` and the `acid` chunk are still not written; a render that does not ask for metadata (`RenderSettings.writeRecipeMetadata`) is byte-identical to before | — | Stream F: tempo, `acid` |

**Finding, now resolved (Review 02, E-115: ping-pong crossfades are refused as `loop_crossfade_undefined`).** `loop.mode = ping_pong` with `crossfade_frames > 0` is rendered with the
same baked crossfade as a forward loop (`tg.loop-xfade/1` blends the audio before the loop start into
the loop end). A ping-pong loop reverses at its ends, so that crossfade does not describe what a
player does there. It is a correctness question in an implemented stage, not a missing one. Decision
for the lead/reviewer: refuse a crossfade on ping-pong loops, or define a ping-pong crossfade.

## Chosen this increment

1. **`eq` minimum phase, `tg.eq.biquad/1`** (DSP-SPECIFICATIONS §10): the cookbook biquads, with an
   independent reference that does not use the digital coefficient formulas (the cookbook's analog
   prototypes evaluated at the bilinear-warped frequency).
2. **`stereo_width`, `tg.width/1`, without bass mono** (DSP-SPECIFICATIONS §11).

Both are implemented in the default path (they need no decision). They change no existing key's
output: recipes with these effects active were refused until now (lead decision E-110). Results are in
DSP-SPECIFICATIONS §10 and §11, with two amendments made after the first measurement and disclosed
there: a 0 dB eq band is skipped, and the width error bound is 6 ulp, from an error analysis.
