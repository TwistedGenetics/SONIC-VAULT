# Fine cents in an exported file's root note: submission for the independent reviewer

Date: 23 December 2026. Status: **proposal only; nothing here is built.** It would change files the owner has accepted.

## The question

A sample with root note 48, repitched by +3 semitones and +30 cents, sounds at 51.30. Today the exported WAV states root 51 and no
fraction (`render/1.4`: "fine cents are not a note"). Should the 30 cents be stated too, and what about negative cents?

## What the file can say

The `smpl` chunk has two fields: `dwMIDIUnityNote`, a whole MIDI note, and `dwMIDIPitchFraction`, how far the sample's pitch lies
**above** that note, as a fraction of a semitone in 1/2^32. It cannot say "below". So 10 cents below note 51 can only be written as note
50 plus 0.90.

## What samplers do with it

Not measured here. No sampler or DAW was tested, and no source is claimed. The rule below is chosen so that a program that ignores the fraction
is never far off:

| The sound | Written exactly | A program that ignores the fraction is wrong by |
|---|---|---|
| +30 ct (51.30) | 51 + 0.30 | 30 ct, as today |
| -10 ct (50.90) | 50 + 0.90 | **90 ct**; today it is 10 ct |

## Proposal

- 0 to +50 cents above the whole note: write the fraction.
- Otherwise: write the nearest whole note without a fraction, as close as today or closer.

So a program that reads the fraction is exact for the first group and at most 50 cents off for the second; one that ignores it is at most 50 cents off for both.

## What would change

- Files of recipes with fine tuning whose root is known or set: the note can change by one (from +51 cents, or below -50), and the fraction is new.
- Their render key changes, because the settings text already contains the root and the fraction. Their audio does not.
- Files without fine tuning, or without a known root: nothing.

## Questions

1. Is the rule acceptable, or should the exact form be written always, or never?
2. Which programs should be checked before the owner is asked? Ableton Live is the one the owner uses.
3. Should a folder's row show the cents beside the root ("D#2 +30 ct")?
