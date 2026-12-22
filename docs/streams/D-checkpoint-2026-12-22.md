# Stream D checkpoint, 22 December 2026, 08:59 UTC (D-53: D is now part of Stream 2)

Written when the lead paused Stream D's D-52 tasks. Everything below is implementation-reported; nothing is reviewer-accepted.

## Branches, commits, worktrees
| Branch | Head | State |
|---|---|---|
| `integration-work/D-d52` | this commit, on `e392b525` (origin/integration/2026-12-14) | pushed; worktree `/home/claude/sv-wt/int-D`; nothing uncommitted after this commit |
| `integration-work/D-app` | `0fb33142` | pushed; merged into integration (suggestion pass, cost item, key/0.6.0 package) |
| `phase-4/ai-dsp` | `f2141cab` | pushed; worktree `/home/claude/sv-wt/D`; methods, prototypes, fresh sets |
| `handover/2026-12-13/D` | unchanged | never delete or reset |

Local build: `/home/claude/sv-wt/int-D/build/local-gui` is from D-app (15 December), **stale** for this branch. No queue entry and no running job of D's (the key-matrix job started at 08:57 was stopped at 08:58 with no output).

## The five D-52 tasks: what is established
1. **The two failures (not started as a document; facts on record).**
   - `key/0.3.0: the opening bass ...` (`tests/streams/ai-dsp/test_ml_dsp.cpp`, the Reese MIDI 29, 5 saws, 20 cents check): frozen `key/0.3.0` reports F major for one sustained detuned note (F-D12); its last partial 0.5 s segment (the release) is not one harmonic series. The Python reference does the same, so it is the method, not the port.
   - `ai_dsp_port_validation_report`: 463 PASS / 2 FAIL / 0 ERROR of 465 gating rows; the two are `CPP-KEY3-SINGLE-reese-29-5saws-20c` and `CPP-KEY4-SINGLE-reese-29-5saws-20c`, the same case in key/0.3.0 and key/0.4.0.
   - Honest pass: none for the frozen versions (a frozen version is never edited). key/0.5.0 and 0.6.0 refuse this note (their Catch2 cases pass). The failures end only if the default moves to 0.5.0 or later (E-116, the reviewer's Q40) and the tests of 0.3.0/0.4.0 stay as records of the old versions; that is a reviewer decision, not D's. Nothing is missing in data, model or port.
2. **Accuracy against coverage (not measured beyond fresh11).** On record: fresh11, 532 records, synthetic: key/0.3.0 214 right / 243 wrong / 75 refused; key/0.6.0 134 / 0 / 398 (`docs/research/ai-dsp/key060-review/`). Written here but **never run, untested**: `docs/research/ai-dsp/key-accuracy-coverage/run_key_matrix.py` and `run_all.sh` (every frozen key version on the nine used key datasets, one JSON line per record with gate, answer, score, margin and class; about 22 CPU-minutes per version). Still to do: run it for 0.1.0 to 0.6.0, the tables, the curve over a post-hoc refusal threshold on margin and score (descriptive only), the recommendation.
3. **Real-world reference set procedure (not started).** Basis: `docs/research/ai-dsp/D-14-REFERENCE-SET-PLAN.md` (local-only tooling, hashes and opaque ids). To add: public-set licensing (register first), freeze and hash before any method runs, single-run rule, the dataset manifest, the leakage test. Owner question exists: D-6 in `docs/parallel/owner-questions/D.md`.
4. **Untouched sets (not verified from git history yet).** As far as the record says, **no key, tempo or root dataset is untouched now**:
   | Set | State |
   |---|---|
   | original, fresh, dnb, fresh3 to fresh8 | development material |
   | fresh9 | declared **used** on 14 December (`a3c0437`): real methods had processed its quick subset |
   | fresh10 | run once on set 0.6.0 (`c01ab8b`); development since |
   | fresh11 | run once on set 0.7.0 (`16d6128`); re-run for the key comparison on 15 December; development since |
   A new set (fresh12) must be committed before any next method revision. The lead's wording "fresh9 is untouched" is out of date.
5. **Jungle and Drum & Bass tempo (not started; nothing written to disk).** Plan: a generated set per mode in `prototypes/ai-dsp` (octave: 160–175 full-time, above the 176 edge, half-time patterns, loops written at 80–87; chopped; grain-timestretched; swung ghosts; sparse intros; pitched-up), classified right / octave error / other level / wrong / refused for tempo/0.4.0 (the app's) and 0.7.0. Known already: F-D17 (above 176 BPM reported at half), F-D22, F-D28. Owner question D-2 covers the range setting.

`docs/parallel/review-04/stream-D.md` does not exist yet.

## Dependencies
- Q40/D-1 (key version), D-2 (tempo range), D-6 (reference set), D-7 (model evaluation): owner or reviewer.
- Stream A owns `app/`, `Scanner.cpp`, `Stages.cpp`; its hook `SuggestionControl::onlySamples` is in D's `ml_Suggestions`.

## Traps in D's modules
- **Frozen versions are never edited.** A change of output is a new version with a set committed before it (rule 13). `suggestionKeyMethod` and friends in `ml_SuggestionMethods.h` set the stage version: changing one re-measures every file.
- **Two tests fail on purpose** (above). Do not move them to characterisation, tag them or skip them.
- `run_validation.run()` refuses fresh10 and fresh11 on older version sets; calling a validator directly bypasses that. Only do it for used sets and say so.
- The cost optimisations in `ml_Spectral.cpp` and `ml_Partials.cpp` use `thread_local` caches and must stay bit-identical: `test_cost_identity.cpp` and the two "stores exactly what the reference computation stores" cases guard them.
- Suggestions are assertions under their own subjects with confidence NULL; resolution must never read them (rule 4 tests in `test_app_suggestions.cpp`).
- Parity (`prototypes/ai-dsp/port_parity.py`) compares C++ with Python; agreement is consistency, not correctness.
