# Before and after, dnb matrix: methods 0.1.0-proto versus 0.2.0-proto

Runs at `12ad256` (clean tree; prototype code identical to `56ac4ef`), Linux sandbox. Regenerate with `python prototypes/ai-dsp/run_validation.py --version 0.1.0 --matrix dnb --out A`,
the same with `--version 0.2.0 --out B`, then `--compare A/validation.json B/validation.json`. Synthetic material only.

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEYD-AEOLIAN | self-check | 24 | 12 | 12 | 12 | 12 |
| KEYD-GATE | self-check | 7 | 6 | 6 | 1 | 1 |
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
| ROOTD-POWER | self-check | 8 | 0 | 8 | 8 | 0 |
| ROOTD-REESE | self-check | 112 | 110 | 110 | 2 | 2 |
| ROOTD-SNARE | self-check | 5 | 5 | 5 | 0 | 0 |
| ROOTD-SUB | self-check | 7 | 7 | 7 | 0 | 0 |
| ROOTD-UNSTABLE | self-check | 27 | 27 | 27 | 0 | 0 |
| TEMPOD-BREAK | self-check | 96 | 81 | 94 | 15 | 2 |
| TEMPOD-CHOPPED | self-check | 10 | 8 | 8 | 2 | 2 |
| TEMPOD-EXCERPT | self-check | 16 | 9 | 16 | 7 | 0 |
| TEMPOD-LEVEL | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPOD-LEVEL | characterisation | 6 | 6 | 6 | 0 | 0 |
| TEMPOD-PITCHED | self-check | 6 | 1 | 5 | 5 | 1 |

## Records whose verdict changed (32)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| ROOTD-POWER-45-saw | self-check | no root or one of [] | 33 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| ROOTD-POWER-45-square | self-check | no root or one of [] | 33 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| ROOTD-POWER-50-saw | self-check | no root or one of [] | 38 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| ROOTD-POWER-50-square | self-check | no root or one of [] | 38 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| ROOTD-POWER-57-saw | self-check | no root or one of [] | 45 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| ROOTD-POWER-57-square | self-check | no root or one of [] | 45 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| ROOTD-POWER-62-saw | self-check | no root or one of [] | 50 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| ROOTD-POWER-62-square | self-check | no root or one of [] | 50 (gate ok), FAIL | None (gate not_single_pitch), PASS |
| TEMPOD-BREAK-160-jungle_b-2bar-44100 | self-check | 160 | None, FAIL | 160.0, PASS |
| TEMPOD-BREAK-160-jungle_b-2bar-48000 | self-check | 160 | None, FAIL | 160.0, PASS |
| TEMPOD-BREAK-165-jungle_b-2bar-44100 | self-check | 165 | None, FAIL | 164.99988307831413, PASS |
| TEMPOD-BREAK-165-jungle_b-2bar-48000 | self-check | 165 | None, FAIL | 165.000429688619, PASS |
| TEMPOD-BREAK-170-jungle_b-2bar-44100 | self-check | 170 | None, FAIL | 169.99951814195538, PASS |
| TEMPOD-BREAK-170-jungle_b-2bar-48000 | self-check | 170 | None, FAIL | 170.00051649462478, PASS |
| TEMPOD-BREAK-172-halftime-2bar-48000 | self-check | 172 | None, FAIL | 172.00062708561958, PASS |
| TEMPOD-BREAK-172-jungle_b-2bar-44100 | self-check | 172 | None, FAIL | 171.99967498171773, PASS |
| TEMPOD-BREAK-172-jungle_b-2bar-48000 | self-check | 172 | None, FAIL | 172.00062708561958, PASS |
| TEMPOD-BREAK-174-jungle_b-2bar-44100 | self-check | 174 | None, FAIL | 174.00024659898895, PASS |
| TEMPOD-BREAK-174-jungle_b-2bar-48000 | self-check | 174 | None, FAIL | 173.9997281254248, PASS |
| TEMPOD-BREAK-175-jungle_b-2bar-44100 | self-check | 175 | None, FAIL | 175.0, PASS |
| TEMPOD-BREAK-175-jungle_b-2bar-48000 | self-check | 175 | None, FAIL | 175.00018988735883, PASS |
| TEMPOD-EXCERPT-00 | self-check | 162 | None, FAIL | 162.1526032900218, PASS |
| TEMPOD-EXCERPT-02 | self-check | 172 | None, FAIL | 171.38094216242166, PASS |
| TEMPOD-EXCERPT-04 | self-check | 162 | None, FAIL | 162.02372656122634, PASS |
| TEMPOD-EXCERPT-05 | self-check | 170 | None, FAIL | 170.14296131166395, PASS |
| TEMPOD-EXCERPT-06 | self-check | 172 | None, FAIL | 171.90412841580468, PASS |
| TEMPOD-EXCERPT-08 | self-check | 162 | None, FAIL | 161.894251956791, PASS |
| TEMPOD-EXCERPT-14 | self-check | 172 | None, FAIL | 171.89756447872807, PASS |
| TEMPOD-PITCHED-135x1.25 | self-check | 168.75 | None, FAIL | 168.75, PASS |
| TEMPOD-PITCHED-136x1.25 | self-check | 169.9995 | None, FAIL | 169.99951814195538, PASS |
| TEMPOD-PITCHED-140x1.2 | self-check | 168.0 | None, FAIL | 168.0, PASS |
| TEMPOD-PITCHED-166x1.05 | self-check | 174.2997 | None, FAIL | 174.29968875055582, PASS |
