# Before and after: docs/research/ai-dsp/validation/session-2026-12-14/fresh10-run/fresh10-0.6.0/validation.json vs /tmp/d-dev3/runs/fresh10-0.7.0/validation.json

Before: `docs/research/ai-dsp/validation/session-2026-12-14/fresh10-run/fresh10-0.6.0/validation.json`  
After: `/tmp/d-dev3/runs/fresh10-0.7.0/validation.json`

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEY10-CONTROL | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY10-I | self-check | 72 | 72 | 72 | 0 | 0 |
| KEY10-NONTONIC | self-check | 216 | 173 | 216 | 43 | 0 |
| KEY10-SINGLE | self-check | 24 | 21 | 24 | 3 | 0 |
| KEY10-VAMP | self-check | 72 | 36 | 72 | 36 | 0 |
| ROOT10-CLEAN | self-check | 9 | 9 | 9 | 0 | 0 |
| ROOT10-WIDE | self-check | 60 | 58 | 60 | 2 | 0 |
| TEMPO10-DENSE | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPO10-FIVEHITS | characterisation | 8 | 0 | 0 | 8 | 8 |
| TEMPO10-FOURHITS | characterisation | 8 | 2 | 2 | 6 | 6 |
| TEMPO10-NULL | self-check | 11 | 11 | 11 | 0 | 0 |
| TEMPO10-PAD | self-check | 11 | 11 | 11 | 0 | 0 |
| TEMPO10-SPARSE2 | self-check | 20 | 17 | 17 | 3 | 3 |
| TEMPO10-SPARSE4 | self-check | 8 | 8 | 8 | 0 | 0 |
| TEMPO10-STRAIGHT | self-check | 6 | 6 | 6 | 0 | 0 |
| TEMPO10-THREEHITS | self-check | 8 | 8 | 8 | 0 | 0 |

