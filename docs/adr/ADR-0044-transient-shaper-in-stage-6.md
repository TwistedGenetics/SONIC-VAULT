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
