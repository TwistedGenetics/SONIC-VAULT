# Before and after: /tmp/svd14/rec/fresh7-before/validation.json vs /tmp/svd14/rec/fresh7-after/validation.json

Before: `/tmp/svd14/rec/fresh7-before/validation.json`  
After: `/tmp/svd14/rec/fresh7-after/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY7-HARMMINOR | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY7-MAJOR | self-check | 252 | 171 | 213 | 81 | 39 |
| KEY7-MINOR | self-check | 252 | 152 | 194 | 100 | 58 |
| KEY7-SINGLE | self-check | 24 | 21 | 21 | 3 | 3 |
| ROOT7-CLEAN | self-check | 9 | 9 | 9 | 0 | 0 |
| ROOT7-CLEAN | characterisation | 9 | 0 | 9 | 9 | 0 |
| ROOT7-REESE | self-check | 96 | 48 | 95 | 48 | 1 |
| ROOT7-WEAKFUND | self-check | 60 | 30 | 60 | 30 | 0 |
| TEMPO7-ALT | self-check | 42 | 6 | 40 | 36 | 2 |
| TEMPO7-FEWHITS | characterisation | 3 | 0 | 0 | 3 | 3 |
| TEMPO7-LOOP | self-check | 42 | 40 | 40 | 2 | 2 |
| TEMPO7-PAD | self-check | 4 | 2 | 2 | 2 | 2 |
| TEMPO7-THREEHITS | self-check | 24 | 24 | 24 | 0 | 0 |
| TEMPO7-TWOHITS | self-check | 2 | 2 | 2 | 0 | 0 |

## Records whose verdict changed (208)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY7-MAJOR-FROM-I-B-I-iii-IV-V-square | self-check | B major | gate ambiguous, PASS | relative pair ['F# major', 'D# minor'], FAIL |
| KEY7-MAJOR-FROM-I-F#-I-IV-vi-V-square | self-check | F# major | D# minor, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MAJOR-FROM-I-F#-I-IV-vi-V-triangle | self-check | F# major | D# minor, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MAJOR-FROM-I-F#-I-iii-IV-V-square | self-check | F# major | gate ambiguous, PASS | relative pair ['C# major', 'A# minor'], FAIL |
| KEY7-MAJOR-FROM-OTHER-A#-vi-IV-V-I-saw | self-check | A# major | G minor, FAIL | relative pair ['A# major', 'G minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-A#-vi-IV-V-I-square | self-check | A# major | G minor, FAIL | relative pair ['A# major', 'G minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-A#-vi-IV-V-I-triangle | self-check | A# major | G minor, FAIL | relative pair ['A# major', 'G minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-A-V-vi-IV-I-triangle | self-check | A major | F# minor, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-A-vi-IV-V-I-saw | self-check | A major | F# minor, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-A-vi-IV-V-I-square | self-check | A major | F# minor, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-A-vi-IV-V-I-triangle | self-check | A major | F# minor, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-B-vi-IV-V-I-saw | self-check | B major | G# minor, FAIL | relative pair ['B major', 'G# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-B-vi-IV-V-I-square | self-check | B major | G# minor, FAIL | relative pair ['B major', 'G# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-B-vi-IV-V-I-triangle | self-check | B major | G# minor, FAIL | relative pair ['B major', 'G# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C#-vi-IV-V-I-saw | self-check | C# major | A# minor, FAIL | relative pair ['C# major', 'A# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C#-vi-IV-V-I-square | self-check | C# major | A# minor, FAIL | relative pair ['C# major', 'A# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C#-vi-IV-V-I-triangle | self-check | C# major | A# minor, FAIL | relative pair ['C# major', 'A# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C-V-vi-IV-I-square | self-check | C major | A minor, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C-V-vi-IV-I-triangle | self-check | C major | A minor, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C-vi-IV-V-I-saw | self-check | C major | A minor, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C-vi-IV-V-I-square | self-check | C major | A minor, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-C-vi-IV-V-I-triangle | self-check | C major | A minor, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-D#-V-vi-IV-I-triangle | self-check | D# major | C minor, FAIL | relative pair ['D# major', 'C minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-D#-vi-IV-V-I-saw | self-check | D# major | C minor, FAIL | relative pair ['D# major', 'C minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-D#-vi-IV-V-I-square | self-check | D# major | C minor, FAIL | relative pair ['D# major', 'C minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-D#-vi-IV-V-I-triangle | self-check | D# major | C minor, FAIL | relative pair ['D# major', 'C minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-D-vi-IV-V-I-saw | self-check | D major | B minor, FAIL | relative pair ['D major', 'B minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-D-vi-IV-V-I-square | self-check | D major | B minor, FAIL | relative pair ['D major', 'B minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-E-V-vi-IV-I-triangle | self-check | E major | C# minor, FAIL | relative pair ['E major', 'C# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-E-vi-IV-V-I-saw | self-check | E major | C# minor, FAIL | relative pair ['E major', 'C# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-E-vi-IV-V-I-square | self-check | E major | C# minor, FAIL | relative pair ['E major', 'C# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-F#-V-vi-IV-I-triangle | self-check | F# major | D# minor, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-F#-vi-IV-V-I-saw | self-check | F# major | D# minor, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-F#-vi-IV-V-I-square | self-check | F# major | D# minor, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-F#-vi-IV-V-I-triangle | self-check | F# major | D# minor, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-F-vi-IV-V-I-saw | self-check | F major | D minor, FAIL | relative pair ['F major', 'D minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-F-vi-IV-V-I-square | self-check | F major | D minor, FAIL | relative pair ['F major', 'D minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-F-vi-IV-V-I-triangle | self-check | F major | D minor, FAIL | relative pair ['F major', 'D minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G#-V-vi-IV-I-triangle | self-check | G# major | F minor, FAIL | relative pair ['G# major', 'F minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G#-vi-IV-V-I-saw | self-check | G# major | F minor, FAIL | relative pair ['G# major', 'F minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G#-vi-IV-V-I-square | self-check | G# major | F minor, FAIL | relative pair ['G# major', 'F minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G#-vi-IV-V-I-triangle | self-check | G# major | F minor, FAIL | relative pair ['G# major', 'F minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G-V-vi-IV-I-triangle | self-check | G major | E minor, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G-vi-IV-V-I-saw | self-check | G major | E minor, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G-vi-IV-V-I-square | self-check | G major | E minor, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MAJOR-FROM-OTHER-G-vi-IV-V-I-triangle | self-check | G major | E minor, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MINOR-FROM-OTHER-A#-VI-III-VII-i-saw | self-check | A# minor | C# major, FAIL | relative pair ['C# major', 'A# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-A#-VI-III-VII-i-square | self-check | A# minor | C# major, FAIL | relative pair ['C# major', 'A# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-A#-VI-III-VII-i-triangle | self-check | A# minor | C# major, FAIL | relative pair ['C# major', 'A# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-A-III-VII-i-iv-saw | self-check | A minor | C major, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MINOR-FROM-OTHER-A-VI-III-VII-i-saw | self-check | A minor | C major, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MINOR-FROM-OTHER-A-VI-III-VII-i-square | self-check | A minor | C major, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MINOR-FROM-OTHER-A-VI-III-VII-i-triangle | self-check | A minor | C major, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY7-MINOR-FROM-OTHER-B-VI-III-VII-i-saw | self-check | B minor | D major, FAIL | relative pair ['D major', 'B minor'], PASS |
| KEY7-MINOR-FROM-OTHER-B-VI-III-VII-i-square | self-check | B minor | D major, FAIL | relative pair ['D major', 'B minor'], PASS |
| KEY7-MINOR-FROM-OTHER-B-VI-III-VII-i-triangle | self-check | B minor | D major, FAIL | relative pair ['D major', 'B minor'], PASS |
| KEY7-MINOR-FROM-OTHER-C#-VI-III-VII-i-saw | self-check | C# minor | E major, FAIL | relative pair ['E major', 'C# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-C#-VI-III-VII-i-square | self-check | C# minor | E major, FAIL | relative pair ['E major', 'C# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-C#-VI-III-VII-i-triangle | self-check | C# minor | E major, FAIL | relative pair ['E major', 'C# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-C-VI-III-VII-i-saw | self-check | C minor | D# major, FAIL | relative pair ['D# major', 'C minor'], PASS |
| KEY7-MINOR-FROM-OTHER-C-VI-III-VII-i-square | self-check | C minor | D# major, FAIL | relative pair ['D# major', 'C minor'], PASS |
| KEY7-MINOR-FROM-OTHER-C-VI-III-VII-i-triangle | self-check | C minor | D# major, FAIL | relative pair ['D# major', 'C minor'], PASS |
| KEY7-MINOR-FROM-OTHER-D#-III-VII-i-iv-triangle | self-check | D# minor | F# major, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-D#-VI-III-VII-i-saw | self-check | D# minor | F# major, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-D#-VI-III-VII-i-square | self-check | D# minor | F# major, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-D#-VI-III-VII-i-triangle | self-check | D# minor | F# major, FAIL | relative pair ['F# major', 'D# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-D-VI-III-VII-i-saw | self-check | D minor | F major, FAIL | relative pair ['F major', 'D minor'], PASS |
| KEY7-MINOR-FROM-OTHER-D-VI-III-VII-i-square | self-check | D minor | F major, FAIL | relative pair ['F major', 'D minor'], PASS |
| KEY7-MINOR-FROM-OTHER-D-VI-III-VII-i-triangle | self-check | D minor | F major, FAIL | relative pair ['F major', 'D minor'], PASS |
| KEY7-MINOR-FROM-OTHER-E-III-VII-i-iv-triangle | self-check | E minor | G major, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MINOR-FROM-OTHER-E-VI-III-VII-i-saw | self-check | E minor | G major, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MINOR-FROM-OTHER-E-VI-III-VII-i-square | self-check | E minor | G major, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MINOR-FROM-OTHER-E-VI-III-VII-i-triangle | self-check | E minor | G major, FAIL | relative pair ['G major', 'E minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F#-III-VII-i-iv-saw | self-check | F# minor | A major, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F#-III-VII-i-iv-triangle | self-check | F# minor | A major, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F#-VI-III-VII-i-saw | self-check | F# minor | A major, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F#-VI-III-VII-i-square | self-check | F# minor | A major, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F#-VI-III-VII-i-triangle | self-check | F# minor | A major, FAIL | relative pair ['A major', 'F# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F-VI-III-VII-i-saw | self-check | F minor | G# major, FAIL | relative pair ['G# major', 'F minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F-VI-III-VII-i-square | self-check | F minor | G# major, FAIL | relative pair ['G# major', 'F minor'], PASS |
| KEY7-MINOR-FROM-OTHER-F-VI-III-VII-i-triangle | self-check | F minor | G# major, FAIL | relative pair ['G# major', 'F minor'], PASS |
| KEY7-MINOR-FROM-OTHER-G#-VI-III-VII-i-saw | self-check | G# minor | B major, FAIL | relative pair ['B major', 'G# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-G#-VI-III-VII-i-square | self-check | G# minor | B major, FAIL | relative pair ['B major', 'G# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-G#-VI-III-VII-i-triangle | self-check | G# minor | B major, FAIL | relative pair ['B major', 'G# minor'], PASS |
| KEY7-MINOR-FROM-OTHER-G-III-VII-i-iv-triangle | self-check | G minor | A# major, FAIL | relative pair ['A# major', 'G minor'], PASS |
| KEY7-MINOR-FROM-OTHER-G-VI-III-VII-i-saw | self-check | G minor | A# major, FAIL | relative pair ['A# major', 'G minor'], PASS |
| KEY7-MINOR-FROM-OTHER-G-VI-III-VII-i-square | self-check | G minor | A# major, FAIL | relative pair ['A# major', 'G minor'], PASS |
| KEY7-MINOR-FROM-OTHER-G-VI-III-VII-i-triangle | self-check | G minor | A# major, FAIL | relative pair ['A# major', 'G minor'], PASS |
| ROOT7-CLEAN-31-saw-CANDIDATES | characterisation | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-CLEAN-31-square-CANDIDATES | characterisation | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-CLEAN-31-triangle-CANDIDATES | characterisation | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-CLEAN-40-saw-CANDIDATES | characterisation | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-CLEAN-40-square-CANDIDATES | characterisation | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-CLEAN-40-triangle-CANDIDATES | characterisation | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-CLEAN-52-saw-CANDIDATES | characterisation | 52 and another octave | none reported, FAIL | [40, 52, 64], PASS |
| ROOT7-CLEAN-52-square-CANDIDATES | characterisation | 52 and another octave | none reported, FAIL | [40, 52, 64], PASS |
| ROOT7-CLEAN-52-triangle-CANDIDATES | characterisation | 52 and another octave | none reported, FAIL | [40, 52, 64], PASS |
| ROOT7-REESE-24-3saws-9c-48000-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-24-3saws-9c-lp250-48000-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-24-5saws-17c-44100-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-24-5saws-17c-lp250-44100-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-24-7saws-23c-48000-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-24-7saws-23c-lp250-48000-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-24-9saws-28c-44100-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-24-9saws-28c-lp250-44100-CANDIDATES | self-check | 24 and another octave | none reported, FAIL | [12, 24, 36], PASS |
| ROOT7-REESE-26-3saws-9c-48000-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-26-3saws-9c-lp250-48000-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-26-5saws-17c-44100-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-26-5saws-17c-lp250-44100-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-26-7saws-23c-48000-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-26-7saws-23c-lp250-48000-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-26-9saws-28c-44100-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-26-9saws-28c-lp250-44100-CANDIDATES | self-check | 26 and another octave | none reported, FAIL | [14, 26, 38], PASS |
| ROOT7-REESE-29-3saws-9c-48000-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-29-3saws-9c-lp250-48000-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-29-5saws-17c-44100-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-29-5saws-17c-lp250-44100-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-29-7saws-23c-48000-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-29-7saws-23c-lp250-48000-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-29-9saws-28c-44100-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-29-9saws-28c-lp250-44100-CANDIDATES | self-check | 29 and another octave | none reported, FAIL | [17, 29, 41], PASS |
| ROOT7-REESE-31-3saws-9c-48000-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-31-3saws-9c-lp250-48000-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-31-5saws-17c-44100-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-31-5saws-17c-lp250-44100-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-31-7saws-23c-48000-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-31-7saws-23c-lp250-48000-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-31-9saws-28c-44100-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-31-9saws-28c-lp250-44100-CANDIDATES | self-check | 31 and another octave | none reported, FAIL | [19, 31, 43], PASS |
| ROOT7-REESE-36-3saws-9c-48000-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-36-3saws-9c-lp250-48000-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-36-5saws-17c-44100-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-36-5saws-17c-lp250-44100-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-36-7saws-23c-48000-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-36-7saws-23c-lp250-48000-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-36-9saws-28c-44100-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-36-9saws-28c-lp250-44100-CANDIDATES | self-check | 36 and another octave | none reported, FAIL | [24, 36, 48], PASS |
| ROOT7-REESE-40-3saws-9c-48000-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-REESE-40-3saws-9c-lp250-48000-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-REESE-40-5saws-17c-44100-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-REESE-40-5saws-17c-lp250-44100-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-REESE-40-7saws-23c-48000-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-REESE-40-7saws-23c-lp250-48000-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-REESE-40-9saws-28c-lp250-44100-CANDIDATES | self-check | 40 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-WEAKFUND-28-12dB-2h-48000-CANDIDATES | self-check | 28 and another octave | none reported, FAIL | [16, 28, 40], PASS |
| ROOT7-WEAKFUND-28-12dB-8h-44100-CANDIDATES | self-check | 28 and another octave | none reported, FAIL | [16, 28, 40], PASS |
| ROOT7-WEAKFUND-28-18dB-2h-48000-CANDIDATES | self-check | 28 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-WEAKFUND-28-18dB-8h-44100-CANDIDATES | self-check | 28 and another octave | none reported, FAIL | [16, 28, 40], PASS |
| ROOT7-WEAKFUND-28-24dB-2h-48000-CANDIDATES | self-check | 28 and another octave | none reported, FAIL | [28, 40, 52], PASS |
| ROOT7-WEAKFUND-28-24dB-8h-44100-CANDIDATES | self-check | 28 and another octave | none reported, FAIL | [16, 28, 40], PASS |
| ROOT7-WEAKFUND-33-12dB-2h-48000-CANDIDATES | self-check | 33 and another octave | none reported, FAIL | [21, 33, 45], PASS |
| ROOT7-WEAKFUND-33-12dB-8h-44100-CANDIDATES | self-check | 33 and another octave | none reported, FAIL | [21, 33, 45], PASS |
| ROOT7-WEAKFUND-33-18dB-2h-48000-CANDIDATES | self-check | 33 and another octave | none reported, FAIL | [33, 45, 57], PASS |
| ROOT7-WEAKFUND-33-18dB-8h-44100-CANDIDATES | self-check | 33 and another octave | none reported, FAIL | [21, 33, 45], PASS |
| ROOT7-WEAKFUND-33-24dB-2h-48000-CANDIDATES | self-check | 33 and another octave | none reported, FAIL | [33, 45, 57], PASS |
| ROOT7-WEAKFUND-33-24dB-8h-44100-CANDIDATES | self-check | 33 and another octave | none reported, FAIL | [21, 33, 45], PASS |
| ROOT7-WEAKFUND-38-12dB-2h-48000-CANDIDATES | self-check | 38 and another octave | none reported, FAIL | [26, 38, 50], PASS |
| ROOT7-WEAKFUND-38-12dB-8h-44100-CANDIDATES | self-check | 38 and another octave | none reported, FAIL | [26, 38, 50], PASS |
| ROOT7-WEAKFUND-38-18dB-2h-48000-CANDIDATES | self-check | 38 and another octave | none reported, FAIL | [38, 50, 62], PASS |
| ROOT7-WEAKFUND-38-18dB-8h-44100-CANDIDATES | self-check | 38 and another octave | none reported, FAIL | [26, 38, 50], PASS |
| ROOT7-WEAKFUND-38-24dB-2h-48000-CANDIDATES | self-check | 38 and another octave | none reported, FAIL | [38, 50, 62], PASS |
| ROOT7-WEAKFUND-38-24dB-8h-44100-CANDIDATES | self-check | 38 and another octave | none reported, FAIL | [26, 38, 50], PASS |
| ROOT7-WEAKFUND-43-12dB-2h-48000-CANDIDATES | self-check | 43 and another octave | none reported, FAIL | [31, 43, 55], PASS |
| ROOT7-WEAKFUND-43-12dB-8h-44100-CANDIDATES | self-check | 43 and another octave | none reported, FAIL | [31, 43, 55], PASS |
| ROOT7-WEAKFUND-43-18dB-2h-48000-CANDIDATES | self-check | 43 and another octave | none reported, FAIL | [43, 55, 67], PASS |
| ROOT7-WEAKFUND-43-18dB-8h-44100-CANDIDATES | self-check | 43 and another octave | none reported, FAIL | [31, 43, 55], PASS |
| ROOT7-WEAKFUND-43-24dB-2h-48000-CANDIDATES | self-check | 43 and another octave | none reported, FAIL | [43, 55, 67], PASS |
| ROOT7-WEAKFUND-43-24dB-8h-44100-CANDIDATES | self-check | 43 and another octave | none reported, FAIL | [31, 43, 55], PASS |
| ROOT7-WEAKFUND-47-12dB-2h-48000-CANDIDATES | self-check | 47 and another octave | none reported, FAIL | [35, 47, 59], PASS |
| ROOT7-WEAKFUND-47-12dB-8h-44100-CANDIDATES | self-check | 47 and another octave | none reported, FAIL | [35, 47, 59], PASS |
| ROOT7-WEAKFUND-47-18dB-2h-48000-CANDIDATES | self-check | 47 and another octave | none reported, FAIL | [47, 59, 71], PASS |
| ROOT7-WEAKFUND-47-18dB-8h-44100-CANDIDATES | self-check | 47 and another octave | none reported, FAIL | [35, 47, 59], PASS |
| ROOT7-WEAKFUND-47-24dB-2h-48000-CANDIDATES | self-check | 47 and another octave | none reported, FAIL | [47, 59, 71], PASS |
| ROOT7-WEAKFUND-47-24dB-8h-44100-CANDIDATES | self-check | 47 and another octave | none reported, FAIL | [35, 47, 59], PASS |
| TEMPO7-ALT-LOOP-ht5_b-162.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [81.37, 162.74, 325.48], FAIL | [81.25, 162.5, 324.999], PASS |
| TEMPO7-ALT-LOOP-ht5_b-162.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [81.229, 162.459, 324.917], FAIL | [81.25, 162.5, 325.0], PASS |
| TEMPO7-ALT-LOOP-ht5_b-167.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [83.7, 167.4, 334.8], FAIL | [83.75, 167.5, 335.001], PASS |
| TEMPO7-ALT-LOOP-ht5_b-167.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [83.708, 167.415, 334.831], FAIL | [83.75, 167.5, 335.0], PASS |
| TEMPO7-ALT-LOOP-ht5_b-173.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [86.687, 173.374, 346.749], FAIL | [86.75, 173.5, 346.999], PASS |
| TEMPO7-ALT-LOOP-jungle_a-162.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [81.229, 162.458, 324.917], FAIL | [81.25, 162.5, 325.0], PASS |
| TEMPO7-ALT-LOOP-jungle_a-167.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [83.636, 167.271, 334.543], FAIL | [83.75, 167.5, 335.001], PASS |
| TEMPO7-ALT-LOOP-jungle_a-167.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [83.71, 167.421, 334.841], FAIL | [83.75, 167.5, 335.0], PASS |
| TEMPO7-ALT-LOOP-jungle_a-173.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [86.703, 173.407, 346.814], FAIL | [86.75, 173.501, 347.001], PASS |
| TEMPO7-ALT-LOOP-jungle_a-173.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [86.712, 173.424, 346.848], FAIL | [86.75, 173.5, 346.999], PASS |
| TEMPO7-ALT-LOOP-ks1h_b-162.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [81.365, 162.729, 325.458], FAIL | [81.25, 162.5, 324.999], PASS |
| TEMPO7-ALT-LOOP-ks1h_b-162.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [81.23, 162.461, 324.921], FAIL | [81.25, 162.5, 325.0], PASS |
| TEMPO7-ALT-LOOP-ks1h_b-167.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [83.698, 167.395, 334.79], FAIL | [83.75, 167.5, 335.001], PASS |
| TEMPO7-ALT-LOOP-ks1h_b-167.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [83.707, 167.414, 334.827], FAIL | [83.75, 167.5, 335.0], PASS |
| TEMPO7-ALT-LOOP-ks1h_b-173.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [86.847, 173.694, 347.388], FAIL | [86.75, 173.501, 347.001], PASS |
| TEMPO7-ALT-LOOP-ks1h_b-173.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [86.739, 173.478, 346.955], FAIL | [86.75, 173.5, 346.999], PASS |
| TEMPO7-ALT-LOOP-ks_a-162.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [81.229, 162.459, 324.918], FAIL | [81.25, 162.5, 325.0], PASS |
| TEMPO7-ALT-LOOP-ks_a-167.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [83.706, 167.412, 334.825], FAIL | [83.75, 167.5, 335.0], PASS |
| TEMPO7-ALT-LOOP-ks_a-173.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [86.85, 173.699, 347.398], FAIL | [86.75, 173.501, 347.001], PASS |
| TEMPO7-ALT-LOOP-ks_a-173.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [86.687, 173.375, 346.749], FAIL | [86.75, 173.5, 346.999], PASS |
| TEMPO7-ALT-LOOP-ksg_b-162.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [81.227, 162.455, 324.909], FAIL | [81.25, 162.5, 325.0], PASS |
| TEMPO7-ALT-LOOP-ksg_b-167.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [83.703, 167.405, 334.811], FAIL | [83.75, 167.5, 335.0], PASS |
| TEMPO7-ALT-LOOP-ksg_b-173.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [86.84, 173.679, 347.358], FAIL | [86.75, 173.5, 346.999], PASS |
| TEMPO7-ALT-LOOP-rolled-162.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [81.258, 162.516, 325.032], FAIL | [81.25, 162.5, 324.999], PASS |
| TEMPO7-ALT-LOOP-rolled-162.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [81.232, 162.464, 324.927], FAIL | [81.25, 162.5, 325.0], PASS |
| TEMPO7-ALT-LOOP-rolled-167.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [83.694, 167.389, 334.778], FAIL | [83.75, 167.5, 335.001], PASS |
| TEMPO7-ALT-LOOP-rolled-167.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [83.724, 167.449, 334.898], FAIL | [83.75, 167.5, 335.0], PASS |
| TEMPO7-ALT-LOOP-rolled-173.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [86.719, 173.438, 346.875], FAIL | [86.75, 173.501, 347.001], PASS |
| TEMPO7-ALT-LOOP-rolled-173.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [86.756, 173.512, 347.023], FAIL | [86.75, 173.5, 346.999], PASS |
| TEMPO7-ALT-LOOP-st_ksg-162.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [81.255, 162.51, 325.019], FAIL | [81.25, 162.5, 324.999], PASS |
| TEMPO7-ALT-LOOP-st_ksg-162.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [81.233, 162.466, 324.931], FAIL | [81.25, 162.5, 325.0], PASS |
| TEMPO7-ALT-LOOP-st_ksg-167.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [83.706, 167.413, 334.825], FAIL | [83.75, 167.5, 335.001], PASS |
| TEMPO7-ALT-LOOP-st_ksg-167.5-4bar-44100 | self-check | T/2 and 2T among the candidates | [83.722, 167.445, 334.89], FAIL | [83.75, 167.5, 335.0], PASS |
| TEMPO7-ALT-LOOP-st_ksg-173.5-2bar-48000 | self-check | T/2 and 2T among the candidates | [86.725, 173.449, 346.898], FAIL | [86.75, 173.501, 347.001], PASS |
