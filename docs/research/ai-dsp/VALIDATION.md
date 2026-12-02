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
| **F-D8** (new) | Policy question, both versions | 1 of 4 seeded pads (triangle, 0.9 s chords) gets a tempo of twice its chord rate. Regular chord changes are a pulse | Owner: should pad loops get a tempo? A pad gate needs a defined expectation first. Reclassified as characterisation before the recorded runs |
| **F-D9** (new) | Consequence of F-D6 | The analysis frame grows from 79.8 to 86.4 ms, so sounds shorter than that are `too_short`: the 80 ms closed hat is refused for that reason instead of `atonal`. It is refused either way | Accept, or choose the floor from the file's length |
| **F-D10** (new) | Open, 0.2.0 | A 0.6 s Reese at 28.9 Hz (MIDI 22, ±15 cents) is refused (`atonal`): the only miss of 560 in the fresh sweep | Characterise sub-30 Hz detuned layers further |

All of this is synthetic and says nothing about real libraries.
