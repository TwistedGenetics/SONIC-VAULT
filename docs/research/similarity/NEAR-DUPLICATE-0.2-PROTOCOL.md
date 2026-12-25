# near-duplicate/0.2-proto: evaluation protocol (written and committed before any 0.2 development)

Stream E, 15 December 2026, on the lead's instruction (rule 13). This file and `prototypes/similarity/fresh_sets.json`
are committed **before** the duration-consistency gate is written, tuned or run on anything.

## Why

In the app's own service, on 1,000 generated detuned-saw one-shots, `near-duplicate/0.1-proto` found every gain and
48 kHz variant (recall 1.000) but only 492 of 2,063 suggested pairs were variants (precision 0.238; RESULTS.md §6.4):
different tonal sounds whose fundamentals lie close together match each other's fingerprint fine structure (L1). Gain,
sample-rate conversion, re-encoding, noise and EQ keep a sound's duration; the designed trims shorten it by a bounded
amount. A pair whose durations are inconsistent with every designed relation is therefore unlikely to be a near
duplicate.

## The method under test

`near-duplicate/0.2-proto` = `near-duplicate/0.1-proto` (the same fingerprint, scores and thresholds: medium 0.8748,
high 0.9726, chosen on DEV seed 201 in December) **and** a duration-consistency gate:

    consistent(a, b)  iff  |d_a - d_b| <= max(slack, (1 - minRatio) * max(d_a, d_b))

where d is the whole decoded duration in seconds. 0.2 suggests a pair if and only if 0.1 does and the pair is
consistent. Nothing else changes. Grouping is not evaluated (pairs only).

## Data

| Set | Use | Definition |
|---|---|---|
| DEV (F1-like) | development: choose the gate's parameters | `eval_near_duplicates.py`'s DEV split, seed 201 (design seeds 98 and 99 may also be looked at) |
| DEV (F2-like) | development | the app-style bench set, seed 20261215 (already run on 15 December) |
| **F1** (fresh) | **validation, run once** | `eval_near_duplicates.py`'s split at **seed 601**, 12 per family, 10,000 cross negatives |
| **F2** (fresh) | **validation, run once** | the app-style bench set at **seed 602**, 1,000 files, through the app's service |

TEST seed 202 (which reported 0.1) is not used for 0.2. F1 and F2's seeds were used by nothing before this commit
(`test_fresh_sets.py`). Neither is generated, scored or looked at until the parameters are frozen in a commit.

## Choosing the parameters (on DEV only; rule stated now)

Grid: minRatio in {0.50, 0.55, 0.60, 0.65, 0.70, 0.75, 0.80, 0.85}; slack in {0.05, 0.10, 0.15, 0.20} seconds.
Admissible: settings whose DEV main-positive recall at the medium threshold is at least 0.1's DEV recall minus 0.005,
and whose DEV (F2-like) variant recall stays 1.000. Chosen: the admissible setting with the fewest DEV (F1-like) false
positives at the medium threshold; ties go to the larger slack, then the smaller minRatio (the more permissive).
If no setting is admissible, 0.2 is abandoned and that is reported.

## The fresh runs (once each, after the freeze)

- **F1** (`eval_near_duplicates_v02.py --fresh`): for 0.1 and 0.2, at the medium and high thresholds: TP, FN, FP, TN,
  recall, FPR, precision in this set, recall by relation, false positives by negative category, stress recall.
- **F2** (`SV_BENCH_SEED=602 sv_tests_similarity_service "[.bench]"`): for 0.1 and 0.2, all and high confidence:
  suggested pairs, precision against the generator's truth, recall of the variant pairs.
- Each result file names the commit, the environment and the time. A second run of a fresh set is not made; if a run
  fails for a technical reason (a crash, a missing tool), that is recorded, and the set counts as used.

## What follows

Nothing changes in the app: 0.1 stays. The lead decides after reading the result, and it goes to the reviewer. Every
figure is on generated audio and is not real-world accuracy.

## Frozen (15 December 2026, before F1 and F2 were generated or run)

**minRatio 0.70, slack 0.15 s**, chosen by the rule above on DEV seed 201 (`prototypes/similarity/results/
near_duplicates_v02_dev_grid.json`): 0.1 at the medium threshold had DEV recall 0.9635 with 203 false positives; the
admissible settings (recall at least 0.9585) were every minRatio from 0.50 to 0.65 and 0.70 with slack 0.15 or 0.20;
the fewest false positives among them: 79 (recall 0.9592), at 0.70 / 0.15. On the F2-like development set (seed
20261215) that setting keeps every variant pair (recall 1.000) and suggests 1,177 pairs instead of 2,063 (precision
0.418 instead of 0.238; at high confidence 901 pairs, 0.546 instead of 0.331). These DEV figures choose; they are not
the result. The result is F1 and F2, run once each with this setting.
