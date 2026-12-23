# ADR-0038: An equal-gain cross-fade when the editor renders the playing sound again

**Status:** Proposed, 23 December 2026. Narrowly approved by the lead for implementation; for the independent review (ChatGPT) and the owner. It touches
the accepted audition engine (R-13.1, rule 3).

## Context
While a box of the sample editor is dragged, the sound is now rendered again about eight times a second and replaces the one that plays, at the same place
(D-59, SV-BETA-002). The engine cross-fades every change of clip over 5 ms with an equal-power curve. That is right for two different sounds. Here the two
are nearly the same signal, so what they share adds up: measured at the device, the middle of a sustained tone, which width never changes, swelled by
41 % (3 dB) for 5 ms at every exchange.

## Decision
- A new call, `AuditionEngine::exchange (clip, loop, startFrame)`: another render of the **same sound at the same place**. Its two fades are the squares of
  the equal-power ones (sin² and cos²), so their gains add up to 1.
- **The caller declares it; the engine does not guess.** The editor does so only when `sameSoundSamePlace` holds: the recipes differ in nothing but gain,
  fades, and the width, equaliser and vintage stages. Another crop, pitch, time, direction, loop or source, A to B, and the original use `play()`.
- **The audio thread takes the place from the voice it replaces**, not from the caller's `startFrame`. The caller reads the position on the message thread,
  and a block of the device can play before the engine gets the clip. Measured once in the app: the sound then repeated 512 frames.
- `play()` and every other path are unchanged. An exchange by `play()` (pitch, crop, A/B) can still repeat a block in that way.
- The curve is taken only from a voice at full level, or one that has it already. A voice in the middle of `play()`'s own fade keeps its curve, because
  changing it there would be a jump.
- An exchange always fades in, also from frame 0. `play()` from frame 0 does not, to keep a sample's own attack.

## Consequences
- Audio thread: one flag for each voice and one multiplication while a fade runs. No allocation, lock, table or dependence on the audio.
- The exchange is right as far as the two renders agree. The measurements for each kind of change are in `tests/streams/editor/test_width_paths.cpp`
  and in [STEREO-WIDTH-ROOT-CAUSE.md](../beta/0.2.0-test-1/STEREO-WIDTH-ROOT-CAUSE.md).

## Alternatives
- *Equal power everywhere (as before):* swells by 3 dB at each exchange.
- *Equal gain everywhere:* two different sounds would dip in the middle, and accepted behaviour would change.
- *The engine compares the clips:* costs time on the audio thread, and is a guess.
- *Change width inside the audio thread, without rendering:* no exchange at all, but a second implementation of each stage, and preview and export could differ.
