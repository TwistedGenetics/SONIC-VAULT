# Before and after: /tmp/svd10/rec/fresh6-t40/validation.json vs /tmp/svd11/rec/fresh6-t41/validation.json

Before: `/tmp/svd10/rec/fresh6-t40/validation.json`  
After: `/tmp/svd11/rec/fresh6-t41/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| TEMPO6-COUNTER | self-check | 14 | 13 | 13 | 1 | 1 |
| TEMPO6-SPARSE2 | self-check | 36 | 35 | 35 | 1 | 1 |
| TEMPO6-SPARSE4 | self-check | 12 | 12 | 12 | 0 | 0 |
| TEMPO6-STRAIGHT | self-check | 18 | 18 | 18 | 0 | 0 |
| TEMPO6-THREEHITS | characterisation | 3 | 2 | 3 | 1 | 0 |

## Records whose verdict changed (1)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO6-THREEHITS-kicks-0.4s | characterisation | no tempo | 149.7988099434642, FAIL | not_rhythmic, PASS |