## Records whose verdict changed (84)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| KEY10-NONTONIC-HELD-A#-minor-III-III-VII-i-saw | self-check | A# minor | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-A#-minor-III-III-VII-i-square | self-check | A# minor | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-A#-minor-III-III-VII-i-triangle | self-check | A# minor | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-A#-minor-i-iv-iv-VI-triangle | self-check | A# minor | relative pair ['F# major', 'D# minor'], FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-A-minor-III-III-VII-i-saw | self-check | A minor | G major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-A-minor-III-III-VII-i-square | self-check | A minor | G major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-A-minor-III-III-VII-i-triangle | self-check | A minor | G major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-B-minor-III-III-VII-i-saw | self-check | B minor | A major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-B-minor-III-III-VII-i-square | self-check | B minor | A major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-B-minor-III-III-VII-i-triangle | self-check | B minor | A major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-B-minor-i-iv-iv-VI-triangle | self-check | B minor | relative pair ['G major', 'E minor'], FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-C#-minor-III-III-VII-i-saw | self-check | C# minor | B major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-C#-minor-III-III-VII-i-square | self-check | C# minor | B major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-C#-minor-III-III-VII-i-triangle | self-check | C# minor | B major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-C-minor-III-III-VII-i-saw | self-check | C minor | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-C-minor-III-III-VII-i-square | self-check | C minor | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-C-minor-III-III-VII-i-triangle | self-check | C minor | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D#-minor-III-III-VII-i-saw | self-check | D# minor | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D#-minor-III-III-VII-i-square | self-check | D# minor | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D#-minor-III-III-VII-i-triangle | self-check | D# minor | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D#-minor-i-iv-iv-VI-triangle | self-check | D# minor | relative pair ['B major', 'G# minor'], FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D-minor-III-III-VII-i-saw | self-check | D minor | C major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D-minor-III-III-VII-i-square | self-check | D minor | C major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D-minor-III-III-VII-i-triangle | self-check | D minor | C major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-D-minor-i-iv-iv-VI-triangle | self-check | D minor | relative pair ['A# major', 'G minor'], FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-E-minor-III-III-VII-i-saw | self-check | E minor | D major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-E-minor-III-III-VII-i-square | self-check | E minor | D major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-E-minor-III-III-VII-i-triangle | self-check | E minor | D major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-F#-minor-III-III-VII-i-saw | self-check | F# minor | E major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-F#-minor-III-III-VII-i-square | self-check | F# minor | E major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-F#-minor-III-III-VII-i-triangle | self-check | F# minor | E major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-F-minor-III-III-VII-i-saw | self-check | F minor | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-F-minor-III-III-VII-i-square | self-check | F minor | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-F-minor-III-III-VII-i-triangle | self-check | F minor | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-F-minor-i-iv-iv-VI-triangle | self-check | F minor | relative pair ['C# major', 'A# minor'], FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G#-minor-III-III-VII-i-saw | self-check | G# minor | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G#-minor-III-III-VII-i-square | self-check | G# minor | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G#-minor-III-III-VII-i-triangle | self-check | G# minor | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G#-minor-i-iv-iv-VI-triangle | self-check | G# minor | C# minor, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G-minor-III-III-VII-i-saw | self-check | G minor | F major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G-minor-III-III-VII-i-square | self-check | G minor | F major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G-minor-III-III-VII-i-triangle | self-check | G minor | F major, FAIL | gate scale_ambiguous, PASS |
| KEY10-NONTONIC-HELD-G-minor-i-iv-iv-VI-triangle | self-check | G minor | relative pair ['D# major', 'C minor'], FAIL | gate scale_ambiguous, PASS |
| KEY10-SINGLE-detuned-chord-38-sus4 | self-check | no key | D major, FAIL | static_harmony, PASS |
| KEY10-SINGLE-detuned-chord-43-maj7 | self-check | no key | B minor, FAIL | static_harmony, PASS |
| KEY10-SINGLE-detuned-chord-49-min | self-check | no key | C# minor, FAIL | static_harmony, PASS |
| KEY10-VAMP-A#-major-I-V-I-V-saw | self-check | A# major | F major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-A#-major-I-V-I-V-square | self-check | A# major | F major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-A#-major-I-V-I-V-triangle | self-check | A# major | F major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-A-major-I-V-I-V-saw | self-check | A major | E major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-A-major-I-V-I-V-square | self-check | A major | E major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-A-major-I-V-I-V-triangle | self-check | A major | E major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-B-major-I-V-I-V-saw | self-check | B major | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-B-major-I-V-I-V-square | self-check | B major | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-B-major-I-V-I-V-triangle | self-check | B major | F# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-C#-major-I-V-I-V-saw | self-check | C# major | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-C#-major-I-V-I-V-square | self-check | C# major | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-C#-major-I-V-I-V-triangle | self-check | C# major | G# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-C-major-I-V-I-V-saw | self-check | C major | G major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-C-major-I-V-I-V-square | self-check | C major | G major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-C-major-I-V-I-V-triangle | self-check | C major | G major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-D#-major-I-V-I-V-saw | self-check | D# major | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-D#-major-I-V-I-V-square | self-check | D# major | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-D#-major-I-V-I-V-triangle | self-check | D# major | A# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-D-major-I-V-I-V-saw | self-check | D major | A major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-D-major-I-V-I-V-square | self-check | D major | A major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-D-major-I-V-I-V-triangle | self-check | D major | A major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-E-major-I-V-I-V-saw | self-check | E major | B major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-E-major-I-V-I-V-square | self-check | E major | B major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-E-major-I-V-I-V-triangle | self-check | E major | B major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-F#-major-I-V-I-V-saw | self-check | F# major | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-F#-major-I-V-I-V-square | self-check | F# major | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-F#-major-I-V-I-V-triangle | self-check | F# major | C# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-F-major-I-V-I-V-saw | self-check | F major | C major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-F-major-I-V-I-V-square | self-check | F major | C major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-F-major-I-V-I-V-triangle | self-check | F major | C major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-G#-major-I-V-I-V-saw | self-check | G# major | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-G#-major-I-V-I-V-square | self-check | G# major | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-G#-major-I-V-I-V-triangle | self-check | G# major | D# major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-G-major-I-V-I-V-saw | self-check | G major | D major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-G-major-I-V-I-V-square | self-check | G major | D major, FAIL | gate scale_ambiguous, PASS |
| KEY10-VAMP-G-major-I-V-I-V-triangle | self-check | G major | D major, FAIL | gate scale_ambiguous, PASS |
| ROOT10-WIDE-37-12saws-40c-44100 | self-check | 37 | 56, FAIL | gate series_harmonic, pitch class None, PASS |
| ROOT10-WIDE-37-12saws-40c-44100-CANDIDATES | self-check | 37 and another octave | [44, 56, 68], FAIL | [25, 37, 49], PASS |
