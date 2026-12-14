# Before and after: /tmp/svd10/rec/fresh6-t31/validation.json vs /tmp/svd10/rec/fresh6-t40/validation.json

Before: `/tmp/svd10/rec/fresh6-t31/validation.json`  
After: `/tmp/svd10/rec/fresh6-t40/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO6-COUNTER | self-check | 14 | 13 | 13 | 1 | 1 |
| TEMPO6-SPARSE2 | self-check | 36 | 29 | 35 | 7 | 1 |
| TEMPO6-SPARSE4 | self-check | 12 | 12 | 12 | 0 | 0 |
| TEMPO6-STRAIGHT | self-check | 18 | 18 | 18 | 0 | 0 |
| TEMPO6-THREEHITS | characterisation | 3 | 2 | 2 | 1 | 1 |

## Records whose verdict changed (6)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO6-SPARSE2-ksg_b-160-kit1-48000 | self-check | 160 | None, FAIL | 160.0, PASS |
| TEMPO6-SPARSE2-ksg_b-163.5-kit2-44100 | self-check | 163.5 | None, FAIL | 163.499860969506, PASS |
| TEMPO6-SPARSE2-ksg_b-166-kit0-48000 | self-check | 166 | None, FAIL | 166.00021614611478, PASS |
| TEMPO6-SPARSE2-ksg_b-169.5-kit1-44100 | self-check | 169.5 | None, FAIL | 169.49993994474914, PASS |
| TEMPO6-SPARSE2-ksg_b-171-kit2-48000 | self-check | 171 | None, FAIL | 170.99979960960982, PASS |
| TEMPO6-SPARSE2-ksg_b-174-kit0-44100 | self-check | 174 | None, FAIL | 174.00024659898895, PASS |
