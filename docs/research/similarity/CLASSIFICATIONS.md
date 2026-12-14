# The six classifications: definitions, confidence thresholds and display rules

**Status.** Owner decisions D-43 to D-45 (2 December 2026) implemented in the engine: `sv::similarity::classify()`, `notesToShow()` (`Classification.h`), and `pitch-variant/0.2-proto` (`PitchVariant.h`, `pitch_variants.py`).
- **No interface yet.** Nothing is drawn until a design is approved.
- **Provisional thresholds.** Every threshold below was chosen on **generated audio** (a DEV split) and is reported on a separate generated TEST split, on the sandbox. These are synthetic results, kept apart from real-world accuracy, which has not been measured (independent engineering checkpoint, 2 December). They are replaced by thresholds from real material and your judgement before any release.

## 1. The six, as approved (D-43)

A pair gets **at most one** classification: the most specific one its evidence supports, in this order:
1. Identical file;
2. Same audio;
3. Repitched copy or Same sound, other note (D-44: before near duplicates);
4. Near duplicate;
5. Similar sound.

| # | Label (approved wording) | What it means | Evidence | Method | Stored as | Never |
|---|---|---|---|---|---|---|
| 1 | **Identical file** | the same bytes | equal content hash (xxh3-128 of the file) | hash equality | `duplicate_groups.kind = 'exact'` | |
| 2 | **Same audio** | other bytes (container, tags), the same decoded audio | equal canonical PCM hash (C1 `pcmHash`, which includes the sample rate and channel count) | hash equality | `duplicate_groups.kind = 'audio'` | |
| 3 | **Near duplicate** | different decoded audio, the same source after gain, trim, sample-rate conversion, lossy re-encoding, moderate noise or mild EQ | a verified fingerprint score at or above the threshold; an embedding only proposes candidates | `fingerprint/0.1-proto`, rule `near-duplicate/0.1-proto` | `duplicate_groups.kind = 'near'` (star groups, no chaining) | a pitch relationship (D-44) |
| 4 | **Similar sound** | not a duplicate: sounds alike | cosine of comparable C2 embeddings (same model and preprocessing) | waits for Stream D's model | never in `duplicate_groups` | a duplicate label |
| 5 | **Repitched copy** | one recording played at another speed | the pitch-variant check passes (a shift of at least 0.5 semitone explains the pair better than no shift, timbre gate, fingerprint after restoration) **and** the durations scale with the shift (mode `varispeed`, within 0.3 semitone) | `pitch-variant/0.2-proto` | a pair suggestion; never grouped | a near duplicate (D-44); grouped |
| 6 | **Same sound, other note** | the check passes but the durations do not scale (mode `keep_duration` or `unknown`): a duration-kept pitch shift of one recording, or another note of one instrument, which the audio alone cannot tell apart (L6) | as 5, with the other mode | `pitch-variant/0.2-proto` | a pair suggestion; never grouped | a near duplicate; grouped; a badge in result lists |

**No automatic action, for any of the six.** Nothing deletes, moves, merges or renames a sample or a file. Classifications 5 and 6 are never grouped (`ClassifiedPair::automaticAction` and `PitchVariantSuggestion::automaticAction` are `false`, and tested).

## 2. Confidence thresholds per classification (D-43)

**What a confidence band means.** It is taken from the classification's own thresholds:
- **high:** at or above the score where at most 0.1 % of the DEV negatives would be shown as this classification;
- **medium:** at or above the score where at most 1 % would be;
- **exact:** hash equality;
- **uncalibrated:** no threshold has been measured. This is never reported as a confidence.

Where the data gives no such point, the band does not exist. It is never invented.

| Classification | Score | medium (threshold → TEST) | high (threshold → TEST) | Source |
|---|---|---|---|---|
| Identical file | — | — | **exact** | hash equality |
| Same audio | — | — | **exact** | hash equality |
| Near duplicate | fingerprint score | **0.8748** → recall 0.958, FPR 1.10 % (1104/1152; 224/20,332) | **0.9726** → recall 0.813, FPR 0.197 % (936/1152; 40/20,332) | `results/near_duplicates.json`, DEV seed 201, TEST seed 202 ([RESULTS.md](RESULTS.md) §1) |
| Similar sound | embedding cosine | **uncalibrated** (placeholder 0.8, never shown as a confidence) | uncalibrated | waits for a real model and owner-judged pairs |
| Repitched copy | pitch-variant score (0.2) | **no such band:** fewer than 1 % of DEV negatives are named "Repitched copy" at any score, so the 1 % point does not bind. Below "high", TEST recall does not rise (556/576 either way) | **0.5964** → recall 0.965 (556/576), FPR 0.23 % (18/7,848) | `results/pitch_variants_v02.json`, DEV seed 301, TEST seed 302 ([RESULTS.md](RESULTS.md) §4.4) |
| Same sound, other note | pitch-variant score (0.2) | **0.9043** → recall 0.670 over the duration-kept variants (386/576), FPR 1.08 % (85/7,848; 47 of them same-family pairs of 336) | **no such band:** same-family tonal sounds score 1.0 (L1, L6), so there is no 0.1 % point | the same run |

