# Stream D prototype validation (first increment)

**Status: prototype validation on synthetic material.**
- **No accuracy claim.** Every number below comes from material that this repository generates, with the ground truth taken from the generator's parameters. These results do not predict accuracy on real sample libraries.
- **Real-library evaluation** needs the owner's D-14 reference set and the engineering authority's acceptance criteria (D-16).
- **The generated reports** are the record: [validation/validation.md](validation/validation.md) and `validation/validation.json`, one record per line. This page summarises them.

## What was run

| Item | Value |
|---|---|
| Full run | `python prototypes/ai-dsp/run_validation.py --out docs/research/ai-dsp/validation`: exit status **1** (5 self-check FAILs, 0 ERROR) |
| Quick run | `python prototypes/ai-dsp/run_validation.py --quick --out docs/research/ai-dsp/validation/quick`: exit status **1** (2 self-check FAILs, 0 ERROR). Its report says "working tree clean: False" only because the full run's output files already existed, uncommitted, when it ran |
| Unit tests | `python -m unittest discover -s prototypes/ai-dsp -p 'test_*.py'`: **38 tests, OK** (46 s; peak resident memory of the test process 245 MiB) |
| Code commit | `18bc853` (the reports record the full hash) |
| Environment | Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1, scikit-learn 1.9.1; Linux x86-64 sandbox (2 shared cores). Not the reference Mac |
| DSP-Lab | Documents at `beaf816`, read only, followed for the report schema and rules |

**C++ contract C2 tests**, run separately (ctest, not part of these reports):
- `tools/dev/locked-build.sh ctest --test-dir build/local -R "C2|reference provider"`: 5 of 5 passed (71 assertions);
- the same tests built with ASan and UBSan (`build/asan`, `-DSV_SANITIZE=ON`): passed.

## Rules followed (DSP-Lab compatibility)

- **Independent references.** Expected values are generator parameters: a tone's frequency, a loop's tempo, a progression's key, a class label. A method under test is never its own reference.
  - The note mathematics is checked against textbook constants (A4 = 440 Hz = MIDI 69, C4 = 261.6256 Hz, A0 = 27.5 Hz).
  - The calibration code is checked against analytic cases: ECE of perfect and always-wrong predictors, and recovery of a known temperature.
- **Verdicts.** Every record is PASS, FAIL, SKIP or ERROR with a reason.
  - A missing or non-finite measurement is ERROR, never PASS.
  - A method that refuses to answer when an answer exists (a gate) is FAIL with the gate as the reason.
  - A crash in a section becomes an ERROR record.
  - JSON never contains NaN or Infinity.
- **Injected defects.** The harness is shown to discriminate:
  - a 48 kHz loop declared as 44.1 kHz must FAIL (it does);
  - f0 values deliberately an octave high or low must be flagged (270 of 270 were).
- **Development and validation material are separate.** Thresholds were chosen on development material: seeds 10–60, the 22.05 kHz saw and triangle key set, 0.75 s chords. The validation matrix uses other seeds, timbres (square, 16-harmonic saw), chord lengths (0.6 s) and sample rates (44.1 and 48 kHz). No method was changed after the validation runs: the failures below are recorded, not tuned away.
- **Roles.** Self-checks (provisional prototype requirements) gate the exit status. Characterisation rows are reported and never gate. Neither is a product acceptance criterion.

## Results (full run)

| Method | Self-checks | Result |
|---|---|---|
| `key/0.1.0-proto` | 134 | **133 PASS, 1 FAIL**. Progressions and scales 71/72 correct, MIREX mean 0.993; all 24 detuned cases correct; tuning estimate within ±5 cents in 24/24; no key for any of 14 negatives (noise, drum loops, single triads, single notes, a Reese, silence) |
| `tempo/0.1.0-proto` | 206 | **206 PASS**. 128/128 trimmed loops (2 and 4 bars, 8 tempi from 90 to 175, 4 patterns, 44.1 and 48 kHz) snapped, worst error 0.00052 BPM; 16/16 swung and jittered loops within 4 %; 24/24 random excerpts within 4 % and none snapped; 8/8 out-of-range tempi correct under Accuracy 2; 5/5 gates; the wrong-rate defect detected |
| `root-note/0.1.0-proto` (with `pitch-track`, `polyphony`) | 1,126 | **1,122 PASS, 4 FAIL**. Root note 549/549 over MIDI 24–84 (six timbres at 44.1 kHz, three at 48 kHz, random offsets up to ±35 cents); cents within ±5 in 545/549; SV-R04 corpus 16/16; octave-stacked tones 12/12 `octave_ambiguous` with the right pitch class |
| `octave-check/0.1.0-proto` | 280 | **280 PASS**. Injected errors 270/270 (90 consistent, 90 suspect_high, 90 suspect_low; nine timbres including missing fundamental and strong 2nd harmonic); written-note decision table 10/10 |
| `classifier/0.1.0-proto` | 3 | **3 PASS** (finite features, no family leakage between splits, valid probabilities). Metrics are characterisation only (below) |

## SV-R04 corpus

The Phase 1 pitch characterisation was regenerated independently in Python.

