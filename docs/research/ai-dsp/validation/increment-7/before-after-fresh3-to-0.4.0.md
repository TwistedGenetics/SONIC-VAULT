# Before and after: docs/research/ai-dsp/validation/increment-3/fresh3-0.3.0/validation.json vs /tmp/svd13/rec/fresh3-040/validation.json

Before: `docs/research/ai-dsp/validation/increment-3/fresh3-0.3.0/validation.json`  
After: `/tmp/svd13/rec/fresh3-040/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY3-HARMMINOR | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY3-MAJOR | self-check | 108 | 97 | 108 | 11 | 0 |
| KEY3-MAJOR | characterisation | 36 | 36 | 36 | 0 | 0 |
| KEY3-MINOR | self-check | 144 | 99 | 114 | 45 | 30 |
| KEY3-SINGLE | self-check | 27 | 25 | 25 | 2 | 2 |
| ROOT3-808 | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOT3-CHAR | characterisation | 2 | 2 | 2 | 0 | 0 |
| ROOT3-REESE | self-check | 126 | 125 | 125 | 1 | 1 |
| ROOT3-RELEASE | self-check | 6 | 6 | 6 | 0 | 0 |
| ROOT3-UNSTABLE | self-check | 4 | 4 | 4 | 0 | 0 |

## Records whose verdict changed (26)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY3-MAJOR-A#-I-V-vi-IV-square | self-check | A# major | G minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-A#-I-V-vi-IV-triangle | self-check | A# major | G minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-C#-I-V-vi-IV-square | self-check | C# major | A# minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-C#-I-vi-IV-V-saw | self-check | C# major | A# minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-C-I-V-vi-IV-square | self-check | C major | A minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-D#-I-vi-IV-V-square | self-check | D# major | C minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-D-I-vi-IV-V-saw | self-check | D major | B minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-F#-I-vi-IV-V-saw | self-check | F# major | D# minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-G#-I-V-vi-IV-triangle | self-check | G# major | F minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-G#-I-vi-IV-V-saw | self-check | G# major | F minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MAJOR-G-I-vi-IV-V-triangle | self-check | G major | E minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-A#-i-iv-VI-VII-square | self-check | A# minor | D# minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-A-i-iv-VI-VII-square | self-check | A minor | D minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-A-i-iv-VI-VII-triangle | self-check | A minor | F major, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-B-i-iv-VI-VII-square | self-check | B minor | E minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-C-i-iv-VI-VII-square | self-check | C minor | F minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-D-i-iv-VI-VII-square | self-check | D minor | G minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-D-i-iv-VI-VII-triangle | self-check | D minor | G minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-E-i-iv-VI-VII-triangle | self-check | E minor | A minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-F#-i-iv-VI-VII-square | self-check | F# minor | B minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-F#-i-iv-VI-VII-triangle | self-check | F# minor | B minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-F-i-iv-VI-VII-triangle | self-check | F minor | A# minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-G#-i-iv-VI-VII-square | self-check | G# minor | C# minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-G#-i-iv-VI-VII-triangle | self-check | G# minor | C# minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-G-i-iv-VI-VII-square | self-check | G minor | C minor, FAIL | gate relative_ambiguous, PASS |
| KEY3-MINOR-FROM-I-G-i-iv-VI-VII-triangle | self-check | G minor | C minor, FAIL | gate relative_ambiguous, PASS |
