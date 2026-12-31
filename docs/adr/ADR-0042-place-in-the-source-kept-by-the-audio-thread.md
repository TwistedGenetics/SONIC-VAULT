# ADR-0042: The audio thread keeps the place in the source when pitch, crop or A/B changes

**Status:** Proposed, 29 December 2026 (package D, D3; Review 08 allows it to start). For the independent review (ChatGPT) and the owner. It touches the accepted
audition engine (R-13.1, rule 3) and extends ADR-0038.

## Context
SV-ENG-018. While a sound plays in the sample editor, another pitch, crop or side of A/B went through `play()`: the message thread read the position, and gave the new clip a
start frame. Two faults:
- A block that the device played in between was heard again.
- The start frame was the same **time** in the new clip, not the same place in the sound. After a crop, or a pitch change, the sound jumped to another place of the source.

ADR-0038 corrected the first for changes that leave length and place alone (gain, width, fades, equaliser, vintage).

## Decision
- **Each clip says what it holds:** `AudioClip::timeline` = source, start, step; frame p of the clip is frame `start + p x step` of the source. Backwards, the step is negative. The
  editor writes it from the recipe before the clip is handed over (`timelineOf`). The source is an address, compared and never followed.
- **`AuditionEngine::exchangeAtPlace (clip, loop, place, curve)`.** At the exchange the audio thread takes the position of the voice that sounds, and works out the frame of the new
  clip with the same place in the source. One multiplication and one division. The part of a frame that rounding takes away is kept in the voice, so that many exchanges do not drift.
- **A place that the new clip does not have** (cropped away) gives its beginning, with the sample's own attack, as before.
- **An exchange never starts a sound.** When the sound has ended or was stopped, or another sound plays, the clip is dropped.
- **Curve.** The caller says it. Only a crop is the same signal at the place where both have it: equal gain. Pitch and A/B keep the equal-power curve that was accepted.
- **Reverse** keeps the time since the start, as before (`Place::time`), but the audio thread takes it, so no block is repeated.
- **All exchanges of the editor use this call**, those of ADR-0038 too. With nothing moved, it gives what `exchange()` gives, bit for bit (tested, also in the middle of fades), and it
  closes a last gap: `exchange()` that arrived just after the end of a sound played its last blocks again. `exchange()` and `play()` themselves are unchanged.

## Consequences
- Changed for the person: after a crop the sound goes on where it was, and does not jump. A/B compares the same place of the sound, also when A is cropped or repitched. From B
  at a place that A has cropped away, A starts at its beginning.
- Time stages (packages A and B): `timelineOf` takes the step from the length of the render, so a stretched sound keeps its place without a change here. For slices it is exact at the
  slice starts only when slice positions are scaled evenly, as `tg.slicefit/1` does.
- Audio thread: no lock, allocation, free, or file access.

## Alternatives
- *The message thread maps the position:* the place is right, the repeated block stays.
- *The caller gives a map from the old clip to the new one:* wrong when several exchanges wait in one block, because the caller does not know which one sounds.
- *Equal gain for pitch and A/B too:* the self-test and Review 05 hold them to equal power. A side that differs little swells by up to 3 dB for 5 ms at the switch, as before. For the reviewer.

## Review 09 (30 December 2026)
- Accepted on Linux evidence: equal power stays for pitch and A/B, equal gain for a crop. Two equal sounds at full level reach +3.01 dB for up to 240 frames (5 ms at 48 kHz). Tested; nothing limits it, and the
  known limitations say so. Another curve needs its own measured proposal.
- **With a Classic Akai stretch the place is nominal.** The clip says "output place ÷ ratio", a straight line. The stretch itself reads a cycle of the source again and again and mixes two of them at each join,
  so the frame heard can lie up to about one cycle beside the nominal place. An exchange lands on the nominal place. For slices (package B) the map is in pieces: to be checked before B is connected.

## D-70 (30 December 2026)
- Measured with the filter, the transient shaper and the Classic Akai stretch in the edit: 1,536 switches, at most +3.010 dB for at most 220 frames at 44.1 kHz, the place within half a frame of the new clip ([D70-D](../research/editor/D70-D.md), section 4).
  An edit with a filter or a shaper always uses the equal-power curve, a crop too.

## Extended 31 December 2026 (Review 12, ruling 3): a clip in pieces
- `Timeline` can hold one piece for each slice of a break fitted to a tempo. At an exchange the audio thread looks for the slice by halving, once in each list, and compares the two lists (at most 4,096 slices). No lock, no memory. The list goes with the clip.
- In the silence behind a slice the place is the slice's end. An exchange there goes on with the next slice: nothing is heard twice, nothing is left out. If only gain, width or the like changes, the lists are equal and the time stays, also in a gap.
- What a shorter slot cut away has no frame in the clip. An exchange from there goes on with the next slice.
- Clips without slices take the same way as before: one multiplication and one division.
