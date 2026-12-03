# Before and after: /tmp/svd14/rec/fresh7-after/validation.json vs /tmp/svd15/rec/fresh7-t42/validation.json

Before: `/tmp/svd14/rec/fresh7-after/validation.json`  
After: `/tmp/svd15/rec/fresh7-t42/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY7-HARMMINOR | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY7-MAJOR | self-check | 252 | 213 | 213 | 39 | 39 |
| KEY7-MINOR | self-check | 252 | 194 | 194 | 58 | 58 |
| KEY7-SINGLE | self-check | 24 | 21 | 21 | 3 | 3 |
| ROOT7-CLEAN | self-check | 9 | 9 | 9 | 0 | 0 |
| ROOT7-CLEAN | characterisation | 9 | 9 | 9 | 0 | 0 |
| ROOT7-REESE | self-check | 96 | 95 | 95 | 1 | 1 |
| ROOT7-WEAKFUND | self-check | 60 | 60 | 60 | 0 | 0 |
| TEMPO7-ALT | self-check | 42 | 40 | 42 | 2 | 0 |
| TEMPO7-FEWHITS | characterisation | 3 | 0 | 0 | 3 | 3 |
| TEMPO7-LOOP | self-check | 42 | 40 | 42 | 2 | 0 |
| TEMPO7-PAD | self-check | 4 | 2 | 2 | 2 | 2 |
| TEMPO7-THREEHITS | self-check | 24 | 24 | 24 | 0 | 0 |
| TEMPO7-TWOHITS | self-check | 2 | 2 | 2 | 0 | 0 |

## Records whose verdict changed (4)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPO7-ALT-LOOP-ht5_b-173.5-2bar-48000 | self-check | T/2 and 2T among the candidates | no tempo reported (gate not_rhythmic), FAIL | [86.75, 173.501, 347.001], PASS |
| TEMPO7-ALT-LOOP-ks_a-167.5-2bar-48000 | self-check | T/2 and 2T among the candidates | no tempo reported (gate not_rhythmic), FAIL | [83.75, 167.5, 335.001], PASS |
| TEMPO7-LOOP-ht5_b-173.5-2bar-48000 | self-check | 173.5 | None, FAIL | 173.50050830227042, PASS |
| TEMPO7-LOOP-ks_a-167.5-2bar-48000 | self-check | 167.5 | None, FAIL | 167.50029079911596, PASS |
