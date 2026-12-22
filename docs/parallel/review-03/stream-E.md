# Stream E: similarity (evidence for Independent Review 03)

**Written by Stream E on its branch**, as the lead asked (2 December 2026, 10:50 London). It is not merged into `develop` by the stream.

## 1. Reviewed commit

**Current (15 December 2026): see §16** (second item, branch `integration-work/E-app2`) and §15 (branch `integration-work/E-app`, D-51: similarity in the integrated app). **14 December 2026: see §14.** Code head `b5f4944`, full matrix green (Build and test 49218077238, Stream checks 49218069119); the documents and results commit that carries this file sits on top of it and changes no code. §2 to §13 below are the record of 2 December, kept as written, with the rows that changed since marked "14 Dec".

**Record of 2 December:**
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
| C1 PCM access | `pcm-access/1.2` (14 Dec; was 1.1) | `pitchInvariantSummary` and `preparePitchVariantItem` read only `sv::contracts::PcmSource`: the first 11 s, in blocks. The source's errors are passed through |
| C2 embedding | `embedding/1.2` (14 Dec; was 1.1) | `C2.h` aliases `sv_contracts`. `inputHash` = `<pcmHash>/<preprocessing>`, split at the first `/`. The mock provider is keyed by the PCM hash and records `decoder`. 1.2: an input is identified by `sameInput()` (inputHash and region; `EmbeddingCatalog`), the decoder is recorded, not compared. Storage: proposal 11's `embeddings` table (region and decoder columns), the single definition of that table (the lead's decision, 14 Dec) |
| C5 provenance | `provenance/1.0` | Method versions are recorded in near-group provenance and index metadata (migration 11) |
| Methods (register rows on `develop`) | `fingerprint/0.1-proto`, `near-duplicate/0.1-proto`, `pitch-variant/0.1-proto`, `pitch-invariant-summary/0.1-proto`, `fp-summary/0.1-proto`, `ann-index/{bruteforce-f16,ivfpq,ivfflat-f16}-0.1-proto` | All `0.1-proto`; none reaches a beta |
| **New this increment** (register rows proposed) | `ann-index/hnsw-f16-0.1-proto`; generator `sv-e-cpp-space/1`; file format `SVHN` v1 | — |
| **New 14 Dec** (register rows requested from the lead) | `pitch-variant/0.2-proto` (E-113 tie margin); `keep-decisions/0.1-proto` (D-46) | 0.1 stays frozen and the default. The HNSW insert optimisation keeps `ann-index/hnsw-f16-0.1-proto`: the same graph, shown by identical answers (§14) |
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
  - `generate` at 20k: deterministic (**INVALID figures, 14 Dec:** this was `sv-e-cpp-space/1` data, whose chunks repeated each other's rows; the recall it reported is not a result. Fixed in `b5f4944`; RESULTS.md §3.9);
  - `compare` at 20k with `--train` and `--build-repeats` (smoke; on `/1` data, so its figures are INVALID; the smoke's structural checks stand).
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
| E-AC1 | Four duplicate kinds and two pitch relationships are kept apart in code, schema and labels. "Similar sound" is never a duplicate group; "Repitched copy" and "Same sound, other note" are never grouped | **Met in tests** (`test_kinds.cpp`, `test_pitch_variant.cpp`, `test_schema_proposal.py`); 14 Dec: the six approved classifications (D-43 to D-45) in `Classification.h`, `test_classification.cpp` |
| E-AC2 | Nothing is removed, moved or merged automatically: no file operation or sample write in `sv_similarity`, and suggestions carry no action | **Met in tests** (source scan in `test_kinds.cpp`; `automaticAction = false`; schema tests) |
| E-AC3 | C++ equals the Python references within tolerances stated before each run (fingerprint, pitch-invariant vector, pitch-variant check, indexes) on macOS, Windows and Linux | **Met on Linux in the sandbox; in CI green at `82cfd0d`** (full matrix). 14 Dec: **full matrix green at `567fd3f`** (run 49196195551, macOS arm64, Windows, Linux); pitch-variant 0.2 on split 501: 0 verdicts differ (§14) |
| E-AC4 | No ASan, UBSan or LeakSanitizer report in Stream E's code, with `halt_on_error=1` | **Met in the sandbox at `141a1f6`** (§6); CI sanitizer job green at `82cfd0d`. 14 Dec: workspace ASan + UBSan 68/68, 0 report lines, at `567fd3f`'s code; CI sanitizer jobs green at `567fd3f` |
| E-AC5 | ANN recall@10 ≥ 0.95 against exact search on **real** embeddings at 1M, within the draft memory and latency budgets, **on the reference Mac** | **Not met; not measurable yet** (no model; the generated-vector 1M results do not meet it) |
| E-AC6 | Similarity recall@10 and near-duplicate precision on **owner-judged** sets (Phase 5 exit) | **Not started** |
| E-AC7 | Index and vector files refuse damaged, truncated or mismatched content | **Met in tests** (`test_index_file.cpp`, `test_vector_store.cpp`, `test_hnsw.cpp`) |
| E-AC8 | Tools that read a library database read a copy, never write the source, and send nothing | **Met in tests** for `export_embeddings.py` (generated databases only) |
| E-AC9 | Pair decisions survive decoder changes only with audio-identical evidence, otherwise go to review, and are never deleted | **Rule prototype tested** (`test_carry_over.py`); 14 Dec: the confirmed "Keep my earlier decisions" engine (D-46) in C++ with preview, digest-checked confirmation, undo and an audit trail in proposal 11 (`test_keep_decisions.cpp`, `test_schema_proposal.py`). Scanner hook (Stream A) and interface not built |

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

## 14. Session of 14 December 2026

**Recovered.** Worktree recreated at `5be083e` with the 31 handover files of `handover/2026-12-13/E` (`d378bfc`) restored as untested working changes; `develop` `5f76010` merged (`761e14b`: documents and `tools/ci/ci_by_commit.py` only). Decisions D-43 to D-47 applied; D-49 priority 4.

**Reviewed and finished; defects found and fixed this session:**

| Defect | Severity | Where | Fixed in |
|---|---|---|---|
| The C++ vector generator `sv-e-cpp-space/1` repeated its rows across chunks (100k: 20,773 distinct; 1M: 45,196 distinct, up to 77 copies). The reference-Mac package uses it (never run) | **High** for any C++-generated benchmark; the Python generator and every published figure before today are unaffected | `bench_similarity.cpp` `generate` | `b5f4944` (`/2`, distinct-rows guard) |
| "Keep my earlier decisions": both sides of a decision decoding alike reported as `identity_unverified`, not `now_audio_identical` (found by the first test run, 67/68) | Medium (review either way; nothing kept wrongly) | `KeepDecisions.cpp` | `567fd3f` |
| `keep::apply()` trusted the shown preview's items (`at()` could throw on an altered or stored preview) | Medium | `KeepDecisions.cpp` | `978c7d8` (recomputes; `stale_preview`) |
| Proposal 11 claimed to work whichever of 10 and 11 came first; its trigger reads `ml_models.state` (the lead's finding) | Medium (integration order) | `E-near-duplicates.sql`, order test | `8b987a8` |
| `hnswbuild` held two copies of the vectors (about 3 GB at 1M) | Low | bench | `7fccb17` |
| Documents referred to RESULTS.md §3.9 and §4.4 and a 5M plan section that did not exist; carry-over document sections out of order | Low | docs | this commit |

**Commits** (CI-tested at `567fd3f`; `8b987a8`, `2ea6ec1`, `b5f4944` CI-tested at `b5f4944`, runs 49218077238 and 49218069119):
- `7fccb17` `hnswbuild` benchmark mode; `00f86ea` F16C kernels (same bits) and no FP contraction in `VectorStore.cpp`; `4161590` HNSW neighbour selection on converted rows (the same graph);
- `50fec56` the six classifications (D-43 to D-45) and `pitch-variant/0.2-proto` in C++, with the 0.2 evaluation; `978c7d8` "Keep my earlier decisions" (D-46); `1adbdef` C2 `embedding/1.2` and its storage in proposal 11; `567fd3f` the keep-decisions fix;
- `8b987a8` proposal 11 requires 10; `2ea6ec1` HNSW level-0 graph statistics and the `keepPrunedConnections` study option (`ann-index/hnsw-f16-0.2-proto`, off by default, not saved in SVHN v1); `b5f4944` generator `sv-e-cpp-space/2`.
- Documents and results, `[skip ci]`: `bd3690b` (benchmarks and records), `7d41d92` (the INVALID record of `/1` results), and the commit carrying this version (IVF and HNSW 0.2 at 1M on `/2`).

**Tests** (Linux cloud workspace, 2 vCPU, GCC 13.3; system SQLite 3.45):
- `svtest.sh E libs -R similarity`: at `567fd3f`'s code **68/68** (the first run, before the fix, 67/68); **70/70 at `b5f4944`** (two new HNSW tests);
- ASan + UBSan (`svbuild.sh E asan`, `halt_on_error=1`): **68/68, 0 report lines** at `567fd3f`'s code;
- Python (`OPENBLAS_NUM_THREADS=1 python3 -m unittest discover -s prototypes/similarity -p 'test_*.py'`): **76 run, 75 passed, 1 skipped** (the order test without D's file); with `SV_D_PROPOSAL` = D's proposal 10 at `1e3d80d`, `test_schema_proposal.py` **18/18** (order 10 then 11) at `8b987a8`.

**CI** (read with `gh run list --branch phase-5/similarity`):
- at `567fd3f`: Build and test **49196195551 success** (macOS arm64 app and tests, macOS ThreadSanitizer, Windows x64, Linux sanitizers, Linux GUI and screenshots); Stream checks **49196189700 success** (239/239 stream tests under ASan + UBSan; Python 76 run, 2 skipped: no FFmpeg, no D file); Phase 0 checks **49196195544 success**;
- at `b5f4944`: Build and test **49218077238 success** (all five jobs); Stream checks **49218069119 success**; Phase 0 checks **49218077256 success**. These two pushes are the session's CI budget.

**Migration 11 (the lead's decisions, 14 December 2026).**
- Proposal 11 (`schema/proposed/E-near-duplicates.sql`) is the **single definition of the `embeddings` table**, including C2 1.2 identity storage: `region_start INTEGER NOT NULL DEFAULT -1`, `region_frames INTEGER NOT NULL DEFAULT 0` in the UNIQUE identity with their CHECK, and `decoder TEXT NOT NULL DEFAULT ''`. D's proposal 10 does not touch `embeddings`.
- Also in 11 this session: `decoder` on `feature_vectors`; `decoder_lo` and `decoder_hi` on pair decisions (never edited); end reason `undone`; the audit trail `decision_keep_runs` and `decision_keep_items` (D-46).
- **11 requires 10** (`ml_models.state`); the chain is applied 9, 10, 11, 12. Tested on schema 8 (0002 to 0008) and after D's proposal 10 at `1e3d80d`, order 10 then 11: passes. The order 11 then 10 is no longer tested or claimed. The lead assigns 0011 at integration; nothing was added to `schema/migrations/` or `sv_db`.

**INVALID results (defective data; the lead's requirement, 14 December).** Every run on `sv-e-cpp-space/1` data is INVALID and never quoted as a result: this session's HNSW 1M run (429 s in the slot) and IVF 1M run (575 s), six HNSW 100k runs, and the 2 December 20k smoke figures (§6). Reason: `/1` repeated its rows across chunks (1M held 45,196 distinct rows). Fixed in `b5f4944`. RESULTS.md §3.9 lists each one and what replaces it. Every figure below is from `/2` data (100k: 100,000 distinct rows; 1M: 1,000,000), or from generated audio for the pitch variants.

**Measurements** (generated data only; never real-world accuracy; RESULTS.md §3.9 and §4.4):
- **pitch-variant/0.2-proto on split 501:** C++ `polyphase` against Python: **0 of 9,112 verdicts differ** (0.1: 1, an exact tie); `r8brain` 5 differ; both within P2.
- **HNSW insert optimisation (100k, `/2`, quiet slot):** build 428–433 s before (`7fccb17`), 68–85 s after (`b5f4944`, the 0.1 code of `4161590`); insert p50 over the last 10 % 5.7–6.2 → 0.9–1.25 ms; mean 4.3 → 0.68–0.85 ms; the same answers (one digest for every 0.1 run). On x86-64 the gain is F16C; the neighbour-selection change gives 24 % on the portable kernels (326 s), the path Apple Silicon takes.
- **HNSW 0.1 at 1M (`/2`):** recall@10 0.628 / 0.735 / 0.817 / 0.882 at ef 64 / 128 / 256 / 512, p95 0.85–4.34 ms; build 1,363 s; insert mean 1.36 ms; resident 1,251 MiB; 7,910 of 1,000,000 nodes unreachable at level 0. **0.95 not met.**
- **HNSW 0.2-proto (keepPrunedConnections):** 100k: 0.9715 at ef 128 against 0.9677, 99,999 reachable against 99,974. 1M (one 27-minute slot approved by the lead): 0.690 / 0.783 / 0.858 / 0.913 at ef 64 to 512, 256 unreachable against 7,910, build 1,637 s. Not adopted; below 0.95.
- **IVF-PQ and IVF-Flat at 1M on `/2`:** IVF-PQ64 with re-rank 2,000 reaches **0.962 at nprobe 64 (p95 10.2 ms) and 0.969 at nprobe 128 (p95 12.9 ms)** with 88 MiB of structures, and IVF-Flat 0.985 at nprobe 64 (p95 18.5 ms, 1,007 MiB); re-rank 500 gives 0.826 to 0.888, as in Review 01. Generated data only: the gate stays open.
- **5M: not feasible here** (4.9 GiB of vectors alone; 7 GB shared by six streams). Reference Mac only.

**Budgets (D-47).** Both sets are reported side by side ([BUDGETS-SIDE-BY-SIDE.md](../../research/similarity/BUDGETS-SIDE-BY-SIDE.md)); neither is relaxed. **Which set applies is an owner question.** "Similar sound" and every recall and memory gate depend on Stream D's model choice (D-13).

**Search-performance gates (§12): all stay open.** Nothing here is on real embeddings or the reference Mac.

**Not done, and why:**
- **macOS benchmarks:** no workflow has a similarity benchmark job. Request to the lead: one step after the macOS build, `tools/ci/reference-mac-smoke.sh` (smoke, 20,000 vectors; the package README), as one hosted run. The owner's Mac: needs his permission.
- **5M:** not feasible in this workspace (4.9 GiB of float16 vectors alone, 7 GB shared by six streams); planned for the reference Mac (REFERENCE-MAC-BENCHMARK-PLAN.md §3.1).

**Owner questions:** which budget set applies (D-47); permission for the reference-Mac benchmark (part A, then part B on his library through the read-only exporter); whether a pure hash-method change should still wait for confirmation in "Keep my earlier decisions" (DECODER-CHANGE-CARRY-OVER.md §7).

**Next:** record the data set in every result file; rerun the reference-Mac smoke on `/2` (its wrapper builds with cmake, so through the lead); an arm64 half-precision path (the F16C analogue) measured on the reference Mac; HNSW rows read from the vector file (memory); the scanner hook for D-46 (Stream A); real embeddings from D's chosen model (D-13), then part B on the reference Mac with the owner's permission.

## 15. Session of 15 December 2026 (D-51: similarity in the integrated app)

**Branch** `integration-work/E-app`, created by the lead at the integration head `04dfa964` (all six streams and migrations 9 to 13). Head commit: see the last commit carrying this file. The branch has no CI of its own; the lead merges it into the integration branch and runs CI there.

**What the integrated app now does, with the evidence for each item:**

| Item | Evidence |
|---|---|
| Background indexing on its own thread: each decoded audio read once through C1 (its PCM hash checked against `audio_hash`), the fingerprint, the spectral summary and the pitch-invariant summary computed from one read | `similarity service: duplicates and Find Similar Sounds end to end on the real schema`; `similarity features: one read of a C1 source gives exactly each method's own result`; the app self-test's "indexed the library on its own thread" |
| Vectors stored in migration 0011's `feature_vectors` per decoded audio, with the decoder and C2's identity; `embeddings` empty (no verified model, D-13) | the end-to-end test's identity checks (hash, method, segment, decoder, float16 length, the `feature_vector_samples` view); the self-test's two checks |
| Incremental: rescans compute only new or changed audio; restarts compute nothing; a lost cache is rebuilt and stored vectors kept | the end-to-end test (rescan, a new file, restart, cache deleted) |
| `fp-summary/0.1-proto` ported to C++, parity with Python | `spectral summary: parity with the Python reference` (fixture `spectral_summary_parity.json`, tolerances stated before the run) |
| Duplicates with D-43's wording; near duplicates verified with the fingerprint and grouped (star groups) in `duplicate_groups` | the end-to-end test; the self-test's Duplicates checks; RESULTS.md §6 |
| Find Similar Sounds (Spectral, Pitch-independent): exact search off the interface thread, own audio never listed, near duplicates labelled | the end-to-end test; the threading test; the self-test's Closest-matches checks |
| Your pair decisions stored, ended never edited or deleted, honoured by regrouping, kept through rescans and restarts (D-46's rule) | the end-to-end test (decide, rescan, replace, withdraw, history count); the self-test (Not a duplicate, Undo); `similarity service invariants` (source scan) |
| No library file written | the end-to-end test and the self-test hash every file before and after (xxh3-128) |
| Threads: queries, decisions and pausing while the indexer runs | `similarity service: queries, decisions and pausing while the indexer runs`, also under ThreadSanitizer (below) |

**Tests** (Linux cloud workspace, 2 vCPU, GCC 13.3, system SQLite 3.45; every command through the shared slot):
- `svtest.sh int-E gui -R similarity` at `e24ab567` (the first build with the service and the app hooks): **79/79 passed** (the similarity unit tests, the two integration similarity tests, the three service tests).
- **The whole gui suite** (`svtest.sh int-E gui`, which contains the libs suite) at `a6f07408`: **605 tests, 602 passed, 3 failed: exactly the three intended failures** (key/0.3.0, the editor S-5 harness, `ai_dsp_port_validation_report`).
- **App self-tests** (xvfb, a fresh generated showcase library each): `--similarity-selftest` 0 checks failed (at `e24ab567` and again at `a6f07408`); `--integration-selftest`, `--editor-selftest` and `--evidence-selftest` exit 0 on both builds.
- **ThreadSanitizer** (`svbuild.sh int-E tsan`, libs only, once, at `697f4fba`'s code; `TSAN_OPTIONS=halt_on_error=1`; `svtest.sh int-E tsan -R similarity`): **79/79 passed, 0 ThreadSanitizer reports**, including the threading test (queries from two threads, decisions and pausing while the indexer writes; 52.5 s under TSan). The build directory was deleted afterwards (disk rule).
- **Measurements, second run** at `8fe624d2`: near-duplicate precision against the generator's truth 0.238 (0.331 at high confidence), recall 1.000 (RESULTS.md §6.4): limitation L1 quantified on generated tonal one-shots; reported in E-Q1.
- Measurements: RESULTS.md §6 (one run each, generated data).

**Pushed:** `d21aadb1` (03:33 UTC; merged by the lead into the integration branch, b369f7ad), then `697f4fba`.

**Defects found and fixed this session:** none in earlier code. In new code before the first build: a shadowed name (`-Wshadow`), and the confirm button's first wording ("Same sound", which D-43 uses for another classification).

**Requests to the lead:**
- add `modules/sv_similarity_service/` (Stream E) to the module ownership register; the target is defined in `modules/sv_similarity/module.cmake` (no lead-owned CMake file changed);
- record the app hooks (Stream A's `app/`): `AppModel` (service lifetime, `poll` pause, `similarity()`, `recordPairDecision()`, `auditionSample()`), `Inspector` (the Similar tab shows `SimilarPanel`), `Main.cpp` (`--similarity-selftest`, the "This build" text), `app/CMakeLists.txt`; new files `app/gui/SimilarPanel.*` and `app/gui/SimilaritySelfTest.*`;
- add `--similarity-selftest OUTDIR --db FILE --peaks FILE` to the integration self-test runs and CI's GUI jobs (it needs a fresh OUTDIR; it writes its generated library there before registering it);
- update `docs/parallel/TESTING-THE-INTEGRATED-BUILD.md` from the new "This build" lines (Main.cpp asks for it to be kept in step);
- feature register: F-32's text still says "similar" for near duplicates; D-43 settled the wording;
- method-version register rows: `fp-summary/0.1-proto` (now stored, `feature_vectors` mode `spectral`), the cache format `similarity-cache/1` with fingerprint format SVFP 1;
- for D-46's action: Stream A's scanner hook recording audio-hash successions (DECODER-CHANGE-CARRY-OVER.md §3.1).

**Owner questions:** `docs/parallel/owner-questions/E.md`, E-Q1 to E-Q9, renders in `docs/parallel/owner-questions/E/`.

**Not done:** "Repitched copy" and "Same sound, other note" in the app (D-44, D-45; next increment); a library-wide list of near duplicates (E-Q3); the full "Similar sounds" window (E-Q2); the D-46 action (scanner hook, E-Q6); real embeddings (D-13); any reference-Mac or real-material figure.

## 16. Session of 15 December 2026, second item (branch `integration-work/E-app2`)

Created by the lead at `1be11acd` (E-app merged); `integration/2026-12-14` merged locally at `966fb2c5` (migration 14,
Stream A's successions; F's export fix). Head: see the last commit carrying this file.

| Item | Evidence |
|---|---|
| D-44, D-45 in the app: "Repitched copy" and "Same sound, other note" for the selected sample (pitch-variant/0.2-proto, decoded on a worker, never stored or grouped), D-45's filter, notes only from your root notes, labelled experimental | service test `"Repitched copy" and "Same sound, other note"`; the threading test runs the query; the app self-test (both kinds, the filter, D-44 precedence); renders `docs/parallel/owner-questions/E/similar-tab-pitch*.png` (deviation SIM-2) |
| D-46 over the scanner's successions: `AudioHashSuccession` to `keep::Succession`, the read-only preview over the database | `tests/streams/similarity_service/test_keep_preview.cpp`: real scanner output on the schema-14 chain; a method change keeps both decisions, a decoder change sends both to review; nothing recorded. The action stays unbuilt (Q55, Q57) |
| near-duplicate/0.2-proto by rule 13 | protocol and fresh seeds first (`5b5cf1ac`, pushed 05:01 UTC); DEV grid and freeze (`7b68a81b`: minRatio 0.70, slack 0.15 s); F1 and F2 run once at `26340fff` (06:06 UTC); RESULTS.md §7. 0.1 stays in the app |

**Fresh-set results (generated audio; RESULTS.md §7).** F1 (seed 601), medium threshold: 0.1 recall 0.9627, FP 242
(FPR 1.19 %), precision 0.821; 0.2 recall 0.9618, FP 103 (0.51 %), precision 0.915. High threshold: 0.1 0.7986 / 43 /
0.955; 0.2 0.7977 / 23 / 0.976. F2 (seed 602, through the app's service): 0.1 precision 0.247 (high 0.318), 0.2 0.396
(high 0.479), recall 1.000 for both.

**Tests** (Linux cloud workspace; every run through the shared slot):
- whole gui suite at `4c72994a` (before the merge): 646 tests, 642 passed; failed: the three intended (key/0.3.0, the editor S-5 harness, `ai_dsp_port_validation_report`) and `integration, export in the app: a library folder as a ZIP` (Stream F's; fixed by F in `b3b561ed`, which the merge brought in). All Stream E tests passed, including the new gate and pitch tests;
- **whole gui suite after the merge, at `26340fff`'s code** (the head's later commits are documents): **650 tests, 647 passed; the only failures are the three intended ones** (key/0.3.0, the editor S-5 harness, `ai_dsp_port_validation_report`). New and changed E tests all pass: the gate, the pitch relationships, the two D-46 preview tests over real scanner output, the threading test (now with the pitch query), the invariants;
- app self-tests: similarity, integration, editor and evidence exit 0 at `4c72994a` and again on the post-merge build (similarity: 0 checks failed; the pitch relationships, 10 candidates decoded and verified in 230 ms).
- **ThreadSanitizer** (libs-only `tsan` build, once, at `59586130`'s code, 15 December 06:33 to 06:47 UTC; `TSAN_OPTIONS=halt_on_error=1`; `svtest.sh int-E tsan -R similarity`): **83/83 passed, 0 ThreadSanitizer reports**, including the threading test with the pitch-relations query and its shared cache of prepared items. The build directory was deleted afterwards.
- **Resumed 21 December 2026** (after the pause of 15 December): nothing was unpushed or uncommitted; no stale queue entry. `origin/integration/2026-12-14` (`0d4aeed0`, schema 14) merged at `aa691555`. **Whole gui suite at `aa691555`: 656 tests, 653 passed; the only failures are the three intended ones** (key/0.3.0, the editor S-5 harness, `ai_dsp_port_validation_report`).

## 17. Session of 22 December 2026 (branch `integration-work/E-app3`, from E-app2 `2c885e5b`)

The lead's item: performance validation at 10k, 100k and 1M in the cloud workspace, fixes with exact results unchanged,
the embeddings refusal test. Records: [SCALE-VALIDATION-PROTOCOL.md](../../research/similarity/SCALE-VALIDATION-PROTOCOL.md)
(criteria committed first, `d66f4d47`), RESULTS.md §8, raw output in `prototypes/similarity/results/scale-2026-12-22/`.
**Every figure: cloud workspace, generated data: not the reference Mac, not real-world.**

- **Before** (`ee954537`): every criterion met at 10k and 100k; at 1M two misses: pitch-independent `findSimilar` p95
  54.9 ms (criterion 50) and added resident memory 1,273 MiB after start-up, 1,763 after a pass (criteria < 1 GB and ≤ 256 MiB).
- **Changes** (code at `8e1fac7f`): threaded exact search for interface queries (bit-identical, tested
  with ties, removals and an excluded id at 2, 3, 4 and 7 threads); regrouping reads only the sounds named by pairs
  or decisions; two bytes of cache state per item.
- **After**: identical answers digests at 10k, 100k and 1M; 1M `findSimilar` p95 20.8 ms (spectral) and 31.3 ms
  (pitch-independent): met; memory 1,120 MiB after start-up and 1,453 after a pass (864 and 952 MiB of it the
  service's own heap): **still missed**; what would meet it is in RESULTS.md §8.2 and depends on E-Q4.
- **Embeddings contract**: `integration similarity: D's C2 1.2 embeddings…` now also proves that a model with no
  registry row, and a registered model in each state other than `verified`, is refused on insert and on update, and
  that nothing was stored. Embedding integration itself stays blocked on D-13 and was not started.
- **Tests**: whole gui suite at `5ff7a1b3`: **657 tests, 654 passed; only the three intended failures**. App self-tests:
  similarity 0 checks failed; integration, editor and evidence exit 0. ThreadSanitizer was not run locally for the
  threaded search (one build per item, queue under load after the restarts); the new test runs under integration CI's TSan job.
- **Interruptions**: the workspace restarted three times during the after-change runs; only the one complete run is recorded.
- **Finding for the owner package (E-Q1)**: on 10,000 generated tonal one-shots near-duplicate precision is 0.071
  (0.238 at 1,000): L1 grows with the density of same-timbre sounds. Generated material only.
- **ThreadSanitizer on the threaded exact search** (22 December, libs-only `tsan` build, `halt_on_error=1`, the lead's request before CI):
  - run 1 at `db4d250c`, `-R similarity`: 85 tests, 84 passed, **0 ThreadSanitizer reports**; the one failure was the test added for this run ("threaded exact searches from several threads while the index is updated…"): a **timeout after 600 s, no report**. Cause: a defect in the test, not a race: its readers took the shared lock back at once and starved the writer (glibc's reader preference);
  - the test's readers now pause 2 ms between searches (`a1586c9f`); run 2, the two index thread tests and the six service tests: **8/8 passed, 0 ThreadSanitizer reports** (the concurrent-update test 37 s; the service's queries-during-indexing test 40 s);
  - both build directories deleted.
  - **Remark for review:** the service uses the same shared lock. Queries from the interface are sporadic, so the indexing thread is not starved in practice, but a caller that queried in a tight loop could delay index updates; nothing was changed for it.

