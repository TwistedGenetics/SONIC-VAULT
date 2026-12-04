# Stream E: similarity (evidence for Independent Review 03)

**Written by Stream E on its branch**, as the lead asked (2 December 2026, 10:50 London). It is not merged into `develop` by the stream.

## 1. Reviewed commit

- **Branch:** `phase-5/similarity`.
- **Reviewed commit:** `141a1f6` (code, tests, results and documents). This file is committed directly on top of it and changes nothing else. Every figure and test result below was produced on this branch, and each result file names the commit it ran at.
- **Last commit with CI:** `8f1e5df`, pushed by the lead at 12:30. Stream E pushes `141a1f6` and this file itself, from 12:35 on.
- **Develop merged:** `origin/develop` at `3ef2a95` (merge `cabf2c6`), which brings Review 02, D-35 and E-115.

## 2. Source paths

| What | Path |
|---|---|
| C++ module (no GUI; never included by `sv_engine`, `sv_dsp` or `sv_render`) | `modules/sv_similarity/` (`module.cmake`, `include/sv/similarity/*.h`, `src/*.cpp`) |
| C++ tests and the measurement program | `tests/streams/similarity.cmake`, `tests/streams/similarity/` (tests, `bench_similarity.cpp`, `fixtures/`) |
| Python prototypes, references and evaluations | `prototypes/similarity/` (results in `prototypes/similarity/results/`) |
| Reference-Mac benchmark package (part A) | `prototypes/similarity/reference-mac/` |
| Migration proposal 11 | `schema/proposed/E-near-duplicates.sql` |
| Documents | `docs/research/similarity/` (ARCHITECTURE, RESULTS, TRADEOFFS, REFERENCE-MAC-BENCHMARK-PLAN, DECODER-CHANGE-CARRY-OVER, SIMILARITY-MAP, LICENCES, MOCK-EMBEDDING-PROVIDER, ADR drafts E1 and E2), `docs/streams/E-similarity.md` |

## 3. CI