| Case | Phase 1 `pitch/1.0` (SV-R04) | `root-note/0.1.0-proto` |
|---|---|---|
| Detuned Reese, 46.25 Hz | no pitch (stability gate) | MIDI 30 (F#0 in C3 = 60 naming) |
| Detuned Reese, 55 and 73.42 Hz | correct | correct |
| FM bass, 55 Hz; sub 41.2 Hz (0.3 s); missing fundamental 110 Hz; tanh(4·saw) 55 Hz; supersaw 110 Hz | correct | correct |
| 808 drop 150 Hz → G1 | no pitch (atonal gate) | MIDI 31, settled pitch; glide reported |
| Vibrato 220 Hz ±30 cents | correct (−13 cents) | correct |
| Chord C–E–G | **false tonal**: 65.5 Hz, confidence 0.99 | `not_single_pitch` (`chord_suspected`: the lowest strong harmonic of 65.4 Hz is the 4th) |
| Short sine, 60 ms | no pitch | `too_short` |
| Snare, closed hat, white noise | not tonal | no root |

## Failures and findings

| ID | Where | What | Cause (diagnosed) | Proposed next step |
|---|---|---|---|---|
| **F-D1** | `KEY-PROG-C-major-square-44100` (full and quick) | C major I–IV–V–I with square waves read as **G major**, margin 0.022 | Harmonic weighting counts a peak at the h-th harmonic of a stronger lower peak as 1/h. Here it also attenuates real octave doublings of the bass (C4 over a C2 bass counts as harmonic 4). Without weighting this case is right, but the harmonic-minor scale over a saw drone becomes a tie (development material) | Evaluate an octave-exempt weighting (h = 2, 4, 8 not attenuated) and bass-weighted tonic evidence on **fresh** seeds; a new method version |
| **F-D2** | `TEMPO-SWING-174-break-0.1` (quick run only) | A 4-bar break at 174 BPM with swing 0.1 and 3 ms jitter was refused as `not_rhythmic` | The rhythm gate tests the salience at the chosen level only (0.196 against 0.2) while the half-tempo level had 0.277 | Gate on the best salience over {T/2, T, 2T}; the metrical choice stays separate |
| **F-D3** | `ROOT-CENTS-{saw,reese}-84-{44100,48000}` | Cents error 5.1–5.6 at MIDI 84 (1,047 Hz) against a ±5 cent self-check; the root note itself is correct | YIN lag interpolation at the 22.05 kHz analysis rate (lag about 21 samples) biases sharp by about 5 cents | Refine f0 from the high-resolution harmonic peaks already computed, or analyse high f0 at the input rate |
| F-D4 | characterisation | A 41.2 Hz sub whose 2nd harmonic is 20 dB louder reads an octave up (MIDI 40), and the octave check says `consistent` | A fundamental 20 dB below the 2nd harmonic is under the sub-harmonic threshold (0.1 energy ratio, −10 dB). Whether the root is then the fundamental or the octave is partly a convention question | Owner and engineering authority: define the root note for sub-dominant fundamentals; then set the threshold |
| F-D5 | characterisation | Power chord C3 + G3 reads C2 (the implied common fundamental), passing the polyphony check | Harmonics 2 and 3 of C2 are exactly C3 and G3; this is acoustically ambiguous | Basic Pitch-style note evidence for chords (survey §3) |
| F-D6 | characterisation | A 30 Hz sine is refused (`atonal`) | The search floor is 30 Hz, and the trough at the maximum lag is excluded | Lower the floor to about 25 Hz (B0 is 30.87 Hz) |
| — | characterisation | Harmonics 3–10 only (a high-passed tone) are refused as `chord_suspected`; a saw at 0 dB SNR is refused | Conservative gates | Accepted for now: no root rather than a wrong root |

**Characterisation that passed:**
- **Key:** a D minor progression with a break at gains 0.25 and 0.5 keeps its key (harmonic ratios 0.94 and 0.91); at gain 1 the percussive gate refuses it (ratio 0.82, against a threshold of 0.85). The Temperley profile is 24/24 on the square progressions.
- **Pitch:** sub with 2nd harmonic +6 and +12 dB; octave-doubled C3 + C4; FM bell refused; 33 Hz sine; 36.7 Hz Reese; vibrato ±50 cents; slow 808 glide; minor triad and dominant 7th refused; saw at 20 and 10 dB SNR.

**Classifier (characterisation only).** Eleven generated classes, six synthesis families each, held-out families:
- accuracy 0.985; macro F1 0.984;
- ECE 0.076 raw, 0.015 after temperature scaling (temperatures 0.05–0.16: the logistic regression is under-confident on separable data);
- abstention 1.3 % at confidence 0.8; worst class closed hat, F1 0.909, confused with snare and clap.

These numbers show that the machinery works, and nothing about real samples.

## Limitations

The generated report lists them in full. In short:
- Synthetic material only, from generators written by the same author as the methods.
- Thresholds are provisional.
- Scores are uncalibrated (only the classifier prototype calibrates, on synthetic data).
- Constant-tempo 4/4 patterns only.
- Pitch from 30 Hz to 2 kHz.
- No timing claims: the sandbox is not the reference Mac.
- No comparison with reference implementations (pYIN, librosa): they are not installed here, and copying GPL code is excluded.

## Reproduce

```sh
python -m venv .venv && . .venv/bin/activate
pip install -r prototypes/ai-dsp/requirements.txt
python -m unittest discover -s prototypes/ai-dsp -p 'test_*.py'            # 38 tests at 18bc853; 44 with the schema test (11d1aea)
python prototypes/ai-dsp/run_validation.py --out /tmp/svd-validation      # exit 1 while F-D1 and F-D3 stand
```

Stream CI (`stream-checks.yml`) runs the unit tests from `prototypes/ai-dsp/requirements.txt`. The validation run itself is not in CI: its known FAILs would make CI red. It is run by hand, and its report is committed here.

---

# Second increment (2 December 2026): methods 0.2.0-proto

The fixes for F-D1 to F-D6 are **new method versions**. `0.1.0-proto` is unchanged and can still be selected (`--version 0.1.0`).
- `key/0.2.0-proto`, `tempo/0.2.0-proto`, `pitch-track/0.2.0-proto`, `polyphony/0.2.0-proto`, `octave-check/0.2.0-proto` and `root-note/0.2.0-proto` are documented in each module's docstring.
- `classifier/0.1.0-proto` pins `root-note/0.1.0-proto`, so its features cannot change silently.

All runs are at `8ff2648` with a clean tree; records are in [validation/increment-2/](validation/increment-2/).

## 0.1.0 is frozen: reproduction

| Check | Result |
|---|---|
| `run_validation.py --version 0.1.0 --matrix original --reproduce docs/research/ai-dsp/validation/validation.json` | **Identical**: every field of every record of the first increment's full run ([reproduction.md](validation/increment-2/original-0.1.0/reproduction.md)) |
| Unit test `test_quick_original_matrix_reproduces_version_010` | The quick matrix with 0.1.0 reproduces the committed quick record (numbers within 1e-9 relative, to allow for other CPUs' SIMD paths; everything else exact). It runs in CI |

## Before and after

**On the fresh matrix.** It uses new seeds, timbres, chord lengths, voicings and levels, and sample rates (`progression_varied`, a MIDI 21–90 sweep, weak-fundamental, dyad and swing cases). Nothing in it was used to choose the 0.2.0 changes, which were chosen on development material.

| Group | 0.1.0 PASS | 0.2.0 PASS | Records |
|---|---|---|---|
| Key progressions and scales (KEYF-PROG, KEYF-SCALE) | 96 | 96 | 96 |
| Key gates (KEYF-GATE) | 14 | 14 | 14 |
| Tempo trimmed loops (TEMPOF-LOOP) | 112 | 112 | 112 |
| Tempo swing and jitter (TEMPOF-SWING), F-D2 | 45 | **48** | 48 |
| Tempo excerpts (TEMPOF-EXCERPT, 24 accuracy + 24 no-snap rows) | 47 | 47 | 48 |
| Tempo gates: noise, kick, silence, short loop (TEMPOF-GATE self-checks; pads are characterisation) | 5 | 5 | 5 |
| Root-note sweep, MIDI 21–90 (ROOTF-SWEEP), F-D6 | 544 | **559** | 560 |
| Cents within ±5 (ROOTF-CENTS), F-D3 | 529 | **559** | 560 |
| Weak fundamentals, no wrong octave (ROOTF-WEAKFUND), F-D4 | 40 | **60** | 60 |
| Octave check, weak-fundamental band (OCTF-WEAK), F-D4 | 0 | **9** | 9 |
| Fifth dyads not a single pitch (ROOTF-DYAD5), F-D5 | 0 | **12** | 18 |
| Missing-fundamental and octave-doubling controls | 15 | 15 | 15 |
| Injected octave errors (OCTF-INJ) | 240 | 240 | 240 |
| **All self-checks** | **1,687 PASS, 98 FAIL** | **1,776 PASS, 9 FAIL** | 1,785 |

Worst cents error in the sweep: 6.79 (0.1.0), 0.82 (0.2.0). Every record whose verdict changed is listed in [before-after-fresh.md](validation/increment-2/before-after-fresh.md).

**On the original matrix** ([before-after-original.md](validation/increment-2/before-after-original.md)), 7 records changed:
- F-D1: `KEY-PROG-C-major-square-44100` now passes (progressions and scales 71/72 → 72/72, MIREX mean 0.993 → 1.000);
- F-D3: the four `ROOT-CENTS-*-84` records now pass (worst cents error 5.64 → 0.08);
- F-D6: the 30 Hz characterisation case is now found;
- **one regression**: `ROOT-SVR04-closed-hat` gates as `too_short` instead of `atonal` (F-D9).

Totals: 1,744 PASS / 5 FAIL → 1,748 PASS / 1 FAIL.

## Findings after the second increment

| ID | Status | Evidence | Next step |
|---|---|---|---|
| F-D1 key, square-wave doubling | **Fixed** in `key/0.2.0-proto` (harmonics 2, 4, 8 exempt from weighting) | Original 72/72; development 96/96, minimum margin 0.008 → 0.064. The fresh material did not trigger the fault under either version (96/96) | — |
| F-D2 tempo, swung break refused | **Fixed** in `tempo/0.2.0-proto` (family gate with at least 8 onsets) | Fresh swing 45 → 48 of 48; pads stay refused | — |
| F-D3 pitch, +5 cents near 1 kHz | **Fixed** in `root-note/0.2.0-proto` (harmonic least-squares refinement at the input rate) | Fresh cents 529 → 559 of 560; worst 6.79 → 0.82 cents | — |
| F-D4 weak fundamental read an octave up | **Flagged, not decided**: `octave-check/0.2.0-proto` says `weak_fundamental` for a sub-octave partial at −30 to −10 dB, and `root-note/0.2.0-proto` gives the pitch class with no octave | 60/60 no wrong octave; 9/9 band cases | Owner question: which octave is the root (ARCHITECTURE.md §11, #2) |
| F-D5 fifth dyad read as its implied fundamental | **Partly fixed** in `polyphony/0.2.0-proto` | Saw and square 12/12; **sine dyads 0/6**: two pure partials at 2f and 3f cannot be told apart from a tone with only harmonics 2 and 3, and the rule needs harmonics 5 and 7 to be observable | A fix (for example, a lone {2f, 3f} pair treated as ambiguous) belongs in a 0.3.0 version, validated on fresh material |
| F-D6 30 Hz refused | **Fixed** in `pitch-track/0.2.0-proto` (floor 25 Hz) | MIDI 21–22 found in the fresh sweep | — |
| **F-D7** (new) | Open, both versions | `TEMPOF-EXCERPT-05`: a 2.98 s excerpt of a break at 96 BPM reads 128 (4:3). Only 3 beat multiples fit, and Accuracy 2 does not allow 4:3 | Require more multiples, or lower the score for short non-loop excerpts |
| **F-D8** (new) | Policy question, both versions | 1 of 4 seeded pads (triangle, 0.9 s chords) gets a tempo of twice its chord rate. Regular chord changes are a pulse | Owner: should pad loops get a tempo? A pad gate needs a defined expectation first. Reclassified as characterisation before the `8ff2648` runs, and gating again from `56ac4ef` (see the correction below) |
| **F-D9** (new) | Consequence of F-D6 | The analysis frame grows from 79.8 to 86.4 ms, so sounds shorter than that are `too_short`: the 80 ms closed hat is refused for that reason instead of `atonal`. It is refused either way | Accept, or choose the floor from the file's length |
| **F-D10** (new) | Open, 0.2.0 | A 0.6 s Reese at 28.9 Hz (MIDI 22, ±15 cents) is refused (`atonal`): the only miss of 560 in the fresh sweep | Characterise sub-30 Hz detuned layers further |

All of this is synthetic and says nothing about real libraries.

**Correction (Independent Review 01).** The pad tempo expectation (F-D8) was gating again from `56ac4ef`, because the review forbids weakening checks. The fresh-matrix totals with it gating are 1,690 PASS / 99 FAIL for 0.1.0 and 1,779 / 10 for 0.2.0 ([validation/increment-2/review-01/](validation/increment-2/review-01/)).

---

# Independent Review 01 and the third increment (2 December 2026): methods 0.3.0-proto

## The drum-and-bass matrix (review 01)

The dnb matrix covers:
- jungle and drum-and-bass breaks: 4 patterns, 160–175 BPM, chopped, pitched up, swung, as excerpts and in half time;
- natural-minor progressions;
- sub-bass and 808s;
- Reese basses and asymmetric detune;
- FM bass and distortion;
- unstable attacks and decays;
- short drum hits;
- chords;
- octave errors on those timbres.

Totals (self-checks; characterisation 22/22 in every version):
- 0.1.0: 655 PASS / 55 FAIL;
- 0.2.0: 687 / 23;
- 0.3.0: 702 / 8.

The 0.3.0 changes were chosen on this matrix, so it is **development material for 0.3.0**.

## Methods 0.3.0-proto

`0.1.0-proto` and `0.2.0-proto` are unchanged and selectable. At `41103a0`, a strict reproduction is **identical** for both:
- the original matrix with 0.1.0 against the first increment's record ([reproduction-original-0.1.0.md](validation/increment-3/reproduction-original-0.1.0.md));
- the dnb matrix with 0.2.0 against its review-01 record ([reproduction-dnb-0.2.0.md](validation/increment-3/reproduction-dnb-0.2.0.md)).

Tempo and octave-check stay at 0.2.0.

- **`root-note/0.3.0-proto` (F-D15).** The settled run is no longer always the last stable run. Take the dominant run: the run with the most energy. A later run is skipped as a harmonic lock of the tracker when both hold:
  - its pitch is within 30 cents of k × the dominant run's pitch, with k ≥ 2;
  - it carries less energy than the dominant run.

  Skipped runs are reported in `harmonic_locks`. On the three existing matrices this changes exactly the two F-D15 records (checked on 1,146 records).
- **`key/0.3.0-proto` (F-D11).** Applies when the best key is major and the lowest strong note of the opening is the tonic of that key's relative minor. That opening is the first frame within 10 dB of the loudest. If the relative minor's correlation is at least 0.5, the relative minor is reported (`tonic_evidence` = `opening_bass`).
  - Relative keys share one scale, so the profiles cannot separate them when the chords are diatonic and equally long.
  - The rule works only from major to minor, so a minor key established by its leading tone is never moved.
  - A major loop that starts on its vi chord is reported as the relative minor. That is a policy question, so those rows are characterisation.
- **`key/0.3.0-proto` (F-D12).** The harmony is also static when every loud 0.5 s segment is one harmonic series, on the same lowest partial in every segment (within 50 cents). A segment is one series when at least 90 % of its partial energy lies within 30 cents of multiples of its lowest strong partial. The gate is `static_harmony`, with `single_series` true.

## Before and after on fresh material (fresh3)

The fresh3 matrix shares none of the dnb matrix's seeds, chord orders, pitches, saw counts, detunes, cutoffs or timbre–duration pairs. It adds cases the new rules must leave alone:
- major loops, including loops starting on IV;
- harmonic-minor loops, including one starting on III;
- minor loops starting on VI;
- 808 drops;
- unstable attacks;
- long release tails.

Records: [validation/increment-3/](validation/increment-3/), all at `41103a0` on a clean tree.

| Group (fresh3) | Records | 0.1.0 | 0.2.0 | 0.3.0 |
|---|---|---|---|---|
| Natural minor starting on i: right / wrong key | 108 | 21 / 78 | 18 / 83 | **57 / 45** |
| — i–VI–III–VII (the F-D11 pattern) | 36 | 1 / 33 | 0 / 35 | **36 / 0** |
| — i–VII–VI–VII (read as the VII major) | 36 | 0 / 33 | 0 / 33 | 3 / 30 |
| — i–iv–VI–VII (mostly read as the iv minor) | 36 | 20 / 12 | 18 / 15 | 18 / 15 |
| Natural minor starting on VI (VI–VII–i–i): right / wrong | 36 | 36 / 0 | 36 / 0 | 36 / 0 |
| Harmonic minor (i–iv–V–i, III–iv–V–i): right / wrong | 72 | 70 / 1 | 71 / 0 | 71 / 0 |
| Major (I–V–vi–IV, I–vi–IV–V, IV–V–I–I): right / wrong | 108 | 82 / 12 | 84 / 11 | 84 / 11 |
| Major starting on vi (characterisation; the relative minor is also accepted): major / relative minor | 36 | 33 / 0 (3 refused) | 36 / 0 | **0 / 36** (by design) |

Refusals make up the rest of each row. In a "no wrong key" check, a refusal passes.
| Single notes and detuned chords, no key (F-D12) | 27 | 13 | 17 | **25** |
| Low-passed Reese basses, exact root (F-D15) | 108 | 106 | 104 | **107** |
| Reese, 808, release tails, unstable attacks (controls) | 40 | 40 | 40 | 40 |
| **All self-checks** | 499 | 392 PASS / 107 FAIL | 391 / 108 | **440 / 59** |

- **Changes from 0.2.0 to 0.3.0:** 49 records change verdict, all from FAIL to PASS. No record goes from PASS to FAIL ([before-after-fresh3-0.2.0-to-0.3.0.md](validation/increment-3/before-after-fresh3-0.2.0-to-0.3.0.md)).
- **Other matrices:** the fresh and original matrices show no verdict change from 0.2.0 to 0.3.0.
- **Fixed records on the dnb matrix:** all 12 Aeolian records, the Reese F1 key gate, and both F-D15 Reese roots.

## Findings after the third increment

| ID | Status after 0.3.0 | Evidence | Next step |
|---|---|---|---|
| F-D11 natural-minor loops read as another key | **Partly fixed.** i–VI–III–VII (relative major) is fixed on fresh material, 36/36. Natural-minor loops whose chord weight sits on VII or iv still read as the VII major or the iv minor. That is not a relative-pair error, so the rule does not apply | fresh3 natural minor from i: 18 → 57 right, 83 → 45 wrong of 108 | Evaluate a general tonic model on new fresh material: loop-start and cadence evidence over chord roots, or EDM-derived profiles once their published values are checked |
| F-D12 a single note gets a key | **Fixed for single notes**: dnb Reese F1; fresh3 single notes 25/27. **Open:** a 6-saw Reese at ±35 cents (wider than the 30-cent series tolerance) and a detuned major triad of Reeses (one chord, but not one series) | fresh3 SINGLE 17 → 25 of 27 | Static harmony on pitch-class sets, or a series tolerance tied to the measured detune |
| F-D13 FM ratio 2, index 3, refused | Open (out of scope this increment) | dnb 3/54 | As proposed in FINDINGS-REPORT.md |
| F-D14 2-bar half-time break at 174 reads 99.4 | Open | dnb, both rates | Bar-level evidence for short loops |
| F-D15 wrong root from a harmonic lock in the release | **Fixed** in `root-note/0.3.0-proto`: no wrong root remains on fresh3. **Open:** one refusal, `ROOT3-REESE-27-6saws-20c-lp300-48000` (`octave_ambiguous`, in both 0.2.0 and 0.3.0) | dnb 2 → 0 wrong; fresh3 low-passed Reese 104 → 107 of 108 (2 wrong values and 1 refusal fixed) | Characterise the remaining octave-ambiguous low-passed Reese |
| F-D16 chopped breaks not snapped | Open | dnb, 2 records | Snap on a duration fit, with a false-snap check |
| F-D17 175.9996 BPM reported as 88 | Open, owner question on the range | dnb, 1 record | Hysteresis at the range edge, or the owner's range |
| **F-D18** (new) | Open, all versions | fresh3: 11 of the 72 major loops that contain a vi chord (I–V–vi–IV, I–vi–IV–V) read as the relative minor in 0.2.0 and 0.3.0 (12 wrong in 0.1.0). This is the mirror image of F-D11. The 0.3.0 rule moves only from major to minor, on purpose | A symmetric rule guarded by leading-tone evidence, validated on new fresh material |
| **F-D19** (policy, new) | By design in 0.3.0 | A major loop that starts on its vi chord (vi–IV–I–V) is reported as the relative minor: 36/36 on fresh3 (characterisation) | Owner: is a loop that starts on vi in the minor key? |

Synthetic material only. These counts describe generated stimuli, not real libraries, and the counts on development material are not evidence of the method's accuracy.

---

# Fourth increment (2 December 2026): tempo/0.3.0-proto and the fresh4 matrix

**Order of work.** The fresh4 generator and seeds were committed first (`ab53037`), before any tempo change. `tempo/0.3.0-proto` was then developed on the original, fresh and dnb matrices and on 60 extra development excerpts (seeds 50000–51029) (`baea296`). Last, fresh4 was run once, before and after, at `baea296`. Records are in [validation/increment-4/](validation/increment-4/).

**tempo/0.3.0-proto** (details in the module docstring):
- **Short material.** When fewer than 4 beat multiples of 88 BPM fit, the tempo is chosen by the mean of the beat salience and the half-beat salience.
- **Loop-length evidence.** When the estimate does not snap, a seamless whole-beat loop length inside the unchanged 88–176 range is reported, provided its metrical family is at least as salient as the estimate's.
- **Unchanged from 0.2.0:**
  - the score, the candidates and the rhythm gate keep the full-beat salience;
  - the range is unchanged, and no edge hysteresis was added.
- **Selecting it.** The version set `0.3.0+tempo0.3.0` (the default) selects it. The `0.3.0` set keeps `tempo/0.2.0-proto`; its dnb record reproduces identically.

**Development matrices**, 0.3.0 set versus 0.3.0+tempo0.3.0:
- **dnb:** 702 PASS / 8 FAIL → 705 / 5. These are the two F-D14 records, plus TEMPOD-PITCHED-160x1.1 (F-D17), the only place the loop-length rule fires.
- **fresh:** 1,779 / 10 → 1,780 / 9 (F-D7).
- **original:** unchanged.
- No other verdict moves; the pad expectation (F-D8) is included in that.

**fresh4** (validation, run once). It uses new 2-bar patterns, a new kit, seeds from 12000, and counter-cases.

| Group | Records | Before (0.3.0 set) | After (0.3.0+tempo0.3.0) |
|---|---|---|---|
| HT2: 2-bar half-time, off-beat kicks (F-D14) | 28 | 26 | 27 |
| HT4: the same at 4 bars (counter-case) | 12 | 12 | 12 |
| LOOP: straight 2- and 4-bar loops (counter-case) | 20 | 20 | 20 |
| EXC: 2.2–3.4 s excerpts that are not loops (F-D7) | 24 | 19 | 20 |
| EXCLONG: 5–8 s excerpts (counter-case) | 8 | 8 | 8 |
| CHOP: chopped loops (F-D16; no change intended) | 12 | 4 | 4 |
| EDGE: pitched breaks near 176 and 88 BPM, folded into the 88–176 policy (F-D17) | 11 | 5 | 7 |
| GATE: noise, silence, 1.6 s, three hits (counter-case) | 4 | 3 | 3 |
| **All self-checks** | 119 | **97 / 22** | **101 / 18** |

**Verdicts that changed** ([before-after-fresh4.md](validation/increment-4/before-after-fresh4.md)):
- 5 records went from FAIL to PASS:
  - two 2-bar tresillo half-time loops;
  - one short excerpt;
  - two pitched breaks at 175.93 and 175.96 BPM, which had read 88.0.
- **1 record went from PASS to FAIL:** `TEMPO4-HT2-ht_off_b-175-44100` is now refused as `not_rhythmic`.

**Records that fail in both versions but whose measurement changed** (found by comparing measured values, not verdicts):

| Record | 0.2.0 | 0.3.0 | Effect |
|---|---|---|---|
| `TEMPO4-EXC-21` | 131.78 (a 4:3 wrong value) | refused (`not_rhythmic`, the F-D20 mechanism) | wrong value → refusal |
| `TEMPO4-CHOP-06` | 116.12 (a 2:3 wrong level) | 173.77 | now 0.23 BPM off, not snapped |
| `TEMPO4-CHOP-09` | 112.73 (a 2:3 wrong level) | 168.91 | now 0.085 BPM off, not snapped |
| `TEMPO4-EDGE-176.3` | 0.16 BPM off | 0.050 BPM off | closer |
| `TEMPO4-EDGE-177.2` | 0.12 BPM off | 0.048 BPM off | closer |

## Findings after the fourth increment

| ID | Status | Evidence | Next step |
|---|---|---|---|
| F-D7 short excerpt 4:3 | **Improved** | fresh 1 record fixed. fresh4 EXC 19 → 20 of 24: one wrong value fixed and one (EXC-21) turned into a refusal. With 0.3.0 the remaining 4 are all `not_rhythmic` refusals; 3 of them were refused by 0.2.0 too | — |
| F-D14 2-bar half-time break | **Improved** | dnb 2/2 fixed; fresh4 HT2 2 more right, 1 regression (F-D20) | — |
| F-D16 chopped loops not snapped | Open (out of scope this increment) | fresh4 CHOP 4/12 in both versions. Wrong levels (2:3): 3 with 0.2.0, 1 with 0.3.0 (162 → 108); the others are within 0.25 BPM but not snapped | Snap on a duration fit with a false-snap check |
| F-D17 tempo at the 176 BPM edge | **Partly addressed by loop-length evidence**, range unchanged | Below the edge: dnb 1, fresh4 2 fixed. Above the edge: 3 trimmed loops are 0.010–0.050 BPM off the folded truth, because a 2-bar loop folded to half tempo is 1 bar long and one-bar loops are not snapped. Just above 88: one loop (88.04) reads 176.09, the other level | Owner's range decision; then a snapping rule for folded loops |
| **F-D20** (new, a regression in 0.3.0) | Open | `TEMPO4-HT2-ht_off_b-175-44100`: the rhythm gate uses the full-beat family salience at the newly chosen tempo (175.14). That is 0.1983, under the 0.2 threshold; at 0.2.0's estimate (175.17) it was 0.2002. The material is borderline and a small move of the estimate crosses the gate. This contradicts the docstring's intent that 0.3.0 does not change whether material is rhythmic | Evaluate the gate at the 0.2.0 estimate, or after snapping. **Not changed:** fresh4 has been run, so a fix needs your decision and new fresh material |
| **F-D21** (new) | Open, both versions | `TEMPO4-GATE-three-hits` (three kicks back to back, then 2 s of silence) gets 149.8 BPM | Count onsets per hit, or require onsets spread over the file |

Synthetic material only. The fresh4 counts describe generated stimuli, not real libraries.

---

# Fifth increment (2 December 2026): tempo/0.3.1-proto and the fresh5 matrix

**Order of work.**
1. The fresh5 generator and seeds were committed first (`74ce565`).
2. `tempo/0.3.1-proto`, the gate change only (lead decision E-108), was developed on the original, fresh, dnb and fresh4 matrices (`10d3fb9`). fresh4 is development material from this increment on.
3. Last, fresh5 was run once with 0.3.0 and 0.3.1, at `10d3fb9`. Records are in [validation/increment-5/](validation/increment-5/).

**tempo/0.3.1-proto.** The rhythm gate is evaluated on the full-beat family salience at the estimate made before the short-material and loop-length rules, which is 0.2.0's estimate.
- **Development, 0.3.0 versus 0.3.1:** two verdicts move, both on fresh4, both from FAIL to PASS. They are the F-D20 loop (175.0, snapped) and `TEMPO4-EXC-21` (98.83). No other tempo measurement changes on any development matrix.
- **Totals with 0.3.1:**
  - dnb: 705 / 5;
  - fresh: 1,780 / 9;
  - fresh4: 103 / 16;
  - original: 1,748 / 1.

**fresh5** (validation, run once). It has new half-time patterns with off-beat kicks and sparse or no hats, three new kits, and seeds from 14000.

| Group | Records | tempo/0.3.0 | tempo/0.3.1 |
|---|---|---|---|
| HT2: 2-bar half-time, sparse hats (F-D20) | 32 | 16 | 15 |
| HT4: the same at 4 bars | 8 | 4 | 4 |
| LOOP: straight loops (counter-case) | 16 | 16 | 16 |
| EXC: 2.2–3.4 s excerpts (F-D7) | 24 | 19 | 19 |
| EXCLONG: 5–8 s excerpts (counter-case) | 8 | 8 | 8 |
| GATE (counter-case) | 4 | 4 | 4 |
| **All self-checks** | 92 | **67 / 25** | **66 / 26** |

- **One verdict changes, PASS to FAIL:** `TEMPO5-HT2-ht5_b-174.5-kit1-44100`. The gate at 0.2.0's estimate sees family 0.128 and refuses. 0.3.0 had accepted it at its own estimate (0.344), and its answer, 174.5, was right. 0.2.0 refuses it too, so this is what E-108 specifies: the rules no longer rescue material that 0.2.0 calls not rhythmic.
- **One record fails in both versions with a changed measurement:** `TEMPO5-HT2-ht5_d-165-kit1-44100`. 0.3.0 refused it; 0.3.1 passes the gate (0.211) and then reports 109.95, a 2:3 wrong value.
- **Most fresh5 failures are refusals in both versions:**
  - 15 of the 16 2-bar loops with no hats or very sparse hats (`ht5_c`, `ht5_d`) are called not rhythmic. Their gate families are 0.06–0.18, against the 0.2 threshold;
  - two 4-bar `ht5_d` loops are at 0.198 and 0.199;
  - 5 short excerpts are refused.

## Findings after the fifth increment

| ID | Status | Evidence | Next step |
|---|---|---|---|
| F-D20 the gate at the newly chosen tempo | **Fixed as specified by E-108** | fresh4 2 records fixed. On fresh5 the gate decides exactly as 0.2.0 does, which refuses one record that 0.3.0 had right | — |
| **F-D22** (new) sparse half-time loops called not rhythmic | Open, all versions | fresh5: 15 of 16 2-bar `ht5_c`/`ht5_d` loops (no or very sparse hats), family salience 0.06–0.18; 4-bar `ht5_d` at 0.198 and 0.199 | A rhythm test that does not rest on ACF salience alone, such as onset regularity or the loop seam. Its false acceptances must be checked on noise and pads, on new fresh material |
| **F-D23** (new) a low-onset gate path in 0.3.1 | Latent; no record affected | With fewer than 8 onsets, 0.3.1's gate uses the salience at the reported tempo, not at 0.2.0's estimate, as the code inherits from 0.2.0. Across 782 tempo records (all matrices, fresh5 included) its decision never differs from 0.2.0's | Lead's choice: align it with E-108 in a later version |
| F-D21 three kicks then silence get 149.8 BPM | **Cause found; not changed** (see below) | — | — |

**F-D21, the cause.**
- **The detector finds four onsets:** the three kicks at 0.0, 0.4 and 0.8 s, and a fourth at 1.18 s.
- **The fourth onset is an artefact of the fixture.** The kick sample is 0.4 s long and is cut off while still at about 20 % of its level. The cut is a broadband transient (onset strength 232, against 1,870–2,190 for the kicks, but above the 0.3 × 99th-percentile threshold of 131). A single kick shows the same second onset at 0.389 s.
- **Four onsets pass the gate.** Four reaches `MIN_ONSETS` = 4. With fewer than 8 onsets, the gate uses the salience at the chosen tempo: 0.217, which passes 0.2.
- **The three kicks really are a pulse.** They are evenly spaced at 0.4 s (150 BPM), and the ACF at that lag is 0.70.
- **So the expectation itself is a policy question.** Should three evenly spaced hits have a tempo?
- **Possible next steps:** fade the fixtures out, discount onsets at a signal's end, or require a minimum number of cycles. Not done in this increment.

Synthetic material only. These counts describe generated stimuli, not real libraries.

---

# Sixth increment (2 December 2026): tempo/0.4.0-proto and the fresh6 matrix

**Order of work.**
1. The fresh6 generator and seeds were committed first (`c33b614`). Its stimuli were checked with the method replaced by a stub, so no verdict was computed.
2. `tempo/0.4.0-proto` was developed on the original, fresh, dnb, fresh4 and fresh5 matrices, and on a null set made for the purpose (`fd3a94b`).
3. Last, fresh6 was run once with 0.3.1 and 0.4.0, at `fd3a94b`. Records are in [validation/increment-6/](validation/increment-6/).

**tempo/0.4.0-proto** (details in the module docstring).
- **Sparse loops (F-D22).** This applies when the salience gate refuses material with at least 8 onsets whose duration is a whole number of beats at a tempo b inside the preferred octave. The material is then called rhythmic and reported as b, snapped, when both hold:
  - at least 0.75 of its onsets lie on the 16th-note grid of b (best phase, within 15 ms);
  - the circular autocorrelation of its onset envelope at one bar is at least 0.17.
- **How the thresholds were set.** They are the 99th percentiles of the two features on 495 null cases (random drum hits and white noise, 2.2–7.5 s). None of those cases passes both.
- **Alternatives tried first and rejected on development data:**
  - the loop seam: sparse 2-bar loops whose bars differ score only 0.42–0.63, while pads score 0.8–0.98;
  - bar repetition with the seam: 1 to 9 of 456 null cases pass, depending on the thresholds;
  - onset alignment weighted by onset strength: it rescued fewer loops.
- **Low-onset gate (F-D23).** With fewer than 8 onsets the gate uses the salience at 0.2.0's estimate.
- **Development results, 0.3.1 versus 0.4.0:** seven verdicts move, all fresh5 sparse loops, all from FAIL to PASS. fresh5 goes from 66 / 26 to 73 / 19.
  - No other verdict or measurement changes on any development matrix.
  - Every counter-case stays refused, and the pad expectation (F-D8) is unchanged.
  - The F-D23 change moves no record.

**fresh6** (validation, run once). It has sparse half-time patterns with kick and snare only, with ghost notes, or with one hat per bar; three new kits; seeds from 16000; and counter-cases.

| Group | Records | tempo/0.3.1 | tempo/0.4.0 |
|---|---|---|---|
| SPARSE2: 2-bar sparse half-time, 160–174 BPM (F-D22) | 36 | 29 | **35** |
| SPARSE4: 4-bar sparse half-time | 12 | 12 | 12 |
| STRAIGHT: straight counterparts | 18 | 18 | 18 |
| COUNTER: noise, pads, sustained chords, one-shots (must stay refused) | 14 | 13 | 13 |
| **All self-checks** | 80 | **72 / 8** | **78 / 2** |
| THREEHITS (characterisation, F-D21) | 3 | 2 | 2 |

- **Verdicts that changed:** six, all from FAIL to PASS. They are the six 2-bar `ksg_b` loops (kick, snare and ghost notes).
- No record went from PASS to FAIL, and no other measurement changed.
- **Remaining failures:**
  - one 2-bar kick-and-snare loop (`ks_b` at 174 BPM) is still refused;
  - one pad with chords every 0.6 s gets 99.83 BPM in both versions. This is F-D8: the pad has 4 onsets, so the sparse-loop test never applies to it.
- **Three even hits (F-D21, an owner question):** the unfaded kicks get 149.8 BPM in both versions. The two faded variants have 3 onsets and are refused in both, which confirms the F-D21 cause (the fourth onset is the cut-off end of the kick sample).

## Findings after the sixth increment

| ID | Status | Evidence | Next step |
|---|---|---|---|
| F-D22 sparse half-time loops called not rhythmic | **Improved** | fresh5 (development) 7 rescued; fresh6 (validation) SPARSE2 29 → 35 of 36. Still refused: fresh6 `ks_b` at 174 BPM (11 onsets; bar repetition 0.48 passes, grid alignment 0.55 is under 0.75). Also all four 2-bar loops of C++ pattern 6 (kick on the bar and at step 7, snare on beat 3); the report does not record why | Investigate the grid alignment on new material: kick and snare onsets may be detected at different latencies, pushing hits outside 15 ms. Any change needs its own null check |
| F-D23 low-onset gate | **Aligned with E-108** in 0.4.0 | No record moves | — |
| F-D8 pads with regular chord changes | Open (owner policy) | fresh6: 1 of 6 pads gets a tempo in both versions; fresh: 1 of 4 | Owner decision |
| F-D21 three even hits | Owner question | fresh6 characterisation: as above | Owner decision |

Synthetic material only. These counts describe generated stimuli, not real libraries.

---

# Seventh increment (2 December 2026): Review 02

**What these results are.** Every number in this section comes from generated material with the truth taken from the generator. A frozen baseline that reproduces shows that a method still gives its recorded result. C++/Python parity shows that the port computes what the prototype computes. Neither, and no count below, is evidence of musical accuracy on real material (Review 02, D-35).

## Failing cases restored to gating

- **C++ analytic report:** the 12 single-note key rows (`CPP-KEY3-SINGLE-reese-*`) are gating again. They had been made characterisation in the fourth increment after one failed. The run at `9983338` gives 319 PASS, 1 FAIL of 320 gating rows. The FAIL is `CPP-KEY3-SINGLE-reese-29-5saws-20c`: `key/0.3.0` reads F major. Details in [PORT-VALIDATION.md](PORT-VALIDATION.md).
- **Catch2:** the single-series check runs again on the note it was first written with (MIDI 29, 5 saws, ±20 cents), beside MIDI 33. It fails: 2 assertions. These are known failures of F-D12, like Stream C's S-5, and nothing was weakened or skipped.
- **Python:** the fresh3 single-note rows (`KEY3-SINGLE-*`) were always gating: 25 of 27 in 0.3.0 and 0.4.0. fresh7 adds 24 gating rows (`KEY7-SINGLE-*`): 21 of 24 in both versions.

## Frozen baselines reproduced

`prototypes/ai-dsp/reproduce_baselines.py` runs each of the 16 committed `validation.json` records again, with the version set and matrix it was recorded with. It compares every field: measured values, verdicts, stimuli and reasons.

The result, at `d8c56bc` on a clean tree ([record](validation/increment-7/reproduction/reproduction.md)):
- **15 of 16 records are identical.** They run from the first increment's `0.1.0` (1,785 records) through fresh6 with `tempo/0.4.0-proto`.
- **The 16th, `increment-2/fresh-0.2.0`, differs in role and reason only,** on the four `TEMPOF-GATE-pad` rows. In that record they were characterisation; the harness made them gating again when the pad check was restored (F-D8). Their measured values and verdicts are identical.

## The two revised C++ bounds

The two bounds stay provisional numerical tolerances, and their independent references are now a committed, tested record: SciPy's `resample_poly`, and the filter design itself.
- DC at 48 kHz: −90.1 dB in SciPy, the design and the port, against a −80 dB bound.
- 1,050 Hz gain: +0.0118 dB (48 kHz) and +0.0090 dB (44.1 kHz), against ±0.02 dB.

One comment claim was corrected: the design's passband ripple reaches +0.0212 dB near 9 kHz. See [PORT-VALIDATION.md](PORT-VALIDATION.md).

## Analysis policies, per method version

| Policy (Review 02, E-115) | Versions that meet it | Versions that do not |
|---|---|---|
| Keep half-time and double-time BPM alternatives | Every tempo version keeps (T/2, T, 2T) with their salience in `candidates`. From `tempo/0.4.1-proto` they are those of the **reported** tempo | Up to `tempo/0.4.0-proto`, and C++ `tempo/0.4.0`: a tempo snapped to the loop length keeps the candidates of the unsnapped estimate (83.02/166.04/332.08 for a loop reported at 166.0002). fresh7: 6 of 42 loops pass this check with 0.4.0, 40 of 42 with 0.4.1. The two failures are loops refused as not rhythmic |
| No confident tempo without adequate rhythmic evidence | The gates of every tempo version. `score` is raw and uncalibrated | F-D8: pads with regular chord changes still get a tempo in every version (fresh7: 2 of 4) |
| No stable BPM from three equally spaced hits alone | `tempo/0.4.1-proto`: fewer than 4 hits is not rhythmic | Up to `tempo/0.4.0-proto`, and C++ `tempo/0.4.0` (F-D21) |
| Keep alternative octave candidates for weak-fundamental and Reese basses | `root-note/0.4.0-proto`: `octave_candidates` (the note, an octave below and an octave above, each with its evidence) | Up to `root-note/0.3.0-proto`, and C++ `root-note/0.3.0`: the octave check's verdict only |
| The first chord does not establish the key | `key/0.4.0-proto`; `key/0.1.0-proto` and `0.2.0-proto` have no first-chord rule | `key/0.3.0-proto` and C++ `key/0.3.0` (opening-bass rule, F-D11) |
| Relative major/minor ambiguity is told apart | `key/0.4.0-proto`: gate `relative_ambiguous`, with both keys in `relative_pair` | Every earlier key version, Python and C++ |
| Genre of an isolated one-shot: unknown or a low-confidence suggestion | No genre method exists. The rule is recorded for the first one (ARCHITECTURE.md §7) | — |
| Explicit user labels and overrides are kept | No method writes user values. The Phase 1 triggers enforce it, and migration 10 keeps them (`test_schema_proposal.py`) | — |

## New versions (developed on development matrices only; fresh7 was committed first and run once at the end)

**Order of work.**
1. The fresh7 generator, seeds and roles were committed first (`d8280e5`). Their stimuli were checked with stub methods.
2. `tempo/0.4.1-proto` (`08ab059`), `root-note/0.4.0-proto` (`b4c940d`) and `key/0.4.0-proto` (`0b10a81`, bass ratio changed in `a46ff0e`) were developed on original, fresh, dnb, fresh3, fresh4, fresh5 and fresh6.
3. fresh7 was run once, before and after, at `a46ff0e`.

**`tempo/0.4.1-proto`.**
- **Rule.** Material with fewer than 4 hits is not rhythmic. A hit is an onset that is an attack: across the onset, the mean square rises (30 ms before against 50 ms after), or the median absolute first difference more than doubles. A cut into silence passes neither, and F-D21's fourth onset is such a cut. A snare or hat over a kick's tail passes the second.
- **On the development matrices,** every loop and excerpt that gets a tempo has at least 6 hits. The two pads that get one (F-D8) have 4. The two three-hit files have 3. Verdicts that move: fresh4 `TEMPO4-GATE-three-hits` (gating) and fresh6 `TEMPO6-THREEHITS-kicks-0.4s` (characterisation), both from FAIL to PASS.
- **Candidates.** The four dnb `TEMPOD-LEVEL-*-CANDIDATES` rows are now centred on the snapped tempo, all still PASS.

**`root-note/0.4.0-proto`.** It adds `octave_candidates` and changes no decision. The development records are identical in every verdict.

**`key/0.4.0-proto`.**
- **The opening-bass rule is removed.** The relative pair of the best key is decided by evidence from the whole file:
  - the minor key's raised 7th at no less than 0.15 of the strongest chroma value;
  - or one tonic of the pair being the lowest strong note at least 3 times as often as the other.
  - Otherwise the gate is `relative_ambiguous` and both keys are reported.
- **The bass ratio was first 2.** On fresh3 (development material) that made 6 new wrong keys at ratios 2.0–2.14. All were square-wave loops with 0.6 s chords: the 0.37 s window straddles chord changes, and the lower bass of the two wins those frames. With ratio 3, fresh3 against `0.3.0`:

| fresh3 loops (right / pair / wrong / refused) | key/0.3.0-proto | key/0.4.0-proto |
|---|---|---|
| major (108) | 84 / 0 / 11 / 13 | 36 / 72 / 0 / 0 |
| natural minor from i (108) | 57 / 0 / 45 / 6 | 21 / 51 / 30 / 6 |
| natural minor from VI (36) | 36 / 0 / 0 / 0 | 36 / 0 / 0 / 0 |
| harmonic minor (72) | 71 / 0 / 0 / 1 | 65 / 6 / 0 / 1 |

On fresh3, 26 verdicts move from FAIL to PASS and none the other way. dnb: the 12 natural-minor i–VI–III–VII loops are now the relative pair (they were right through the opening bass); no verdict moves. fresh and original: no change.

**The trade-off is deliberate (Review 02).** A loop whose chords are diatonic, equally long and loop-symmetric holds no evidence for either relative key apart from its first chord. 0.4.0 says so instead of guessing, so many former right answers become pair answers.

## fresh7, run once ([records](validation/increment-7/))

Run at `a46ff0e` on a clean tree. Before means `key/0.3.0`, `tempo/0.4.0` and `root-note/0.3.0`; after means set `0.4.0`. Self-checks: **577 / 302 before, 772 / 107 after**. Verdicts: 206 from FAIL to PASS, 2 from PASS to FAIL.

| Group | Before | After |
|---|---|---|
| Key, minor loops from i (108): right / pair / refused / wrong | 52 / 0 / 10 / 46 | 5 / 48 / 9 / 46 |
| Key, minor loops from another chord (144) | 75 / 0 / 15 / 54 | 72 / 50 / 10 / 12 |
| Key, harmonic minor (72) | 72 right | 72 right |
| Key, major loops from I (108) | 64 / 0 / 18 / 26 | 35 / 36 / 11 / 26 |
| Key, major loops from another chord (144) | 80 / 0 / 9 / 55 | 21 / 108 / 2 / 13 |
| Key, single notes, chords, drums, noise (24): refused / wrong | 21 / 3 | 21 / 3 |
| Tempo, three hits (24) and two hits (2): refused | 24, 2 | 24, 2 |
| Tempo, loops (42): right and snapped | 40 | 40 |
| Tempo, alternatives of the reported tempo (42) | 6 | 40 |
| Tempo, pads (4): refused | 2 | 2 |
| Tempo, four and five hits (3, reported only): refused | 0 | 0 |
| Root, no wrong root: weak fundamental (30), Reese (24), low-passed Reese (24), clean (9) | 30, 24, 24, 9 | 30, 24, 24, 9 |
| Root, octave candidates: weak fundamental, Reese, low-passed Reese | 0, 0, 0 | 30, 23, 24 |

**What fresh7 shows and does not show.**
- **Relative-key errors.** Every one of them (84 before) becomes a relative-pair answer.
- **The two new FAILs** are `KEY7-MAJOR-FROM-I-{B,F#}-I-iii-IV-V-square`. 0.3.0 refused them as ambiguous; 0.4.0 reports a relative pair that holds neither tonic: the dominant's key and its relative (F-D25).
- **The wrong answers left are profile errors outside the pair,** the same in both versions (F-D24): 58 minor loops read as the major key on their VII, and 39 major loops read as their IV or V key, all in loops where that chord is held twice or where V and IV dominate.
- **fresh7's three-hit files do not separate the tempo versions:** 0.4.0 refuses them too, on salience. The evidence for the three-hit rule is the development cases above.
- **Two 2-bar loops are refused in both versions:** `ks_a` at 167.5 and `ht5_b` at 173.5, 48 kHz (F-D22).
- **One Reese has no octave candidates:** 9 saws at ±28 cents, MIDI 40, refused as atonal (F-D27).

## Findings after the seventh increment

| ID | Status | Evidence | Next step |
|---|---|---|---|
| F-D21 three even hits get a tempo | **Fixed by the Review 02 policy in `tempo/0.4.1-proto`** | Development: fresh4 and fresh6 three-hit files refused (3 hits). fresh7 does not separate the versions | Port to C++ |
| F-D11 / F-D18 relative keys from the first chord | **Policy applied in `key/0.4.0-proto`**: reported as a pair | fresh7: 84 relative-key errors to 0, with 242 pair answers | Port to C++; ask the owner how a pair is shown (workflow) |
| F-D12 single notes get a key | Open (known failures, gating) | C++ report 1 of 12; Catch2 MIDI 29; fresh3 2 of 27; fresh7 3 of 24 | A single-series test that tolerates the release segment, on new fresh material |
| **F-D22** sparse loops refused | Open; **cause of the fresh6 case found** | fresh6 `ks_b` 174: 11 onsets, of which 5 are hits, all on the grid. The 6 that are not hits are offsets (tails cut by the next hit), about 0.67 of a 16th late, so alignment is 0.55. Isolated hits have the same onset latency for every voice (−19 ms), so per-voice latency is not the cause. fresh7: 2 loops refused | Compute the grid alignment over hits only, then validate on new material with the null set |
| **F-D24** (new) profile errors outside the relative pair | Open, all versions | fresh7: 58 minor loops read as the VII major key, 39 major loops as IV or V | Tonic evidence beyond the profile (chord-root histogram, cadence), on new fresh material |
| **F-D25** (new) a wrong relative pair where 0.3.0 refused | Open, `key/0.4.0-proto` | fresh7: 2 major I–iii–IV–V square loops (B, F#) | Keep the general ambiguity gate between the best key and the best key outside its pair |
| **F-D26** (new) bass evidence biased by window straddling | Mitigated (ratio 3) | fresh3 development: 6 wrong keys at ratio 2 | Count bass only in frames that do not straddle a chord change, or use a shorter bass window |
| **F-D27** (new) wide Reese refused, so no octave candidates | Open | fresh7: `ROOT7-REESE-40-9saws-28c-44100` atonal | Decide whether a refused root still reports candidates (the policy text says "preserve") |
| F-D8 pads get a tempo | Open; Review 02's policy says refuse without adequate rhythmic evidence | fresh7 2 of 4, all versions | A rhythm test for pads that keeps the gating loops; new fresh material |
| F-D16, F-D17 | Unchanged | — | F-D17's range stays with the owner |
| KI-64 refinement | `written-compare/0.2.0-proto` | Unit tests: a written octave physically present (partial ≥ −30 dB) is `written_octave_supported`; the other convention is never chosen this way | The lead decides adoption in `Resolve` |

Synthetic material only. These counts describe generated stimuli, not real libraries.

---

# Eighth increment (2 December 2026): C++ ports of the Review 02 versions, fresh8, tempo/0.4.2-proto

Every number below comes from generated material with the truth taken from the generator, or from the agreement of two implementations. None of it is evidence of musical accuracy on real material.

## Order of work

1. **C++ ports** of `key/0.4.0`, `tempo/0.4.1`, `root-note/0.4.0` and `written-compare/0.1.0` and `0.2.0` (`51361ac`). The C++ defaults are unchanged (E-116). See [PORT-VALIDATION.md](PORT-VALIDATION.md).
2. **The fresh8 generator, seeds and roles** were committed (`e9973d5`) before any method change of this increment. Their stimuli were checked with stub methods. fresh7 became development material.
3. **`tempo/0.4.2-proto`** (`90297e9`) was developed on original, fresh, dnb and fresh4 to fresh7, with a new null set.
4. **fresh8 was run once,** before and after, at `51361ac` ([records](validation/increment-8/)).

## tempo/0.4.2-proto (F-D22 candidate fix)

- **Cause, on development material.** The refused sparse loops have onsets that are not attacks: the ends of decaying samples, about 0.6 of a 16th off the grid. Example: fresh6 `ks_b` at 174 BPM has 11 onsets and 5 hits; its alignment is 0.55 over the onsets and 1.0 over the hits.
- **Change.** The sparse-loop test's grid alignment is computed over the hits only (0.4.1's attack test). The threshold stays 0.75.
- **The null set is new:** 500 files.
  - random drum hits: seeds 30000–30099;
  - white noise: seeds 30100–30119;
  - 437 of them are eligible.
  - The 99th percentile of the alignment is 0.75 over the onsets and over the hits alike; bar repetition's is 0.229. Neither rule accepts any file.
- **Development, against 0.4.1:**
  - fresh5 HT2: 20 → 30 of 32;
  - fresh6 SPARSE2: 35 → 36 of 36;
  - fresh7 LOOP: 40 → 42 of 42, ALT 40 → 42 of 42;
  - fresh4, dnb, fresh and original: no change.
  - No verdict moves from PASS to FAIL, and every counter-case keeps its verdict.

## fresh8, run once

| fresh8 group | Before (key/0.4.0, tempo/0.4.1) | After (key/0.4.0, tempo/0.4.2) |
|---|---|---|
| Self-checks PASS / FAIL | 343 / 146 | 343 / 146 |
| Tempo, sparse 2-bar loops (16) | 14 | 14 |
| Tempo, sparse 4-bar (8), straight (6) | 8, 6 | 8, 6 |
| Tempo, random hits and noise refused (11) | 11 | 11 |
| Tempo, three equal hits refused (12) | 12 | 12 |
| Tempo, pads refused (4; E-116: no tempo) | 2 | 2 |
| Tempo, four equal hits that get a tempo (12, reported only) | 8 | 8 |
| Tempo, five and six equal hits that get a tempo (12 each, reported only) | 12, 12 | 12, 12 |
| Key, minor loops with VII held longer (108): right / pair / refused / wrong | 5 / 0 / 9 / 94 | same |
| Key, major loops with IV or V held longer (108) | 50 / 0 / 11 / 47 | same |
| Key, I–iii loops (72) | 35 / 31 / 5 / 1 | same |
| Key, tonic held twice (72) | 72 / 0 / 0 / 0 | same |
| Key, controls (72) | 72 / 0 / 0 / 0 | same |

**What fresh8 shows.**
- **F-D22: tempo/0.4.2 rescues none of fresh8's refused loops.** No fresh8 verdict or measurement moves.
  - `ksg8_a` at 168.5 BPM (48 kHz): its alignment over the hits is 1.0, but its two bars differ, so bar repetition is 0.15 (< 0.17). That is a cause 0.4.2 does not address.
  - `ksg8_a` at 175.5 BPM gets 88.0, unsnapped: the estimate sits at the range's lower edge. This is the F-D17 kind of error (the range is the owner's).
  - Sparse loops in fresh8 otherwise pass.
  - **The 0.4.2 change is supported by development material only;** its fresh validation shows no effect.
- **F-D24 is confirmed on fresh material, and large.** key/0.4.0 reads 94 of 108 minor loops with VII held longer as another key, and 47 of 108 major loops with IV or V held longer.
- **F-D25:** 1 wrong of 72 I–iii loops.
- **F-D26 is not seen:** 72 of 72 right with the tonic held twice, at 0.5 to 0.9 s chords.
- **Four equal hits:** 8 of 12 get a tempo; the 4 refused are at 0.33 s spacing. **Five and six hits** always get one. This is for the reviewer (E-116).
- **Pads:** 2 of 4 get a tempo in both versions (F-D8, engineering since E-116).

## Findings after the eighth increment

| ID | Status | Evidence | Next step |
|---|---|---|---|
| F-D22 sparse loops refused | **Partly fixed on development material; no effect on fresh8** | 0.4.2: development +13 loops, no regression, null 0/437. fresh8: ksg8_a 168.5 refused on bar repetition (two different bars) | A two-bar (phrase) repetition next to the one-bar test, with its own null check; new fresh material |
| F-D24 profile errors outside the pair | **Open, confirmed** | fresh8: 94/108 VII-heavy minor, 47/108 IV/V-heavy major wrong | Tonic evidence beyond the profile, such as weighting chord roots by duration together with harmonic function; new fresh material |
| F-D25 a wrong relative pair | Open, small | fresh8 1/72 | As before |
| F-D26 bass straddling | Not seen on fresh8 | 72/72 | Keep the ratio of 3; recheck with shorter chords |
| F-D8 pads get a tempo | Open, engineering (E-116) | fresh8 2/4; fresh7 2/4 | A rhythm test for pads that keeps the gating loops |
| Four and five equal hits | For the reviewer (E-116) | fresh8: 4 hits 8/12, 5 hits 12/12, 6 hits 12/12 get a tempo | Reviewer decision |
| F-D17 range edge | Owner | fresh8 ksg8_a 175.5 → 88.0 | Owner's range |
| F-D12 single notes | Open, known failures (gating) | C++ report: the KEY3 and the new KEY4 row for MIDI 29 | As before |

Synthetic material only. These counts describe generated stimuli, not real libraries.

# Engineering checkpoint (2 December 2026) and the session of 14 December 2026: fresh9, set 0.5.0, fresh10

Every number below comes from generated material with the truth taken from the generator. None of it is evidence of musical accuracy on real material, and none of it is an untouched validation of set 0.5.0.

## Order of work

1. **fresh9** (`9247633`, 2 December): generator, seeds and roles for F-D12, F-D24, F-D25, F-D22, F-D8 and F-D27, committed before the versions it was to judge. fresh8 became development material.
2. **`key/0.5.0-proto`** (`c5a2b24`) and **`tempo/0.5.0-proto`** (`0f201dd`), developed on development matrices (fresh8's captured evidence for key; fresh4 to fresh8 for tempo). Set `0.5.0` = key/0.5.0, tempo/0.5.0, root-note/0.4.0, octave-check/0.2.0, frozen as committed.
   - key/0.5.0: full 0.5 s segments only in the harmonic-change and single-series tests (F-D12); the scale fit before the profile chooses (F-D24, F-D25).
   - tempo/0.5.0: with fewer than 8 onsets, a percussive energy share below 0.02 is not rhythmic (F-D8); a loop length whose alignment over at least 6 hits reaches 0.95 needs no bar repetition (F-D22).
3. **fresh9 verification** (14 December, `a3c0437`): **declared used.** Real methods (key/0.3.0, tempo/0.4.0, root-note/0.3.0, through `run()`'s default set) had processed its 25-record quick subset at least three times, two commit messages misdescribe what ran on it, and the workspace where the 0.5.0 versions were written is gone. Record: [fresh9-verification.md](validation/session-2026-12-14/fresh9-verification.md).
4. **fresh10** (`bc48eff`): committed before any later method version. It judges the **next** revision; `run()` refuses it with real methods on every set that exists at its commit (`FRESH10_NOT_FOR`). 611 records, seeds from 21000, stimulus fingerprint `sha256:d68ef39e…` over 581 calls (stub check only).
5. **fresh9 run once as development material** (`b61f5c6`, at `9ca79af`), set `0.4.0+tempo0.4.2` against set `0.5.0`: [record](validation/session-2026-12-14/fresh9-development-run.md).

## fresh9, development evidence

| Group (finding) | 0.4.0 + tempo 0.4.2 | 0.5.0 |
|---|---|---|
| Non-tonic chord held longer (F-D24) | 142 of 216 wrong | 0 wrong (188 right, 28 refused) |
| I–iii loops (F-D25) | 37 of 72 wrong | 0 wrong (71 right, 1 refused) |
| Controls | 5 of 72 wrong | 0 wrong (36 right, 36 relative pair) |
| Single notes, detuned chords (F-D12) | 3 of 24 got a key | 0 of 24 |
| Pads, sustained chord (F-D8) | 4 of 9 got a tempo | 0 of 9 |
| Sparse loops whose bars differ (F-D22) | 17 of 28 not exact | 16 of 28 not exact |
| Wide Reese octave candidates (F-D27) | 5 of 30 missing | 5 of 30 missing (root-note/0.4.0 in both) |
| Straight, dense, null, three hits | all pass | all pass |
| Four and five equal hits (E-116, characterisation) | 8 of 8 get a tempo | unchanged |

Gating: 301 PASS / 213 FAIL → 493 / 21, 0 ERROR; 192 verdicts from FAIL to PASS, none the other way.

## Findings after the session of 14 December

| Finding | Status | Evidence | Next |
|---|---|---|---|
| F-D12 single notes get a key | **Fixed in key/0.5.0 on development evidence**; the C++ gating rows for 0.3.0 and 0.4.0 stay failing | fresh9: 0/24 | fresh10 with the next revision |
| F-D24 keys outside the pair | **Fixed in key/0.5.0 on development evidence** | fresh9: 0/216 wrong; fresh8's remaining case (i–VII–i–VII vamps) is not in fresh9 | fresh10 has vamps |
| F-D25 a wrong relative pair | **Fixed in key/0.5.0 on development evidence** | fresh9: 0/72 | fresh10 |
| F-D8 pads get a tempo | **Fixed in tempo/0.5.0 on development evidence** | fresh9: 0/9 | fresh10 |
| F-D22 sparse loops | **Open; cause moved to the snap stage** | fresh9: 14 loops within 0.038–0.285 BPM but unsnapped (seam correlation 0.24–0.66 < 0.7 when the two bars differ); 2 at 7:8 and 2:3 | A seam test over the whole phrase (two bars) for sparse loops, with its own null check |
| F-D27 no candidates for a refused wide Reese | **Open** | fresh9: 5/30 (11-saw ±36 cents atonal; low-passed MIDI 45 not single pitch) | A root-note revision that reports octave candidates from the partials when it refuses |
| Four and five equal hits | For the reviewer (E-116) | fresh9: 8/8 get a tempo | Reviewer decision |
| F-D17 range edge | Owner | unchanged | Owner's range |

Synthetic material only. These counts describe generated stimuli, not real libraries.

# Session of 14 December 2026, continued: set 0.6.0 (tempo/0.6.0-proto, root-note/0.5.0-proto) and its fresh10 run

Synthetic material only. Development record: [revision-0.6.0-development.md](validation/session-2026-12-14/revision-0.6.0-development.md); freeze: [FREEZE.md](validation/session-2026-12-14/fresh10-run/FREEZE.md).

## Order of work
1. fresh10 committed (`bc48eff`) before any work on this revision.
2. `tempo/0.6.0-proto` (F-D22, the phrase-level seam test) and `root-note/0.5.0-proto` (F-D27, candidates when refused), developed on the original, fresh and dnb matrices, fresh3 to fresh9 and generated sets (`6fe58f7`). A first tempo draft was rejected on a new stress null (it added 16 wrong exact tempos).
3. Set `0.6.0` frozen (`24ea638`).
4. fresh10 run once on set `0.6.0` (`c01ab8b`, [records](validation/session-2026-12-14/fresh10-run/)).

## Development evidence (set 0.5.0 -> 0.6.0)
- No verdict moved from PASS to FAIL in any development matrix.
- fresh9 (development since 14 December): 493 -> 504 of 514 gating rows. Six 4-bar loops whose bars differ are now snapped exactly; five refused wide Reese basses now carry octave candidates.
- fresh7: 878 -> 879 (the original F-D27 case).
- Stress null of 200 near-whole-beat excerpts: wrong exact tempos 63 -> 63; loops exact 106 -> 107 of 120.

## fresh10, run once

The run: `svrun.sh fresh10` with [run-fresh10.sh](validation/session-2026-12-14/fresh10-run/run-fresh10.sh) at `24ea638`, in a clean clone.
- The stub-only fingerprint check matched first; then one real run, 06:24:38–06:28:25 UTC, exit 1.
- Environment: Linux x86-64, Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1.
- **Gating: 508 PASS, 87 FAIL, 0 ERROR of 595.** Characterisation (four and five equal hits, reported only, E-116): 14 of 16 get a tempo.
- fresh10 is used from now on.

| Group (finding) | Result | What it says about set 0.6.0 |
|---|---|---|
| TEMPO10-SPARSE4, 4-bar loops whose bars differ (F-D22) | **8 / 8** exact | The phrase-level seam test holds on untouched material |
| TEMPO10-SPARSE2, 2-bar loops (F-D22) | 17 / 20 | Open as declared: two one-phrase loops unsnapped (157.18 for 157, 164.88 for 165); one refused (`kd10_b` at 173) |
| TEMPO10-PAD, pads and a sustained chord (F-D8) | **11 / 11** no tempo | Holds |
| TEMPO10-STRAIGHT, DENSE, NULL, THREEHITS | 6/6, 6/6, 11/11, 8/8 | No regression |
| KEY10-I-iii (F-D25) | **0 / 72** wrong (36 right, 36 pairs) | Holds |
| KEY10-CONTROL | 0 / 72 wrong | Holds |
| KEY10-NONTONIC-HELD (F-D24) | **43 / 216 wrong**: III–III–VII–i 36/36 (read as the VII key, e.g. A# major for C minor); i–iv–iv–VI 7/12 (triangle only) | **Not fixed.** fresh9's 0/216 did not carry over to progressions whose chords fit three keys' scales |
| KEY10-VAMP (F-D24) | **36 / 72 wrong**: I–V–I–V 36/36 (read as the V key); i–iv–i–iv 0/36 | **Not fixed** for major two-chord vamps |
| KEY10-SINGLE (F-D12) | 3 / 24 get a key: the detuned maj7, minor and sus4 chords (harmonic change 0.17–0.41); all 20 single Reese notes refused | **Partly fixed**: single notes yes, detuned chords no |
| ROOT10-WIDE and WIDE-LP candidates (F-D27) | **29 / 30** | Fixed for refused notes |
| ROOT10-WIDE-37-12saws-40c | Gate ok, root **56** (37 + 19: the third harmonic); candidates [44, 56, 68] | **New finding F-D29**: a wrong root with gate ok, not a refusal (the decision is root-note/0.3.0's, unchanged since) |
| ROOT10-CLEAN | 9 / 9 | Holds |

These are synthetic results. They show where the methods fail on material they were not developed on. They are not
real-world musical accuracy.

## Findings after fresh10

| Finding | Status | Evidence | Next |
|---|---|---|---|
| F-D12 | Single notes fixed; **detuned chords open** | fresh10 3/4 chords get a key | A one-chord test beside the single-series test |
| F-D22 | **Fixed for loops of two phrases or more**; open for one-phrase loops | fresh10 8/8 and 17/20 | A length-error measure for one-phrase loops (with F-D28) |
| F-D24 | **Open** | fresh10 79/288 wrong (III–III–VII–i, I–V–I–V) | Tonic evidence when several scales fit equally: refuse or report the ambiguity instead of choosing by profile |
| F-D25 | Fixed (fresh10 0/72) | | |
| F-D8 | Fixed (fresh10 11/11) | | Four and five hits: the reviewer (E-116) |
| F-D27 | Fixed for refusals (fresh10 29/30) | | |
| F-D28 (new) | **Open**, medium | Stress null: 63/200 near-whole-beat excerpts snapped to a wrong exact tempo, every version | A seam test that measures the length error |
| F-D29 (new) | **Open**, medium | fresh10: a wide Reese (12 saws ±40 cents, MIDI 37) reported as MIDI 56, gate ok | Octave-and-fifth check in the root-note decision; candidates that include sub-harmonics |

The next revision needs new untouched material (fresh11), committed before it.

## Order of work (set 0.7.0)
1. fresh11 committed (`4f54120`) before any work on this revision; `run()` refuses it on every set that existed then.
2. `key/0.6.0-proto` (F-D24 scale ambiguity, F-D12 one chord), `tempo/0.7.0-proto` (F-D28, the hits' grid phase) and `root-note/0.6.0-proto` (F-D29, a harmonic of one detuned series), developed on the original, fresh and dnb matrices, fresh3 to fresh10, the stress null and generated draws (`e2fd3c5`; [development record](validation/session-2026-12-14/revision-0.7.0-development.md)). Rejected on development evidence: a grid-regression tempo check (no separation) and a first one-chord rule (it refused 26 scale melodies).
3. Set `0.7.0` frozen (`dfc30d8`).
4. fresh11 run once on set `0.7.0` ([records](validation/session-2026-12-14/fresh11-run/)).

## Development evidence (set 0.6.0 -> 0.7.0)
- fresh10 (development since its run): 508 -> 592 of 595 gating rows; the 3 left are one-phrase sparse loops (F-D22).
- fresh8: 462 -> 488 of 489 (the i-VII-i-VII vamps of F-D24 now refused as `scale_ambiguous`).
- Stress null: wrong exact tempos 63 -> 39 of 200; loops exact 107 -> 107 of 120, none wrong.
- **Cost, recorded:** key/0.6.0 refuses 216 right keys on the development key records (2,514). Two exact-key records of the fresh matrix move from PASS to FAIL (I-IV-V-I with weak dominant third and fifth). The method's policy is no key rather than a wrong key.

## fresh11, run once

The run: `SV_PRIORITY=high svrun.sh fresh11` with [run-fresh11.sh](validation/session-2026-12-14/fresh11-run/run-fresh11.sh) at `dfc30d8`, in a clean clone.
- The stub-only fingerprint check matched first; then one real run, 12:42:12–12:47:17 UTC, exit 1 (raw records `16d6128`).
- Environment: Linux x86-64, Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1.
- **Gating: 693 PASS, 18 FAIL, 0 ERROR of 711.** Characterisation (four and five equal hits, reported only, E-116): 16 of 16 get a tempo.
- fresh11 is used from now on.

| Group (finding) | Result | What it says about set 0.7.0 |
|---|---|---|
| KEY11-SCALE-AMBIG, loops whose chords fit two scales (F-D24) | **0 / 216 wrong** (215 `scale_ambiguous`, 1 `atonal`) | Fixed, by refusal |
| KEY11-VAMP, two-chord vamps (F-D24) | **0 / 144 wrong** (all `scale_ambiguous`) | Fixed, by refusal |
| KEY11-I-iii (F-D25) | 0 / 72 wrong: 66 right, 6 refused | Holds |
| KEY11-CONTROL | 0 / 72 wrong: 68 right, 4 refused | Holds; the refusals are the coverage cost |
| KEY11-SINGLE, notes and detuned chords (F-D12) | **28 / 28 refused** (8 chords) | Fixed |
| ROOT11-WIDE and WIDE-LP (F-D27, F-D29) | **30 / 30** no wrong root (10 right, 2 pitch class only, 18 refused), candidates 30 / 30 | Holds; no wrong root. The new series-harmonic rule did not fire on this material |
| ROOT11-CLEAN | 9 / 9 | Holds |
| TEMPO11-EXCERPT, near-whole-beat excerpts (F-D28) | **8 / 40 wrong exact** | **Partly fixed, as declared**: 5 of the 8 start on a beat (offset 0); 3 do not (offsets 0.11, 0.81 and 1.18 s) |
| TEMPO11-SPARSE4, 4-bar loops whose bars differ (F-D22) | 6 / 8 exact | Two kd11_b loops: phrase seam 0.85 and 0.76, below 0.98 (diagnosis below) |
| TEMPO11-SPARSE2, one-phrase loops (F-D22) | 13 / 20 | Open as declared: 5 unsnapped within 0.28 BPM, 2 refused |
| TEMPO11-NULL, random hits and noise | **10 / 11** | **New finding F-D30**: random hits (7 onsets, all hits) got 92.86 BPM, unsnapped; they passed the rhythm gate at its edge (recorded family salience 0.2013, threshold 0.2) |
| TEMPO11-PAD, STRAIGHT, DENSE, THREEHITS | 11/11, 6/6, 6/6, 8/8 | Hold |

**Diagnosis after the run** (fresh11 used; nothing tuned for set 0.7.0).
- The eight SPARSE4 loops and twenty SPARSE2 loops were run again with tempo/0.6.0 and 0.7.0 ([diag11.py](validation/session-2026-12-14/fresh11-run/diag11.py), [output](validation/session-2026-12-14/fresh11-run/diag11.txt), 5 s). No snap differs between the two versions.
- The grid-phase check vetoed none of them; each phase lay within 2 ms of the reference.
- The two failures are 0.6.0's: the phrase seam of kd11_b's loops is 0.85 and 0.76.

These are synthetic results. They show where the methods fail on material they were not developed on. They are not
real-world musical accuracy.

## Findings after fresh11

| Finding | Status | Evidence | Next |
|---|---|---|---|
| F-D24 | **Fixed on untouched data, by refusal** | fresh11 0/360 wrong | Coverage: 216 right keys refused on development material, 10 on fresh11 |
| F-D12 | **Fixed on untouched data** | fresh11 8/8 detuned chords refused | |
| F-D29 | No wrong root on untouched data | fresh11 30/30; the rule did not fire there | A failing case on new material would test it |
| F-D28 | **Partly fixed** | Null 63 -> 39 / 200; fresh11 8/40 wrong exact | Excerpts that start on a beat need a length-error measure |
| F-D22 | Open for one-phrase loops and for 4-bar loops whose phrase seam is below 0.98 | fresh11 13/20, 6/8 | |
| F-D30 (new, low) | **Open** | fresh11 random hits got 92.86 BPM (unsnapped) at the gate's edge | The rhythm gate's margin for few onsets |
| F-D17 | Owner | | |
