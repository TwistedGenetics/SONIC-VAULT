# Before and after: /tmp/svd8/rec/fresh4-0.3.0/validation.json vs /tmp/svd8/rec/fresh4-t3/validation.json

Before: `/tmp/svd8/rec/fresh4-0.3.0/validation.json`  
After: `/tmp/svd8/rec/fresh4-t3/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO4-CHOP | self-check | 12 | 4 | 4 | 8 | 8 |
| TEMPO4-EDGE | self-check | 11 | 5 | 7 | 6 | 4 |
| TEMPO4-EXC | self-check | 24 | 19 | 20 | 5 | 4 |
| TEMPO4-EXCLONG | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO4-GATE | self-check | 4 | 3 | 3 | 1 | 1 |
| TEMPO4-HT2 | self-check | 28 | 26 | 27 | 2 | 1 |
| TEMPO4-HT4 | self-check | 12 | 12 | 12 | 0 | 0 |
| TEMPO4-LOOP | self-check | 20 | 20 | 20 | 0 | 0 |

## Records whose verdict changed (6)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO4-EDGE-175.9 | self-check | 175.925 | 88.0, FAIL | 175.92500249326818, PASS |
| TEMPO4-EDGE-175.97 | self-check | 175.9601 | 88.0, FAIL | 175.96009975062344, PASS |
| TEMPO4-EXC-20 | self-check | 171 | 113.59723759194786, FAIL | 170.84245066661987, PASS |
| TEMPO4-HT2-ht_off_b-175-44100 | self-check | 175 | 175.0, PASS | None, FAIL |
| TEMPO4-HT2-ht_tresillo-169-48000 | self-check | 169 | 112.36526263447055, FAIL | 169.00044744042074, PASS |
| TEMPO4-HT2-ht_tresillo-175-44100 | self-check | 175 | 116.56411542403129, FAIL | 175.0, PASS |
