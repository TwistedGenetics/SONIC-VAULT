# Before and after: docs/research/ai-dsp/validation/session-2026-12-14/fresh9-dev-0.4.0+tempo0.4.2/validation.json vs docs/research/ai-dsp/validation/session-2026-12-14/fresh9-dev-0.5.0/validation.json

Before: `docs/research/ai-dsp/validation/session-2026-12-14/fresh9-dev-0.4.0+tempo0.4.2/validation.json`  
After: `docs/research/ai-dsp/validation/session-2026-12-14/fresh9-dev-0.5.0/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY9-CONTROL | self-check | 72 | 67 | 72 | 5 | 0 |
| KEY9-I | self-check | 72 | 35 | 72 | 37 | 0 |
| KEY9-NONTONIC | self-check | 216 | 74 | 216 | 142 | 0 |
| KEY9-SINGLE | self-check | 24 | 21 | 24 | 3 | 0 |
| ROOT9-CLEAN | self-check | 6 | 6 | 6 | 0 | 0 |
| ROOT9-WIDE | self-check | 60 | 55 | 55 | 5 | 5 |
| TEMPO9-DENSE | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPO9-FIVEHITS | characterisation | 4 | 0 | 0 | 4 | 4 |
| TEMPO9-FOURHITS | characterisation | 4 | 0 | 0 | 4 | 4 |
| TEMPO9-NULL | self-check | 11 | 11 | 11 | 0 | 0 |
| TEMPO9-PAD | self-check | 9 | 5 | 9 | 4 | 0 |
| TEMPO9-SPARSE2 | self-check | 20 | 9 | 10 | 11 | 10 |
| TEMPO9-SPARSE4 | self-check | 8 | 2 | 2 | 6 | 6 |
| TEMPO9-STRAIGHT | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPO9-THREEHITS | self-check | 4 | 4 | 4 | 0 | 0 |

## Records whose verdict changed (192)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY9-CONTROL-A#-major-I-vi-ii-V-square | self-check | A# major | F major, FAIL | relative pair ['A# major', 'G minor'], PASS |
| KEY9-CONTROL-B-major-I-vi-ii-V-saw | self-check | B major | F# major, FAIL | relative pair ['B major', 'G# minor'], PASS |
| KEY9-CONTROL-C#-major-I-vi-ii-V-square | self-check | C# major | G# major, FAIL | relative pair ['C# major', 'A# minor'], PASS |
| KEY9-CONTROL-C-major-I-vi-ii-V-square | self-check | C major | G major, FAIL | relative pair ['C major', 'A minor'], PASS |
| KEY9-CONTROL-D-major-I-vi-ii-V-square | self-check | D major | A major, FAIL | relative pair ['D major', 'B minor'], PASS |
| KEY9-I-iii-A#-major-I-iii-ii-V-saw | self-check | A# major | relative pair ['F major', 'D minor'], FAIL | A# major, PASS |
| KEY9-I-iii-A#-major-I-iii-ii-V-square | self-check | A# major | relative pair ['F major', 'D minor'], FAIL | A# major, PASS |
| KEY9-I-iii-A#-major-I-iii-ii-V-triangle | self-check | A# major | relative pair ['F major', 'D minor'], FAIL | A# major, PASS |
| KEY9-I-iii-A-major-I-iii-ii-V-saw | self-check | A major | relative pair ['E major', 'C# minor'], FAIL | A major, PASS |
| KEY9-I-iii-A-major-I-iii-ii-V-square | self-check | A major | relative pair ['E major', 'C# minor'], FAIL | A major, PASS |
| KEY9-I-iii-A-major-I-iii-ii-V-triangle | self-check | A major | relative pair ['E major', 'C# minor'], FAIL | A major, PASS |
| KEY9-I-iii-B-major-I-iii-ii-V-saw | self-check | B major | relative pair ['F# major', 'D# minor'], FAIL | B major, PASS |
| KEY9-I-iii-B-major-I-iii-ii-V-square | self-check | B major | relative pair ['F# major', 'D# minor'], FAIL | B major, PASS |
| KEY9-I-iii-B-major-I-iii-ii-V-triangle | self-check | B major | relative pair ['F# major', 'D# minor'], FAIL | B major, PASS |
| KEY9-I-iii-C#-major-I-iii-ii-V-saw | self-check | C# major | relative pair ['G# major', 'F minor'], FAIL | C# major, PASS |
| KEY9-I-iii-C#-major-I-iii-ii-V-square | self-check | C# major | relative pair ['G# major', 'F minor'], FAIL | C# major, PASS |
| KEY9-I-iii-C#-major-I-iii-ii-V-triangle | self-check | C# major | relative pair ['G# major', 'F minor'], FAIL | C# major, PASS |
| KEY9-I-iii-C-major-I-iii-ii-V-saw | self-check | C major | relative pair ['G major', 'E minor'], FAIL | C major, PASS |
| KEY9-I-iii-C-major-I-iii-ii-V-square | self-check | C major | relative pair ['G major', 'E minor'], FAIL | C major, PASS |
| KEY9-I-iii-C-major-I-iii-ii-V-triangle | self-check | C major | relative pair ['G major', 'E minor'], FAIL | C major, PASS |
| KEY9-I-iii-D#-major-I-iii-ii-V-saw | self-check | D# major | relative pair ['A# major', 'G minor'], FAIL | D# major, PASS |
| KEY9-I-iii-D#-major-I-iii-ii-V-square | self-check | D# major | relative pair ['A# major', 'G minor'], FAIL | D# major, PASS |
| KEY9-I-iii-D#-major-I-iii-ii-V-triangle | self-check | D# major | relative pair ['A# major', 'G minor'], FAIL | D# major, PASS |
| KEY9-I-iii-D#-major-iii-IV-I-V-triangle | self-check | D# major | relative pair ['A# major', 'G minor'], FAIL | D# major, PASS |
| KEY9-I-iii-D-major-I-iii-ii-V-saw | self-check | D major | relative pair ['A major', 'F# minor'], FAIL | D major, PASS |
| KEY9-I-iii-D-major-I-iii-ii-V-square | self-check | D major | relative pair ['A major', 'F# minor'], FAIL | D major, PASS |
| KEY9-I-iii-D-major-I-iii-ii-V-triangle | self-check | D major | relative pair ['A major', 'F# minor'], FAIL | D major, PASS |
| KEY9-I-iii-E-major-I-iii-ii-V-saw | self-check | E major | relative pair ['B major', 'G# minor'], FAIL | E major, PASS |
| KEY9-I-iii-E-major-I-iii-ii-V-square | self-check | E major | relative pair ['B major', 'G# minor'], FAIL | E major, PASS |
| KEY9-I-iii-E-major-I-iii-ii-V-triangle | self-check | E major | relative pair ['B major', 'G# minor'], FAIL | E major, PASS |
| KEY9-I-iii-F#-major-I-iii-ii-V-saw | self-check | F# major | relative pair ['C# major', 'A# minor'], FAIL | F# major, PASS |
| KEY9-I-iii-F#-major-I-iii-ii-V-square | self-check | F# major | relative pair ['C# major', 'A# minor'], FAIL | F# major, PASS |
| KEY9-I-iii-F#-major-I-iii-ii-V-triangle | self-check | F# major | relative pair ['C# major', 'A# minor'], FAIL | gate atonal, PASS |
| KEY9-I-iii-F-major-I-iii-ii-V-saw | self-check | F major | relative pair ['C major', 'A minor'], FAIL | F major, PASS |
| KEY9-I-iii-F-major-I-iii-ii-V-square | self-check | F major | relative pair ['C major', 'A minor'], FAIL | F major, PASS |
| KEY9-I-iii-F-major-I-iii-ii-V-triangle | self-check | F major | relative pair ['C major', 'A minor'], FAIL | F major, PASS |
| KEY9-I-iii-G#-major-I-iii-ii-V-saw | self-check | G# major | relative pair ['D# major', 'C minor'], FAIL | G# major, PASS |
| KEY9-I-iii-G#-major-I-iii-ii-V-square | self-check | G# major | relative pair ['D# major', 'C minor'], FAIL | G# major, PASS |
| KEY9-I-iii-G#-major-I-iii-ii-V-triangle | self-check | G# major | relative pair ['D# major', 'C minor'], FAIL | G# major, PASS |
| KEY9-I-iii-G-major-I-iii-ii-V-saw | self-check | G major | relative pair ['D major', 'B minor'], FAIL | G major, PASS |
| KEY9-I-iii-G-major-I-iii-ii-V-square | self-check | G major | relative pair ['D major', 'B minor'], FAIL | G major, PASS |
| KEY9-I-iii-G-major-I-iii-ii-V-triangle | self-check | G major | relative pair ['D major', 'B minor'], FAIL | G major, PASS |
| KEY9-NONTONIC-HELD-A#-major-I-IV-V-V-square | self-check | A# major | F major, FAIL | A# major, PASS |
| KEY9-NONTONIC-HELD-A#-major-I-IV-V-V-triangle | self-check | A# major | F major, FAIL | A# major, PASS |
| KEY9-NONTONIC-HELD-A#-major-V-V-I-IV-saw | self-check | A# major | F major, FAIL | A# major, PASS |
| KEY9-NONTONIC-HELD-A#-major-V-V-I-IV-square | self-check | A# major | F major, FAIL | A# major, PASS |
| KEY9-NONTONIC-HELD-A#-major-V-V-I-IV-triangle | self-check | A# major | F major, FAIL | A# major, PASS |
| KEY9-NONTONIC-HELD-A#-minor-VII-i-VII-VI-saw | self-check | A# minor | G# major, FAIL | A# minor, PASS |
| KEY9-NONTONIC-HELD-A#-minor-VII-i-VII-VI-square | self-check | A# minor | G# major, FAIL | A# minor, PASS |
| KEY9-NONTONIC-HELD-A#-minor-VII-i-VII-VI-triangle | self-check | A# minor | G# major, FAIL | A# minor, PASS |
| KEY9-NONTONIC-HELD-A#-minor-i-VII-VI-VI-saw | self-check | A# minor | F# major, FAIL | A# minor, PASS |
| KEY9-NONTONIC-HELD-A#-minor-iv-VII-VII-i-saw | self-check | A# minor | G# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-A#-minor-iv-VII-VII-i-square | self-check | A# minor | G# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-A#-minor-iv-VII-VII-i-triangle | self-check | A# minor | G# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-A-major-I-IV-V-V-square | self-check | A major | E major, FAIL | A major, PASS |
| KEY9-NONTONIC-HELD-A-major-I-IV-V-V-triangle | self-check | A major | E major, FAIL | A major, PASS |
| KEY9-NONTONIC-HELD-A-major-V-V-I-IV-square | self-check | A major | E major, FAIL | A major, PASS |
| KEY9-NONTONIC-HELD-A-major-V-V-I-IV-triangle | self-check | A major | E major, FAIL | A major, PASS |
| KEY9-NONTONIC-HELD-A-minor-VII-i-VII-VI-square | self-check | A minor | G major, FAIL | A minor, PASS |
| KEY9-NONTONIC-HELD-A-minor-VII-i-VII-VI-triangle | self-check | A minor | G major, FAIL | A minor, PASS |
| KEY9-NONTONIC-HELD-A-minor-i-VII-VI-VI-saw | self-check | A minor | F major, FAIL | A minor, PASS |
| KEY9-NONTONIC-HELD-A-minor-i-VII-VI-VI-square | self-check | A minor | F major, FAIL | A minor, PASS |
| KEY9-NONTONIC-HELD-A-minor-iv-VII-VII-i-saw | self-check | A minor | G major, FAIL | A minor, PASS |
| KEY9-NONTONIC-HELD-A-minor-iv-VII-VII-i-square | self-check | A minor | G major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-A-minor-iv-VII-VII-i-triangle | self-check | A minor | G major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-B-major-I-IV-V-V-square | self-check | B major | F# major, FAIL | B major, PASS |
| KEY9-NONTONIC-HELD-B-major-I-IV-V-V-triangle | self-check | B major | F# major, FAIL | B major, PASS |
| KEY9-NONTONIC-HELD-B-major-V-V-I-IV-saw | self-check | B major | F# major, FAIL | B major, PASS |
| KEY9-NONTONIC-HELD-B-major-V-V-I-IV-square | self-check | B major | F# major, FAIL | B major, PASS |
| KEY9-NONTONIC-HELD-B-major-V-V-I-IV-triangle | self-check | B major | F# major, FAIL | B major, PASS |
| KEY9-NONTONIC-HELD-B-minor-VII-i-VII-VI-square | self-check | B minor | A major, FAIL | B minor, PASS |
| KEY9-NONTONIC-HELD-B-minor-VII-i-VII-VI-triangle | self-check | B minor | A major, FAIL | B minor, PASS |
| KEY9-NONTONIC-HELD-B-minor-i-VII-VI-VI-saw | self-check | B minor | G major, FAIL | B minor, PASS |
| KEY9-NONTONIC-HELD-B-minor-i-VII-VI-VI-square | self-check | B minor | G major, FAIL | B minor, PASS |
| KEY9-NONTONIC-HELD-B-minor-iv-VII-VII-i-saw | self-check | B minor | A major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-B-minor-iv-VII-VII-i-square | self-check | B minor | A major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-B-minor-iv-VII-VII-i-triangle | self-check | B minor | A major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-C#-major-I-IV-V-V-saw | self-check | C# major | G# major, FAIL | C# major, PASS |
| KEY9-NONTONIC-HELD-C#-major-I-IV-V-V-triangle | self-check | C# major | G# major, FAIL | C# major, PASS |
| KEY9-NONTONIC-HELD-C#-major-V-V-I-IV-saw | self-check | C# major | G# major, FAIL | C# major, PASS |
| KEY9-NONTONIC-HELD-C#-major-V-V-I-IV-square | self-check | C# major | G# major, FAIL | C# major, PASS |
| KEY9-NONTONIC-HELD-C#-major-V-V-I-IV-triangle | self-check | C# major | G# major, FAIL | C# major, PASS |
| KEY9-NONTONIC-HELD-C#-minor-VII-i-VII-VI-saw | self-check | C# minor | B major, FAIL | C# minor, PASS |
| KEY9-NONTONIC-HELD-C#-minor-VII-i-VII-VI-square | self-check | C# minor | B major, FAIL | C# minor, PASS |
| KEY9-NONTONIC-HELD-C#-minor-VII-i-VII-VI-triangle | self-check | C# minor | B major, FAIL | C# minor, PASS |
| KEY9-NONTONIC-HELD-C#-minor-i-VII-VI-VI-saw | self-check | C# minor | A major, FAIL | C# minor, PASS |
| KEY9-NONTONIC-HELD-C#-minor-i-VII-VI-VI-square | self-check | C# minor | A major, FAIL | C# minor, PASS |
| KEY9-NONTONIC-HELD-C#-minor-iv-VII-VII-i-saw | self-check | C# minor | B major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-C#-minor-iv-VII-VII-i-square | self-check | C# minor | B major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-C#-minor-iv-VII-VII-i-triangle | self-check | C# minor | B major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-C-major-I-IV-V-V-saw | self-check | C major | G major, FAIL | C major, PASS |
| KEY9-NONTONIC-HELD-C-major-I-IV-V-V-square | self-check | C major | G major, FAIL | C major, PASS |
| KEY9-NONTONIC-HELD-C-major-I-IV-V-V-triangle | self-check | C major | G major, FAIL | C major, PASS |
| KEY9-NONTONIC-HELD-C-major-IV-I-IV-V-saw | self-check | C major | F major, FAIL | C major, PASS |
| KEY9-NONTONIC-HELD-C-major-V-V-I-IV-saw | self-check | C major | G major, FAIL | C major, PASS |
| KEY9-NONTONIC-HELD-C-major-V-V-I-IV-square | self-check | C major | G major, FAIL | C major, PASS |
| KEY9-NONTONIC-HELD-C-major-V-V-I-IV-triangle | self-check | C major | G major, FAIL | C major, PASS |
| KEY9-NONTONIC-HELD-C-minor-VII-i-VII-VI-saw | self-check | C minor | A# major, FAIL | C minor, PASS |
| KEY9-NONTONIC-HELD-C-minor-VII-i-VII-VI-square | self-check | C minor | A# major, FAIL | C minor, PASS |
| KEY9-NONTONIC-HELD-C-minor-VII-i-VII-VI-triangle | self-check | C minor | A# major, FAIL | C minor, PASS |
| KEY9-NONTONIC-HELD-C-minor-i-VII-VI-VI-saw | self-check | C minor | G# major, FAIL | C minor, PASS |
| KEY9-NONTONIC-HELD-C-minor-iv-VII-VII-i-saw | self-check | C minor | A# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-C-minor-iv-VII-VII-i-square | self-check | C minor | A# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-C-minor-iv-VII-VII-i-triangle | self-check | C minor | A# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-D#-major-I-IV-V-V-square | self-check | D# major | A# major, FAIL | D# major, PASS |
| KEY9-NONTONIC-HELD-D#-major-I-IV-V-V-triangle | self-check | D# major | A# major, FAIL | D# major, PASS |
| KEY9-NONTONIC-HELD-D#-major-V-V-I-IV-square | self-check | D# major | A# major, FAIL | D# major, PASS |
| KEY9-NONTONIC-HELD-D#-major-V-V-I-IV-triangle | self-check | D# major | A# major, FAIL | D# major, PASS |
| KEY9-NONTONIC-HELD-D#-minor-VII-i-VII-VI-square | self-check | D# minor | C# major, FAIL | D# minor, PASS |
| KEY9-NONTONIC-HELD-D#-minor-VII-i-VII-VI-triangle | self-check | D# minor | C# major, FAIL | D# minor, PASS |
| KEY9-NONTONIC-HELD-D#-minor-i-VII-VI-VI-saw | self-check | D# minor | B major, FAIL | D# minor, PASS |
| KEY9-NONTONIC-HELD-D#-minor-iv-VII-VII-i-saw | self-check | D# minor | C# major, FAIL | D# minor, PASS |
| KEY9-NONTONIC-HELD-D#-minor-iv-VII-VII-i-square | self-check | D# minor | C# major, FAIL | D# minor, PASS |
| KEY9-NONTONIC-HELD-D#-minor-iv-VII-VII-i-triangle | self-check | D# minor | C# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-D-major-I-IV-V-V-triangle | self-check | D major | A major, FAIL | D major, PASS |
| KEY9-NONTONIC-HELD-D-major-V-V-I-IV-saw | self-check | D major | A major, FAIL | D major, PASS |
| KEY9-NONTONIC-HELD-D-major-V-V-I-IV-square | self-check | D major | A major, FAIL | D major, PASS |
| KEY9-NONTONIC-HELD-D-major-V-V-I-IV-triangle | self-check | D major | A major, FAIL | D major, PASS |
| KEY9-NONTONIC-HELD-D-minor-VII-i-VII-VI-saw | self-check | D minor | C major, FAIL | D minor, PASS |
| KEY9-NONTONIC-HELD-D-minor-VII-i-VII-VI-triangle | self-check | D minor | C major, FAIL | D minor, PASS |
| KEY9-NONTONIC-HELD-D-minor-i-VII-VI-VI-saw | self-check | D minor | A# major, FAIL | D minor, PASS |
| KEY9-NONTONIC-HELD-D-minor-i-VII-VI-VI-square | self-check | D minor | A# major, FAIL | D minor, PASS |
| KEY9-NONTONIC-HELD-D-minor-iv-VII-VII-i-saw | self-check | D minor | C major, FAIL | D minor, PASS |
| KEY9-NONTONIC-HELD-D-minor-iv-VII-VII-i-square | self-check | D minor | C major, FAIL | D minor, PASS |
| KEY9-NONTONIC-HELD-D-minor-iv-VII-VII-i-triangle | self-check | D minor | C major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-E-major-I-IV-V-V-saw | self-check | E major | B major, FAIL | E major, PASS |
| KEY9-NONTONIC-HELD-E-major-I-IV-V-V-triangle | self-check | E major | B major, FAIL | E major, PASS |
| KEY9-NONTONIC-HELD-E-major-V-V-I-IV-square | self-check | E major | B major, FAIL | E major, PASS |
| KEY9-NONTONIC-HELD-E-major-V-V-I-IV-triangle | self-check | E major | B major, FAIL | E major, PASS |
| KEY9-NONTONIC-HELD-E-minor-VII-i-VII-VI-saw | self-check | E minor | D major, FAIL | E minor, PASS |
| KEY9-NONTONIC-HELD-E-minor-VII-i-VII-VI-square | self-check | E minor | D major, FAIL | E minor, PASS |
| KEY9-NONTONIC-HELD-E-minor-VII-i-VII-VI-triangle | self-check | E minor | D major, FAIL | E minor, PASS |
| KEY9-NONTONIC-HELD-E-minor-i-VII-VI-VI-saw | self-check | E minor | C major, FAIL | E minor, PASS |
| KEY9-NONTONIC-HELD-E-minor-i-VII-VI-VI-square | self-check | E minor | C major, FAIL | E minor, PASS |
| KEY9-NONTONIC-HELD-E-minor-iv-VII-VII-i-saw | self-check | E minor | D major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-E-minor-iv-VII-VII-i-square | self-check | E minor | D major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-E-minor-iv-VII-VII-i-triangle | self-check | E minor | D major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-F#-major-I-IV-V-V-square | self-check | F# major | C# major, FAIL | F# major, PASS |
| KEY9-NONTONIC-HELD-F#-major-I-IV-V-V-triangle | self-check | F# major | C# major, FAIL | F# major, PASS |
| KEY9-NONTONIC-HELD-F#-major-V-V-I-IV-triangle | self-check | F# major | C# major, FAIL | F# major, PASS |
| KEY9-NONTONIC-HELD-F#-minor-VII-i-VII-VI-saw | self-check | F# minor | E major, FAIL | F# minor, PASS |
| KEY9-NONTONIC-HELD-F#-minor-VII-i-VII-VI-square | self-check | F# minor | E major, FAIL | F# minor, PASS |
| KEY9-NONTONIC-HELD-F#-minor-VII-i-VII-VI-triangle | self-check | F# minor | E major, FAIL | F# minor, PASS |
| KEY9-NONTONIC-HELD-F#-minor-i-VII-VI-VI-saw | self-check | F# minor | D major, FAIL | F# minor, PASS |
| KEY9-NONTONIC-HELD-F#-minor-iv-VII-VII-i-saw | self-check | F# minor | E major, FAIL | F# minor, PASS |
| KEY9-NONTONIC-HELD-F#-minor-iv-VII-VII-i-square | self-check | F# minor | E major, FAIL | F# minor, PASS |
| KEY9-NONTONIC-HELD-F#-minor-iv-VII-VII-i-triangle | self-check | F# minor | E major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-F-major-I-IV-V-V-saw | self-check | F major | C major, FAIL | F major, PASS |
| KEY9-NONTONIC-HELD-F-major-I-IV-V-V-square | self-check | F major | C major, FAIL | F major, PASS |
| KEY9-NONTONIC-HELD-F-major-I-IV-V-V-triangle | self-check | F major | C major, FAIL | F major, PASS |
| KEY9-NONTONIC-HELD-F-major-IV-I-IV-V-square | self-check | F major | A# major, FAIL | F major, PASS |
| KEY9-NONTONIC-HELD-F-major-V-V-I-IV-saw | self-check | F major | C major, FAIL | F major, PASS |
| KEY9-NONTONIC-HELD-F-major-V-V-I-IV-triangle | self-check | F major | C major, FAIL | F major, PASS |
| KEY9-NONTONIC-HELD-F-minor-VII-i-VII-VI-saw | self-check | F minor | D# major, FAIL | F minor, PASS |
| KEY9-NONTONIC-HELD-F-minor-VII-i-VII-VI-square | self-check | F minor | D# major, FAIL | F minor, PASS |
| KEY9-NONTONIC-HELD-F-minor-VII-i-VII-VI-triangle | self-check | F minor | D# major, FAIL | F minor, PASS |
| KEY9-NONTONIC-HELD-F-minor-i-VII-VI-VI-saw | self-check | F minor | C# major, FAIL | F minor, PASS |
| KEY9-NONTONIC-HELD-F-minor-i-VII-VI-VI-square | self-check | F minor | C# major, FAIL | F minor, PASS |
| KEY9-NONTONIC-HELD-F-minor-iv-VII-VII-i-saw | self-check | F minor | D# major, FAIL | F minor, PASS |
| KEY9-NONTONIC-HELD-F-minor-iv-VII-VII-i-square | self-check | F minor | D# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-F-minor-iv-VII-VII-i-triangle | self-check | F minor | D# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-G#-major-I-IV-V-V-saw | self-check | G# major | D# major, FAIL | G# major, PASS |
| KEY9-NONTONIC-HELD-G#-major-I-IV-V-V-triangle | self-check | G# major | D# major, FAIL | G# major, PASS |
| KEY9-NONTONIC-HELD-G#-major-V-V-I-IV-saw | self-check | G# major | D# major, FAIL | G# major, PASS |
| KEY9-NONTONIC-HELD-G#-major-V-V-I-IV-square | self-check | G# major | D# major, FAIL | G# major, PASS |
| KEY9-NONTONIC-HELD-G#-major-V-V-I-IV-triangle | self-check | G# major | D# major, FAIL | G# major, PASS |
| KEY9-NONTONIC-HELD-G#-minor-VII-i-VII-VI-saw | self-check | G# minor | F# major, FAIL | G# minor, PASS |
| KEY9-NONTONIC-HELD-G#-minor-VII-i-VII-VI-square | self-check | G# minor | F# major, FAIL | G# minor, PASS |
| KEY9-NONTONIC-HELD-G#-minor-VII-i-VII-VI-triangle | self-check | G# minor | F# major, FAIL | G# minor, PASS |
| KEY9-NONTONIC-HELD-G#-minor-i-VII-VI-VI-saw | self-check | G# minor | E major, FAIL | G# minor, PASS |
| KEY9-NONTONIC-HELD-G#-minor-i-VII-VI-VI-square | self-check | G# minor | E major, FAIL | G# minor, PASS |
| KEY9-NONTONIC-HELD-G#-minor-iv-VII-VII-i-saw | self-check | G# minor | F# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-G#-minor-iv-VII-VII-i-square | self-check | G# minor | F# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-G#-minor-iv-VII-VII-i-triangle | self-check | G# minor | F# major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-G-major-I-IV-V-V-triangle | self-check | G major | D major, FAIL | G major, PASS |
| KEY9-NONTONIC-HELD-G-major-V-V-I-IV-triangle | self-check | G major | D major, FAIL | G major, PASS |
| KEY9-NONTONIC-HELD-G-minor-VII-i-VII-VI-saw | self-check | G minor | F major, FAIL | G minor, PASS |
| KEY9-NONTONIC-HELD-G-minor-VII-i-VII-VI-square | self-check | G minor | F major, FAIL | G minor, PASS |
| KEY9-NONTONIC-HELD-G-minor-VII-i-VII-VI-triangle | self-check | G minor | F major, FAIL | G minor, PASS |
| KEY9-NONTONIC-HELD-G-minor-i-VII-VI-VI-saw | self-check | G minor | D# major, FAIL | G minor, PASS |
| KEY9-NONTONIC-HELD-G-minor-i-VII-VI-VI-square | self-check | G minor | D# major, FAIL | G minor, PASS |
| KEY9-NONTONIC-HELD-G-minor-iv-VII-VII-i-saw | self-check | G minor | F major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-G-minor-iv-VII-VII-i-square | self-check | G minor | F major, FAIL | gate atonal, PASS |
| KEY9-NONTONIC-HELD-G-minor-iv-VII-VII-i-triangle | self-check | G minor | F major, FAIL | gate atonal, PASS |
| KEY9-SINGLE-reese-24-9saws-33c-rel0.3-48000 | self-check | no key | C major, FAIL | atonal, PASS |
| KEY9-SINGLE-reese-28-9saws-33c-rel0.3-48000 | self-check | no key | E major, FAIL | atonal, PASS |
| KEY9-SINGLE-reese-36-9saws-33c-rel0.3-48000 | self-check | no key | C major, FAIL | atonal, PASS |
| TEMPO9-PAD-A-major-0.75s-square-48000 | self-check | no tempo | 160.0, FAIL | not_rhythmic, PASS |
| TEMPO9-PAD-C-minor-0.6s-saw-44100 | self-check | no tempo | 99.41136921943784, FAIL | not_rhythmic, PASS |
| TEMPO9-PAD-E-minor-0.55s-saw-44100 | self-check | no tempo | 108.78883581971216, FAIL | not_rhythmic, PASS |
| TEMPO9-PAD-F-major-0.5s-square-48000 | self-check | no tempo | 119.51150090781711, FAIL | not_rhythmic, PASS |
| TEMPO9-SPARSE2-kd1h9_a-171.5-kit1-48000 | self-check | 171.5 | None, FAIL | 171.50002977431072, PASS |
