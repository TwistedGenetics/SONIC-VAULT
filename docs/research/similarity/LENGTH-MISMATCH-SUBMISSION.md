# Submission to the reviewer: closest matches of very different length (SV-BETA-010, 22 December 2026)

Implementation-reported, for ChatGPT's independent review. **Nothing described under "Proposal" is in the application.** No score, threshold,
ranking or acceptance criterion was changed. Generated sounds only: none of this is real-world accuracy.

## What the owner saw

High similarity between short samples and much longer, apparently unrelated recordings (build `36039673`). The files are not known to us, so
the owner's own pairs are not reproduced; the behaviour is reproduced on generated sounds.

## Cause

"Closest matches" is the cosine of two summary vectors with no length in them. For Spectral (`fp-summary/0.1-proto`) the vector is the mean and
the spread of 33 band levels over the loud frames of **the first 10 seconds** (`SpectralSummary.h`: `maxSeconds`; `SpectralSummary.cpp`:
`analysisSignal`, `spectralSummaryMono`); Pitch-independent reads 11 seconds. A 0.3 s hit and a three-minute recording with a similar average spectrum therefore score alike.

**Length does not raise the score; it is not looked at.** A sound of any length has about the same chance of an accidental high score.

## Reproduction and measurements

    OPENBLAS_NUM_THREADS=1 python3 -I prototypes/similarity/study_length_mismatch.py --out FILE

Development seed 701; 132 one-shots (0.05 to 3.87 s, 11 families) and 65 recordings (20 to 58 s, built from other sounds). "Unrelated" = no
sound of the short one's family is in the recording. Raw result: `prototypes/similarity/results/beta010_length_mismatch_dev701.json`. The Python
references are used (their parity with the C++ methods has its own tests). Linux cloud workspace; other platforms not run.

Unrelated pairs:

| Method | Pair | n | median | 95 % | highest | at 0.90 or more |
|---|---|---|---|---|---|---|
| Spectral | short, short | 7,920 | 0.149 | 0.721 | 0.994 | 1.5 % |
| Spectral | short, long | 6,936 | 0.272 | 0.779 | 0.987 | 1.7 % |
| Pitch-independent | short, short | 7,920 | 0.720 | 0.943 | 0.996 | 12.1 % |
| Pitch-independent | short, long | 6,936 | 0.635 | 0.853 | 0.933 | 0.8 % |

- The same recordings cut to 1, 2, 5, 10, 20 and 40 s against unrelated short sounds (Spectral): 95 % at 0.783, 0.781, 0.769, 0.779, 0.779,
  0.755. The 10 s and 20 s rows are equal because only the first 10 s are read; the 40 s row has fewer recordings.
- 17.4 % of the short sounds have an unrelated long recording at 0.90 or more by Spectral, 8.3 % by Pitch-independent.
- In the 20 closest matches by Spectral, 12.5 % of the places go to unrelated long recordings; by Pitch-independent 0.5 %.
- **Near duplicates are not the cause here**: of 8,580 short and long pairs, 52 could be compared at all by the fingerprint and none reached the
  medium threshold. (`fingerprint/0.1-proto` also reads only 10 s; a gate on duration exists in `near-duplicate/0.2-proto`, not adopted.)

## Proposal (not built)

List sounds of very different length apart: when the shorter is less than a quarter of the longer, under their own heading ("Much longer or
shorter sounds"), scores unchanged. Alternatives measured on the same data (20 places per short sound; "found" = share of the other one-shots of
the same family that are in them):

| Rule | Spectral: unrelated long | Spectral: found | Pitch-ind.: unrelated long | Pitch-ind.: found |
|---|---|---|---|---|
| today | 12.5 % | 0.606 | 0.5 % | 0.813 |
| apart below 0.5 | 0 | 0.698 | 0 | 0.756 |
| **apart below 0.25** | 0 | 0.737 | 0 | 0.825 |
| apart below 0.1 | 0.8 % | 0.706 | 0 | 0.815 |
| score x ratio^0.05 | 4.1 % | 0.694 | 0 | 0.832 |
| score x ratio^0.1 | 1.5 % | 0.729 | 0 | 0.820 |
| score x ratio^0.2 | 0.3 % | 0.751 | 0 | 0.787 |

Why listing apart rather than a multiplier: the number shown stays the measured cosine, and a long recording that really contains the short
sound stays visible in its own list.

## Limits

- The rule and its limit were compared on development data, so these figures choose, they do not validate. Adoption needs an untouched set
  committed first (rule 13). Seeds 801 and 811 to 813 were not run.
- It cannot fix accidental high scores between sounds of similar length (1.5 % and 12.1 % above): those come from the summaries themselves.
- The share of long recordings here (33 %) is a property of the generated pool; a real library's is different. ERROR (not measured): the owner's
  own files, real recordings, and long recordings that contain the short sound itself.

## Questions for the reviewer

1. Is listing apart below a ratio of 0.25 the right correction, or a penalty on the score?
2. Which untouched set and which pass criterion should judge it?
3. Should the first-10-seconds limit be kept for Find Similar Sounds?
