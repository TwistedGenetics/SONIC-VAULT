# Stream D: AI and DSP, Review 03 evidence

**Branch:** `phase-4/ai-dsp`. Pull request into `develop`: #6. This package was written by the stream on 2 December 2026, after Review 02 (D-35, E-115).

## 1. Exact commits

- **Reviewed head:** `8cbad37`. It holds all code, records and docs of this increment. This file is committed on top of it, and that commit changes nothing else.
- **Review 01 package head:** `5f1d295`.
- **`develop` merged:** `783f565` (merge commit `989396b`). It contains Review 02, D-34, D-35 and E-115.

## 2. Source paths (all stream-owned)

| Area | Paths |
|---|---|
| Python prototypes and harness | `prototypes/ai-dsp/svproto/{key,tempo,pitch,signals,spectral,classify,validation}.py`; `prototypes/ai-dsp/{run_validation,reproduce_baselines,reference_bounds,port_parity}.py`; tests `prototypes/ai-dsp/test_*.py`; pins `prototypes/ai-dsp/requirements.txt` (NumPy 2.5.3, SciPy 1.18.1, scikit-learn 1.9.1) |
| C++ DSP ports | `modules/sv_analysis/include/sv/analysis/ml_*.h`, `modules/sv_analysis/src/ml_{Spectral,Tempo,Key,OctaveCheck,Partials,RootNote}.cpp` |
| C2 provider, registry, runtime | `modules/sv_ml/` (`Embedding.h`, `Registry.h`, `Result.h`, `Runtime.h`, `testing/`, `src/`) |
| C++ tests and tools | `tests/streams/ai-dsp/{test_ml_dsp,test_embedding_contract,test_registry}.cpp`, `Synth.h`, `ai_dsp_cli.cpp`, `ai_dsp_report.cpp`; `tests/streams/ai-dsp.cmake` |
| Model pipeline (D-13 skeleton) | `tools/model-pipeline/` |
| Schema proposal | `schema/proposed/D-ml-registry-and-provenance.sql` (migration 10) |
| Records and docs | `docs/research/ai-dsp/` (`VALIDATION.md`, `PORT-VALIDATION.md`, `ARCHITECTURE.md`, `SURVEY.md`, `FINDINGS-REPORT.md`, `validation/`); `docs/streams/D-ai-dsp.md` |

## 3. CI

- **Runs on `628c3e1`** (pushed by the lead at 12:30; the code is the same as `8cbad37`, which adds docs and records only):
  - Build and test: `46881434850`;
  - Stream checks: `46881413118`;
  - Phase 0 checks: `46881434792`.
- **They were queued or running when this was written.** The dashboard has their result.
- **Expected failures, intended:**
  - the Catch2 test case "key/0.3.0: the opening bass gives natural-minor loops their key; one detuned note has none" (2 assertions, MIDI 29);
  - the ctest `ai_dsp_port_validation_report` (one gating row), on every platform that runs them.
  - Both are the restored F-D12 cases (section 4); they are not to be made green.
- **Previous green run:** `46833841651`, Build and test, at `29bf7e3`, before the restoration.

## 4. Failures, exclusions and skips (all of them)

**Gating failures, known and reported:**
- **C++ analytic report: 319 PASS, 1 FAIL, 0 ERROR of 320.**
  - The FAIL is `CPP-KEY3-SINGLE-reese-29-5saws-20c`: `key/0.3.0` reads F major. F-D12 is open.
  - The 12 single-note rows were moved to characterisation in the fourth increment, after one failed. They are gating again.
- **Catch2:** 25 of 26 test cases pass; 43,816 of 43,818 assertions pass. The 2 failures are the restored MIDI 29 single-series checks (gate `ok` and no single series).
- **Python validation runs exit 1 wherever a self-check fails,** and all of these are recorded:
  - fresh7, after: 107 FAIL;
  - fresh3 with set 0.4.0: 33;
  - dnb: 5;
  - fresh: 9;
  - original: 1.
  - The fresh7 failures, by group:
    - key loops, 97 (F-D24) and 2 (F-D25);
    - single notes, 3 (F-D12);
    - loops refused, 2 (F-D22);
    - alternatives missing on those 2 refused loops, 2;
    - pads that get a tempo, 2 (F-D8);
    - Reese with no candidates, 1 (F-D27).

