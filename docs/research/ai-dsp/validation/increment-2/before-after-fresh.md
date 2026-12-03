# Before and after, fresh matrix: methods 0.1.0-proto versus 0.2.0-proto

Runs at `8ff2648` (clean tree), Linux sandbox. Before: `fresh-0.1.0`; after: `fresh-0.2.0`. Regenerate with
`python prototypes/ai-dsp/run_validation.py --version 0.1.0 --matrix fresh --out A`, the same with `--version 0.2.0 --out B`,
then `--compare A/validation.json B/validation.json`. Synthetic material only.

| Group | Role | Records | PASS before | PASS after | FAIL before | FAIL after |
|---|---|---|---|---|---|---|
| KEYF-GATE | self-check | 14 | 14 | 14 | 0 | 0 |
| KEYF-PROG | self-check | 72 | 72 | 72 | 0 | 0 |
| KEYF-SCALE | self-check | 24 | 24 | 24 | 0 | 0 |
| OCTF-INJ | self-check | 240 | 240 | 240 | 0 | 0 |
| OCTF-WEAK | self-check | 9 | 0 | 9 | 9 | 0 |
| ROOTF-CENTS | self-check | 560 | 529 | 559 | 31 | 1 |
| ROOTF-DYAD5 | self-check | 18 | 0 | 12 | 18 | 6 |
| ROOTF-MISSINGFUND | self-check | 12 | 12 | 12 | 0 | 0 |
| ROOTF-OCTAVEDOUBLE | self-check | 3 | 3 | 3 | 0 | 0 |
| ROOTF-SWEEP | self-check | 560 | 544 | 559 | 16 | 1 |
| ROOTF-WEAKFUND | self-check | 60 | 40 | 60 | 20 | 0 |
| TEMPOF-EXCERPT | self-check | 48 | 47 | 47 | 1 | 1 |
| TEMPOF-GATE | self-check | 5 | 5 | 5 | 0 | 0 |
| TEMPOF-GATE | characterisation | 4 | 3 | 3 | 1 | 1 |
| TEMPOF-LOOP | self-check | 112 | 112 | 112 | 0 | 0 |
| TEMPOF-SWING | self-check | 48 | 45 | 48 | 3 | 0 |

## Records whose verdict changed (89)

