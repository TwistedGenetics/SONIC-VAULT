# ADR-0030 — Exporting a virtual sample at another sample rate: render at the source rate, then convert

Status: **Proposed** 2026-12-14 by the lead (integration, D-48). Implementation follows it now (stream F); accepted when
the owner approves (ADR README).

## Context

Stream F's integration test "export end to end" (`integration-work/F`, `5e33bdd`; record
`docs/parallel/integration/EXPORT-CONTRACTS-2026-12-14.md`) found a cross-stream defect. A virtual sample whose source is
48 kHz cannot be exported to a 44.1 kHz target. F asks C's `render()` for the target rate, but C's `FileRenderer`
(renderer 0.3.0) converts sample rate only in `convert()`. The job ends `completed_with_errors`. Three options were set out:
(1) F renders at the source rate and then converts that render; (2) C's `render()` resamples as `convert()` does; (3) F
refuses such items while planning.

## Decision

**Option 1.** For a target whose rate differs from the source's, F asks `render()` for the **source rate in floating point**,
with no dither and no word-length reduction, then passes that render through C's `convert()` for rate, word length and
dither, with dither last. The render cache keeps both steps by their own keys: the render key (C4 1.2) and the conversion's key.

## Reasons

- `convert()`'s resampler is already validated (DSP-SPECIFICATIONS; C's DSP-Lab run: worst 6.9e-9 cent, 1.3e-7 dB,
  THD+N ≤ −152.7 dB on 186 outputs, synthetic tones). Option 2 would need a second validated resampling path in `render()`.
- Renders stay pure functions of (source, recipe, settings) (rule 2), and every stage is reproducible on its own key.
- Dither belongs at the final word length. A float render followed by one conversion places it there exactly once.
- Option 3 would refuse a common export (48 kHz material to a 44.1 kHz device) that the approved device kits need.

## Consequences

- An export at another rate costs one extra cache entry, the float render, which is reused by later exports at any rate.
- C's renderer is unchanged. A later renderer that resamples inside `render()` would need its own ADR and validation.
- Integration test 397 passes once F implements this. It stays failing until then.
