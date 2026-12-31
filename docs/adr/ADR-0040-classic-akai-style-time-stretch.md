# ADR-0040: The Classic Akai style time stretch in stage 5b

**Status:** Proposed, 29 December 2026 (D-67, package A). For the independent review and the owner.

## Context
Stage 5b was refused whole. No transparent stretcher passes S-5. The character stretch does not need one: Twisted Genetics has its own code (D-19),
and recipe 1.0 already names its modes. Review 08 approved Classic, Revised and Hard, without AKAIZER.

## Decision
- **A port, not a call.** `cyclicStretch` of Paula's Revenge (`e9348ec2`) is ported to `sv_dsp` (`AkaiStretch`) in double precision, behind
  `OfflineStretcher`, with a provenance header. Its AKAIZER code is not copied. Its pitch shift is left out: stage 5a does that.
- **The renderer stays 0.3.0.** Every recipe with a stretch was refused until now, so no key that rendered before changes its bytes (rule E-110). The
  method is written into the render's list of methods. A change to the method needs `/2` and a new renderer version.
- **One file for the stage**, `TimeStage.cpp`: lengths, positions, refusals, and the choice by `time.algorithm`. Package B adds its case there.
- **Lengths are rounded once**, from the region to the output (doc 09 §3), also after a repitch. So a repitched loop lands on its tempo to the frame.
- **No hidden default.** A recipe without `cycle_length` is refused. The editor writes 1,000.
- **T = 1 leaves the audio as it is**, bit for bit, although Revised itself would move some cycles.
- **Slices** of a sound stretched to a number of frames get the ratio instead: the number belongs to the whole region.

## Consequences
- The recipe module, the database and old recipes are unchanged. An older app of version 0.3.0 opens such a recipe and refuses to play or export it.
- Tempo in the lists: an edited sample stretched by length shows the source's tempo divided by the stretch. By tempo it shows the target, as before.
- Playing sound is exchanged as for a change of pitch (`play()`), with package D's improvement when that comes.

## Alternatives
- *Call the original:* single precision, and a dependency on another program. Rejected.
- *A new renderer version:* every kept render would be made again for no change in any byte.
- *Mend the end of the sound* (the last cycles run past the source): it would no longer be the reference. Left for the review.

## Addition, 30 December 2026 (D-69, Review 09)
- **The method is a character effect. It does not promise the pitch.** A4/V2 and A6/V4 stay FAIL. The output and the method names (`/1`) are unchanged.
- **Own criteria for the three modes**: [AKAI-CHARACTER-CRITERIA-1](../research/editor/AKAI-CHARACTER-CRITERIA-1.md), committed before the measurement. The transparent criteria are unchanged.
- **Results** ([D69-A](../research/editor/D69-A.md)): pitch inside the cycles passes in 4,860 of 4,860 runs. The level from the second cycle on **fails** in 31 of 3,240, all tones above 3.3 kHz, because cycles that start
  between two frames are read on a straight line. The first pair is as in the original, to 0.00001 dB.
- **Port and original can differ in Revised** for an exactly periodic sound and a long cycle: several joins fit equally well and rounding decides (2 of 6,120 runs). The rule "the first of equal ones wins" does not settle it, because the values are equal only before rounding. **(Corrected in the addition of D-70 below: the two sounds were not exactly periodic. They differed in their last bits; true repeats agree.)**
- **The end:** above x1 sound is missing from up to (C + F + R)(T - 1) + R frames before the end, partly silence; below x1 the source's last frames, up to about C (1/T - 1), are not played. Both as in the original.
- **Later, only if the owner's ears ask for it:** a method `/2` with another name, which mends the end or reads between frames without dulling. It needs its own criteria and a new renderer version. Not proposed now.

## Addition, 30 December 2026 (D-70, Review 10)
- **`/1` stays as it is**, with L1, L3, A4 and A6 FAIL. Near-ties of Revised are a scoped exception for the diagnostic build only.
- **What keeps `/1` reproducible is the flag `-ffp-contract=off`** of `sv_dsp`: 0 of 3,362 runs changed over 8 such builds, arm64 under QEMU among them; 11 to 29 changed with fused or reordered arithmetic ([D70-A](../research/editor/D70-A.md)). **The flag is part of the method and must not be removed.**
- **The addition of D-69 is corrected:** its two tones were not exactly periodic. For exact ties "the first of equal ones wins" does hold. For nearly equal places it does not: a change of the sound's last bit moves the joins of `/1`.
- **Proposed, not introduced:** `tg.akai.revised/2`: scores in whole numbers, and the earliest place within 1/4,096 of the best squared correlation ([criteria 1](../research/editor/AKAI-TIE-CRITERIA-1.md), [criteria 2](../research/editor/AKAI-TIE-CRITERIA-2.md)). It passes on held-out sounds except for the level (T6), which fails as in `/1`.
- **If it is ever introduced:** a new value of `time.algorithm` in a new recipe version. `akai_revised` means `/1` for good; no saved recipe changes unless the user asks. Classic and Hard stay `/1`.

## Addition, 30 December 2026 (D-71, Review 11)
- **`/1` stays; `/2` stays a test program.** Criteria version 2 is accepted for the prototype only. It is no pass for `/1`, and T6 of `/2` stays FAIL.
- **The flag has a test** for `sv_recipe`, `sv_dsp` and `sv_render`, Repitch included ([D71-A](../research/editor/D71-A.md)).
- **Open:** the app may link the copy of r8brain that `sv_engine` compiles without the flag. In that link order on arm64 (QEMU), Repitch changes in its last bits and Revised takes other joins in 79 or 80 of 542 sounds. A one-line repair is proposed, not applied. Equal bytes after a Repitch also depend on the system's sin, cos and exp.
- **Before `/2` could go further:** the owner's listening ([plan](../research/editor/AKAI-LISTENING-PLAN-1.md)), then the conditions of Review 11.

## Addition, 31 December 2026 (D-73, Review 12)
- **The open point of D-71 is closed on Linux:** r8brain is compiled without fused arithmetic everywhere ([ADR-0045](ADR-0045-resampler-arithmetic-and-renderer-0-3-1.md)). In the app's link order 0 of 542 sounds differ, arm64 under QEMU included ([D73-A](../research/editor/D73-A.md)). A Mac has not run it.
- `/1` is unchanged. A render with a repitch has the key version 0.3.1; one without keeps 0.3.0.
