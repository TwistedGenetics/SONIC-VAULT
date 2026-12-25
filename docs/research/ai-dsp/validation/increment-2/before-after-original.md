# Before and after, original matrix: methods 0.1.0-proto versus 0.2.0-proto

Runs at `8ff2648` (clean tree), Linux sandbox. Before: `original-0.1.0`; after: `original-0.2.0`. Regenerate with
`python prototypes/ai-dsp/run_validation.py --version 0.1.0 --matrix original --out A`, the same with `--version 0.2.0 --out B`,
then `--compare A/validation.json B/validation.json`. Synthetic material only.

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| CLASS-ABSTENTION | characterisation | 1 | 1 | 1 | 0 | 0 |
| CLASS-ACCURACY | characterisation | 2 | 2 | 2 | 0 | 0 |
| CLASS-ECE | characterisation | 2 | 2 | 2 | 0 | 0 |
| CLASS-FEATURES | self-check | 1 | 1 | 1 | 0 | 0 |
| CLASS-MACRO | characterisation | 1 | 1 | 1 | 0 | 0 |
| CLASS-PROBABILITIES | self-check | 1 | 1 | 1 | 0 | 0 |
| CLASS-SPLIT | self-check | 1 | 1 | 1 | 0 | 0 |
| CLASS-WORST | characterisation | 1 | 1 | 1 | 0 | 0 |
| KEY-CHAR | characterisation | 4 | 4 | 4 | 0 | 0 |
| KEY-DETUNE | self-check | 24 | 24 | 24 | 0 | 0 |
| KEY-GATE | self-check | 14 | 14 | 14 | 0 | 0 |
| KEY-PROG | self-check | 48 | 47 | 48 | 1 | 0 |
| KEY-SCALE | self-check | 24 | 24 | 24 | 0 | 0 |
| KEY-TUNING | self-check | 24 | 24 | 24 | 0 | 0 |
| NOTE-CMP | self-check | 10 | 10 | 10 | 0 | 0 |
| OCT-INJ | self-check | 270 | 270 | 270 | 0 | 0 |
| ROOT-CENTS | self-check | 549 | 545 | 549 | 4 | 0 |
| ROOT-CHAR | characterisation | 17 | 12 | 13 | 5 | 4 |
| ROOT-SHEPARD | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOT-SVR04 | self-check | 16 | 16 | 15 | 0 | 1 |
| ROOT-SWEEP | self-check | 549 | 549 | 549 | 0 | 0 |
| TEMPO-EXCERPT | self-check | 48 | 48 | 48 | 0 | 0 |
| TEMPO-GATE | self-check | 5 | 5 | 5 | 0 | 0 |
| TEMPO-LOOP | self-check | 128 | 128 | 128 | 0 | 0 |
| TEMPO-NEG | self-check | 1 | 1 | 1 | 0 | 0 |
| TEMPO-OUTRANGE | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO-OUTRANGE | characterisation | 8 | 0 | 0 | 8 | 8 |
| TEMPO-SWING | self-check | 16 | 16 | 16 | 0 | 0 |

## Records whose verdict changed (7)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY-PROG-C-major-square-44100 | self-check | C major | G major, FAIL | C major, PASS |
| ROOT-CENTS-reese-84-44100 | self-check | -24.18 | -19.0686908886903, FAIL | -24.153189752482263, PASS |
| ROOT-CENTS-reese-84-48000 | self-check | -18.31 | -12.730053388661133, FAIL | -18.284312732960473, PASS |
| ROOT-CENTS-saw-84-44100 | self-check | -17.77 | -12.137086591511093, FAIL | -17.77330287818586, PASS |
| ROOT-CENTS-saw-84-48000 | self-check | -13.94 | -8.464146261960082, FAIL | -13.936330876913416, PASS |
| ROOT-CHAR-sine-30Hz | characterisation | 23 | None (gate atonal, octave None, poly None, corrected 0), FAIL | 23 (gate ok, octave consistent, poly single_pitch, corrected 0), PASS |
| ROOT-SVR04-closed-hat | self-check | atonal|not_single_pitch | atonal, PASS | too_short, FAIL |
