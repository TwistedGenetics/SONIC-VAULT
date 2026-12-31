# Which false onsets are the method's own: `tg.eval.slicefit3.attribution/1`

31 December 2026 (Review 14, ruling 4; D-77). Pushed with its scripts **before** the fresh sounds of section 5 are made.
**No verdict changes.** B5 (all extra onsets) and the supplementary gate (all new onsets) stay as they are, are printed first and stay gates. The stress set **fails** them. What follows is counted beside them.

## 1. The source's events, frozen first
Written to a file from the unprocessed break alone, and committed before any method has run on the fresh sounds:
- the audio's SHA-256, the hits, the markers;
- **cut-offs**: the frames where the generator ends a sound that still rings (stress sets; from the generator's own list, [events.cpp](../slicefit2/events.cpp));
- **heard extras**: what the instrument `tg.eval.onset/2` hears in the unprocessed break beside the hits.

A heard extra within 20 ms of a cut-off (one to one) is the same event: it is a cut-off that is **heard already**. All other cut-offs are **hidden** in the source.

## 2. Where an event lies in the output
By the specification, never from the audio: the frame `t` of slice `i` lies at `o(i) + t - s(i)` if the slice still sounds there. In `/3` the last 5 ms before a marker sound a second time; an event there has a second place.

## 3. Matching, one to one, 20 ms, as `tg.eval.match/2`
1. Onsets of the output with the hits. As ever.
2. What is left, with the events at their first places. A pair is **inherited**: *heard already*, or *exposed* (hidden in the source, heard now).
3. What is left, with the second places. A pair is **doubled**, and that is the method's doing.
4. What is left is **made** by the method.

**Attributable to the method = doubled + made.** Nothing is left out: the four numbers add up to B5's extra onsets. No place, class or tolerance is changed after a result.
An event excuses one onset at most. By chance some of the method's own artefacts will lie near an event; so the same is counted with every event moved by 60 ms, and clicks are put in on purpose to see how many are found (section 4).

## 4. The clean counterpart, and the control
- **Clean stress** ([CleanBreaks.h](CleanBreaks.h)): the same breaks from the same seeds, with the same hits, frames, noise and conditions, but no sound is cut off: every sound rings on until it is 70 dB down and ends softly over 30 ms. Built from a copy of the old generator which, with the tails switched off, must give the old breaks bit for bit.
  Only the dense set needs one: the sounds of the separated set are over (more than 120 dB down) where they end.
- If the stress set's new onsets come from the cut-offs, they must be gone here. If they are the method's, they stay. The clean set is judged by the **old** gates, all of them. It does not replace the stress set.
- **Control:** one click (one frame, 0.3) put into each output at a random place at least 40 ms from every hit, before the instrument listens. The counts must rise by nearly as many: at least 75 % of the clicks that the instrument hears must end as "made". If not, this method of attribution is worth nothing and that is the result.

## 5. Sounds
- Known: development seeds and the sets of D-73 and D-74. May be run at any time.
- **Fresh, held out:** [heldout-d77.json](heldout-d77.json): new natural patterns and tempos, seeds 877100001 and 877100101; stress and clean stress, seeds 877200001 and 877200101, offset 1.15. Events frozen and pushed, then **one run** ([run_attribution_once.sh](run_attribution_once.sh)).
- The fresh sounds are also the breaks of [G2-RULES.md](G2-RULES.md), section 3.

## 6. Expected
Stress: FAIL by the old gates, nearly all new onsets exposed cut-offs. Clean stress and natural: PASS by the old gates.
Generated sounds. Real breaks have cuts of their own that nobody lists; there, only "heard already" can be told from "new".
