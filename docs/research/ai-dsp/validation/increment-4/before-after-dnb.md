# Before and after: docs/research/ai-dsp/validation/increment-3/dnb-0.3.0/validation.json vs /tmp/svd8/rec/dnb-t3/validation.json

Before: `docs/research/ai-dsp/validation/increment-3/dnb-0.3.0/validation.json`  
After: `/tmp/svd8/rec/dnb-t3/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEYD-AEOLIAN | self-check | 24 | 24 | 24 | 0 | 0 |
| KEYD-GATE | self-check | 7 | 7 | 7 | 0 | 0 |
| OCTD-808tail | self-check | 12 | 12 | 12 | 0 | 0 |
| OCTD-dist | self-check | 12 | 12 | 12 | 0 | 0 |
| OCTD-fm2 | self-check | 12 | 12 | 12 | 0 | 0 |
| OCTD-reese | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOTD-808 | self-check | 91 | 91 | 91 | 0 | 0 |
| ROOTD-CHAR | characterisation | 4 | 4 | 4 | 0 | 0 |
| ROOTD-CLAP | self-check | 5 | 5 | 5 | 0 | 0 |
| ROOTD-DETUNE | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOTD-DETUNE | characterisation | 12 | 12 | 12 | 0 | 0 |
| ROOTD-DIST | self-check | 18 | 18 | 18 | 0 | 0 |
| ROOTD-FM | self-check | 54 | 51 | 51 | 3 | 3 |
| ROOTD-HAT | self-check | 5 | 5 | 5 | 0 | 0 |
| ROOTD-KICK | self-check | 5 | 5 | 5 | 0 | 0 |
| ROOTD-OCTAVES | self-check | 4 | 4 | 4 | 0 | 0 |
| ROOTD-POLY | self-check | 144 | 144 | 144 | 0 | 0 |
| ROOTD-POWER | self-check | 8 | 8 | 8 | 0 | 0 |
| ROOTD-REESE | self-check | 112 | 112 | 112 | 0 | 0 |
| ROOTD-SNARE | self-check | 5 | 5 | 5 | 0 | 0 |
| ROOTD-SUB | self-check | 7 | 7 | 7 | 0 | 0 |
| ROOTD-UNSTABLE | self-check | 27 | 27 | 27 | 0 | 0 |
| TEMPOD-BREAK | self-check | 96 | 94 | 96 | 2 | 0 |
| TEMPOD-CHOPPED | self-check | 10 | 8 | 8 | 2 | 2 |
| TEMPOD-EXCERPT | self-check | 16 | 16 | 16 | 0 | 0 |
| TEMPOD-LEVEL | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPOD-LEVEL | characterisation | 6 | 6 | 6 | 0 | 0 |
| TEMPOD-PITCHED | self-check | 6 | 5 | 6 | 1 | 0 |

## Records whose verdict changed (3)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| TEMPOD-BREAK-174-halftime-2bar-44100 | self-check | 174 | 99.3875729081957, FAIL | 174.00024659898895, PASS |
| TEMPOD-BREAK-174-halftime-2bar-48000 | self-check | 174 | 99.38661246186841, FAIL | 173.9997281254248, PASS |
| TEMPOD-PITCHED-160x1.1 | self-check | 175.9996 | 88.0, FAIL | 175.99960090793445, PASS |
