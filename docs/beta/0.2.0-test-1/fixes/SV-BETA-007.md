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
@TESTS@

## Not verified
Recorded breaks. Loosely played or badly trimmed loops do worse; section L gives the numbers.

## Owner retest
None in this build: nothing changes on screen. If the reviewer approves it, scan the 172 BPM break again and look at its Analysis tab.
