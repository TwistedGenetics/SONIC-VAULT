# Set 0.7.0 (key/0.6.0-proto, tempo/0.7.0-proto, root-note/0.6.0-proto): development record (14 December 2026)

Development material only: the original, fresh and dnb matrices, fresh3 to fresh10 (fresh10 since its single run on set
0.6.0), the stress null and loop set of the previous revision (seeds 67100-67299 and 67500+), and generated draws with
seeds 71000+ and 72000+. **fresh11 was not touched.** It was committed at `4f54120`, before any method change of this
revision. `run()` refuses it on every set that existed then (`FRESH11_NOT_FOR`), and its structure test uses stubs only.
Synthetic material throughout: nothing here is real-world accuracy.

Set `0.7.0` = key/0.6.0-proto, tempo/0.7.0-proto, root-note/0.6.0-proto, octave-check/0.2.0-proto.

Environment of every run below: Linux x86-64 cloud workspace, Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1. Studies and
matrix runs went through the shared slot (`svrun.sh`). The working tree was at `4f54120` plus this revision, as
development records are.

## key/0.6.0-proto (F-D24, F-D12)

**Cause.**
- fresh10's III-III-VII-i and I-V-I-V loops (36 of 36 each) and other loops that use five or six pitch classes fit the
  scales of two relative pairs.
- key/0.5.0's scale fit kept the pair with the least chroma share outside its scale. Between two pairs that both hold
  every chord tone, that share is decided by harmonics and leakage. Example, C minor III-III-VII-i: 0.0157 for G minor,
  0.0257 for C minor.
- Three of fresh10's four detuned chords got a key. Beating moved their chroma past the static-harmony distance.

**Rules.**
- **Scale ambiguity.** A pitch class is *used* when, in at least one loud full 0.5 s segment, it reaches 0.2 of that
  segment's strongest pitch class. When the used pitch classes lie in the scales of two or more relative pairs, the gate
  is `scale_ambiguous`: no key, and the pairs go into `scale_pairs`.
- **One chord.** The harmony is also static when every used pitch class stays, in every loud full segment, at 0.2 or
  more of its own largest share.

**Evidence** (study4: 2,514 key records of the development matrices, computed with key/0.5.0, whose decisions 0.6.0
keeps outside its two gates; offline evaluation `scripts/eval4.py`; outcome per record in `study4-summary.jsonl`).
- The offline evaluation reproduces the matrix runs: 2,513 of 2,514 records agree with the first run's records. The
  one that does not is a characterisation count, not a key.
- **Separation is not clean.**
  - Loops that use five or six pitch classes: the strongest presence outside the second pair is 0.02 to 0.15.
  - Seven-note progressions: 0.14 to 0.94. They overlap when a chord third or fifth is weak because it lies on a
    stronger bass note's harmonic (the chroma weights such a peak 1/h).
- **Thresholds for the used level** (fresh10 loops still wrong):

  | Used level | fresh10 loops still wrong | Right keys lost | Wrong keys removed |
  |---|---|---|---|
  | 0.12 | 16 | 112 | 151 |
  | 0.16 | 1 | 166 | 190 |
  | **0.2 (chosen)** | **0** | **216** | **210** |

  The method's policy is "no key rather than a wrong key", so 0.2 was chosen.
- **The cost.**
  - 216 right keys become refusals, most of them loops that use five or six pitch classes.
  - Two exact-key records of the fresh matrix move from PASS to FAIL: `KEYF-PROG-G#-major-square-44100` and
    `KEYF-PROG-G-major-saw-48000`, I-IV-V-I with seeded voice levels whose dominant third and fifth are weak.
  - No key is reported where 0.5.0 reported none.
- **First one-chord draft, rejected.** Only the tones reaching 0.5 were held, to an absolute 0.2. That called the 24
  scale melodies over a drone of the original matrix, and 2 of the fresh matrix, one chord: their melody notes stay
  below 0.5 of the drone. The relative rule keeps them (offline evaluation; the final runs below).
- **Detuned chords.** The final rule refuses fresh10's maj7, min and sus4 chords, and every other single note and chord
  record stays refused.

## root-note/0.6.0-proto (F-D29)

**Cause.** fresh10 `ROOT10-WIDE-37-12saws-40c-44100` read MIDI 56 with gate ok. Its only voiced run was 0.06 s of the
release, where the third harmonic dominates. The settled run's audio alone cannot show it: there, the centre of the
detuned cluster is the third harmonic itself, at a ratio of 0.99. The first attempt used that audio and did not fire.