**Current runs** (read with `gh` from the stream's session). The table lists the runs at `82cfd0d`; the runs at `8f1e5df`, the head the lead pushed at 12:30, follow it:

| Run | Workflow | Result |
|---|---|---|
| 46828747243 | Build and test (pull request #7) | **success**: macOS arm64 app and tests, macOS ThreadSanitizer, Linux sanitizers, Linux GUI screenshots, Windows x64 |
| 46828740516 | Stream checks (push) | **success** |
| 46828747174 | Phase 0 checks | **success** |

**At `8f1e5df`:**
- Stream checks 46881416840: **success**.
- Phase 0 checks 46881424537: **success**.
- Build and test 46881424547: **cancelled**, superseded by the next push.

**At `61c79f0`** (this package's first commit; code identical to `8f1e5df`):
- Stream checks 46884199906: **success**, with all stream tests under the sanitizers and the Python prototypes.
- Build and test 46884212207: queued when this correction was written. A later push supersedes it.

**Failures since Review 01:**
- **Run 46821268047** (Build and test at `c9d20c7`) **failed** in the Linux sanitizer job's "Sanitizer reports" step.
  - The cause was a UBSan report in `modules/sv_audio_io/src/Readers.cpp:613`, a null pointer passed to `memcpy`. That is Stream A's code, fixed on `develop` by PR #9 (`990487a`). It is not Stream E's code.
  - The same step listed the third-party SQLite report (KI-71) as a warning.
  - The next run, after `develop` was merged (46828747243), passed.
- **The Windows failures** of run 46794824855 (Review 01 era: shared temporary names, files removed under readers) were fixed. The Windows job has passed in every Build and test run since `7f43594`.

## 4. Failures, exclusions and skips

| Item | Where | Status |
|---|---|---|
| Failing tests | C++ and Python | **none** at `141a1f6` (§6) |
| ctest exclusions | `tests/streams/similarity.cmake` | **none.** Parity tests carry the `print-on-pass` label (printed on every platform); nothing is excluded |
| Skipped: `MigrationOrderTests` | Python, `test_schema_proposal.py` | Skips when Stream D's proposal 10 is not in the tree, which is the case on this branch and in CI. Reported as a skip, never a pass. **Run in this increment** with D's file read from `origin/phase-4/ai-dsp` at `29bf7e3`: passes, migrations 7→11 and 8→11 with D's 10 before or after |
| Skipped where FFmpeg is absent | Python, `test_fingerprint.py` (MP3 round trip) | **skipped in CI** (no FFmpeg on the runner); runs in the sandbox (FFmpeg 6.1.1) |
| Python prototype tests in CI | `prototypes/similarity/test_*.py`, 73 tests | **run in CI** by the stream checks job "Python prototypes (pinned requirements, unittest)". At `61c79f0` (run 46884199906): 73 run, OK, **2 skipped**: `MigrationOrderTests` (no D file) and the MP3 round trip (no FFmpeg). Correction: an earlier draft of this file said they were not in CI |
| Measurement programs | `sv_similarity_bench` (modes `index`, `compare`, `generate`, `fingerprint`, `idmap`, `pitchinv`, `pitchvar`) | built by CI, never run by it. Every figure in §7 came from a hand run, recorded with its commit and environment |

## 5. Contract and format versions

| Contract or format | Version | Use in Stream E |
|---|---|---|
| C1 PCM access | `pcm-access/1.1` | `pitchInvariantSummary` and `preparePitchVariantItem` read only `sv::contracts::PcmSource`: the first 11 s, in blocks. The source's errors are passed through |
| C2 embedding | `embedding/1.1` | `C2.h` aliases `sv_contracts`. `inputHash` = `<pcmHash>/<preprocessing>`, split at the first `/`. The mock provider is keyed by the PCM hash |
| C5 provenance | `provenance/1.0` | Method versions are recorded in near-group provenance and index metadata (migration 11) |
| Methods (register rows on `develop`) | `fingerprint/0.1-proto`, `near-duplicate/0.1-proto`, `pitch-variant/0.1-proto`, `pitch-invariant-summary/0.1-proto`, `fp-summary/0.1-proto`, `ann-index/{bruteforce-f16,ivfpq,ivfflat-f16}-0.1-proto` | All `0.1-proto`; none reaches a beta |
| **New this increment** (register rows proposed) | `ann-index/hnsw-f16-0.1-proto`; generator `sv-e-cpp-space/1`; file format `SVHN` v1 | — |
| Files | `SVIP` v1, `SVIF` v1, `SVVS` v1, `SVHN` v1; `sv-e-bench-vectors/1`, `sv-e-pitch-pool/2`, `sv-e-pitch-pairs/1` | Index files are caches: checksummed, they refuse other vectors, and they are rebuilt rather than migrated |

## 6. Tests run in this increment (sandbox: shared 2-core x86-64 VM, Linux, GCC 13.3)

Machine for everything below: the sandbox, a shared 2-core x86-64 VM running Linux, with GCC 13.3. The code is that of `8f1e5df` (unchanged at `141a1f6`).
- **C++ suite.** `tools/dev/locked-build.sh ctest --test-dir build/local -R similarity -j2`: **58/58 passed**, including the 9 `print-on-pass` parity tests:
  - fingerprint;
  - mock embeddings;
  - float16;
  - index parity;
  - pitch-invariant vector;
  - pitch-variant check, with both restorers.
- **Sanitizers.** `UBSAN_OPTIONS=halt_on_error=1 ASAN_OPTIONS=halt_on_error=1:detect_leaks=1 tools/dev/locked-build.sh ctest --test-dir build/local-asan -R similarity`: **58/58 passed**. `LastTest.log` has 0 lines matching `runtime error:` or ASan/LSan errors (the check CI's sanitizer step makes).
- **Python suite.** `OPENBLAS_NUM_THREADS=1 python3 -m unittest discover -s prototypes/similarity -p 'test_*.py'`: **73 run, 72 passed, 1 skipped** (`MigrationOrderTests`, for want of D's file).
  - **The skipped test, run separately:** with `SV_D_PROPOSAL` set to D's proposal (from `origin/phase-4/ai-dsp` `29bf7e3`), `MigrationOrderTests` **passes**.
- **Measurement programs**, run by hand:
  - `compare` at 100k, at `d513037`, about 60 minutes;
  - `generate` at 20k: deterministic, with exact search finding recall@10 0.999 against its truth;
  - `compare` at 20k with `--train` and `--build-repeats` (smoke).
- **Earlier increments' parity runs** (split 501, through C1 and the index) are in RESULTS.md §4.2 and §4.3. They were not repeated here: their code did not change, apart from the pitch relationships, which the C++ tests cover.

## 7. Measurements (provisional: generated vectors, sandbox, not the reference Mac)

**At 100k:** one run, at `d513037`, in a loaded sandbox (load average 2 to 5.5). Five repeats per setting; recall was identical in every repeat. Detail: RESULTS.md §3.8 and `results/cpp_compare_four_indexes_100000.json`.

| Index | Recall@10 | p50 ms (median of 5) | Memory | Build | Insert |
|---|---|---|---|---|---|
| Exact, float16 | 0.9994 | 85 | 103 MiB | 0.4 s | 1.8 µs |
| IVF-Flat, nprobe 16 / 32 / 64 | 0.963 / 0.979 / 0.986 | 6.7 / 10.8 / 21.7 | 101 MiB | 36-54 s | 1.7 µs (merge 0.7 s) |
| IVF-PQ64 re-rank 500, nprobe 16 / 32 / 64 | 0.942 / 0.956 / 0.963 | 0.9 / 1.6 / 1.7 | 10.3 MiB | 142-160 s | 1.3 µs (merge 0.6 s) |
| HNSW (own), M 16, efConstruction 200, ef 64 / 128 / 256 | 0.938 / 0.969 / 0.983 | 2.1 / 3.8 / 7.6 | 119 MiB | 584-671 s | 6.3 ms |

**Persistence.** Every index loads with identical answers, warm and cold. Cold loads took 0.07 to 0.58 s, after eviction verified at 0 % resident; the hypervisor's cache is not controlled.

**At 1M:** only Review 01's provisional single runs (IVF-PQ). Nothing new was run at 1M in this increment.

**The draft target is not met at 1M.** The draft 95 % recall@10 target stays, and the current provisional one-million-vector results do not meet it:
- IVF-PQ64 with re-rank 500: recall@10 0.815 to 0.882 at 1M (Review 01 figures, one run, generated vectors).
- No index has been measured at 1M on real embeddings or on the reference Mac.
- The production index is **not** chosen from these synthetic results (Review 02; E-115).

## 8. Migration compatibility (migration 11, `schema/proposed/E-near-duplicates.sql`)

- **Base schema.** Applies on `develop`'s schema 8 (migrations 0002 to 0008). The proposal tests pass: 15, with integrity, history and refusal rules, all run in this increment.
- **With Stream D's proposal 10.** 7→11 and 8→11, with D's 10 before or after 11, pass (`MigrationOrderTests`, D's file from `origin/phase-4/ai-dsp` `29bf7e3`).
- **With every allocated proposal on schema 8** (ad hoc check, this increment): the proposals were read from `origin/phase-2/library-organisation` `dca1c75` (B, 9), `origin/phase-4/ai-dsp` `29bf7e3` (D, 10) and `origin/phase-6/export` `045f53d` (F, 12).
  - They apply cleanly in the orders B-D-E-F, B-E-D-F and F-E-D-B.
  - `integrity_check` returns ok, with 0 foreign-key violations, on an empty database.
  - This is not a test in the tree; adding it is a proposal for the lead, who owns migrations.
- **Data safety.** 11 refuses to drop an embedding or feature vector (tested). Samples keep being removable with their library (tested). Nothing in 11 deletes or changes sample rows (tested).
- **Carry-over columns** (`carried_from`; end reasons `carried_over` and `now_audio_identical`) are in 11. The conservative rule that would write them is a proposal (§9).

## 9. Limitations

- **Generated data only.** Every figure comes from generated vectors or generated audio. There are no real embeddings (they wait for Stream D's model), no owner-judged sets, and no figure from the reference Mac.
- **One shared sandbox.** Latencies vary with other agents' load; the load average is recorded in every result.
  - **Cold cache.** The page-cache eviction is verified (0 % resident), but the hypervisor's own cache is not controlled, so "cold" reads here are not cold disk reads.
  - **macOS.** The macOS package cannot measure cold cache without administrator rights, and says so.
- **HNSW** is an own implementation, measured for the study only. The library candidates (USearch, hnswlib, FAISS) are proposals with licences to verify, not fetched (LICENCES.md §3.1).
- **1M not run in this increment** (the sandbox's memory guideline). The 1M figures are still Review 01's provisional single runs.
- **Pitch variants** (B-13):
  - L6: notes of the same patch match;
  - exact ties at 1.0 are decided by rounding (a margin is proposed for the next method version);
  - not tested on real material.
- **Decision carry-over** across decoder changes is a design and a tested rule prototype. No scanner hook or schema exists yet.

## 10. Independent acceptance criteria (proposed for Stream E; met or not, with evidence)

| # | Criterion | Status |
|---|---|---|
| E-AC1 | Four duplicate kinds and two pitch relationships are kept apart in code, schema and labels. "Similar sound" is never a duplicate group; "Repitched copy" and "Same sound, other note" are never grouped | **Met in tests** (`test_kinds.cpp`, `test_pitch_variant.cpp`, `test_schema_proposal.py`) |
| E-AC2 | Nothing is removed, moved or merged automatically: no file operation or sample write in `sv_similarity`, and suggestions carry no action | **Met in tests** (source scan in `test_kinds.cpp`; `automaticAction = false`; schema tests) |
| E-AC3 | C++ equals the Python references within tolerances stated before each run (fingerprint, pitch-invariant vector, pitch-variant check, indexes) on macOS, Windows and Linux | **Met on Linux in the sandbox; in CI green at `82cfd0d`** (full matrix). Stream checks green at `8f1e5df` and `61c79f0`; the full matrix for this head is pending |
| E-AC4 | No ASan, UBSan or LeakSanitizer report in Stream E's code, with `halt_on_error=1` | **Met in the sandbox at `141a1f6`** (§6); CI sanitizer job green at `82cfd0d` |
| E-AC5 | ANN recall@10 ≥ 0.95 against exact search on **real** embeddings at 1M, within the draft memory and latency budgets, **on the reference Mac** | **Not met; not measurable yet** (no model; the generated-vector 1M results do not meet it) |
| E-AC6 | Similarity recall@10 and near-duplicate precision on **owner-judged** sets (Phase 5 exit) | **Not started** |
| E-AC7 | Index and vector files refuse damaged, truncated or mismatched content | **Met in tests** (`test_index_file.cpp`, `test_vector_store.cpp`, `test_hnsw.cpp`) |
| E-AC8 | Tools that read a library database read a copy, never write the source, and send nothing | **Met in tests** for `export_embeddings.py` (generated databases only) |
| E-AC9 | Pair decisions survive decoder changes only with audio-identical evidence, otherwise go to review, and are never deleted | **Rule prototype tested** (`test_carry_over.py`); scanner hook and schema not built |

## 11. What changed since Review 01 (`73bcec1`)

| Increment | Changes |
|---|---|
| 3rd | C2 1.1 adopted; sorted id index; IVF-PQ files; migration 11 per distinct audio; carry-over proposal v1 |
| 4th | IVF-Flat; migration 11 after D's review (E-106); the Windows file rule |
| 5th | Shared row-id and delta component (identical answers and files); read-only `export_embeddings.py` |
| 6th | Pitch-variant prototype (B-13) as its own kind |
| 7th | Pitch-invariant candidate vector; the L6 proposal ("Repitched copy" and "Same sound, other note") |
| 8th | Pitch-invariant vector in C++ from C1, through `BruteForceIndex` (bit-identical vectors) |
| 9th | Pitch-variant check in C++ with r8brain; "related" recall |
| 10th (this) | See below |

**This increment (Review 02):**
- the two pitch relationships, separately identified in C++;
- the HNSW licence proposals and an own HNSW;
- the four-index comparison: warm and cold, repeats, persistence, rebuild, incremental;
- the C++ vector generator and the reference-Mac package;
- carry-over strategy v2 (conservative), with its rule prototype;
- the open gates (§12);
- this report.

## 12. Search-performance gates that are open (Stream E)

From the draft budgets (ARCHITECTURE.md §6.1, for the reference Mac) and the Phase 5 exit (doc 12):

| Gate | Status |
|---|---|
| ANN recall@10 ≥ 0.95 against exact, real embeddings, 1M | **open**; generated 1M below it |
| Find Similar (ANN plus exact re-rank), one query at 1M: p95 ≤ 50 ms | **open**; sandbox only, not on the reference Mac |
| End to end, including SQL filters and result rows: p95 ≤ 150 ms off the interface thread | **open**; needs integration |
| Resident memory of all similarity structures per model at 1M ≤ 256 MiB | **open**; sandbox only (IVF-PQ 118 MiB at 1M, Review 01) |
| Full index build at 1M ≤ 15 min, background | **open**; sandbox only |
| Incremental insert ≤ 1 ms amortised | **open**; sandbox only (§7) |
| Phase 5 exit: recall@10 on owner-judged sets; 1M benchmark (search, ANN query, memory) recorded | **open**; not started; part A package ready, part B waits for D |
| CI search-performance threshold (dashboard, "still owed") | **open**; the lead's CI. Phase 1's A-01 is the lead's and Stream A's (met on the reference Mac, subject to independent review) |

## 13. Open questions

**Engineering** (lead, Stream A, Stream D, reviewer):
1. Let the stream checks see Stream D's proposal 10 (for example `SV_D_PROPOSAL`), so `MigrationOrderTests` runs in CI instead of skipping, and install FFmpeg on the runner for the MP3 round trip.
2. A migration test applying every allocated proposal (9 to 12) together, owned by the lead.
3. The dependency register's "where" column for r8brain, which is now also used by `sv_similarity`.
4. HNSW candidates: which library, if any, to fetch for comparison. Their licences have to be verified from the releases first.
5. Stream A's scanner hook for successions with evidence; every shipped PCM-hash method kept computable; the method recorded per sample (carry-over v2).
6. The pitch-variant tie margin: a new method version, `pitch-variant/0.2-proto`.
7. When Stream D's model and preprocessing can feed part B.

**Owner** (product decisions; appearance and workflow kept apart):
- **Labels** (wording with the owner): "Identical file", "Same audio", "Near duplicate", "Similar sound"; "Repitched copy" and "Same sound, other note".
- **Pitch variants and kind 3.** Are pitch variants part of "Near duplicate" (B-13's wording), or separate, as proposed?
- **The "Same sound, other note" hint (workflow):** wanted or not, shown in the inspector only, never in result lists.
- **Carry-over (workflow).** Is a confirmed bulk "keep my earlier decisions" action wanted?
- **Draft budgets.** Approve or change §6.1: 256 MiB, p95 50 ms, 0.95.
- **When to run** the reference-Mac part A package, and later part B on the owner's library with the read-only exporter.
