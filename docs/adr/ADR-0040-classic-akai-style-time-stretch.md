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
