# First look at nine real breaks (anonymous)

1 January 2027. Nine one-bar breaks from one commercial source, supplied by the owner for private tests. **Examples only, not the formal set** of the real-break protocol: one source, one bar each, edited by their makers in a way that is not known, and nobody here has listened. Sounds, names, marks and slice files stay private.

The makers supplied a slice list for each break. It is independent of the app and of our marks, but it is a choice of useful slices, not a list of every audible hit.

| Compared with the makers' 91 slices, within 20 ms, one to one | Found | More than theirs |
|---|---|---|
| Our first marks, made from pictures before the lists were here (104) | 91 of 91; median distance 0.14 ms, 87 within 5 ms | 13 |
| The app's hit finder `tg.onset.flux/1`, sensitivity 50 %, code `3e6890be` (128) | **90 of 91**; median distance 0.5 ms, 86 within 5 ms, 87 within 10 ms | **38**, of which 11 are also in our marks |

- Sensitivity 30 % and 70 % find the same 90, with 30 and 43 more than theirs.
- The one that was missed has a hit of the app 22 ms before it.
- **The weak side is too many slices, not missing ones:** 27 of the app's 128 are in neither list. In one break three of them are slow swells of the cymbals.
- **The makers' MIDI files** agree with their slice lists within 0.5 ms and are laid out as Break Out writes them: slice 1 on MIDI 36, one key up for each slice, no gaps between notes, 4/4. This is the same convention, not a test of Break Out.
- **Tempo from one bar's length** gives the makers' tempo within 0.03 BPM for all nine.
- No method, setting or limit was changed after seeing this. A better hit finder is a new method version, judged on other breaks than these.
- REX2: only the slice lists of these files were read for this comparison. Support in the app still waits for the licence check.
