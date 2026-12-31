# ADR-0044: The transient shaper `tg.transient/1` in stage 6

**Status:** Proposed, 30 December 2026 (D-69). The specification was accepted by Review 09; the code waits for the review and the owner's ears.

## Context
Recipe 1.0 has an effect `transient_shaper` with `attack_db`, `sustain_db` and `speed`, refused until now because the detector and the meaning of `speed` were open. [SPEC-TRANSIENT-1](../research/editor/SPEC-TRANSIENT-1.md) answers them.

## Decision
- **One method** (`sv_dsp/Transient`): three followers of the level, one gain for all channels, at most 12 dB either way, 1 ms of look-ahead. The stage of the renderer is `TransientStage.cpp`, with one call for the check and one for the audio.
- **No latency offline.** The look-ahead reads the sound itself; after its end it reads silence. Nothing is appended.
- **Refused, never limited:** more than 12 dB (the schema allows 24), any other algorithm.
- **No limiter, no gain of its own.** Attack +12 can bring a hit over full scale; the encoder counts it and the export says it.
- **The recipe, the schema and the renderer's version (0.3.0) stay**, as in ADR-0043.

## Consequences
- Quiet material up to 1 ms before a loud hit, and after it until the followers have fallen, is changed with the hit. Only a sound that is quiet everywhere (never over -60 dBFS) is untouched. The notes to the person must say so.
- Held tones below 30 Hz may be modulated at fast settings.
- Older apps refuse such a recipe and keep it (as in ADR-0043).
- The window has no control for it: the approved design draws none.

## Alternatives
- *Two followers:* the attack of a fast break is lost (SPEC-TRANSIENT-1, section 3).
- *No look-ahead:* the first click of a hit escapes Attack -12.

## Review 10 (30 December 2026) and D-70
- **Merged for the next joint candidate, hidden:** no command, menu or saved setting makes one of these stages or switches one on. The one place that says so is `withoutControls()` in `EditorController.cpp`; the controls,
  when the owner has approved them, begin by changing it. A stage that is on can be switched off, and Undo brings it back.
- An edit that already holds one is heard, saved, copied, cut into slices and exported with it. Its row says that there are no controls. Nothing is dropped, and the recipe version stays 1.0.
- **No new tiny values** (SPEC-TRANSIENT-1, addendum 2): a result under 2^-126 whose source was not under it becomes 0. Values that small in the source pass unchanged where the gain is 0. For the reviewer to confirm: it is one
  line more in the definition of `/1`, made before any app had it; no recorded hash changed.

## Review 11 (30 December 2026) and D-71
- **One way off.** Switching off a filter or a shaper that is on asks first: it has no controls in this version, and only Undo or an earlier version brings it back. The text comes from `EditorController::warningBefore`, the window only asks
  (`EditorBinding::askFirst`); without someone to ask, nothing is switched. Its row says the same as a tooltip. Applies to ADR-0043 too.
- **A stage this version cannot render** (another method, a value outside the range) is not switched off here either: the edit would sound, and not as it was made. The window plays the original and names it. An edit with an unknown kind of stage does not open; the message names the original.
- **The tiny rule at the precision of a float** (SPEC-TRANSIENT-1, addendum 3): the border is where a double becomes a subnormal 32-bit float. No recorded hash changed.
- Alternative not taken: refuse to switch off at all. The person must be able to get out of a sound that is too loud.

## Review 12 (31 December 2026) and D-73
The rule about tiny numbers at the precision of a 32-bit float, and +0, are accepted for the prerelease. The 18 hashes stay, and so does the recorded failure 48 of 672. ARM and Windows are still to be verified. Redo, lists, controls: ADR-0043, the same heading.

## Review 13 (31 December 2026) and D-74
- **The controls are written and cannot be reached.** One switch, `shaperHasControls` in `ParameterRanges.h`, is off; a source check fails when anything in the product sets it.
- **The 48 of 672 cannot be passed by any method:** addendum 1 forbids a tiny result, Reviews 10 and 11 forbid changing the tiny source values that cause it ([proof](../research/editor/d74-d/contradiction.txt)). So there is no `tg.transient/2`. The reviewer has the question.

## Review 14 (31 December 2026) and D-77
- **The controls are shown** (`shaperHasControls`, on), for a diagnostic build only. Not a production approval. The method, its 18 hashes and the recorded FAIL 48 of 672 are unchanged.
- The gate is [SHAPER-CRITERIA-2](../research/editor/SHAPER-CRITERIA-2.md), version 2 of the rule about tiny numbers, committed before its run: 0 faults in 672 and 1,134 runs ([D77-shaper](../research/editor/D77-shaper.md)).
- Switching a shaper off no longer asks, and its switch works both ways, as the filter's. The code for a stage without controls stays and is tested with the switch off.
- To hide it again: `false` in `ParameterRanges.h`, and the line in `check_sound_doors.cmake` that expects it on. Saved edits keep their shaper and are heard with it.
