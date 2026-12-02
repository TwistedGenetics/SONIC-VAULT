# Before and after: /tmp/svd11/rec/fresh5-t41/validation.json vs /tmp/svd15/rec/fresh5-t42/validation.json

Before: `/tmp/svd11/rec/fresh5-t41/validation.json`  
After: `/tmp/svd15/rec/fresh5-t42/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO5-EXC | self-check | 24 | 19 | 19 | 5 | 5 |
| TEMPO5-EXCLONG | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO5-GATE | self-check | 4 | 4 | 4 | 0 | 0 |
| TEMPO5-HT2 | self-check | 32 | 20 | 30 | 12 | 2 |
| TEMPO5-HT4 | self-check | 8 | 6 | 6 | 2 | 2 |
| TEMPO5-LOOP | self-check | 16 | 16 | 16 | 0 | 0 |

## Records whose verdict changed (10)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO5-HT2-ht5_b-174.5-kit1-44100 | self-check | 174.5 | None, FAIL | 174.49941058636352, PASS |
| TEMPO5-HT2-ht5_c-162-kit1-48000 | self-check | 162 | None, FAIL | 162.00025312539552, PASS |
| TEMPO5-HT2-ht5_c-165-kit2-44100 | self-check | 165 | None, FAIL | 164.99988307831413, PASS |
| TEMPO5-HT2-ht5_c-166.5-kit0-48000 | self-check | 166.5 | None, FAIL | 166.5004552746824, PASS |
| TEMPO5-HT2-ht5_c-168-kit1-44100 | self-check | 168 | None, FAIL | 168.0, PASS |
| TEMPO5-HT2-ht5_c-172.5-kit2-48000 | self-check | 172.5 | None, FAIL | 172.50028076217572, PASS |
| TEMPO5-HT2-ht5_c-174.5-kit0-44100 | self-check | 174.5 | None, FAIL | 174.49941058636352, PASS |
| TEMPO5-HT2-ht5_d-162-kit0-48000 | self-check | 162 | None, FAIL | 162.00025312539552, PASS |
| TEMPO5-HT2-ht5_d-166.5-kit2-48000 | self-check | 166.5 | None, FAIL | 166.5004552746824, PASS |
| TEMPO5-HT2-ht5_d-168-kit0-44100 | self-check | 168 | None, FAIL | 168.0, PASS |
