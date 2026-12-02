# Before and after: /tmp/svd8/rec/fresh-0.3.0/validation.json vs /tmp/svd8/rec/fresh-t3/validation.json

Before: `/tmp/svd8/rec/fresh-0.3.0/validation.json`  
After: `/tmp/svd8/rec/fresh-t3/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEYF-GATE | self-check | 14 | 14 | 14 | 0 | 0 |
| KEYF-PROG | self-check | 72 | 72 | 72 | 0 | 0 |
| KEYF-SCALE | self-check | 24 | 24 | 24 | 0 | 0 |
| OCTF-INJ | self-check | 240 | 240 | 240 | 0 | 0 |
| OCTF-WEAK | self-check | 9 | 9 | 9 | 0 | 0 |
| ROOTF-CENTS | self-check | 560 | 559 | 559 | 1 | 1 |
| ROOTF-DYAD5 | self-check | 18 | 12 | 12 | 6 | 6 |
| ROOTF-MISSINGFUND | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOTF-OCTAVEDOUBLE | self-check | 3 | 3 | 3 | 0 | 0 |
| ROOTF-SWEEP | self-check | 560 | 559 | 559 | 1 | 1 |
| ROOTF-WEAKFUND | self-check | 60 | 60 | 60 | 0 | 0 |
| TEMPOF-EXCERPT | self-check | 48 | 47 | 48 | 1 | 0 |
| TEMPOF-GATE | self-check | 9 | 8 | 8 | 1 | 1 |
| TEMPOF-LOOP | self-check | 112 | 112 | 112 | 0 | 0 |
| TEMPOF-SWING | self-check | 48 | 48 | 48 | 0 | 0 |

## Records whose verdict changed (1)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPOF-EXCERPT-05 | self-check | 96.0 | 127.99441804324029, FAIL | 96.01841051279557, PASS |