**Characterisation rows** (reported, never gating; each role was set before its first result unless stated):
- **C++:**
  - 22 rows, 18 PASS and 4 FAIL. The FAILs are the four 2-bar pattern-6 sparse loops, F-D22.
  - These rows are the short tempo excerpts (F-D7) and the sparse loops. Both groups were characterisation from their first run.
- **Python:**
  - the fresh3 MAJOR-FROM-VI group (36, a policy question until Review 02);
  - fresh6 THREEHITS (3);
  - fresh7 FEWHITS (3: four and five hits get a tempo; the policy covers three);
  - fresh7 clean-tone candidates (9);
  - the long-standing `*-CANDIDATES` and SV-R04 rows of the earlier matrices.

**Rows that changed role after a result, ever:**
- **The pad "no tempo" check:** moved to characterisation, then restored as gating. This is why `fresh-0.2.0` reproduces with role differences.
- **The 12 C++ single-note rows:** moved to characterisation, now restored to gating.
- **The Catch2 MIDI 29 check:** replaced by MIDI 33, now restored, with MIDI 33 kept beside it.
- **No other row.**

**Skips:**
- `test_port_parity` is skipped when `SV_AI_DSP_CLI` is not set. The stream CI job sets it, so a missing CLI there is an error.
- `test_reference_bounds`'s port check is skipped without the CLI.
- `test_schema_proposal`'s other-proposal tests skip when the pinned B or E commit is absent (shallow clone). `SV_REQUIRE_OTHER_PROPOSALS=1` turns that into a failure.

**Exclusions:** none. No sanitizer suppression. No test filtered out of ctest.

## 5. Method versions

Every version below is selectable and frozen once recorded. The defaults are in bold.

| Method | Python prototype | C++ (`sv_analysis`) |
|---|---|---|
| tempo | 0.1.0, 0.2.0, 0.3.0, 0.3.1, 0.4.0, **0.4.1-proto** (new) | 0.2.0, 0.3.1, **0.4.0** |
| key | 0.1.0, 0.2.0, 0.3.0, **0.4.0-proto** (new) | 0.2.0, **0.3.0** |
| root-note | 0.1.0, 0.2.0, 0.3.0, **0.4.0-proto** (new) | **0.3.0** |
| pitch-track / polyphony / octave-check | 0.1.0, **0.2.0-proto** | **0.2.0** |
| written-compare (KI-64) | 0.1.0, 0.2.0-proto (new, used when candidates are given) | — |
| classifier / dsp-features | 0.1.0-proto (evaluation machinery only) | — |

- **Not ported yet:** the three new Python versions.
- **What applies in C++:** the C++ defaults keep the behaviour that the Review 02 policy table marks as not meeting a policy: the first-chord rule in key, three hits in tempo, and no octave candidates in root-note. VALIDATION.md has the table, policy by policy.
- **Proposed register rows:**
  - `tempo/0.4.1-proto`, `key/0.4.0-proto`, `root-note/0.4.0-proto`, `written-compare/0.2.0-proto`;
  - the record of `reproduce_baselines.py` and `reference_bounds.py` as validation tools.

## 6. Contract versions

- **C2 `embedding/1.1`** (lead header): implemented and unchanged. Two additions are proposed for `embedding/1.2` (ARCHITECTURE.md §6):
  - decoder name and version recorded beside a stored vector;
  - an optional `Region { startFrame, frameCount }`, outside `inputHash`, so that C1 matching and `comparable()` are unchanged.
- **C1 `pcm-access/1.1`:** consumed. Its PCM hash is the identity of every embedding.
- **Untouched:** `provenance/1.0` and the other contracts.

## 7. Migration compatibility (migration 10)

