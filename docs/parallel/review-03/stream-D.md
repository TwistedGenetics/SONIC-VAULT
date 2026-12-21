# Stream D: AI and DSP, Review 03 evidence

**Branch:** `phase-4/ai-dsp`. Pull request into `develop`: #6. This package was written by the stream on 2 December 2026, after Review 02 (D-35, E-115).

**Updated 14 December 2026:** see [Session of 14 December 2026](#session-of-14-december-2026) at the end (code head `b73a371`). Sections 1 to 12 describe the package of 2 December.

**Updated 15 December 2026 (D-51):** see [Session of 15 December 2026](#session-of-15-december-2026-d-51-integration-workd-app) at the end: Stream D's analysis in the integrated app, branch `integration-work/D-app`.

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

## Session of 14 December 2026

Recovery session after HANDOVER-2026-12-13 (D-49 priority 3, D-50). **Head of this package:** the commit that adds this
section; the code head is `b73a371`.

### Recovered
- `handover/2026-12-13/D` (`0000133`): the six uncommitted files of the C2 `embedding/1.2` adoption, restored as working
  changes on `1e3d80d`. Reviewed, finished (stale 1.1 comments, ARCHITECTURE.md §6), tested and committed as `7f2513b`.
- The branch history, unshallowed (278 commits back to `719f527`), for the fresh9 check.

### Decisions recorded here
- **Lead, 14 December 2026 (schema owner):** proposal 10 does **not** touch `embeddings`. Migration 11 (Stream E) is the
  single definition of that table, including the C2 1.2 identity storage (`region_start`, `region_frames`, `decoder`, the
  CHECK) as in E's handover version. Proposal 10 records the requirement in a comment; D's provider tests use the contract
  and mock storage. Reason: E's migration 11 drops and recreates the table, so columns added by 10 would be lost (10 then 11)
  or collide (11 then 10). Commit `9ca79af`, with `test_embeddings_left_to_migration_11`.
- **fresh9 declared used** (rule 13, HANDOVER §6): [record](../../research/ai-dsp/validation/session-2026-12-14/fresh9-verification.md), `a3c0437`.

### Commits
| Commit | What | CI |
|---|---|---|
| `a3c0437` | fresh9 verification record; declared used | docs, `[skip ci]` |
| `bc48eff` | fresh10 generator, seeds and roles; refusal on existing sets; `--structure-only` | code |
| `9ca79af` | proposal 10 leaves `embeddings` to migration 11 | code |
| `b61f5c6` | fresh9 run once as development material (records) | docs, `[skip ci]` |
| `7f2513b` | C2 `embedding/1.2` adoption | code |
| `b73a371` | C++ ports key/0.5.0, tempo/0.4.2, tempo/0.5.0; parity harness; Catch2 cases | code |
| (the commit adding this section) | parity record; VALIDATION.md, PORT-VALIDATION.md, stream doc, this section | docs, `[skip ci]` |

### Tests run
- **Python prototypes** (`python -m unittest discover -s prototypes/ai-dsp -p 'test_*.py'`, the tree that became `bc48eff` and `9ca79af`): **115 OK, 2 skipped** (parity without the CLI). Again at `b73a371` in a clean clone with `SV_AI_DSP_CLI` set: **115 OK, none skipped** (222.7 s), parity and the bound references included.
- **Schema proposal** (`test_schema_proposal`, at `9ca79af`): 9 OK, including 10/11 in both orders and 9/10/11 in every order (B at `1450e9b`, E at `483330c`).
- **C++** (`svbuild.sh D libs`, `svtest.sh D libs -R <the 33 D case names>|ai_dsp_port_validation_report`; GCC RelWithDebInfo, system SQLite 3.45): 35 tests matched (one is the contracts suite's C2 case). Before the correction: 32 pass; 3 fail: the two intended gating failures and the new key/0.5.0 case (its premise, corrected before commit `b73a371`). After the correction (`svtest.sh D libs -R "^key/0.5.0|^tempo/0.4.2|^C2 "`): 6 of 6 pass. So at `b73a371`: 33 of 35 pass, the 2 failures are the intended ones.
- **Analytic report:** 463 PASS, 2 FAIL, 0 ERROR of 465 gating rows (the KEY3 and KEY4 MIDI 29 rows, F-D12), unchanged; characterisation 32 / 4 of 36.
- **Parity:** quick 218/218 (64 of the new versions); full, at `b73a371`, clean clone: **1,075 of 1,075** (295 new: key/0.5.0 111, tempo/0.4.2 92, tempo/0.5.0 92), [record](../../research/ai-dsp/validation/port/parity.md).
- **fresh10 structure check** (stubs only): 611 records, 0 ERROR, fingerprint `sha256:d68ef39e…` over 581 calls, twice.
- **fresh9 development run** (`9ca79af`, clean clone): gating 301 / 213 → 493 / 21, 0 ERROR.
- **Not run locally:** ASan, UBSan and TSan builds (shared build queue); CI's Linux job runs the stream tests with sanitizers.

### Pushed and CI
- **Push 1 (CI), 01:47 UTC:** `1e3d80d..b73a371` (six commits, two of them `[skip ci]`), after `git fetch` and the ancestor
  check (fast-forward, no rebase).
- **Runs at `b73a371`:** Phase 0 checks `49193871869` **success**; Stream checks `49193861218` (Python prototypes **success**;
  Linux x64 all stream tests with sanitizers 203 / 205); Build and test `49193871878` (Linux GUI and screenshot regression
  **success**; Linux x64 with sanitizers 203 / 205; macOS arm64 211 / 213; macOS arm64 ThreadSanitizer 208 / 210; Windows
  x64 195 / 197).
- **Every failing job fails on exactly the two intended gating tests** (the key/0.3.0 MIDI 29 Catch2 case and
  `ai_dsp_port_validation_report`, whose only gating FAILs are the KEY3 and KEY4 rows, 463 / 465 on every platform). This is
  the same pattern as at `1e3d80d` (HANDOVER §5).
- **Sanitizers:** "No sanitizer reports in Sonic Vault code" on both Linux jobs; the SQLite UBSan reports (KI-71) are listed
  as before. No ThreadSanitizer report on macOS.
- **Gap, for the lead:** the CI step "C++ and Python port parity (Stream D)" in `stream-checks.yml` has no `if: always()`, so
  it is skipped whenever the ctest step fails, which the intended gating failures make permanent. Parity under the sanitizer
  build has therefore not run in CI since the gating rows were restored; locally it ran in the normal build only (1,075 / 1,075).
- **Push 2 (no CI):** this docs commit, `[skip ci]`.

### Open defects (severity as in HANDOVER §5)
- **Medium, open:** F-D22 (sparse loops with two different bars: not snapped, seam correlation 0.24–0.66 < 0.7; two at 7:8 and 2:3); F-D27 (refused wide Reese, no octave candidates).
- **Medium, fixed on development evidence only:** F-D12, F-D24, F-D25 (key/0.5.0) and F-D8 (tempo/0.5.0). Not confirmed on untouched data: set 0.5.0 has none; fresh10 judges the next revision.
- **Intended gating failures, unchanged:** the Catch2 key/0.3.0 MIDI 29 case and `ai_dsp_port_validation_report` (KEY3 and KEY4 rows).
- **For the reviewer:** four and five equal hits get a tempo (E-116). **Owner:** F-D17, relative-pair display and search, D-14.

### Owner questions (not blocking; work continues)
1. **D-14 reference-set plan** (`bb69597`, [plan](../../research/ai-dsp/D-14-REFERENCE-SET-PLAN.md) §9): approve or change the
   stratification targets (500 items, §3); agree that the manifest and all results stay on the Mac and only aggregate reports
   by opaque id are shared, if the owner chooses; the source-kind field and the rule that commercial items never train a
   shipped model; when to start, and whether to label in the Phase 1 Review tab before F-01 exists. Nothing runs on the
   owner's computer until the owner says so.
2. **Tempo range (F-D17):** the reported octave is 88–176 BPM, so 175.9996 BPM is reported as 88. Which range should a
   tempo be reported in (for example 85–175, 90–180, or per category, such as 160–180 for drum and bass)?
3. **Relative-pair keys:** key/0.4.0 and 0.5.0 report loop-symmetric material as a pair (fresh9: 36 of 72 controls). How is
   it shown (for example "A minor or C major") and does a pair answer a key search for either key?

### Next
1. The next revision (key, tempo with a phrase-level seam test for F-D22, root-note with candidates when refused for F-D27), developed on development material, fresh9 included.
2. fresh10 run once on that revision, recorded with its commit; C++ ports of it with parity.
3. D-13 on the reference Mac and D-14, both waiting for the owner.

### Continuation, 14 December 2026 (the lead's second list)

**Decisions recorded here**
- **Lead, schema option (a):** the chain is numbered and applied in order (9 B, 10 D, 11 E, 12 F). 11 depends on 10 (E's
  trigger reads `ml_models.state`). D's order test keeps all six permutations. It asserts that (B, D, E) applies and that
  (E, B, D) fails with exactly that trigger error. E is re-pinned to `567fd3f` (`6bfebda`).
- **Lead:** the single fresh10 run may use the high-priority queue lane; fresh10 must run exactly once.

**Commits**
| Commit | What |
|---|---|
| `9ac29bd` | merge of `develop` (`bca66e5`): parity steps under `!cancelled()` |
| `6bfebda` | schema: E re-pinned, dependency 11 → 10 recorded and tested |
| `6fe58f7` | `tempo/0.6.0-proto` (F-D22, phrase-level seam), `root-note/0.5.0-proto` (F-D27), set `0.6.0`, development records |
| `24ea638` | set `0.6.0` frozen for its single fresh10 run `[skip ci]` |
| `c01ab8b` | fresh10 run once: raw records `[skip ci]` |
| `29b988c` | C++ ports `tempo/0.6.0`, `root-note/0.5.0`; parity fixtures; Catch2 cases |
| (this commit) | parity record, VALIDATION.md, PORT-VALIDATION.md, stream doc, this section `[skip ci]` |

**Development of set 0.6.0, honestly**
- **A first tempo draft was rejected on development evidence.** It used a phrase seam ≥ 0.7 plus a grid rule for 2-bar
  loops. On a new stress null of 200 near-whole-beat excerpts it raised the wrong exact tempos from 63 to 79.
- **The frozen rule adds none:** phrase seam ≥ 0.98, 16 beats or more only.
- [Development record](../../research/ai-dsp/validation/session-2026-12-14/revision-0.6.0-development.md).

**fresh10, run once on the frozen set** (`c01ab8b`; svrun "fresh10", high-priority lane; 06:24:38–06:28:25 UTC)
- Gating: **508 PASS, 87 FAIL, 0 ERROR of 595.** Synthetic evidence, not real-world accuracy.
- Re-queued once before it ran. The first queue entry had a two-hour tool limit and could have been stopped mid-run.
  It was stopped while still waiting (no clone, no real method run). The record and the run directory were checked
  before and after: exactly one run.
- Results by finding (details in VALIDATION.md):
  - F-D22: 4-bar loops 8/8 exact; 2-bar loops 17/20.
  - F-D8: 11/11.
  - F-D25: 0/72 wrong.
  - F-D27: 29/30 candidates.
  - **F-D24 not fixed:** 79/288 wrong.
  - **F-D12:** detuned chords 3/4 get a key.

**Findings recorded in this package**
- **F-D28 (new, open, medium):** the bar-level seam test of every tempo version snaps near-whole-beat excerpts to a
  wrong exact tempo: 63 of 200 on the stress null (seeds 67100–67299).
- **F-D29 (new, open, medium):** fresh10 `ROOT10-WIDE-37-12saws-40c`, a wide Reese read as MIDI 56 (its third harmonic)
  with gate ok. A wrong root, not a refusal; the decision is root-note/0.3.0's, unchanged since.
- **Open from before:** F-D24, F-D12 (detuned chords), F-D22 (one-phrase loops), four and five hits (E-116 reviewer),
  F-D17 (owner).

**Tests and CI (continuation)**
- Development matrices (set 0.5.0 → 0.6.0, ten matrices): no verdict from PASS to FAIL ([tables](../../research/ai-dsp/validation/session-2026-12-14/revision-0.6.0-development/before-after/)).
- Python, affected modules (before the freeze): 97 OK.
- Python, full suite:
  - at `29b988c` without the CLI: 123 OK, 2 skipped;
  - with the CLI, clean clone: 123 OK, none skipped.
- C++ at `29b988c` (`svtest.sh D libs -R <the D case names>|ai_dsp_port_validation_report`): 35/37 pass; the 2 failures are
  the intended gating ones; the new tempo/0.6.0 and root-note/0.5.0 cases pass. Analytic report 463/465, unchanged.
- Parity at `29b988c`: 1,249/1,249 (174 new).
- Not run locally: sanitizer builds (shared queue); CI runs them.
- **Push (CI 1 of the 2 approved):** `ec9d13d..29b988c`, fast-forward after the ancestor check; the merge `9ac29bd` is
  kept.
- **CI at `29b988c`:**
  - Phase 0 checks `49243890219` **success**;
  - Stream checks `49243882888`: Python prototypes **success**; Linux x64 all stream tests with sanitizers 205/207, and
    the **parity step now runs** (`!cancelled()`): `test_quick_fixtures_agree` OK under the sanitizer build;
  - Build and test `49243890207`: Linux GUI and screenshot regression **success**; Linux x64 with sanitizers 205/207;
    macOS arm64 213/215; macOS arm64 ThreadSanitizer 210/212; Windows x64 197/199.
  - **Every failing job fails on exactly the two intended gating tests.** The analytic report is 463/465 on every
    platform (the KEY3 and KEY4 rows). "No sanitizer reports in Sonic Vault code" on both Linux jobs; KI-71 is listed as
    before; no ThreadSanitizer report.
- **Docs push (no CI):** this commit, `[skip ci]`. CI budget: both approved CI pushes are accounted for (`b73a371` earlier
  and `29b988c`).

### Continuation, 14 December 2026 (the lead's third list)

**Commits**
| Commit | What |
|---|---|
| `4f54120` | fresh11 matrix (generator, seeds, roles), committed before any method change; `run()` refuses it on all 12 sets that existed then |
| `e2fd3c5` | `key/0.6.0-proto` (F-D24, F-D12), `tempo/0.7.0-proto` (F-D28, partly), `root-note/0.6.0-proto` (F-D29); set `0.7.0`; development record; register rows |
| `dfc30d8` | set `0.7.0` frozen for its single fresh11 run `[skip ci]` |
| `16d6128` | fresh11 run once: raw records, unedited `[skip ci]` |
| `4a5d487` | C++ ports `key/0.6.0`, `root-note/0.6.0`, `tempo/0.7.0`; parity fixtures and parts; Catch2 cases |
| (this commit) | parity record, VALIDATION.md, PORT-VALIDATION.md, stream doc, this section `[skip ci]` |

**Development of set 0.7.0, honestly** ([record](../../research/ai-dsp/validation/session-2026-12-14/revision-0.7.0-development.md))
- **Rejected on development evidence:**
  - a grid-regression tempo check: it did not separate loops from the null's excerpts (study2);
  - a first one-chord rule: it refused 24 scale melodies of the original matrix and 2 of the fresh matrix.
- **Accepted cost (key/0.6.0).** On 2,514 development key records it removes 210 wrong keys and refuses 216 right ones,
  mostly loops of five or six pitch classes.
  - Two fresh-matrix exact-key records move from PASS to FAIL (KEYF-PROG G# major square and G major saw: refusals).
  - The used-level 0.2 was chosen because 0.16 would leave one of fresh10's wrong keys, and the method's policy is no key
    rather than a wrong key. **For the reviewer.**
- **Stress null (tempo/0.7.0):** wrong exact tempos 63 → 39 of 200; loops exact 107 → 107 of 120. No snap can be added.
- **Final development run** (original, fresh, dnb, after the freeze, as a confirmation): exactly the two predicted
  changes. Unit tests 105 OK.

**fresh11, run once on the frozen set** (`16d6128`; svrun "fresh11", high lane, 12:42:12–12:47:17 UTC; stub fingerprint
matched first)
- Gating: **693 PASS, 18 FAIL, 0 ERROR of 711.** Synthetic evidence, not real-world accuracy. fresh11 is used.
- **Key:** no wrong key anywhere.
  - Scale-ambiguous loops and vamps (F-D24): 0/360 wrong, all refused.
  - I-iii (F-D25): 66 right, 6 refused. Controls: 68 right, 4 refused.
  - Single notes and detuned chords (F-D12): 28/28 refused.
- **Root:** 30/30 wide Reese without a wrong root, candidates 30/30, clean tones 9/9. The series-harmonic rule (F-D29)
  did not fire on this material.
- **Tempo:**
  - Excerpts (F-D28): 8/40 wrong exact. Five of them start on a beat, the case declared open.
  - 4-bar loops (F-D22): 6/8. The two failures have phrase seams of 0.85 and 0.76, below 0.98. After the run,
    tempo/0.6.0 and 0.7.0 make the same snaps on all 28 sparse loops: the new check vetoed none.
  - 2-bar loops: 13/20 (F-D22, one phrase, open).
  - Random hits: 10/11. **New finding F-D30, low:** 7 hits at the gate's edge got 92.86 BPM, unsnapped.
  - Pads 11/11, three hits 8/8, straight 6/6, dense 6/6.

**Findings**
| Finding | Status |
|---|---|
| F-D24, F-D12 | Fixed on untouched data, by refusal (coverage cost recorded) |
| F-D29 | No wrong root on untouched data; not exercised there |
| F-D28 | Partly fixed |
| F-D22 | Open for one-phrase loops and some 4-bar loops |
| F-D30 | New, open |
| F-D17 | Owner |

**Tests and CI**
- Development runs and studies were queued through svrun. Each was about 10 minutes or less after the lead's rule; one
  study (study4, 35 min) ran before the rule was given.
- Python, affected modules (final code): 105 OK. Full suite with the CLI, clean clone at `4a5d487`: 136 OK, none
  skipped.
- C++ at `4a5d487` (`svtest.sh D libs -R` on D's case names): 31 matched, 29 pass. The 2 failures are the intended
  gating ones. The three new cases (key/0.6.0, root-note/0.6.0, tempo/0.7.0) pass. Analytic report 463/465, unchanged.
- Parity at `4a5d487`, clean clone, in three parts (`--part`): **1,563/1,563** (314 new: key/0.6.0 123, root-note/0.6.0
  84, tempo/0.7.0 107).
- **Shared queue incident.** From about 13:14 to 13:47 UTC the shared slot was blocked by an orphaned Xvfb that held
  the build lock (fd 9). It was found with lsof and reported. The lead stopped it and changed the wrappers to close
  fd 9 for every job.
- **Push (CI 1 of the 2 approved):** `042fcbf..4a5d487`, fast-forward after the ancestor check.
- **CI at `4a5d487`:**
  - Phase 0 checks `49311451854` **success**;
  - Stream checks `49311434956`: Python prototypes **success**; Linux x64 all stream tests with sanitizers 208/210,
    parity step `test_quick_fixtures_agree` OK;
  - Build and test `49311451958`: Linux GUI and screenshot regression **success**; Linux x64 with sanitizers 208/210;
    macOS arm64 216/218; macOS arm64 ThreadSanitizer 213/215; Windows x64 200/202.
  - **Every failing job fails on exactly the two intended gating tests.** The analytic report is 463/465 on every
    platform (the KEY3 and KEY4 rows). "No sanitizer reports in Sonic Vault code" on both Linux jobs; KI-71 is listed
    as before; no ThreadSanitizer report.
- **Docs push (no CI):** this commit, `[skip ci]`. One approved CI push remains unused.

## Session of 15 December 2026 (D-51, integration-work/D-app)

**Branch** `integration-work/D-app`, from the integration head `04dfa964` (all six streams, migrations 9 to 13). First
push `61a226a6` (the lead merged it into the integration branch locally at `b369f7ad`, 03:38 UTC).

**What the integrated app now does with Stream D's analysis** (before: no caller of `sv_ml` or the `ml_*` ports)
- Each scan in the app runs a suggestion pass after the decode pass (`ScanOptions::suggestions`): `tempo/0.4.0`,
  `key/0.3.0`, `root-note/0.3.0` and `octave-check/0.2.0` (on Phase 1's measured pitch), the last accepted defaults.
  Workers, cancel, pause and the SV-R26 worker limit are the scanner's. Audio is read again through C1 `PcmReader`;
  nothing is written if the PCM hash differs from the scan's. Files over 60 s are not read; their stages say why.
- Results are **suggestions**: assertions with source `dsp`, producer = method and version, confidence NULL (no
  calibrator), evidence with gate, raw score, `"calibrated": false`, `"evidence_kind": "dsp_measurement"`, input hash
  and decoder, under subjects that resolution does not read. No resolved attribute or label changes.
- Stages `tempo`, `key`, `root_note`, `octave_check` at the method versions: the Analysis tab's "Measured with" and
  Library Health show method and currency. Not decode stages: Phase 1's decode pass and upgrade tests are unchanged.
- Re-measured only when a stage is missing, failed or at another version, or the file was analysed again after it.
  The app's start-up update also counts outdated suggestions.
- The Analysis tab lists "Suggested from the audio (not applied)": value, method, raw score, "your value is kept",
  "older". Preview: [owner-questions/D-4-analysis-tab.png](../owner-questions/D-4-analysis-tab.png).

**Hooks in other streams' files (minimal, all marked "Stream D (D-51)")**
- `sv_library` (A/lead): `Library.h` (`ScanOptions::suggestions`, `ScanProgress::suggesting`, `suggestionTotal`,
  `suggestionDone`, `suggestionSeconds`), `Scanner.cpp` (the pass after the libraries' decode passes), `Stages.cpp`
  (four stages in `analysisStages()` and `currentStageVersion()`).
- `app/` (A): `AppModel` (scan option, start-up count, status text, suggestion rows), `Inspector` (the section, and
  `scrollToEnd()` for the preview), `Main.cpp` (evidence self-test check, `--suggestions-preview`, What Works text).
- `tools/svault` (`scan` and `bench-scan --suggestions`); `docs/parallel/TESTING-THE-INTEGRATED-BUILD.md` (the
  suggestions section, now 7a after the lead's merge).
- Stream D's own: `sv_analysis` `ml_SuggestionMethods`, `sv_library` `ml_Suggestions` (compiled through
  `modules/sv_ml/module.cmake`), `tests/streams/ai-dsp/test_app_suggestions.cpp` (`sv_tests_ai_dsp_app`).

**Tests** (local gui build of `cbf6fe42`, the code of `61a226a6`)
- `svtest.sh int-D gui -L suggestions`: **6/6 pass**, 23.99 s. Through the real scanner and the real schema (every
  migration) on generated files: values and versions stored (174 and 140 BPM loops, A minor, MIDI 45); every resolved
  attribute and label identical, column for column, to a scan without suggestions; **user_confirmed, user_override,
  locked and rejected (cleared value and rejected label) each kept byte for byte, timestamp included**, across a
  re-measurement of every suggestion and a full re-analysis; re-measured only on a method change or new audio, never
  re-decoding for Phase 1 (`remeasured` 0); a cancelled pass leaves files with all four stages or none; the
  content-type table.
- App checks (`svrun` "intD-appchecks", `61a226a6`, Linux, xvfb): screenshots against the Linux baselines **7/7 PASS,
  mean difference 0.0**; evidence self-test rc 0 with its new check ("made for 12 files by the rescan", four rows in the
  selected sample's Analysis tab); integration self-test rc 0 (47 ok lines); the preview rendered.
- Cost (recorded in
  [validation/session-2026-12-15](../../research/ai-dsp/validation/session-2026-12-15/suggestion-pass-cost.md)): 47 ms
  per short file and 355 ms per showcase file with two threads on the cloud VM. Owner question D-11.
- ThreadSanitizer (the pass adds a feeder thread and a pool): `svbuild.sh int-D tsan`, then `svtest.sh int-D tsan -L
  suggestions`: **6/6 pass, 0 ThreadSanitizer reports** (03:51 UTC). The build was deleted afterwards (disk rule).
- Full suite, `svtest.sh int-D gui` (all ctest tests of the gui build, 04:00 UTC): **601 of 604 pass**; the 3 failures
  are exactly the intended ones (key/0.3.0's F-D12 case, the editor S-5 harness, `ai_dsp_port_validation_report`).

**Owner questions:** [owner-questions/D.md](../owner-questions/D.md), D-1 to D-11 (the lead's package Q40 to Q49 holds
D-1 to D-10).

**Requests to the lead**
- Method-version register: the C++ rows `tempo/0.4.0`, `key/0.3.0`, `root-note/0.3.0`, `octave-check/0.2.0` are now
  "called by the app's suggestion pass (stored as suggestions, never applied)" instead of "not called by the app".
- No schema change: the stage names were already in migration 10's CHECK, and suggestion subjects are free text.

**Not done:** genre from audio (D-5) and personal learning (D-15 approved; it needs an embedding model, D-7); the
"Use suggestion" action (D-4). No new method revision was started.

### 15 December 2026, the lead's item of 04:08 UTC (cost of the suggestion pass; the key/0.6.0 package)

**Cost, with no result change** ([record](../../research/ai-dsp/validation/session-2026-12-15/suggestion-pass-cost.md))
- Test first (`b8210420`): the pass must store exactly what an independent reference computation stores (fixtures and
  the GUI showcase, all columns but timestamps).
- Profile (callgrind): FFTs 60–88 % of the pass's instructions, `sincos` for twiddles about 28 %, HPSS medians 26 % on
  loops, repeated partial analyses 23–42 %.
- Changes (`b85ca5ee`, `a91df539`, `sv_analysis` only, no method revision): FFT twiddles kept per thread; resampling
  filter designed once per rate pair; sliding-window HPSS medians; root-note's three analyses of the same audio reuse
  one. `test_cost_identity.cpp` checks each against verbatim copies of the code at `35b4055b`, bit for bit.
- Measured before and after in one `svrun` job, same machine and method, twice: short files 52 → 35 ms per file
  (about −34 %), showcase 401 → 208 ms (−48 %), 48 kHz loops 565 → 289 ms (−49 %). Every stored suggestion identical
  before and after (1,511, 65 and 118 rows, both runs).
- Full gui suite at `a91df539`: **607 of 610**, only the three intended failures; the analytic port report unchanged
  (463/465 gating, 32/36 characterisation).
- Proposed, not done (they change output): compute-time gating by content type; a real-input FFT.

**key/0.6.0 against key/0.3.0** ([package](../../research/ai-dsp/key060-review/README.md), for the reviewer; Q40/D-1)
- fresh11 (used), 532 records, frozen Python references, re-run of 0.6.0 equal to the recorded run in all 532:
  key/0.3.0 214 right, 243 wrong, 75 refused; key/0.6.0 134 right, 0 wrong, 398 refused. 0.6.0 refuses 120 that 0.3.0
  gets right (89 two-chord vamps, 24 minor III-i-VII-i loops) and corrects 21 that 0.3.0 gets wrong.
- The switch is one constant pair; what changes in the app is listed there. No switch made.

**Merged** `origin/integration/2026-12-14` (`1be11acd`, with Stream A's `SuggestionControl::onlySamples` hook) into
D-app at `1615c216`.
- Full gui suite on the merged tree (`1615c216` code, 05:59 UTC): **646 of 650 pass**. Failures: the three intended
  ones, and `integration, export in the app: a library folder as a ZIP; refusals before anything is written; Stop`
  (expects the ZIP named after the folder, "Drums", gets "Export"; and a pre-flight `destination_exists` that is not
  reported). That test and its code come with the integration branch (Stream F's export work); nothing of Stream D is
  involved. Reported to the lead.
