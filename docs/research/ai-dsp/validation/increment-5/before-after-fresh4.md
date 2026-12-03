# Before and after: /tmp/svd8/rec/fresh4-t3/validation.json vs /tmp/svd9/rec/fresh4-t31/validation.json

Before: `/tmp/svd8/rec/fresh4-t3/validation.json`  
After: `/tmp/svd9/rec/fresh4-t31/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO4-CHOP | self-check | 12 | 4 | 4 | 8 | 8 |
| TEMPO4-EDGE | self-check | 11 | 7 | 7 | 4 | 4 |
| TEMPO4-EXC | self-check | 24 | 20 | 21 | 4 | 3 |
| TEMPO4-EXCLONG | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO4-GATE | self-check | 4 | 3 | 3 | 1 | 1 |
| TEMPO4-HT2 | self-check | 28 | 27 | 28 | 1 | 0 |
| TEMPO4-HT4 | self-check | 12 | 12 | 12 | 0 | 0 |
| TEMPO4-LOOP | self-check | 20 | 20 | 20 | 0 | 0 |

## Records whose verdict changed (2)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO4-EXC-21 | self-check | 99 | None, FAIL | 98.83217621453261, PASS |
| TEMPO4-HT2-ht_off_b-175-44100 | self-check | 175 | None, FAIL | 175.0, PASS |
