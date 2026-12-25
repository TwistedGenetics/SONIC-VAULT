# fresh9 run on set 0.5.0: development evidence, not an untouched validation (14 December 2026)

**What this is.** fresh9 was declared used before this run ([fresh9-verification.md](fresh9-verification.md)), and fresh10
was committed (`bc48eff`) before it, so nothing seen here can shape fresh10. This run is development evidence on a
synthetic set that real methods had partly seen (25 of its stimuli, by key/0.3.0, tempo/0.4.0 and root-note/0.3.0).
**It is not the untouched validation that D-49 asks for.** The set 0.5.0 has none. fresh10 judges the next revision.
**Synthetic results are not real-world musical accuracy** (the real reference set is D-14, owner review pending).

## Method and environment

| | |
|---|---|
| Commit | `9ca79af` (all Python code as at `bc48eff`), local clone `/tmp/d-clean`, clean before the first run |
| Commands | `python prototypes/ai-dsp/run_validation.py --matrix fresh9 --version 0.4.0+tempo0.4.2 --out .../fresh9-dev-0.4.0+tempo0.4.2`, then the same with `--version 0.5.0` |
| Environment | Linux x86-64 (cloud workspace), Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1; `OMP_NUM_THREADS=1` |
| Sets | before: key/0.4.0, tempo/0.4.2, root-note/0.4.0; after (`0.5.0`): key/0.5.0, tempo/0.5.0, root-note/0.4.0 |
| Run | Once each, 00:15–00:22 UTC. Exit 1 for both (gating FAILs, recorded, not tuned away) |
| Records | [before](fresh9-dev-0.4.0+tempo0.4.2/), [after](fresh9-dev-0.5.0/), [comparison](fresh9-dev-before-after/before-after.md) |

The second record says `working_tree_clean: false`. The only change in the clone was the first run's output directory
(untracked); no tracked file differed.

## Results (522 records; gating rows 514)

| Group (finding) | Before: PASS / n | After (0.5.0): PASS / n |
|---|---|---|
| KEY9-NONTONIC (F-D24) | 74 / 216 (142 wrong) | **216 / 216** (188 right, 28 refused, 0 wrong) |
| KEY9-I-iii (F-D25) | 35 / 72 (37 wrong) | **72 / 72** (71 right, 1 refused) |
| KEY9-CONTROL | 67 / 72 (5 wrong) | **72 / 72** (36 right, 36 relative pair) |
| KEY9-SINGLE (F-D12) | 21 / 24 (3 got a key) | **24 / 24** |
| TEMPO9-PAD (F-D8) | 5 / 9 | **9 / 9** |
| TEMPO9-SPARSE2 (F-D22) | 9 / 20 | 10 / 20 |
| TEMPO9-SPARSE4 (F-D22) | 2 / 8 | 2 / 8 |
| TEMPO9-STRAIGHT, DENSE, NULL, THREEHITS | 6/6, 6/6, 11/11, 4/4 | unchanged |
| ROOT9-WIDE incl. candidates (F-D27) | 55 / 60 | 55 / 60 (root-note is 0.4.0 in both sets) |
| ROOT9-CLEAN | 6 / 6 | 6 / 6 |
| Four and five hits (characterisation, E-116) | 8 get a tempo (162.1–162.3 and 125.0 BPM) | unchanged |

Gating totals: before 301 PASS, 213 FAIL; after 493 PASS, 21 FAIL; 0 ERROR in both. 192 verdicts changed, all from
FAIL to PASS (the comparison lists them).

## What remains, and why (diagnosed afterwards on fresh9, now development material)

- **F-D22: 16 sparse loops are not exact.** All 16 pass the rhythm gate and get a tempo. Fourteen are within 0.038 to
  0.285 BPM but **not snapped**: their loop seam correlates 0.24 to 0.66, under the 0.7 snap threshold, because the two
  bars of the loop differ. Two get another metrical level (171.5 → 150.08, ratio 7:8; 163 → 108.79, ratio 2:3) with no
  loop length within 1.5 %. The refusals that 0.4.x showed are gone; what remains is the snap stage.
- **F-D27: 5 wide Reese basses get no octave candidates:** MIDI 40 and 45 with 11 saws ±36 cents (refused as `atonal`),
  and MIDI 45 low-passed at 350 Hz with 7, 9 and 11 saws (refused as `not_single_pitch`); and root-note/0.4.0 gives candidates only when it measures a pitch. No root-note
  revision exists yet.

## What this says about the findings (development evidence only)

| Finding | On fresh9 (development) | Status |
|---|---|---|
| F-D12 single notes get a key | 0 of 24 with 0.5.0 (3 with 0.4.0) | Fixed on this material; needs fresh10 with the next revision |
| F-D24 keys outside the pair | 0 of 216 wrong (142 with 0.4.0) | Fixed on this material; fresh9 has no two-chord vamps (fresh8's remaining case); fresh10 has them |
| F-D25 a wrong relative pair | 0 of 72 wrong (37) | Fixed on this material |
| F-D8 pads get a tempo | 0 of 9 (4 with 0.4.2) | Fixed on this material |
| F-D22 sparse loops | 16 of 28 not exact (17 with 0.4.2) | **Open:** the snap stage (seam correlation) for loops whose bars differ |
| F-D27 no octave candidates for refused wide Reese | 5 of 30 | **Open:** no root-note revision |

None of these is a real-world accuracy figure, and none is an untouched validation of set 0.5.0.
