# Before and after: /tmp/d-dev/runs/fresh-0.6.0r/validation.json vs /tmp/d-dev3/runs/fresh-0.7.0/validation.json

Before: `/tmp/d-dev/runs/fresh-0.6.0r/validation.json`  
After: `/tmp/d-dev3/runs/fresh-0.7.0/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEYF-GATE | self-check | 14 | 14 | 14 | 0 | 0 |
| KEYF-PROG | self-check | 72 | 72 | 70 | 0 | 2 |
| KEYF-SCALE | self-check | 24 | 24 | 22 | 0 | 2 |
| OCTF-INJ | self-check | 240 | 240 | 240 | 0 | 0 |
| OCTF-WEAK | self-check | 9 | 9 | 9 | 0 | 0 |
| ROOTF-CENTS | self-check | 560 | 559 | 559 | 1 | 1 |
| ROOTF-DYAD5 | self-check | 18 | 12 | 12 | 6 | 6 |
| ROOTF-MISSINGFUND | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOTF-OCTAVEDOUBLE | self-check | 3 | 3 | 3 | 0 | 0 |
| ROOTF-SWEEP | self-check | 560 | 559 | 559 | 1 | 1 |
| ROOTF-WEAKFUND | self-check | 60 | 60 | 60 | 0 | 0 |
| TEMPOF-EXCERPT | self-check | 48 | 48 | 48 | 0 | 0 |
| TEMPOF-GATE | self-check | 9 | 9 | 9 | 0 | 0 |
| TEMPOF-LOOP | self-check | 112 | 112 | 112 | 0 | 0 |
| TEMPOF-SWING | self-check | 48 | 48 | 48 | 0 | 0 |

## Records whose verdict changed (4)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEYF-PROG-G#-major-square-44100 | self-check | G# major | G# major, PASS | None, FAIL |
| KEYF-PROG-G-major-saw-48000 | self-check | G major | G major, PASS | None, FAIL |
| KEYF-SCALE-G-major | self-check | G major | G major, PASS | None, FAIL |
| KEYF-SCALE-G-minor | self-check | G minor | G minor, PASS | None, FAIL |