**Rule.** The whole analysed sound (the first 4 s, as on the `atonal` gate) is checked.
- **Condition.** It is one detuned harmonic series (0.5.0's test: explained ≥ 0.95 within 60 cents, flatness < 0.05).
  The measured pitch is within 50 cents of h times the series centre (h = 2 to 5) and explains at least 0.2 less.
- **Result.** The candidates become the centre's.
  - h = 3 or 5: gate `series_harmonic`, no root and no pitch class.
  - h = 2 or 4: gate `octave_ambiguous` (the pitch class stands).
- **Evidence.**
  - The failing case: ratio 2.98, explained 0.218 against 0.999.
  - fresh10's other wide Reese records keep their verdicts (first run below). Spot checks of wide Reese basses read
    correctly, clean tones and an 808 drop: unchanged.
  - Two wide Reese basses that 0.5.0 gave as `octave_ambiguous` with the right pitch class keep it.

## tempo/0.7.0-proto (F-D28, partly)

**Rejected: a grid-regression check** (study2; script `scripts/study2.py`). A least-squares fit of the hits'
sub-frame times to the 16th-note grid of the snapped tempo did not separate:
- loops: exact snaps deviate up to 0.27 % (99th percentile) and 0.67 % at most;
- the null's wrong snaps: mostly under 0.5 %, even for excerpts cut 0.8 % long.

The nearest-step assignment absorbs a drift of up to half a step, which biases the fit towards the assumed tempo.

**Chosen: the grid phase of the hits** (study3, `study3.jsonl`).
- **Principle.** A file trimmed as a loop starts on its grid, so its hits lie on the 16th-note grid of the loop tempo
  counted from the file's start. An excerpt cut at an arbitrary point does not.
- **Measure.** The circular mean of the hits' sub-frame times after the first 30 ms, modulo the step 15 / b.
- **Evidence.**
  - Over 700 exact snaps of every development tempo section and the loop set, the phase lies between −26.3 and −1.6 ms
    (median −15.3). The widest are swung breaks (0.2 swing) and sparse 2-bar loops with 6 hits.
  - The null's wrong snaps: excerpts cut at a random point spread over the whole step; those cut at a beat lie within
    10 ms.
- **Thresholds.** Reference −15 ms (the onset envelope's latency), tolerance 20 ms. That leaves 6.6 ms beyond the latest
  exact snap and 8.7 ms beyond the earliest.
- **Stress null** (full pipeline, `snapnull3.log`, the draws of the previous revision):

  | Measure | tempo/0.6.0 | tempo/0.7.0 |
  |---|---|---|
  | Wrong exact tempos (of 200) | 63 | **39** (24 vetoed) |
  | Loops exact (of 120) | 107 | 107 (none wrong) |

  No snap is added: the check only ever removes one.
- **Still open.**
  - **F-D28:** excerpts that start on the grid and are cut a little long or short (39 of 200).
  - **F-D22:** loops that are exactly one phrase. Their tempo cannot be told from such an excerpt's by the hits'
    timing; the regression above shows the precision is not there.

## Development matrices, set 0.6.0 → 0.7.0

### First run: every matrix, with the first one-chord draft

Tables are in `before-after-first-run/`. Tempo and root-note were final in this run.

| Matrix | Gating PASS / FAIL, 0.6.0 → first run | Verdicts changed |
|---|---|---|
| original | 1,748 / 1 → 1,724 / 25 | 24 PASS → FAIL, the scale melodies (one-chord draft; fixed below) |
| fresh | 1,781 / 8 → 1,777 / 12 | 4 PASS → FAIL: 2 scale melodies (fixed below), 2 KEYF-PROG (kept; see the cost above) |
| dnb | 705 / 5 → 705 / 5 | 0 |
| fresh3 | 498 / 1 → 498 / 1 | 0 |
| fresh4 | 104 / 15 → 104 / 15 | 0 |
| fresh5 | 83 / 9 → 83 / 9 | 0 |
| fresh6 | 80 / 0 → 80 / 0 | 0 |
| fresh7 | 879 / 0 → 879 / 0 | 0 |
| fresh8 | 462 / 27 → 488 / 1 | 26 FAIL → PASS: the i-VII-i-VII vamps (F-D24), now `scale_ambiguous` |
| fresh9 | 504 / 10 → 504 / 10 | 0 |
| fresh10 | 508 / 87 → 592 / 3 | 84 FAIL → PASS: 79 F-D24 loops, 3 F-D12 chords, F-D29 and its candidates |

- The remaining failures are the one-phrase sparse loops of F-D22 (fresh8 1, fresh9 10, fresh10 3) and earlier ones.
- **Stress null and loop set:** as in the table above.
- **Unit tests:** 106 run, OK (1 skipped).

### Final key rule

- **Offline, fresh3 to fresh10:** the final one-chord rule differs from the draft in exactly one record.
  `KEY8-VII-HEAVY-C#-i-VII-i-VII-square` goes from `scale_ambiguous` to `static_harmony`: a refusal either way, same
  verdict. fresh3 to fresh10 were therefore not run again.
- **Final run** of the original, fresh and dnb matrices with the final code (`e2fd3c5`; svrun "d-dev4-1", 12:55:09-12:58:59
  UTC; tables in `before-after-final/`):

  | Matrix | Gating PASS / FAIL, 0.6.0 → 0.7.0 | Verdicts changed |
  |---|---|---|
  | original | 1,748 / 1 → 1,748 / 1 | 0 (the scale melodies keep their keys) |
  | fresh | 1,781 / 8 → 1,779 / 10 | 2 PASS → FAIL, the two KEYF-PROG refusals predicted by the offline evaluation |
  | dnb | 705 / 5 → 705 / 5 | 0 |

  This run was made after the freeze (`dfc30d8`) and the fresh11 run, as a confirmation. The shared queue held it for
  1 h 53 min; it changed nothing that the offline evaluation had not predicted.

## Findings after the revision (development evidence only; fresh11 judges)

| Finding | Status | Detail |
|---|---|---|
| **F-D24** | Fixed on development evidence, by refusal | fresh10 79/79, fresh8 26/26; coverage cost recorded above |
| **F-D12** | Fixed on development evidence | fresh10's three detuned chords |
| **F-D29** | Fixed on development evidence | |
| **F-D28** | Partly fixed | 63 → 39 wrong exact tempos on the null; excerpts that start on the grid remain |
| **F-D22** | Open for one-phrase loops | |
