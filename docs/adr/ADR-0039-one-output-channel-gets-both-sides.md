# ADR-0039: An output with one channel gets (L + R) / 2

**Status:** Proposed, 24 December 2026 (D-63). Recommended by the reviewer (Review 06, finding 2) and ordered by the lead; for Review 07 and the owner. It
touches the accepted audition engine (R-13.1, rule 3).

## Context
A sound output with one channel (a headset in call mode, a mono interface, one active channel) got the left channel alone. What lies only on the right was silent,
and nothing in the window said so.

## Decision
- With one output channel `AuditionEngine::process` makes the finished two-channel sound as always: voices, notes, fades, the loop's seam, the volume. The very last
  step replaces it by **(L + R) / 2**. Everything that has or measures two channels comes before; exports, dragged files and renders do not pass here and stay stereo.
- The right side is kept in 4,096 frames that belong to the engine object. A larger block goes in parts. No allocation, lock or file access on the audio thread.
- The number of channels is read for each block. A device may change it while a sound plays: the place is kept and nothing is started again.
- **With two channels nothing changes, bit for bit.** A sound of one channel on an output of one channel is what it was, bit for bit.
- The app says it: at the Stereo width ("Your sound output is mono. Width cannot be heard on it.") and in the health report.

## Consequences
- (L + R) / 2 is the middle of the width formula, so on such an output every width sounds the same. That is what mono means; it is said, not hidden.
- What is opposite on the two sides cancels and is silent. A part on one side only is 6 dB quieter than on its own channel. A sound that is the same on both sides
  keeps its level, and nothing can clip that did not clip before.

## Alternatives
- *Left only (as before):* hides half of the sound.
- *(L + R) / sqrt 2:* keeps the level of unrelated sides, but raises what is the same on both by 3 dB: it can clip, and a sound of one channel would change.
- *In the device callback:* the same arithmetic, but every other caller of the engine (the simulated device, tests) would have to repeat it.
