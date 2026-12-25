# SV-BETA-007: Tempo of short loops

**State: a method exists and is measured. It is OFF in the app until the independent reviewer decides.** So in this build a
one-bar break above 120 BPM still gets no tempo.

## Symptom
A one-bar jungle break at 172 BPM, about 1.39 s long, was refused as too short.

## Cause
`tempo/0.4.0` refuses every file under 2.0 s (`minSeconds`, `modules/sv_analysis/src/ml_Tempo.cpp`). A one-bar loop is shorter than
that at any tempo above 120 BPM. Reproduced on generated loops: 51 of 51 one-bar loops under 2 s were refused.

## Change
`tempo/0.8.0`, beside the older versions. From 2 s up it is `tempo/0.4.0` unchanged. Below that it tests whether the hits really make
one bar; the length alone never gives a tempo. When half time and full time cannot be told apart, it says so and offers both.
Method, results, failures and questions: `docs/parallel/review-04/stream-2.md`, section L.

To switch it on: `suggestionTempoMethod = TempoMethod::v080` in `ml_SuggestionMethods.h`. The next scan then measures tempos again.

Commits: `e7d13834` (test sets), `5f3354fc` (method frozen), `1194a1fc` (C++), `c1b92f86` (the one run).

## Result on the untouched set (generated drums, not real-world accuracy)
One-bar loops under 2 s, 51 files: 30 right, 12 "both offered", 9 without a tempo, 0 wrong. Of 136 files that are not loops, 1 got a
wrong tempo. Files of 2 s or more: 0 results changed.

## Tests
- `tests/streams/ai-dsp/test_ml_dsp.cpp`, "tempo/0.8.0", passes: one-bar loops at 125, 140 and 174 BPM get their tempo; noise, silence and
  random hits of the same length get none; 16 longer loops are field for field as `tempo/0.4.0`. The older tempo tests also pass.
- `prototypes/ai-dsp/short_parity.py`: C++ against the Python reference on 254 development files, 0 differ (90 of 2 s or more).
- Full gui suite: 766 tests at `5426d494`: 762 pass. The 4 failures are the known gating ones, with the same failing values as in earlier
  suites: key/0.3.0 on one detuned note, the S-5 harness, its finding H1, and the AI/DSP port report.

## Not verified
Recorded breaks. Loosely played or badly trimmed loops do worse; section L gives the numbers.

## Owner retest
None in this build: nothing changes on screen. If the reviewer approves it, scan the 172 BPM break again and look at its Analysis tab.
