# Before and after: /tmp/svd9/rec/fresh5-t30/validation.json vs /tmp/svd9/rec/fresh5-t31/validation.json

Before: `/tmp/svd9/rec/fresh5-t30/validation.json`  
After: `/tmp/svd9/rec/fresh5-t31/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO5-EXC | self-check | 24 | 19 | 19 | 5 | 5 |
| TEMPO5-EXCLONG | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO5-GATE | self-check | 4 | 4 | 4 | 0 | 0 |
| TEMPO5-HT2 | self-check | 32 | 16 | 15 | 16 | 17 |
| TEMPO5-HT4 | self-check | 8 | 4 | 4 | 4 | 4 |
| TEMPO5-LOOP | self-check | 16 | 16 | 16 | 0 | 0 |

## Records whose verdict changed (1)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO5-HT2-ht5_b-174.5-kit1-44100 | self-check | 174.5 | 174.49941058636352, PASS | None, FAIL |
