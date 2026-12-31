# ADR-0043: The filter `tg.svf/1` in stage 6

**Status:** Proposed, 30 December 2026 (D-69). The specification was accepted by Review 09; the code waits for the review and the owner's ears.

## Context
Recipe 1.0 has had an effect `filter` since the start, and every renderer refused it: the topology, the meaning of `resonance` and of `slope_db_oct` were open. [SPEC-SVF-1](../research/editor/SPEC-SVF-1.md) answers them.

## Decision
- **One method,** a trapezoidal state-variable filter in double precision (`sv_dsp/Svf`), one or two stages; the stage of the renderer is one file, `FilterStage.cpp`, with one call for the check and one for the audio.
- **Refused, never limited:** slopes other than 12 and 24, a cut-off under 20 Hz or over 0.45 of the rate (at most 30 kHz), any other algorithm. The last also for a caller that accepts other renderer versions: another method is another sound.
- **No limiter, no gain.** Resonance can raise a tone by 26 dB. Peaks over full scale are counted by the encoder and said by the export, as before.
- **The recipe, the schema and the renderer's version (0.3.0) stay.** An active filter was refused until now, so no key that rendered before changes its bytes (rule E-110).
- **Offline and preview are the same render.** A new value replaces the playing sound with the equal-power exchange (ADR-0042); the equal-gain one is not used for a filter.

## Consequences
- An older app of version 0.3.0 reads such a recipe, keeps it as it is, says that the stage is not implemented, and does not play or export it. Checked with `3e40c8d6`, `44b401ff` and `85a48458`.
- After loud sound at a low cut-off and a high rate the output needs up to minutes of silence to be exactly 0 (near the end what is left is under -500 dBFS). A cause is the rule that sets each state to 0 by itself. Another rule would be `/2`.
- The window has no control for this filter: the approved design draws only its row. A recipe that has one renders and shows its row.

## Alternatives
- *The equaliser's high- and low-pass* stay as they are; they have one stage, no band or notch.
- *Limit a value that is out of range:* the recipe would say one thing and the sound another.
- *Set both states to 0 together:* quicker silence, but not the accepted definition.

## Review 10 (30 December 2026) and D-70
- **Merged for the next joint candidate, hidden:** no command, menu or saved setting makes one of these stages or switches one on. The one place that says so is `withoutControls()` in `EditorController.cpp`; the controls,
  when the owner has approved them, begin by changing it. A stage that is on can be switched off, and Undo brings it back.
- An edit that already holds one is heard, saved, copied, cut into slices and exported with it. Its row says that there are no controls. Nothing is dropped, and the recipe version stays 1.0.
- **The slow silence** (decision 6) is the decay of the filter's state inside the render. The render has the length of the region, always; nothing is appended.

## Review 11 (30 December 2026) and D-71
Switching it off asks first and is one way; a filter this version cannot render stays as it is. See ADR-0044, the same heading.

## Review 12 (31 December 2026) and D-73
- The near-silence rule at 2^-100 stands as this filter's own documented rule: an active filter is not transparent for very quiet sound ([SPEC-SVF-1](../research/editor/SPEC-SVF-1.md), addendum 2). Bypass and an edit without the stage are exact.
- **Redo** repeats a switch-off without a second question only for the step that the person confirmed: from that recipe to that recipe, in the edit that is open. The same switch in another state, stage, value or method is asked about, also by a click forward in
  the history. `EditorController::confirmed` keeps this in memory only; nothing of it is saved, and no recipe holds it.
- A list stays silent for an edit it cannot make, names the original and says that it is a separate sample. The controls and the peak display wait for the owner ([mock-ups](../design/d73-processing/DECISIONS.md)).

## The owner's approval (31 December 2026, D-75) and D-74
- **The filter has controls:** shape, 12 or 24 dB (2-pole or 4-pole for band and notch), cut-off, resonance. Commands `filter` and `effect-add` "Filter". It is added switched off, low-pass, 1,000 Hz, 0 %, 12 dB, because no setting of it leaves the sound alone.
- `withoutControls()` no longer names it: its switch works both ways and asks nothing. The questions of D-71 and D-73 stay for the shaper.
- A value out of range is refused with the range for this sample. An unknown method still fails closed, and its switch does nothing.
- The row says shape and cut-off, as drawn; the slope is in its body.
- It came together with the question before a very loud sound ([ADR-0046](ADR-0046-question-before-a-very-loud-sound.md)), never before it.