**What these figures do and do not cover.**
- **Repitched copy by shift.** At 0.5964 on TEST: ±1 semitone 189/192, ±2 190/192, ±12 177/192.
- **No mislabelled positives.** No varispeed variant was named "Same sound, other note", and no duration-kept variant was named "Repitched copy" (0/576 each way).
- **Same sound, other note by shift.** ±1 semitone 172/192, ±2 141/192, ±12 73/192. The phase-vocoder octave is the weak case, as in 0.1.
- **Other notes of one instrument are not in this protocol.** Separately rendered notes are measured by `eval_pitch_candidates.py` ([RESULTS.md](RESULTS.md) §4.1). There the 0.1 check accepted 166 of 224, all with mode "duration kept": the description "Same sound, other note" fits them.
- **Not measured:** real recordings, real instruments, and the owner's library.

## 3. Repitched copies are not near duplicates (D-44)

**The rule.** `classify()` puts the pitch relationships before near duplicates. A pair counts as a pitch relationship when a shift of at least 0.5 semitone explains it better than no shift, by at least the 0.2 margin. Such a pair is never a near duplicate, whatever its unshifted fingerprint score.
- **Shown:** if it reaches its own classification's threshold, it is shown as a Repitched copy or as Same sound, other note.
- **Not shown:** if it falls below that threshold, it is not shown as a duplicate at all. It can still be a Similar sound.

**Why it matters, measured on the 0.1 TEST split** ([RESULTS.md](RESULTS.md) §4):
- The near-duplicate fingerprint alone would accept 16 % of the pitch variants as near duplicates.
- With the pitch check first, 2.5 % would be accepted.

**Tested.** `test_classification.cpp`: a pair with fingerprint 0.99 and a verified varispeed shift is a Repitched copy, not a Near duplicate.

## 4. "Same sound, other note" (D-45)

**Filter.** It has its own classification id, `same_sound_other_note`, so a filter can show or hide it on its own. It is never mixed with duplicates or with "Similar sound".

**Confidence indicator.** It has the "medium" band only, at 0.9043 (§2). No "high" exists on present evidence, and none is shown.

**The musical note, only where reliable** (`notesToShow`). The note comes from Stream D's root-note evidence (`root-note/0.3.0` in C++, 0.4.0 in Python), or from a root note you confirmed. A sample's root note counts as reliable on its own when one of these holds:
- **You confirmed or entered it.** User data wins: it is shown as you gave it.
- **D's result meets every condition:**
  - gate `ok`: not `octave_ambiguous`, `not_single_pitch`, `atonal`, `silent` or `too_short`;
  - a MIDI root note;
  - cents within ±35. That is the range D's validation covers: root note 549/549 over MIDI 24 to 84 with offsets up to ±35 cents. Nearer a quarter tone, the note name is a coin toss.

**When both samples are reliable,** their two notes must also agree with the measured interval within 0.5 semitone. These are two independent measurements: D's pitch tracker and E's spectral shift, whose median error is 0.03 cents. If they disagree, no automatic note is shown for either sample, and the conflict is flagged. A confirmed note is still shown.

**No note is shown otherwise.** It is never a guess, and never a pitch class without its octave. Whether an octave-ambiguous pitch class should be shown as, say, "E (octave unknown)" is an owner question.

**Where it appears (proposal, unchanged from [ARCHITECTURE.md](ARCHITECTURE.md) §4.8).** A collapsed inspector row, "Other notes of this sound (n)". Each entry has:
- the interval;
- the note where reliable;
- the confidence;
- a preview button.

There is no badge in result lists. The design itself waits for approval.

## 5. pitch-variant/0.2-proto (E-113)

**What changes.** Only "the shift must beat no shift", which becomes `score - unshifted >= 0.001`.
- **Why.** In 0.1 the strict comparison was decided by rounding when both scores were 1.0. The C++ port found these exact ties.
- **How the margin was chosen.** On the design seeds 398 and 399 only, before any DEV or TEST run (`pitch_variants.py` says how). The first value, 0.01, cost 11 of 510 true pitch variants there; 0.001 cost 3.
- **The 0.1 method is frozen.** It is unchanged and stays the default wherever no version is named.

**Measured** (`eval_pitch_variants_v02.py`; protocol committed at `5be083e` before the run; one verification per pair, both versions):
- **0.1 reproduced its frozen run exactly.** The regression check passed: the same DEV thresholds and the same TEST counts.
- **At the DEV 1 % point (0.9043, the same threshold for both versions):**
  - 0.2: TEST recall 0.8151 (939/1152), FPR 1.147 % (90/7,848);
  - 0.1: 0.8168 (941/1152), 1.160 % (91/7,848).
- **Where the two disagree:** 3 pairs per split, all accepted by 0.1 only:
  - TEST: one same-family negative and two positives, one of them an exact tie;
  - DEV: the same pattern, with no exact tie.
- **The C++ port** has `PitchVariantMatch::effectiveV02()`, computed with the same expression. Its split-501 check against Python's verdicts is in [RESULTS.md](RESULTS.md) §4.4.
