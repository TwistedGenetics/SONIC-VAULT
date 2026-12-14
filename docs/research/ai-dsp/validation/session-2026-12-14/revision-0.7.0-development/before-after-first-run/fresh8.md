# Before and after: /tmp/d-dev/runs/fresh8-0.6.0r/validation.json vs /tmp/d-dev3/runs/fresh8-0.7.0/validation.json

Before: `/tmp/d-dev/runs/fresh8-0.6.0r/validation.json`  
After: `/tmp/d-dev3/runs/fresh8-0.7.0/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY8-CONTROL | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY8-I | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY8-IV | self-check | 108 | 108 | 108 | 0 | 0 |
| KEY8-TONIC | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY8-VII | self-check | 108 | 82 | 108 | 26 | 0 |
| TEMPO8-FIVEHITS | characterisation | 12 | 0 | 0 | 12 | 12 |
| TEMPO8-FOURHITS | characterisation | 12 | 4 | 4 | 8 | 8 |
| TEMPO8-NULL | self-check | 11 | 11 | 11 | 0 | 0 |
| TEMPO8-PAD | self-check | 4 | 4 | 4 | 0 | 0 |
| TEMPO8-SIXHITS | characterisation | 12 | 0 | 0 | 12 | 12 |
| TEMPO8-SPARSE2 | self-check | 16 | 15 | 15 | 1 | 1 |
| TEMPO8-SPARSE4 | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO8-STRAIGHT | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPO8-THREEHITS | self-check | 12 | 12 | 12 | 0 | 0 |

## Records whose verdict changed (26)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY8-VII-HEAVY-A#-i-VII-i-VII-saw | self-check | A# minor | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-A#-i-VII-i-VII-triangle | self-check | A# minor | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-A-i-VII-i-VII-saw | self-check | A minor | G major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-A-i-VII-i-VII-triangle | self-check | A minor | G major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-B-i-VII-i-VII-saw | self-check | B minor | A major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-B-i-VII-i-VII-triangle | self-check | B minor | A major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-C#-i-VII-i-VII-saw | self-check | C# minor | B major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-C#-i-VII-i-VII-square | self-check | C# minor | B major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-C#-i-VII-i-VII-triangle | self-check | C# minor | B major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-C-i-VII-i-VII-saw | self-check | C minor | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-C-i-VII-i-VII-square | self-check | C minor | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-C-i-VII-i-VII-triangle | self-check | C minor | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-D#-i-VII-i-VII-saw | self-check | D# minor | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-D#-i-VII-i-VII-triangle | self-check | D# minor | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-D-i-VII-i-VII-saw | self-check | D minor | C major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-D-i-VII-i-VII-triangle | self-check | D minor | C major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-E-i-VII-i-VII-saw | self-check | E minor | D major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-E-i-VII-i-VII-triangle | self-check | E minor | D major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-F#-i-VII-i-VII-saw | self-check | F# minor | E major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-F#-i-VII-i-VII-triangle | self-check | F# minor | E major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-F-i-VII-i-VII-saw | self-check | F minor | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-F-i-VII-i-VII-triangle | self-check | F minor | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-G#-i-VII-i-VII-saw | self-check | G# minor | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-G#-i-VII-i-VII-triangle | self-check | G# minor | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-G-i-VII-i-VII-saw | self-check | G minor | F major, FAIL | gate scale_ambiguous, PASS |
| KEY8-VII-HEAVY-G-i-VII-i-VII-triangle | self-check | G minor | F major, FAIL | gate scale_ambiguous, PASS |