| ID | Role | Expected | Before (measured, verdict) | After (measured, verdict) |
|---|---|---|---|---|
| OCTF-WEAK-36.71--15dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-36.71--20dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-36.71--25dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-49--15dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-49--20dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-49--25dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-73.42--15dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-73.42--20dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| OCTF-WEAK-73.42--25dB | self-check | weak_fundamental | consistent, FAIL | weak_fundamental, PASS |
| ROOTF-CENTS-dist-21-48000 | self-check | 24.13 | None, FAIL | 24.135392228892982, PASS |
| ROOTF-CENTS-dist-22-48000 | self-check | -19.24 | None, FAIL | -19.245169383403038, PASS |
| ROOTF-CENTS-fm-21-44100 | self-check | -21.57 | None, FAIL | -21.571758697591292, PASS |
| ROOTF-CENTS-fm-22-44100 | self-check | 16.37 | None, FAIL | 16.365097257106953, PASS |
| ROOTF-CENTS-reese-21-44100 | self-check | -34.11 | None, FAIL | -33.557147377383956, PASS |
| ROOTF-CENTS-reese-23-44100 | self-check | -29.27 | -23.57774635040215, FAIL | -29.30914500167674, PASS |
| ROOTF-CENTS-reese-24-44100 | self-check | -7.29 | -0.9874857708780382, FAIL | -6.83922767894245, PASS |
| ROOTF-CENTS-reese-25-44100 | self-check | -12.04 | -5.4996924547978665, FAIL | -11.23842684644245, PASS |
| ROOTF-CENTS-reese-26-44100 | self-check | -0.27 | 6.372972408812672, FAIL | -0.2747788371706861, PASS |
| ROOTF-CENTS-reese-27-44100 | self-check | -13.02 | -6.796963143082024, FAIL | -12.87087179677684, PASS |
| ROOTF-CENTS-reese-28-44100 | self-check | 20.23 | 25.95411202180813, FAIL | 20.290484959344468, PASS |
| ROOTF-CENTS-reese-29-44100 | self-check | -27.29 | -21.352451329076416, FAIL | -27.233742159481977, PASS |
| ROOTF-CENTS-reese-30-44100 | self-check | 27.22 | 33.041051317641745, FAIL | 27.38512483460056, PASS |
| ROOTF-CENTS-reese-31-44100 | self-check | 19.1 | 25.4146103101192, FAIL | 18.75324550677675, PASS |
| ROOTF-CENTS-reese-32-44100 | self-check | -14.98 | -9.495384577213883, FAIL | -14.932585226360828, PASS |
| ROOTF-CENTS-reese-33-44100 | self-check | -3.69 | 2.2648379718624767, FAIL | -3.594184844868664, PASS |
| ROOTF-CENTS-reese-35-44100 | self-check | -17.45 | -11.640895656368855, FAIL | -17.37374896677295, PASS |
| ROOTF-CENTS-reese-87-44100 | self-check | 34.64 | 41.427007975454444, FAIL | 34.70547518045919, PASS |
| ROOTF-CENTS-saw-21-44100 | self-check | 30.93 | None, FAIL | 30.934380225760094, PASS |
| ROOTF-CENTS-saw-21-48000 | self-check | 29.8 | None, FAIL | 29.800156858088656, PASS |
| ROOTF-CENTS-saw-22-44100 | self-check | 6.7 | None, FAIL | 6.700253312066451, PASS |
| ROOTF-CENTS-saw-22-48000 | self-check | 16.59 | None, FAIL | 16.5860739156642, PASS |
| ROOTF-CENTS-saw-88-44100 | self-check | 32.8 | 39.05222526386325, FAIL | 32.801011178159456, PASS |
| ROOTF-CENTS-sine-21-48000 | self-check | 9.95 | None, FAIL | 9.951309802726627, PASS |
| ROOTF-CENTS-sine-22-48000 | self-check | -9.74 | None, FAIL | -9.737040403557273, PASS |
| ROOTF-CENTS-square-21-44100 | self-check | -8.35 | None, FAIL | -8.347696358110568, PASS |
| ROOTF-CENTS-square-22-44100 | self-check | 28.96 | None, FAIL | 28.96553542455962, PASS |
| ROOTF-CENTS-square-86-44100 | self-check | 34.03 | 39.06288247060559, FAIL | 34.02815965925754, PASS |
| ROOTF-CENTS-triangle-21-44100 | self-check | -3.31 | None, FAIL | -3.314396172505951, PASS |
| ROOTF-CENTS-triangle-22-44100 | self-check | -13.77 | None, FAIL | -13.778488103780973, PASS |
| ROOTF-DYAD5-36-saw | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-36-square | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-40-saw | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-40-square | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-43-saw | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-43-square | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-45-saw | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-45-square | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-48-saw | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-48-square | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-52-saw | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-DYAD5-52-square | self-check | not_single_pitch | ok, FAIL | not_single_pitch, PASS |
| ROOTF-SWEEP-dist-21-48000 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-dist-22-48000 | self-check | 22 | None, FAIL | 22, PASS |
| ROOTF-SWEEP-fm-21-44100 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-fm-22-44100 | self-check | 22 | None, FAIL | 22, PASS |
| ROOTF-SWEEP-reese-21-44100 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-saw-21-44100 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-saw-21-48000 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-saw-22-44100 | self-check | 22 | None, FAIL | 22, PASS |
| ROOTF-SWEEP-saw-22-48000 | self-check | 22 | None, FAIL | 22, PASS |
| ROOTF-SWEEP-sine-21-48000 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-sine-22-48000 | self-check | 22 | None, FAIL | 22, PASS |
| ROOTF-SWEEP-square-21-44100 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-square-22-44100 | self-check | 22 | None, FAIL | 22, PASS |
| ROOTF-SWEEP-triangle-21-44100 | self-check | 21 | None, FAIL | 21, PASS |
| ROOTF-SWEEP-triangle-22-44100 | self-check | 22 | None, FAIL | 22, PASS |
| ROOTF-WEAKFUND-36.71--16dB-1h | self-check | 26 or octave_ambiguous with pc 2 | 38 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-36.71--20dB-1h | self-check | 26 or octave_ambiguous with pc 2 | 38 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-36.71--24dB-1h | self-check | 26 or octave_ambiguous with pc 2 | 38 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-36.71--28dB-1h | self-check | 26 or octave_ambiguous with pc 2 | 38 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-41.2--16dB-1h | self-check | 28 or octave_ambiguous with pc 4 | 40 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-41.2--20dB-1h | self-check | 28 or octave_ambiguous with pc 4 | 40 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-41.2--24dB-1h | self-check | 28 or octave_ambiguous with pc 4 | 40 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-41.2--28dB-1h | self-check | 28 or octave_ambiguous with pc 4 | 40 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-49--16dB-1h | self-check | 31 or octave_ambiguous with pc 7 | 43 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-49--20dB-1h | self-check | 31 or octave_ambiguous with pc 7 | 43 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-49--24dB-1h | self-check | 31 or octave_ambiguous with pc 7 | 43 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-49--28dB-1h | self-check | 31 or octave_ambiguous with pc 7 | 43 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-55--16dB-1h | self-check | 33 or octave_ambiguous with pc 9 | 45 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-55--20dB-1h | self-check | 33 or octave_ambiguous with pc 9 | 45 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-55--24dB-1h | self-check | 33 or octave_ambiguous with pc 9 | 45 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-55--28dB-1h | self-check | 33 or octave_ambiguous with pc 9 | 45 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-61.74--16dB-1h | self-check | 35 or octave_ambiguous with pc 11 | 47 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-61.74--20dB-1h | self-check | 35 or octave_ambiguous with pc 11 | 47 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-61.74--24dB-1h | self-check | 35 or octave_ambiguous with pc 11 | 47 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| ROOTF-WEAKFUND-61.74--28dB-1h | self-check | 35 or octave_ambiguous with pc 11 | 47 (gate ok, octave consistent), FAIL | None (gate octave_ambiguous, octave weak_fundamental), PASS |
| TEMPOF-SWING-140-break-0.1-4ms | self-check | 140 | None, FAIL | 140.0, PASS |
| TEMPOF-SWING-165-break-0.1-4ms | self-check | 165 | None, FAIL | 165.036946413396, PASS |
| TEMPOF-SWING-174-break-0.15-4ms | self-check | 174 | None, FAIL | 174.00024659898895, PASS |
