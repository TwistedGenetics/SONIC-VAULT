# Set 0.6.0 (tempo/0.6.0-proto, root-note/0.5.0-proto): development record (14 December 2026)

Development material only: the original, fresh and dnb matrices, fresh3 to fresh9 (fresh9 since it was declared used),
and generated sets with seeds 65000-69199. **fresh10 was not touched**: it was committed before this revision (`bc48eff`)
and judges it once, after the freeze. Synthetic material; nothing here is real-world accuracy.

Set `0.6.0` = key/0.5.0-proto (unchanged), tempo/0.6.0-proto, root-note/0.5.0-proto, octave-check/0.2.0-proto.

## tempo/0.6.0-proto: the phrase-level seam test (F-D22)

**Cause (fresh9, development since 14 December).** Fourteen 2- and 4-bar loops whose two bars differ got a tempo within
0.038-0.285 BPM but were not snapped. The snap compares the loop seam with the bar line one bar earlier (correlation
>= 0.7). When the two bars differ, those two windows differ too (0.24-0.66).

**Study** ([scripts](revision-0.6.0-development/scripts/), [features](revision-0.6.0-development/snapfeat.jsonl),
[variants](revision-0.6.0-development/variants.txt)):
- **4-bar loops:** the seam compared with the boundary one phrase (two bars) earlier is 0.98-1.00 on fresh9's six.
- **2-bar loops:** a loop that is exactly one phrase has no earlier phrase boundary.
- **Onset times** carry a constant detection bias of about -17 ms, so grid tests need the best phase.
- **A stress null:** 200 excerpts cut from 8-bar loops of every development pattern family, at the downbeat or
  anywhere, 8 or 16 beats long within ±0.05 to ±1.5 % (seeds 67100-67299). A snap there reports a wrong tempo as exact.

**First draft, rejected.** Phrase seam >= 0.7, plus a grid rule for one-phrase loops (>= 6 hits, alignment >= 0.95, the
measured tempo within 0.2 % of the loop tempo).
- Development matrices: +3 fresh4, +2 fresh5, +14 fresh9, no regressions.
- On the null: wrong exact tempos **63 -> 79 of 200**, so it added 16. The draft was rejected for that.

**Variants on the null and the loop set** (snap-stage model, `variants.txt`):

| Variant | Wrong exact (200) | Added | Loops exact (120) | fresh9 loops (28) |
|---|---|---|---|---|
| 0.5.0 | 50 | — | 101 | 9 |
| draft (0.7 + grid 0.2 %) | 67 | 17 | 115 | 25 |
| phrase seam 0.95 | 52 | 2 | 108 | 15 |
| **phrase seam 0.98, no grid (chosen)** | **50** | **0** | **104** | **15** |
| phrase seam 0.98 + grid at 0.05 % | 50 | 0 | 105 | 18 |

The snap-stage model gives 50 for 0.5.0. The full pipeline gives 63, because the loop-length rule also snaps.
- **Why 0.98:** excerpts with a wrong loop tempo reach a phrase seam of 0.971 at most. Loops whose phrase repeats reach
  0.98 or more.
- **Why no grid rule:** at 0.05 % it adds nothing on this null, but one null case sits at 0.065 %, so the margin is too
  thin. The measured tempo of a 2-bar loop is only good to about 0.17 % (fresh9), the size of the errors the rule must
  reject. One-phrase loops therefore stay as in 0.5.0, and **F-D22 stays open for them**.

## root-note/0.5.0-proto: octave candidates when refused (F-D27)

**Cause.** Wide Reese basses (11 saws ±36 cents; low-passed 7 to 11 saws) are refused as `atonal` (no voiced run) or
`not_single_pitch` (the detuning reads as inharmonic), and 0.4.0 gives candidates only with a measured pitch.

**Rule.** On those two gates only, the candidates of 0.4.0 are given around the centre of the detuned cluster at the
lowest strong partial, when the material is one detuned harmonic series: explained energy within 60 cents of the
centre's harmonics at least 0.95, and spectral flatness below 0.05. The gate stays and no root is reported.

**Separation** (development signals):
- Wide Reese: explained 0.997 or more; each centre lands on its note (39.99, 44.99, 49.99, 27.99, 55.00).
- Chords, detuned chords and dyads: 0.874 at most.
- White noise: flatness 0.56.

## Development matrices, set 0.5.0 -> 0.6.0 (final rule)

[Tables](revision-0.6.0-development/before-after/). Run on 14 December 2026 at `6bfebda` plus the revision (working tree,
as development records are); Linux x86-64, Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1.

| Matrix | Gating PASS / FAIL, 0.5.0 -> 0.6.0 | Verdicts changed |
|---|---|---|
| original | 1,748 / 1 -> 1,748 / 1 | 0 |
| fresh | 1,781 / 8 -> 1,781 / 8 | 0 |
| dnb | 705 / 5 -> 705 / 5 | 0 |
| fresh3 | 498 / 1 -> 498 / 1 | 0 |
| fresh4 | 104 / 15 -> 104 / 15 | 0 |
| fresh5 | 83 / 9 -> 83 / 9 | 0 |
| fresh6 | 80 / 0 -> 80 / 0 | 0 |
| fresh7 | 878 / 1 -> 879 / 0 | 1, FAIL -> PASS (ROOT7-REESE-40-9saws-28c candidates) |
| fresh8 | 462 / 27 -> 462 / 27 | 0 |
| fresh9 | 493 / 21 -> 504 / 10 | 11, FAIL -> PASS: six 4-bar loops whose bars differ now snapped exactly (phrase seam); five wide Reese with candidates |

No verdict moved from PASS to FAIL anywhere. On the stress null (full pipeline, [log](revision-0.6.0-development/snapnull-final.log)):
wrong exact tempos 63 -> 63 of 200; loops exact 106 -> 107 of 120, none wrong.

## Findings after the revision

- **F-D22:** fixed for loops of two phrases or more on development evidence. **Open** for loops that are exactly one
  phrase (fresh9: 8 of 20 two-bar loops), and for two loops at another metrical level (7:8 and 2:3).
- **F-D27:** fixed on development evidence (fresh9 5/5, fresh7 1/1).
- **F-D28 (new, open, medium):** the bar-level seam test of every version since 0.1.0 snaps excerpts whose length is
  within about 0.3 % of a whole number of beats to a wrong exact tempo: 63 of the 200 stress excerpts. Development
  matrices rarely contain such excerpts. 0.6.0 adds none and fixes none. Next: a seam test that measures the length
  error, not only the seam's shape.
