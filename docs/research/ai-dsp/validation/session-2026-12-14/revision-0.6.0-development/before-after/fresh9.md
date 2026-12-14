# Before and after: /tmp/d-dev/runs/fresh9-0.5.0/validation.json vs /tmp/d-dev/runs/fresh9-0.6.0r/validation.json

Before: `/tmp/d-dev/runs/fresh9-0.5.0/validation.json`  
After: `/tmp/d-dev/runs/fresh9-0.6.0r/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY9-CONTROL | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY9-I | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY9-NONTONIC | self-check | 216 | 216 | 216 | 0 | 0 |
| KEY9-SINGLE | self-check | 24 | 24 | 24 | 0 | 0 |
| ROOT9-CLEAN | self-check | 6 | 6 | 6 | 0 | 0 |
| ROOT9-WIDE | self-check | 60 | 55 | 60 | 5 | 0 |
| TEMPO9-DENSE | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPO9-FIVEHITS | characterisation | 4 | 0 | 0 | 4 | 4 |
| TEMPO9-FOURHITS | characterisation | 4 | 0 | 0 | 4 | 4 |
| TEMPO9-NULL | self-check | 11 | 11 | 11 | 0 | 0 |
| TEMPO9-PAD | self-check | 9 | 9 | 9 | 0 | 0 |
| TEMPO9-SPARSE2 | self-check | 20 | 10 | 10 | 10 | 10 |
| TEMPO9-SPARSE4 | self-check | 8 | 2 | 8 | 6 | 0 |
| TEMPO9-STRAIGHT | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPO9-THREEHITS | self-check | 4 | 4 | 4 | 0 | 0 |

## Records whose verdict changed (11)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| ROOT9-WIDE-40-11saws-36c-44100-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT9-WIDE-45-11saws-36c-48000-CANDIDATES | self-check | 45 and another octave | none reported, FAIL | [33, 45, 57], PASS |
| ROOT9-WIDE-45-11saws-36c-lp350-48000-CANDIDATES | self-check | 45 and another octave | none reported, FAIL | [33, 45, 57], PASS |
| ROOT9-WIDE-45-7saws-26c-lp350-48000-CANDIDATES | self-check | 45 and another octave | none reported, FAIL | [33, 45, 57], PASS |
| ROOT9-WIDE-45-9saws-30c-lp350-44100-CANDIDATES | self-check | 45 and another octave | none reported, FAIL | [33, 45, 57], PASS |
| TEMPO9-SPARSE4-kd1h9_a-160-kit0 | self-check | 160 | 159.96218840098203, FAIL | 160.0, PASS |
| TEMPO9-SPARSE4-kd1h9_a-169.5-kit1 | self-check | 169.5 | 169.4480514886899, FAIL | 169.49993994474914, PASS |
| TEMPO9-SPARSE4-kd9_a-160-kit0 | self-check | 160 | 159.95606344329767, FAIL | 160.0, PASS |
| TEMPO9-SPARSE4-kd9_a-169.5-kit1 | self-check | 169.5 | 169.44895497430545, FAIL | 169.49993994474914, PASS |
| TEMPO9-SPARSE4-kdg9_a-160-kit1 | self-check | 160 | 159.95867106091592, FAIL | 160.0, PASS |
| TEMPO9-SPARSE4-kdg9_a-169.5-kit2 | self-check | 169.5 | 169.4476718159471, FAIL | 169.49993994474914, PASS |