- **`schema/proposed/D-ml-registry-and-provenance.sql`.** It uses `declared_preprocessing` (E-106) and adds `ml_models` registry state, `ml_calibrations`, `ml_training_runs` and the `analysis_stages` rebuild.
- **Tests (`prototypes/ai-dsp/test_schema_proposal.py`):**
  - it applies on top of `schema/migrations/0002`–`0008`;
  - migrations 10 and 11 apply in either order;
  - 9, 10 and 11 apply in every order, reading B's proposal at `1450e9b` and E's at `483330c` read-only;
  - the Phase 1 user-protection triggers survive.
- **The Python suite run for this package covers these tests;** its result is in section 9.
- **Nothing is destructive:** the stage table is rebuilt with its rows kept, and there is no `DROP` of user data.
- **Ownership:** the lead owns migrations. Nothing in `schema/migrations/` or `sv_db` was edited.

## 8. Limitations

- **Synthetic material only.** Every result comes from this repository's generators.
- **Accuracy:**
  - Reproduction of the frozen baselines shows that the methods still give their recorded results.
  - Parity shows that the C++ computes what the Python computes.
  - Neither is evidence of musical accuracy, on real material or otherwise.
  - Real-library evaluation needs the owner's D-14 reference set and D-16 acceptance criteria. Neither exists yet.
- **Thresholds.** They are provisional and were chosen on development matrices. Each validation matrix was committed before its method and run once.
- **fresh7 is now used up.** The next method change needs new fresh material.
- **Platform.** The Python records come from one machine, Linux x86-64, with pinned packages. The C++ reports come from GCC RelWithDebInfo; the other platforms run them in CI.
- **Key/0.4.0 trade-off.** On fresh7, 242 answers are relative pairs: no single key. That is the honest answer for loop-symmetric diatonic progressions, and it is less informative than a guess.
- **No genre method and no personal-learning code exist.** Their Review 02 rules are recorded as design rules (ARCHITECTURE.md §7–8).

## 9. Tests run for this package

Results as run in this session.

**Python and C++ suites:**
- **Python prototypes:** `SV_AI_DSP_CLI=build/local/tests/sv_ai_dsp_cli python -m unittest discover -s prototypes/ai-dsp -p 'test_*.py'` at `628c3e1`: **100 tests OK**, none skipped. This includes parity through the CLI, the migration 10/11 and 9/10/11 order tests, the bound references, and the fresh7 structure test.
- **ctest, Stream D set** (`tools/dev/locked-build.sh ctest --test-dir build/local -R "<the 26 Catch2 case names>|ai_dsp"`) at `628c3e1`: **25 of 27 pass**. The 2 failures are the intended ones: the key/0.3.0 Catch2 case and `ai_dsp_port_validation_report`.
- **Catch2:** `./build/local/tests/sv_tests_ai_dsp "[ai-dsp]"` at `628c3e1`: 25/26 test cases pass; 2 assertions fail (section 4).
- **ASan and UBSan:** `build/asan`, `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ASAN_OPTIONS=halt_on_error=1:detect_leaks=1`, at `8cbad37`.
  - Catch2: the same 2 assertion failures (43,816 of 43,818).
  - Report: 319 of 320 gating rows, the same FAIL.
  - No sanitizer output in either.
- **Analytic report:** `./build/local/tests/sv_ai_dsp_report` at `9983338`: 319/1 of 320 gating rows; exit 1.
- **Parity:** `python prototypes/ai-dsp/port_parity.py --cli …` at `9983338`: 514/514.

**Records:**
- **Reproduction:** `python prototypes/ai-dsp/reproduce_baselines.py --out DIR` at `d8c56bc`, clean tree: 15/16 identical. The 16th differs in role and reason only (section 4).
- **Bound references:** `python prototypes/ai-dsp/reference_bounds.py --cli … --out docs/research/ai-dsp/validation/port` at `ae59c17`: all references inside the bounds.
- **fresh7:** run once at `a46ff0e`, clean tree, with `--version 0.3.0+tempo0.4.0` and `--version 0.4.0`: 577/302 → 772/107.

