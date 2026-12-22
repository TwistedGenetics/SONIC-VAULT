# Review 04, Stream C (sample editor and DSP): submission for the independent reviewer

D-52 (owner direction of 22 December 2026). The reviewer decides every measurement correction. Stream C
prepares the evidence and changes no criterion, threshold, target or measurement method. Every result here is
**implementation-reported**: none has been accepted by the reviewer.

## Targets written before measuring (22 December 2026, 09:10 UTC)

These are additions for item 2 (mono conversion, `tg.channels/1`). They were committed before the tests that
measure them were built or run. They add to DSP-SPECIFICATIONS §2.1's (Ca) to (Ch); they replace nothing.
All run with proposed methods enabled, because the gate `sv::render::channelsByDefault` stays false.

- **(Ci) More channel counts.** `mono_sum` of 3, 5, 6 and 8 channels of float32 noise equals
  `((0 + x0) + x1 + …) / C`, bit for bit.
- **(Cj) More rate changes.** In `convert()`, stereo to mono with each offered rate change (44.1 → 48,
  44.1 → 96, 48 → 44.1, 48 → 96 kHz) equals the rate change of the formula's result, sample for sample. Six
  channels to mono without a rate change equals the mean, bit for bit.
- **(Ck) 16-bit material.** `mid` and `side` equal their formulas bit for bit, and M + S = L and M − S = R
  exactly at every frame.
- **(Cl) Tiny values.** For every pair drawn from the float32 values {smallest denormal, 1e-40, smallest
  normal, −1e-42, 0, 0.25}, `mid`, `side` and `mono_sum` equal their formulas bit for bit and are finite.
- **(Cm) NaN and infinity in the source: recorded, no target.** §2 does not define the behaviour. The test
  prints what happens (refused or rendered, and the value) and asserts nothing.
- **(Cn) Bounds.** On float32 noise, |M| and |S| never exceed max(|L|, |R|). At the four full-scale corners
  (L, R = ±1), `mid` is exactly 1, 0, 0, −1 and `side` exactly 0, 1, −1, 0.

Not covered by any test, and stated as such in item 2: 32-bit integer and 64-bit float sources (the render
path holds sources as float32), and recipes that combine a channel mode with other stages.

For item 1 (H1), the proposed correction is evaluated in `tests/streams/editor/test_h1_proposal_eval.cpp`
with the evaluation copy `eval/SineFitProposal.h`. Its expectation, written now: the fit started from the
zero-crossing estimate is within 0.01 cents on all 168 (H1) fixtures, all 3,328 (L1) fixtures, the 8 (L2)
phases, and 832 further fixtures at drifts of 1.5, 2, 5 and 20 cycles. Noisy and two-tone signals are
recorded without an expectation.
