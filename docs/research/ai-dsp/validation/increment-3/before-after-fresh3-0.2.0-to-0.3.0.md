# Before and after: /tmp/svd6/rec/fresh3-0.2.0/validation.json vs /tmp/svd6/rec/fresh3-0.3.0/validation.json

Before: `/tmp/svd6/rec/fresh3-0.2.0/validation.json`  
After: `/tmp/svd6/rec/fresh3-0.3.0/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY3-HARMMINOR | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY3-MAJOR | self-check | 108 | 97 | 97 | 11 | 11 |
| KEY3-MAJOR | characterisation | 36 | 36 | 36 | 0 | 0 |
| KEY3-MINOR | self-check | 144 | 61 | 99 | 83 | 45 |
| KEY3-SINGLE | self-check | 27 | 17 | 25 | 10 | 2 |
| ROOT3-808 | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOT3-CHAR | characterisation | 2 | 2 | 2 | 0 | 0 |
| ROOT3-REESE | self-check | 126 | 122 | 125 | 4 | 1 |
| ROOT3-RELEASE | self-check | 6 | 6 | 6 | 0 | 0 |
| ROOT3-UNSTABLE | self-check | 4 | 4 | 4 | 0 | 0 |

## Records whose verdict changed (49)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY3-MINOR-FROM-I-A#-i-VI-III-VII-saw | self-check | A# minor | C# major, FAIL | A# minor, PASS |
| KEY3-MINOR-FROM-I-A#-i-VI-III-VII-square | self-check | A# minor | C# major, FAIL | A# minor, PASS |
| KEY3-MINOR-FROM-I-A#-i-VI-III-VII-triangle | self-check | A# minor | C# major, FAIL | A# minor, PASS |
| KEY3-MINOR-FROM-I-A-i-VI-III-VII-saw | self-check | A minor | C major, FAIL | A minor, PASS |
| KEY3-MINOR-FROM-I-A-i-VI-III-VII-square | self-check | A minor | C major, FAIL | A minor, PASS |
| KEY3-MINOR-FROM-I-A-i-VI-III-VII-triangle | self-check | A minor | C major, FAIL | A minor, PASS |
| KEY3-MINOR-FROM-I-B-i-VI-III-VII-saw | self-check | B minor | D major, FAIL | B minor, PASS |
| KEY3-MINOR-FROM-I-B-i-VI-III-VII-square | self-check | B minor | D major, FAIL | B minor, PASS |
| KEY3-MINOR-FROM-I-B-i-VI-III-VII-triangle | self-check | B minor | D major, FAIL | B minor, PASS |
| KEY3-MINOR-FROM-I-C#-i-VI-III-VII-saw | self-check | C# minor | E major, FAIL | C# minor, PASS |
| KEY3-MINOR-FROM-I-C#-i-VI-III-VII-square | self-check | C# minor | E major, FAIL | C# minor, PASS |
| KEY3-MINOR-FROM-I-C#-i-VI-III-VII-triangle | self-check | C# minor | E major, FAIL | C# minor, PASS |
| KEY3-MINOR-FROM-I-C-i-VI-III-VII-saw | self-check | C minor | D# major, FAIL | C minor, PASS |
| KEY3-MINOR-FROM-I-C-i-VI-III-VII-square | self-check | C minor | D# major, FAIL | C minor, PASS |
| KEY3-MINOR-FROM-I-D#-i-VI-III-VII-saw | self-check | D# minor | F# major, FAIL | D# minor, PASS |
| KEY3-MINOR-FROM-I-D#-i-VI-III-VII-square | self-check | D# minor | F# major, FAIL | D# minor, PASS |
| KEY3-MINOR-FROM-I-D#-i-VI-III-VII-triangle | self-check | D# minor | F# major, FAIL | D# minor, PASS |
| KEY3-MINOR-FROM-I-D#-i-VII-VI-VII-square | self-check | D# minor | F# major, FAIL | D# minor, PASS |
| KEY3-MINOR-FROM-I-D-i-VI-III-VII-saw | self-check | D minor | F major, FAIL | D minor, PASS |
| KEY3-MINOR-FROM-I-D-i-VI-III-VII-square | self-check | D minor | F major, FAIL | D minor, PASS |
| KEY3-MINOR-FROM-I-D-i-VI-III-VII-triangle | self-check | D minor | F major, FAIL | D minor, PASS |
| KEY3-MINOR-FROM-I-E-i-VI-III-VII-saw | self-check | E minor | G major, FAIL | E minor, PASS |
| KEY3-MINOR-FROM-I-E-i-VI-III-VII-square | self-check | E minor | G major, FAIL | E minor, PASS |
| KEY3-MINOR-FROM-I-E-i-VI-III-VII-triangle | self-check | E minor | G major, FAIL | E minor, PASS |
| KEY3-MINOR-FROM-I-E-i-VII-VI-VII-triangle | self-check | E minor | G major, FAIL | E minor, PASS |
| KEY3-MINOR-FROM-I-F#-i-VI-III-VII-saw | self-check | F# minor | A major, FAIL | F# minor, PASS |
| KEY3-MINOR-FROM-I-F#-i-VI-III-VII-square | self-check | F# minor | A major, FAIL | F# minor, PASS |
| KEY3-MINOR-FROM-I-F#-i-VI-III-VII-triangle | self-check | F# minor | A major, FAIL | F# minor, PASS |
| KEY3-MINOR-FROM-I-F-i-VI-III-VII-saw | self-check | F minor | G# major, FAIL | F minor, PASS |
| KEY3-MINOR-FROM-I-F-i-VI-III-VII-square | self-check | F minor | G# major, FAIL | F minor, PASS |
| KEY3-MINOR-FROM-I-F-i-VI-III-VII-triangle | self-check | F minor | G# major, FAIL | F minor, PASS |
| KEY3-MINOR-FROM-I-F-i-VII-VI-VII-square | self-check | F minor | G# major, FAIL | F minor, PASS |
| KEY3-MINOR-FROM-I-G#-i-VI-III-VII-saw | self-check | G# minor | B major, FAIL | G# minor, PASS |
| KEY3-MINOR-FROM-I-G#-i-VI-III-VII-square | self-check | G# minor | B major, FAIL | G# minor, PASS |
| KEY3-MINOR-FROM-I-G#-i-VI-III-VII-triangle | self-check | G# minor | B major, FAIL | G# minor, PASS |
| KEY3-MINOR-FROM-I-G-i-VI-III-VII-saw | self-check | G minor | A# major, FAIL | G minor, PASS |
| KEY3-MINOR-FROM-I-G-i-VI-III-VII-square | self-check | G minor | A# major, FAIL | G minor, PASS |
| KEY3-MINOR-FROM-I-G-i-VI-III-VII-triangle | self-check | G minor | A# major, FAIL | G minor, PASS |
| KEY3-SINGLE-reese-26-3saws-10c | self-check | no key | D major, FAIL | static_harmony, PASS |
| KEY3-SINGLE-reese-26-6saws-35c | self-check | no key | D major, FAIL | static_harmony, PASS |
| KEY3-SINGLE-reese-26-8saws-12c | self-check | no key | D major, FAIL | static_harmony, PASS |
| KEY3-SINGLE-reese-31-3saws-10c | self-check | no key | G major, FAIL | static_harmony, PASS |
| KEY3-SINGLE-reese-31-4saws-25c | self-check | no key | G major, FAIL | static_harmony, PASS |
| KEY3-SINGLE-reese-31-8saws-12c | self-check | no key | G major, FAIL | static_harmony, PASS |
| KEY3-SINGLE-reese-33-6saws-18c-lp600 | self-check | no key | A major, FAIL | static_harmony, PASS |
| KEY3-SINGLE-reese-35-8saws-12c | self-check | no key | B major, FAIL | static_harmony, PASS |
| ROOT3-REESE-30-6saws-25c-lp300-48000 | self-check | 30 | 49, FAIL | 30, PASS |
| ROOT3-REESE-30-6saws-25c-lp600-48000 | self-check | 30 | 49, FAIL | 30, PASS |
| ROOT3-REESE-30-8saws-25c-lp600-44100 | self-check | 30 | None, FAIL | 30, PASS |