**C++ build warnings:** the Stream D targets build without warnings. The full build shows `-Wmissing-field-initializers` warnings in `modules/sv_audio_io/src/Readers.cpp` (Phase 1 code, merged from `develop`, not this stream's).

## 10. Independent acceptance criteria (proposed; for the reviewer to check without the stream's help)

These test the stream's claims, not product readiness: there are no product thresholds yet (D-16).

1. **The frozen baselines reproduce.** `reproduce_baselines.py` gives 15/16 identical. The only differences allowed are the role and reason of the four `TEMPOF-GATE-pad-*` rows in `fresh-0.2.0`, with equal measured values and verdicts.
2. **fresh7 reproduces.** Run with `--version 0.4.0 --matrix fresh7 --reproduce docs/research/ai-dsp/validation/increment-7/fresh7-after/validation.json`, and the same for `before` with `0.3.0+tempo0.4.0`. Both must be identical on the same pinned packages.
3. **The restored gating fails exactly as reported:**
   - `sv_ai_dsp_report` exits 1, with exactly one gating FAIL, `CPP-KEY3-SINGLE-reese-29-5saws-20c`;
   - Catch2 fails exactly the two MIDI 29 assertions.
4. **The bound references stand.** `test_reference_bounds` passes: SciPy and the filter design lie inside both bounds and match the record.
5. **Each policy is met by the versions the table names.** The unit tests that show it:
   - `TestPoliciesVersion041` (tempo);
   - `TestPoliciesKeyVersion040` (a loop and its rotation get the same answer in 0.4.0 and different answers in 0.3.0);
   - `TestPolicyRootVersion040`;
   - `TestWrittenNoteWithCandidates`.
   - The reviewer should also check the table's "do not meet" column against the frozen versions.
6. **No accuracy claim is made anywhere in the stream's documents.** Search them for any claim of real-world accuracy.

## 11. What changed since Review 01 (`5f1d295`)

- **Methods (Python), all on development matrices with a fresh matrix run once each:**
  - `key/0.3.0-proto`: F-D11, F-D12;
  - `root-note/0.3.0-proto`: F-D15;
  - `tempo/0.3.0`, `0.3.1` and `0.4.0-proto`: F-D7, F-D14, F-D20, F-D22, F-D23;
  - this increment: `tempo/0.4.1`, `key/0.4.0`, `root-note/0.4.0` and `written-compare/0.2.0`.
- **C++ ports:** `key/0.3.0`, `root-note/0.3.0` with `pitch-track` and `polyphony/0.2.0`, and `tempo/0.3.1` and `0.4.0`. Parity grew from 226 to 514 fixtures.
- **Contract work:** C2 1.1 adopted. E-106 (`declared_preprocessing`), with the migration-order tests.
- **Validation matrices:**
  - dnb: Review 01;
  - fresh3 through fresh6;
  - fresh7, Review 02.
- **Review 02 in this increment:**
  - the single-note gating restored;
  - all baselines reproduced, with a script;
  - the bounds' references kept and tested;
  - the policy table per version;
  - the identity, personal-learning, genre and user-label rules recorded.

## 12. Open questions

**Engineering, for the stream and the lead** (no product decision needed):
- **F-D12:** single notes still get a key (known failures).
- **F-D22:** sparse loops. The cause of the fresh6 case is found: offset onsets off the grid. The next step is alignment over hits only, on new fresh material.
- **F-D24:** profile errors outside the relative pair: 97 on fresh7, in both versions.
- **F-D25:** a wrong relative pair where 0.3.0 refused (2).
- **F-D26:** the bass evidence is biased by window straddling.
- **F-D27:** a refused wide Reese reports no octave candidates.
- **C++ ports** of the three new versions.
- **For the lead:**
  - whether to adopt `written-compare/0.2.0` in `Resolve` (KI-64);
  - the `embedding/1.2` proposals (decoder provenance, region identity).

**For the owner** (appearance, workflow or policy):
- **F-D17:** the tempo range, unchanged.
- **How a relative-pair key is shown and filtered:** for example "A minor or C major", and whether a pair answers a key search for either key. This is a workflow question.
- **F-D8:** pads with regular chord changes. Review 02's rule (no confident tempo without adequate rhythmic evidence) points to refusing them. The stream asks whether the owner treats that as settled.
- **Whether four or five equal hits should get a tempo.** The policy names three; fresh7 reports four and five as getting one.
