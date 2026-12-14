# Before and after: /tmp/d-dev/runs/fresh7-0.5.0/validation.json vs /tmp/d-dev/runs/fresh7-0.6.0r/validation.json

Before: `/tmp/d-dev/runs/fresh7-0.5.0/validation.json`  
After: `/tmp/d-dev/runs/fresh7-0.6.0r/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY7-HARMMINOR | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY7-MAJOR | self-check | 252 | 252 | 252 | 0 | 0 |
| KEY7-MINOR | self-check | 252 | 252 | 252 | 0 | 0 |
| KEY7-SINGLE | self-check | 24 | 24 | 24 | 0 | 0 |
| ROOT7-CLEAN | self-check | 9 | 9 | 9 | 0 | 0 |
| ROOT7-CLEAN | characterisation | 9 | 9 | 9 | 0 | 0 |
| ROOT7-REESE | self-check | 96 | 95 | 96 | 1 | 0 |
| ROOT7-WEAKFUND | self-check | 60 | 60 | 60 | 0 | 0 |
| TEMPO7-ALT | self-check | 42 | 42 | 42 | 0 | 0 |
| TEMPO7-FEWHITS | characterisation | 3 | 0 | 0 | 3 | 3 |
| TEMPO7-LOOP | self-check | 42 | 42 | 42 | 0 | 0 |
| TEMPO7-PAD | self-check | 4 | 4 | 4 | 0 | 0 |
| TEMPO7-THREEHITS | self-check | 24 | 24 | 24 | 0 | 0 |
| TEMPO7-TWOHITS | self-check | 2 | 2 | 2 | 0 | 0 |

## Records whose verdict changed (1)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| ROOT7-REESE-40-9saws-28c-44100-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
