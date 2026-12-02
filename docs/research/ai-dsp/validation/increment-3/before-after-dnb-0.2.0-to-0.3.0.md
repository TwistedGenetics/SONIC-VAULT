# Before and after: docs/research/ai-dsp/validation/increment-2/review-01/dnb-0.2.0/validation.json vs /tmp/svd6/rec/dnb-0.3.0/validation.json

Before: `docs/research/ai-dsp/validation/increment-2/review-01/dnb-0.2.0/validation.json`  
After: `/tmp/svd6/rec/dnb-0.3.0/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEYD-AEOLIAN | self-check | 24 | 12 | 24 | 12 | 0 |
| KEYD-GATE | self-check | 7 | 6 | 7 | 1 | 0 |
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
| ROOTD-REESE | self-check | 112 | 110 | 112 | 2 | 0 |
| ROOTD-SNARE | self-check | 5 | 5 | 5 | 0 | 0 |
| ROOTD-SUB | self-check | 7 | 7 | 7 | 0 | 0 |
| ROOTD-UNSTABLE | self-check | 27 | 27 | 27 | 0 | 0 |
| TEMPOD-BREAK | self-check | 96 | 94 | 94 | 2 | 2 |
| TEMPOD-CHOPPED | self-check | 10 | 8 | 8 | 2 | 2 |
| TEMPOD-EXCERPT | self-check | 16 | 16 | 16 | 0 | 0 |
| TEMPOD-LEVEL | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPOD-LEVEL | characterisation | 6 | 6 | 6 | 0 | 0 |
| TEMPOD-PITCHED | self-check | 6 | 5 | 5 | 1 | 1 |

## Records whose verdict changed (15)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEYD-AEOLIAN-A#-i-VI-III-VII | self-check | A# minor | C# major, FAIL | A# minor, PASS |
| KEYD-AEOLIAN-A-i-VI-III-VII | self-check | A minor | C major, FAIL | A minor, PASS |
| KEYD-AEOLIAN-B-i-VI-III-VII | self-check | B minor | D major, FAIL | B minor, PASS |
| KEYD-AEOLIAN-C#-i-VI-III-VII | self-check | C# minor | E major, FAIL | C# minor, PASS |
| KEYD-AEOLIAN-C-i-VI-III-VII | self-check | C minor | D# major, FAIL | C minor, PASS |
| KEYD-AEOLIAN-D#-i-VI-III-VII | self-check | D# minor | F# major, FAIL | D# minor, PASS |
| KEYD-AEOLIAN-D-i-VI-III-VII | self-check | D minor | F major, FAIL | D minor, PASS |
| KEYD-AEOLIAN-E-i-VI-III-VII | self-check | E minor | G major, FAIL | E minor, PASS |
| KEYD-AEOLIAN-F#-i-VI-III-VII | self-check | F# minor | A major, FAIL | F# minor, PASS |
| KEYD-AEOLIAN-F-i-VI-III-VII | self-check | F minor | G# major, FAIL | F minor, PASS |
| KEYD-AEOLIAN-G#-i-VI-III-VII | self-check | G# minor | B major, FAIL | G# minor, PASS |
| KEYD-AEOLIAN-G-i-VI-III-VII | self-check | G minor | A# major, FAIL | G minor, PASS |
| KEYD-GATE-reese-F1 | self-check | no key | F major, FAIL | static_harmony, PASS |
| ROOTD-REESE-24-7saws-15c-lp400 | self-check | 24 | 58, FAIL | 24, PASS |
| ROOTD-REESE-26-5saws-15c-lp400 | self-check | 26 | 54, FAIL | 26, PASS |
