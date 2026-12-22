# Transient sensitivity: submission for the independent reviewer

Date: 22 December 2026. Status: **proposal only; nothing here is built** (lead's decision of 22 December).
Implementation-reported, generated audio only. It says nothing about accuracy on real breaks.

## The question

The slicer's Sensitivity slider (0 to 100, default 50) often changes nothing. Should its range be widened, and how?

## Why it does so little

The slider is connected: window, command and detector receive the same value. The detector (`tg.onset.flux/1`,
`modules/sv_dsp/src/Onsets.cpp`) takes a peak when it is above 0.8 x the local mean plus `delta` x the largest peak, with
`delta = 0.04 - 0.04 x sensitivity`, never below 0.005. So the whole slider moves `delta` from 4 % to 0.5 % of the largest
peak. The spectrum is log-compressed before peaks are taken, which lifts quiet hits: in the 24 breaks the weakest detected
peak at 50 lies between 4 % and 13 % of the largest. Most hits are therefore above the limit at every setting. The two constants came from tuning that
detector to find all hits; no record found says they were chosen as a user's range.

## Measurements

Setup: 48 hits, 8 at each of 0, -6, -12, -18, -24 and -30 dB, eighth notes at 170 BPM, stereo, 44.1 kHz; noise at -90, -60
and -45 dBFS; hit found = a point within 15 ms. Each cell is points / hits found / missed / false, at -60 dBFS noise.

| Hits | 0 | 25 | 50 | 75 | 100 |
|---|---|---|---|---|---|
| Snare | 41 / 41 / 7 / 0 | 41 / 41 / 7 / 0 | 41 / 41 / 7 / 0 | 41 / 41 / 7 / 0 | 41 / 41 / 7 / 0 |
| Kick | 53 / 40 / 8 / 13 | 54 / 40 / 8 / 14 | 62 / 48 / 0 / 14 | 62 / 48 / 0 / 14 | 62 / 48 / 0 / 14 |
| Hat | 50 / 48 / 0 / 2 | 50 / 48 / 0 / 2 | 50 / 48 / 0 / 2 | 50 / 48 / 0 / 2 | 50 / 48 / 0 / 2 |

On the 24 generated breaks (`BreakGenerator.h`, set 1, 17 to 27 onsets each) the count is the same at 0 and at 100 in 16;
the largest change is 4 points.

## Candidates

All three leave the result at 50 to 100 as it is, so the default does not change. Below 50:

- **S, strength limit:** take the detector's result at 50; keep a point if its strength is at least 1.2 x (0.5 - s), s from 0 to 1.
- **A, linear range:** `delta` goes in a straight line from 0.02 at 50 to 0.5 at 0.
- **B, geometric range:** `delta` = 0.02 x 25^(1 - 2s), the same ends as A.

Points on the graded hits, -60 dBFS noise (false points in brackets):

| Hits | S at 0 / 25 | A at 0 / 25 | B at 0 / 25 | all at 50 |
|---|---|---|---|---|
| Snare | 1 / 23 | 5 / 23 | 5 / 40 | 41 |
| Kick | 7 / 16 | 8 / 16 | 8 / 40 (8) | 62 (14) |
| Hat | 12 / 27 | 12 / 26 | 12 / 48 (2) | 50 (2) |

- With S every lower setting is a subset of the higher ones, by construction. With A or B a point absent at 50 appeared at
  a lower setting in 3 of the 24 breaks, because a dropped peak no longer hides its neighbour.
- A spreads the change over the whole lower half; B does most of it below 25.
- The author prefers A: it changes only a range, not the kind of rule, and never left fewer than 5 points here. S is the most predictable.

## Limits

- The constants (1.2, 0.5, 25) were chosen on this same development material. None is validated.
- No candidate changes anything above 50. The slider's upper half stays almost without effect.
- S can leave one slice at 0.
- A quiet setting keeps loud hits, not musically important ones: ghost notes go first.
- The kick's false points come from its decay and are present now; no candidate is meant to correct them at 50.

## Existing edits

Stored markers are read as frame positions. Opening an edit never runs the detector, and the recipe and its hash do not contain the
sensitivity. The value is stored with each detected marker as a note of its origin. A candidate would therefore change no existing
edit, but the same number below 50 would mean something else for new markers, so the method identifier stored with them should change.

## What the build does meanwhile

The detector is unchanged. When the transients are the same at 0, 50 and 100 for the audio and region, the slicer
says "same at any setting" beside the slider.

## Questions

1. Is a change of the slider's range (A or B) a method revision that needs its own untouched set, or a control change?
2. Which candidate, if any, should go forward, and with which acceptance criterion?
3. Should the new range carry a new method identifier, as proposed above?
4. Should the upper half be given an effect too, given that it can only add quieter and more doubtful points?

If a method test is asked for, an untouched set has to be committed first. None has been made or run.

## Files

`sensitivity_measure.cpp` and `sensitivity-ranges-2026-12-22.txt` (now, A, B); `sensitivity_measure_strength.cpp` and
`sensitivity-strength-2026-12-22.txt` (now, S). Both compile with `Onsets.cpp`, `ZeroCrossing.cpp` and the test's `BreakGenerator.h`.
