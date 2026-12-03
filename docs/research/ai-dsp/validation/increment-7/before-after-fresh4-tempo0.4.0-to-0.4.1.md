# Before and after: /tmp/svd10/rec/fresh4-t40/validation.json vs /tmp/svd11/rec/fresh4-t41/validation.json

Before: `/tmp/svd10/rec/fresh4-t40/validation.json`  
After: `/tmp/svd11/rec/fresh4-t41/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO4-CHOP | self-check | 12 | 4 | 4 | 8 | 8 |
| TEMPO4-EDGE | self-check | 11 | 7 | 7 | 4 | 4 |
| TEMPO4-EXC | self-check | 24 | 21 | 21 | 3 | 3 |
| TEMPO4-EXCLONG | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO4-GATE | self-check | 4 | 3 | 4 | 1 | 0 |
| TEMPO4-HT2 | self-check | 28 | 28 | 28 | 0 | 0 |
| TEMPO4-HT4 | self-check | 12 | 12 | 12 | 0 | 0 |
| TEMPO4-LOOP | self-check | 20 | 20 | 20 | 0 | 0 |

## Records whose verdict changed (1)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO4-GATE-three-hits | self-check | no tempo | 149.79865671095118, FAIL | not_rhythmic, PASS |
