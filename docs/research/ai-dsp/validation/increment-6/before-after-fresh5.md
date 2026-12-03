# Before and after: /tmp/svd9/rec/fresh5-t31/validation.json vs /tmp/svd10/rec/fresh5-t40/validation.json

Before: `/tmp/svd9/rec/fresh5-t31/validation.json`  
After: `/tmp/svd10/rec/fresh5-t40/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO5-EXC | self-check | 24 | 19 | 19 | 5 | 5 |
| TEMPO5-EXCLONG | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO5-GATE | self-check | 4 | 4 | 4 | 0 | 0 |
| TEMPO5-HT2 | self-check | 32 | 15 | 20 | 17 | 12 |
| TEMPO5-HT4 | self-check | 8 | 4 | 6 | 4 | 2 |
| TEMPO5-LOOP | self-check | 16 | 16 | 16 | 0 | 0 |

## Records whose verdict changed (7)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO5-HT2-ht5_c-157-kit2-48000 | self-check | 157 | None, FAIL | 156.99956389010032, PASS |
| TEMPO5-HT2-ht5_c-159.5-kit0-44100 | self-check | 159.5 | None, FAIL | 159.49967976490979, PASS |
| TEMPO5-HT2-ht5_d-157-kit1-48000 | self-check | 157 | None, FAIL | 156.99956389010032, PASS |
| TEMPO5-HT2-ht5_d-159.5-kit2-44100 | self-check | 159.5 | None, FAIL | 159.49967976490979, PASS |
| TEMPO5-HT2-ht5_d-172.5-kit1-48000 | self-check | 172.5 | None, FAIL | 172.50028076217572, PASS |
| TEMPO5-HT4-ht5_d-160.5 | self-check | 160.5 | None, FAIL | 160.4998180274172, PASS |
| TEMPO5-HT4-ht5_d-171 | self-check | 171 | None, FAIL | 170.99996364796692, PASS |
