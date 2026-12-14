# Before and after: /tmp/d-dev/runs/original-0.6.0r/validation.json vs /tmp/d-dev3/runs/original-0.7.0/validation.json

Before: `/tmp/d-dev/runs/original-0.6.0r/validation.json`  
After: `/tmp/d-dev3/runs/original-0.7.0/validation.json`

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
| KEY-PROG | self-check | 48 | 48 | 48 | 0 | 0 |
| KEY-SCALE | self-check | 24 | 24 | 0 | 0 | 24 |
| KEY-TUNING | self-check | 24 | 24 | 24 | 0 | 0 |
| NOTE-CMP | self-check | 10 | 10 | 10 | 0 | 0 |
| OCT-INJ | self-check | 270 | 270 | 270 | 0 | 0 |
| ROOT-CENTS | self-check | 549 | 549 | 549 | 0 | 0 |
| ROOT-CHAR | characterisation | 17 | 13 | 13 | 4 | 4 |
| ROOT-SHEPARD | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOT-SVR04 | self-check | 16 | 15 | 15 | 1 | 1 |
| ROOT-SWEEP | self-check | 549 | 549 | 549 | 0 | 0 |
| TEMPO-EXCERPT | self-check | 48 | 48 | 48 | 0 | 0 |
| TEMPO-GATE | self-check | 5 | 5 | 5 | 0 | 0 |
| TEMPO-LOOP | self-check | 128 | 128 | 128 | 0 | 0 |
| TEMPO-NEG | self-check | 1 | 1 | 1 | 0 | 0 |
| TEMPO-OUTRANGE | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO-OUTRANGE | characterisation | 8 | 0 | 0 | 8 | 8 |
| TEMPO-SWING | self-check | 16 | 16 | 16 | 0 | 0 |

## Records whose verdict changed (24)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY-SCALE-A#-major | self-check | A# major | A# major, PASS | None, FAIL |
| KEY-SCALE-A#-minor | self-check | A# minor | A# minor, PASS | None, FAIL |
| KEY-SCALE-A-major | self-check | A major | A major, PASS | None, FAIL |
| KEY-SCALE-A-minor | self-check | A minor | A minor, PASS | None, FAIL |
| KEY-SCALE-B-major | self-check | B major | B major, PASS | None, FAIL |
| KEY-SCALE-B-minor | self-check | B minor | B minor, PASS | None, FAIL |
| KEY-SCALE-C#-major | self-check | C# major | C# major, PASS | None, FAIL |
| KEY-SCALE-C#-minor | self-check | C# minor | C# minor, PASS | None, FAIL |
| KEY-SCALE-C-major | self-check | C major | C major, PASS | None, FAIL |
| KEY-SCALE-C-minor | self-check | C minor | C minor, PASS | None, FAIL |
| KEY-SCALE-D#-major | self-check | D# major | D# major, PASS | None, FAIL |
| KEY-SCALE-D#-minor | self-check | D# minor | D# minor, PASS | None, FAIL |
| KEY-SCALE-D-major | self-check | D major | D major, PASS | None, FAIL |
| KEY-SCALE-D-minor | self-check | D minor | D minor, PASS | None, FAIL |
| KEY-SCALE-E-major | self-check | E major | E major, PASS | None, FAIL |
| KEY-SCALE-E-minor | self-check | E minor | E minor, PASS | None, FAIL |
| KEY-SCALE-F#-major | self-check | F# major | F# major, PASS | None, FAIL |
| KEY-SCALE-F#-minor | self-check | F# minor | F# minor, PASS | None, FAIL |
| KEY-SCALE-F-major | self-check | F major | F major, PASS | None, FAIL |
| KEY-SCALE-F-minor | self-check | F minor | F minor, PASS | None, FAIL |
| KEY-SCALE-G#-major | self-check | G# major | G# major, PASS | None, FAIL |
| KEY-SCALE-G#-minor | self-check | G# minor | G# minor, PASS | None, FAIL |
| KEY-SCALE-G-major | self-check | G major | G major, PASS | None, FAIL |
| KEY-SCALE-G-minor | self-check | G minor | G minor, PASS | None, FAIL |
