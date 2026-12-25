# Before and after: /tmp/svd11/rec/fresh6-t41/validation.json vs /tmp/svd15/rec/fresh6-t42/validation.json

Before: `/tmp/svd11/rec/fresh6-t41/validation.json`  
After: `/tmp/svd15/rec/fresh6-t42/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO6-COUNTER | self-check | 14 | 13 | 13 | 1 | 1 |
| TEMPO6-SPARSE2 | self-check | 36 | 35 | 36 | 1 | 0 |
| TEMPO6-SPARSE4 | self-check | 12 | 12 | 12 | 0 | 0 |
| TEMPO6-STRAIGHT | self-check | 18 | 18 | 18 | 0 | 0 |
| TEMPO6-THREEHITS | characterisation | 3 | 3 | 3 | 0 | 0 |

## Records whose verdict changed (1)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO6-SPARSE2-ks_b-174-kit0-44100 | self-check | 174 | None, FAIL | 174.00024659898895, PASS |
