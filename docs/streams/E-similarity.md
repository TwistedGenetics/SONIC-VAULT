# Stream E — Similarity and large-scale indexing

**Branch:** `phase-5/similarity` (from `develop`; PR into `develop`); since 15 December 2026 also `integration-work/E-app` (D-51, the integrated app). **Owns:** `modules/sv_similarity/`, `modules/sv_similarity_service/` (new, 15 December; the lead to add it to the ownership register), `prototypes/similarity/`, `docs/research/similarity/`, `schema/proposed/E-*`, `tests/streams/similarity*`, this file. App files added in Stream A's `app/` (recorded hooks): `app/gui/SimilarPanel.*`, `app/gui/SimilaritySelfTest.*`. **Started as:** architecture and isolated prototypes.

## Scope (the owner's list)
Audio fingerprints; embedding-based similarity; similar-sounding sample discovery; near-duplicate detection; vector indexing; large-library scalability; one-million-sample catalogue performance; a future interactive similarity map.

## Rules specific to this stream
Production integration waits for Stream D's embeddings (contract C2). Until then: synthetic vectors with planted neighbours, and fingerprints of generated audio. Near duplicates stay clearly separate from exact duplicates (F-32, R-21). Licences first: record and assess every library before any use. For example, Chromaprint is **not** simply LGPL: its own code is MIT in 1.5.1, and its bundled resampler (`src/avresample`) is LGPL-2.1+. That comes from the Debian 1.5.1 copyright file, read offline; upstream's current terms are to verify. A built binary's licence also depends on its FFT backend ([LICENCES.md](../research/similarity/LICENCES.md) §2).

## Acceptance criteria (draft, for review)
Architecture document; prototypes with recall@k against brute force, query latency and memory at 100k and 1M synthetic vectors (measured, with the machine stated); near-duplicate precision and recall on generated variants (gain, trim, resample, re-encode).

## Integration dependencies
C2 from D; C1 PCM. Provides near-duplicate groups and similarity queries to B (smart folders) and the GUI later.

## Status

Branch `phase-5/similarity`, not integrated; the lead pushes. All figures are **provisional** sandbox measurements: a shared 2-core x86-64 VM, one core, generated data. The 1M figures come from one run each. Details: [RESULTS.md](../research/similarity/RESULTS.md).

**First increment** (1 December 2026, `22c20bb`): architecture, licence survey, mock C2 spec, ADR drafts E1 and E2, and the Python prototypes.
- **Near duplicates on generated audio,** TEST split, at the DEV 1 % FPR point: recall 0.958, against 0.818 for the baseline.
- **Index benchmark** at 100k and 1M.
- **Schema proposal,** since allocated migration 11.

**Second increment** (2 December 2026):
- **`sv_similarity` in C++** (`modules/sv_similarity/`, `tests/streams/similarity*`):
  - the C2 adapter `C2.h`, mirroring the contract's shape;
  - a float16 store with vectorised kernels;
  - brute force; IVF-PQ with exact re-rank, delta list and tombstones;
  - the fingerprint port with a streaming builder;
  - star grouping, where your decisions win;
  - the mock C2 provider;
  - the four kinds (`Kinds.h`).
- **Parity with Python.** The mock and float16 bytes are bit-exact. Brute-force neighbours are identical. IVF-PQ recall@10 is within 0.002. Fingerprint bits are identical.
- **Tests.** 31/31, also under ASan + UBSan.
- **C++ measurements:**
  - 100k: IVF-PQ64 re-rank 500, nprobe 32: 1.31 ms p50, recall@10 0.956. Brute force float16: 29.0 ms.
  - 1M: 1.74 ms p50 at 0.815, and 4.56 ms at 0.873, with 118 MiB resident.
  - Incremental updates: add 0.6 µs, merge about 50 µs per item.
  - Fingerprint: extraction 1.79 ms per audio second.
- **Independent Review 01 items:**
  - four distinct definitions (exact file, audio-identical, near duplicate, musically similar) in code, schema proposal and documents;
  - the invariant "nothing is deleted or merged automatically", stated and tested;
  - the 1M results marked provisional;
  - the trade-off study ([TRADEOFFS.md](../research/similarity/TRADEOFFS.md));
  - the reference-Mac benchmark plan ([REFERENCE-MAC-BENCHMARK-PLAN.md](../research/similarity/REFERENCE-MAC-BENCHMARK-PLAN.md));
  - the similarity-map architecture ([SIMILARITY-MAP.md](../research/similarity/SIMILARITY-MAP.md)).

**Third increment** (2 December 2026):
- **`develop` merged.** `develop` (`35f3c33`) is merged in.
- **C2 `embedding/1.1` adopted.** `C2.h` is aliases of `sv_contracts` and `sv::Result`. `inputHash` is split at the first `/`. The mock is keyed by the PCM hash, and its golden values are unchanged (tested).
- **Chromaprint corrected** in this brief.
- **IVF-PQ ids** are sorted arrays instead of a hash map. At 100k: −24 % index bytes, unchanged RSS, recall and latency. 1M was not rerun.
- **IVF-PQ index files**, versioned and checksummed, refusing other vectors. At 100k: 8.75 MB, saved in 0.03 s, loaded in 0.05 s, 0 queries answered differently.
- **Migration 11** gains embeddings per distinct audio (the lead's decision), with a guard against dropping data.
- **Decoder-change carry-over** of your pair decisions: a design proposal.
- **Tests:** C++ 35/35, also under ASan + UBSan; Python 37/37.

**Fourth increment** (2 December 2026):
- **Migration 11, carry-over columns.** `carried_from` and two `end_reason` values; the carry-over logic stays a proposal, as marked.
- **Migration 11, E-106** after D's review:
  - `inputHash` text;
  - `AUTOINCREMENT` ids;
  - a verified-model trigger, working in either order of 10 and 11;
  - `feature_vectors` per audio, with rhythmic per sample.
  - **Migration orders.** 7 → 11 and 8 → 11, with D's 10 before or after, are tested with D's real file (16 ok). Without it, the order test is skipped.
- **Windows.** Unique temporary directories per test; readers closed first; `VectorFile` opens with share-delete; the replacement rule is documented and tested.
- **IVF-Flat in C++** with exact scores, a delta list, tombstones, index files and Python parity. At 100k (one run): recall@10 0.963 / 0.979 / 0.986 at 2.3 / 4.5 / 8.7 ms (nprobe 16 / 32 / 64), against IVF-PQ's 0.942 / 0.956 / 0.963 at 1.0 / 1.3 / 1.8 ms. Heap 106 MB against 10.8 MB.
- **Allocator heap counters** in the bench. The id index alone: hash map 45.85, sorted arrays 12.00 bytes per item (measured).
- **Tests:** C++ 43/43, also under ASan + UBSan and with `ctest -j2`; Python 43 + 1 skipped (44/44 with D's file and develop's schema).

**Fifth increment** (2 December 2026):
- **`develop` merged** (`0e71759`, merge `d7a87c5`). The six parity tests carry the `print-on-pass` label, so CI prints their figures on every platform. They print only generated-data figures, never a path or file name.
- **One shared component.** `detail::RowIds` and `detail::DeltaList` (`RowIds.h`) hold the row ids, tombstones, sorted live-id index and exact delta list for both IVF-PQ and IVF-Flat. Answers and files are unchanged at 100k (sandbox):
  - both saved index files are byte-identical before and after;
  - 0 of 1,000 queries' answers differ, for each index;
  - recall, index bytes and heap are equal.
  - Latency was not compared (one run each). Evidence: [RESULTS.md](../research/similarity/RESULTS.md) §3.7.
- **`export_embeddings.py`** for the reference-Mac benchmark, part B. It reads a copy, never the source, and nothing leaves the machine. It refuses any schema but 11, and has run on generated databases only. Its rules: [REFERENCE-MAC-BENCHMARK-PLAN.md](../research/similarity/REFERENCE-MAC-BENCHMARK-PLAN.md) §4.
- **No 1M run,** as instructed.
- **Tests:** C++ 45/45, also under ASan + UBSan with `halt_on_error=1` (0 reports); Python 50 + 1 skipped.
- **Windows.** The PR run at `7f43594` passed every job, including Windows (the lead's report): the share-delete `VectorFile` and the per-test directories work there.

**Sixth increment** (2 December 2026):
- **B-13 pitch variants, Python prototype** `pitch-variant/0.1-proto` ([ARCHITECTURE.md](../research/similarity/ARCHITECTURE.md) §4.7). It is reported as its own kind, "pitch variant", until decision 7. It makes pair suggestions only and never groups.
- **Generated test set.** Originals repitched by ±1, ±2 and ±12 semitones, with and without time change, plus unrelated controls and unshifted copies. The protocol and seeds were committed before the run (DEV 301, TEST 302).
- **Result at the DEV 1 % point:** TEST recall 0.817 at FPR 1.16 %.
  - Varispeed 0.92 to 0.98.
  - Duration kept: 0.90 (±1), 0.73 (±2), 0.38 (±12).
  - The shift estimate's median error is 0.03 cents.
  - There is no usable 0.1 % point: same-patch tonal notes match (L1 in another form).
  - Evidence: [RESULTS.md](../research/similarity/RESULTS.md) §4.
- **Kinds.** The near-duplicate fingerprint alone would take 16 % of pitch variants as near duplicates; 2.5 % if a pair the shift explains better goes to the pitch-variant kind (proposed).
- **Register rows** listed for the lead (method, format and tool versions).
- **Nothing at 1M, nothing on owner data.**

**Seventh increment** (2 December 2026):
- **A pitch-invariant candidate source (A-11)**, `pitch-invariant-summary/0.1-proto` ([ARCHITECTURE.md](../research/similarity/ARCHITECTURE.md) §4.7). It has 160 values: the Fourier magnitudes of the whole-file log spectrum, and a time-normalised envelope. The protocol was committed first, with fresh seeds 501 and 502.
- **Recall.** Strict recall@10 of the original from its pitch variant rises from 0.41 / 0.46 (the current summary) to 0.85 / 0.83. At ±12 it rises from 0.02 to 0.05 up to 0.83 (varispeed) and 0.41 to 0.51 (duration kept).
- **False candidates** per top 10 fall from about 6 to 1.7.
- **End to end,** with the pitch-variant check: 0.38 / 0.41 rises to 0.76 / 0.74. Evidence: [RESULTS.md](../research/similarity/RESULTS.md) §4.1.
- **L6.** Separately rendered other notes of a patch pass the pitch-variant check in 166 of 224 cases, all with equal durations and never as a varispeed repitch. Proposal ([ARCHITECTURE.md](../research/similarity/ARCHITECTURE.md) §4.8): "Repitched copy" when the durations scale with the shift, and otherwise a "Same sound, other note" hint in the inspector. Neither is ever grouped. Proposal only.
- **Nothing at 1M, nothing on owner data.**

**Eighth increment** (2 December 2026):
- **The pitch-invariant vector in C++.** `pitchInvariantSummary()` in `sv_similarity` (`PitchInvariant.h`):
  - it reads C1 PCM only, the first 11 s, in blocks;
  - it uses the module's own FFT, moved to the internal `src/Fft.h`; no new dependency.
- **Tolerances** were stated and committed before the first run ([RESULTS.md](../research/similarity/RESULTS.md) §4.2).
- **Vector parity.** Vectors are bit-identical to Python's:
  - on the 10 analytic fixtures (the worst intermediate difference is 1.3e-11 dB);
  - on all 1,648 items of split 501.
- **Index path.** Through `BruteForceIndex` on split 501, recall@10 is 0.8455:
  - equal to a Python float16 replica (no query differs);
  - 0.0017 below the published 0.8472; the largest cell difference is 0.016.
- **Rounding noise.** The strict figure moves by about 1 % with rounding alone (float32 0.8472, float64 0.8368, float16 0.8455). The original competes with its own near-identical copies.
- **Tests.** C++ 49/49, also under ASan + UBSan with `halt_on_error=1` (0 reports, the pool check too). Python 66 + 1 skipped.
- **Nothing at 1M, nothing on owner data.**

**Ninth increment** (2 December 2026):
- **`develop` merged** (`4e23842`, merge `f534fa4`), including PR #9's sanitizer step. After the merge the suite passes under ASan + UBSan with `halt_on_error=1`, with 0 reports.
- **The pitch-variant check in C++** (`PitchVariant.h`), from C1 PCM:
  - shift candidates, the timbre gate, restoration, both hypotheses, "the shift must beat no shift" and the likely mode;
  - suggestions of kind `pitch_variant` with no automatic action, never grouped;
  - restoration by **r8brain** (in the tree, MIT; now a private dependency of `sv_similarity`), or by a SciPy-equivalent `polyphase` resampler for parity.
- **Tolerances** were committed before the first run ([RESULTS.md](../research/similarity/RESULTS.md) §4.3).
- **Fixture parity.** With `polyphase`, scores are equal to 2e-16; with `r8brain`, within 0.001.
- **Split 501** (9,112 pairs, threshold 0.9043):

  | | Recall | FPR |
  |---|---|---|
  | Python | 0.8116 | 0.01058 |
  | C++ `polyphase` | 0.8108 (1 exact tie at 1.0 differs) | 0.01058 |
  | C++ `r8brain` | 0.8082 | 0.01058 |

  Other notes are accepted 89/112 in all three. All within tolerance. C++ verifies a pair in 2.3 ms; Python takes about 20 ms.
- **Finding: exact ties.** "The shift must beat no shift" is decided by rounding when both scores are 1.0. Proposal: a margin in the next version.
- **Related recall.** Beside the strict figure on split 501: strict spreads 0.8368 to 0.8472 with the arithmetic, related only 0.8568 to 0.8585. C++ equals the float16 replica in both. `eval_pitch_candidates.py` now reports it too.
- **Tests.** C++ 54/54, also under ASan + UBSan (0 reports); the r8brain split check under both is identical, with 0 reports. Python 66 + 1 skipped.
- **Nothing at 1M, nothing on owner data.**

**Tenth increment** (2 December 2026, Review 02; `develop` `3ef2a95` merged):
- **Labels.** "Identical file", "Same audio", "Near duplicate" and "Similar sound" are kept; the wording is with the owner. **"Repitched copy" and "Same sound, other note"** are separately identified relationships in C++ (`pitchRelation`). Never grouped, never any automatic action.
- **The draft 95 % recall@10 target stays, and the provisional 1M results do not meet it** (IVF-PQ 0.815 to 0.882).
- **HNSW, licences first.** Dependency-register proposals for USearch, hnswlib and FAISS: none fetched or approved (LICENCES.md §3.1). An own HNSW (`Hnsw.h`) was written for the study.
- **Four indexes at 100k** (exact, IVF-Flat, IVF-PQ, HNSW): repeated runs, warm and cold loads with residency checked, persistence, rebuilds, incremental updates. Sandbox, loaded ([RESULTS.md](../research/similarity/RESULTS.md) §3.8).
  - IVF-PQ is fastest and smallest (0.956 at 1.6 ms, 10 MiB).
  - HNSW reaches 0.969 / 0.983 at 3.8 / 7.6 ms with 119 MiB, but needs about 10 min to build and 6 ms per insert.
  - **No production choice from synthetic vectors.**
- **Reference-Mac part A package** (`prototypes/similarity/reference-mac/`): one double-click, with a C++ vector generator. For the lead; the owner is not asked yet.
- **Conservative decision carry-over (v2).** Carried over only on bit-identical-frame evidence; otherwise listed for review, never deleted. A rule prototype with 6 tests.
- **Open search-performance gates** are listed in `docs/parallel/review-03/stream-E.md` §12.
- **Tests.** C++ 58/58, also under ASan + UBSan with `halt_on_error=1` (0 reports). Python 72 + 1 skipped. Migration 11 passes with D's proposal in both orders, and with B, D and F applied together.
- **Pushing.** From 12:35, Stream E pushes its own branch (the lead's process change).

**Session of 14 December 2026 (recovery after the handover of 13 December, D-50):**
- **Recovered.** The worktree was recreated at `5be083e` with the 31 handover files of `handover/2026-12-13/E` (`d378bfc`) restored as untested working changes; `develop` `5f76010` was merged (`761e14b`, documents and one CI tool only).
- **Reviewed, finished and split into reviewable commits** (pushed together, CI-tested at `567fd3f`):
  - `7fccb17` `hnswbuild` benchmark mode: build, insert cost, ef sweep, peak memory, answer digest; rows streamed from the file (it held two copies of the vectors, about 3 GB at 1M);
  - `00f86ea` float16 kernels with F16C on x86-64 (same bits, tested over all 65,536 halves) and no FP contraction in `VectorStore.cpp` (arm64 gives x86-64's exact scores);
  - `4161590` HNSW insert: neighbour selection on converted rows, the same graph;
  - `50fec56` the six classifications (D-43 to D-45) and `pitch-variant/0.2-proto` in C++, with the 0.2 evaluation;
  - `978c7d8` "Keep my earlier decisions" (D-46): engine, audit trail in proposal 11; hardened so a preview whose items do not match its inputs is refused;
  - `1adbdef` C2 `embedding/1.2` adopted, with its storage in proposal 11 (the single definition of the `embeddings` table, the lead's decision);
  - `567fd3f` **defect found by the first test run:** both sides of a decision decoding alike was reported as `identity_unverified` instead of `now_audio_identical` (review either way; nothing was kept wrongly);
  - `8b987a8` proposal 11 **requires** proposal 10 (the lead's finding: the trigger reads `ml_models.state`; the chain is 9, 10, 11, 12); the order test applies 10 then 11 only;
  - `2ea6ec1` HNSW level-0 graph statistics, and `keepPrunedConnections` as a study option (`ann-index/hnsw-f16-0.2-proto`, off by default, not saved in SVHN v1);
  - `b5f4944` **defect found while checking an implausible 1M result:** the C++ generator `sv-e-cpp-space/1` repeated its rows across chunks (1M held 45,196 distinct rows). `/2` fixes the seeding and refuses a set with copies. The Python generator and every earlier published figure are unaffected; the reference-Mac package (never run) now uses `/2`.
- **Tests.** Workspace (Linux, 2 vCPU, GCC 13.3): `ctest -R similarity` 68/68 at `567fd3f` (the first run, before the fix, 67/68) and **70/70 at `b5f4944`**; ASan + UBSan with `halt_on_error=1` 68/68, 0 report lines (at `567fd3f`'s code); Python 76 run, 75 passed, 1 skipped, and with D's proposal 10 (`1e3d80d`) the order test (10 then 11) passes.
- **CI:** at `567fd3f` Build and test 49196195551, Stream checks 49196189700 and Phase 0 49196195544, all **success**; at `b5f4944` Build and test **49218077238**, Stream checks **49218069119** and Phase 0 **49218077256**, all **success** (macOS arm64, macOS TSan, Windows, Linux sanitizers, Linux GUI). Two CI pushes, the session's budget.
- **pitch-variant/0.2-proto in C++ on split 501:** with `polyphase` 0 of 9,112 verdicts differ from Python (0.1 had one, an exact tie); with `r8brain` 5 differ; both within tolerance ([RESULTS.md](../research/similarity/RESULTS.md) §4.4).
- **INVALID (defective data):** every run on `sv-e-cpp-space/1` (this session's first 1M HNSW and IVF runs, six 100k HNSW runs, the 2 December 20k smoke figures). Never quoted; listed with their replacements in [RESULTS.md](../research/similarity/RESULTS.md) §3.9; fixed in `b5f4944`. Every figure below is from `/2` data.
- **HNSW insert optimisation, as a benchmark** (100k, `/2` data, quiet shared slot, [RESULTS.md](../research/similarity/RESULTS.md) §3.9): build 428–433 s before, 68–85 s after; insert p50 (last 10 %) 5.7–6.2 ms → 0.9–1.25 ms; identical answers. The gain on x86-64 is the F16C kernels; the neighbour-selection change gives 24 % on the portable kernels Apple Silicon runs (326 s).
- **1M, own HNSW (0.1):** recall@10 0.628 / 0.735 / 0.817 / 0.882 at ef 64 / 128 / 256 / 512 (p95 0.85 to 4.34 ms); build 1,363 s; resident 1,251 MiB; 7,910 nodes unreachable at level 0. 0.2-proto (keepPrunedConnections, one approved 27-min slot): 0.690 / 0.783 / 0.858 / 0.913, 256 unreachable, build 1,637 s. **HNSW does not reach 0.95.**
- **1M, IVF on `/2`:** IVF-PQ64 with re-rank 2,000 reaches **0.962 at nprobe 64 (p95 10.2 ms) and 0.969 at nprobe 128 (p95 12.9 ms)** with 88 MiB of structures, and IVF-Flat 0.985 at nprobe 64 (p95 18.5 ms, 1,007 MiB); re-rank 500 gives 0.826 to 0.888, as in Review 01. Generated data only: the gate stays open.
- **5M is not feasible in this workspace** (4.9 GiB of vectors alone, 7 GB shared by six streams): reference Mac only.
- **All search-performance gates stay open** (real embeddings, reference Mac).
- **macOS benchmarks: not run.** No workflow has a similarity benchmark job; the lead adds one step (`tools/ci/reference-mac-smoke.sh`, [README](../../prototypes/similarity/reference-mac/README.md)). Running on the owner's Mac needs his permission.
- **Budgets.** Both sets are reported side by side ([BUDGETS-SIDE-BY-SIDE.md](../research/similarity/BUDGETS-SIDE-BY-SIDE.md)); which applies is the owner's decision. "Similar sound" depends on D's model choice (D-13).

**Session of 15 December 2026 (D-51: similarity in the integrated app; branch `integration-work/E-app` from the integration head `04dfa964`):**
- **What the integrated app now does** (it did not link `sv_similarity` before; "Find Similar Sounds" was a placeholder and duplicates were Phase 1's identical files only):
  - **Background indexing** on its own thread (`sv_similarity_service`, lowered priority, paused while a scan runs or analysis is paused, started after every scan): each distinct decoded audio is read once through contract C1 (`PcmReader`, read-only; its PCM hash must equal the sample's `audio_hash`, otherwise it waits for the next scan), and three DSP results are computed from one read of its first 11 s: the fingerprint `fingerprint/0.1-proto`, the spectral summary `fp-summary/0.1-proto` (66 values; ported to C++ this session with a Python parity fixture) and the pitch-invariant summary `pitch-invariant-summary/0.1-proto` (160 values).
  - **Storage with C2 identity:** both vectors go to migration 0011's `feature_vectors` (one row per decoded audio, method and segment; the decoder that produced the frames; float16). **`embeddings` stays empty:** it accepts only a verified model, and none exists (D-13); D's band-energy provider is for tests only, so it is not used. Fingerprints, outcomes and verified pairs live in a rebuildable cache file beside the peaks cache (`similarity-cache.sqlite`, fingerprint format SVFP 1: the mask and the signs inside it only). Incremental: a rescan computes only new or changed audio; a restart loads the indexes and computes nothing; a lost cache is rebuilt and the stored vectors are kept.
  - **Exact search** (BruteForceIndex, float16, one per mode) built and refreshed on the indexing thread; queries search it under a shared lock from the interface's worker jobs, never the message thread. No approximate index: no recall loss (D-47: no production ANN is chosen from synthetic data).
  - **Duplicates** with the approved wording (D-43): "Identical file" (content hash), "Same audio" (audio hash) and "Near duplicate" (each new item's 20 nearest by the spectral summary, verified pair by pair with the fingerprint at near-duplicate/0.1-proto's thresholds: medium at the DEV 1 % point, high at the DEV 0.1 % point), with the likely relation (gain from the stored levels, trim, resample, encoding, processed). Near groups (star groups, your decisions win) are stored in `duplicate_groups` (kind `near`, method, threshold, representative), rebuilt as derived data.
  - **Your pair decisions:** "Not a duplicate", "Is a duplicate" (confirmed) and Undo (withdraw) are stored in `near_duplicate_decisions`, keyed by the two decoded-audio hashes, with the decoders and the score shown; never edited or deleted (a new decision ends the old one as `replaced`); every regrouping honours them, and they persist through rescans and restarts (D-46's rule; the carry-over action itself waits for the scanner's successions).
  - **The inspector's Similar tab** (`app/gui/SimilarPanel`): Reference; "Compare by" chips in the approved screen's order (Spectral and Pitch-independent; the others dimmed with their reason: Overall needs an embedding model, D-13); Duplicates with the decision buttons; Closest matches (name, details, score; a match that is also a near duplicate carries that label; click to listen); a status line. The approved `similar.html` window's map, threshold slider, filter chips and A/B area are not built: deviation SIM-1 and owner question E-Q2, with renders.
  - **"This build" text** (`app/Main.cpp`) lists it under "works" as experimental, and the placeholders that remain.
- **Hooks in Stream A's `app/`** (minimal, recorded): `AppModel` owns the service (start, `requestUpdate` after scans when automatic updates are on, `setPaused` in `poll`, stopped in the destructor after the background jobs), `similarity()`, `recordPairDecision()` (the interface's connection, refused while an organisation job runs) and `auditionSample()` (plays a match; a pending selection audition is recorded as replaced, so SV-R18 evidence stays exact); `Inspector` shows `SimilarPanel` for its Similar tab; `Main.cpp` gains `--similarity-selftest` and the status text; `app/CMakeLists.txt` lists the two new files and links `sv_similarity_service`.
- **Tests and evidence:** see the review package `docs/parallel/review-03/stream-E.md` §15 (commands, counts, commits). Measurements: [RESULTS.md](../research/similarity/RESULTS.md) §6.
- **Owner questions:** `docs/parallel/owner-questions/E.md` (E-Q1 to E-Q9, with renders in `docs/parallel/owner-questions/E/`).

**Session of 15 December 2026, second item (branch `integration-work/E-app2` from the integration head `1be11acd`; the lead's instruction of 05:00 and 05:20):**
- **D-44 and D-45 in the app.** `LibrarySimilarity::pitchRelationsOf()` lists "Repitched copy" and "Same sound, other note" for one sample: its 10 nearest by the pitch-invariant summary, each decoded through C1 and verified with `pitch-variant/0.2-proto` (r8brain restoration), classified by D-43's rules (`classify()`: a pair the shift explains better than no shift is a pitch relationship, never a near duplicate, D-44); thresholds per classification from the December DEV splits. Computed on request, as a star from the selected sample, never stored or grouped; prepared items cached (16). The note beside "Same sound, other note" only where reliable (D-45): your own root notes (Stream D's root-note results are not in the app). The Similar tab shows them in their own section with D-45's filter (deviation SIM-2, renders in `docs/parallel/owner-questions/E/`), as a second worker job. Labelled experimental. Tests: `similarity service: "Repitched copy" and "Same sound, other note"` (a +2 semitone varispeed copy, the same patch 3 semitones up at the same length, a gain copy that must stay a near duplicate, your root notes A1 and C2 shown); the threading test also runs the query; the app self-test checks both and the filter.
- **D-46 over the scanner's successions** (Stream A's migration 0014, merged from the integration branch at `966fb2c5`): `toKeepSuccession()`, `readKeepInputs()` and the read-only `previewKeepDecisions()` (`sv/similarity_service/KeepDecisionsDb.h`), tested on real scanner output (`tests/streams/similarity_service/test_keep_preview.cpp`): a stand-in hash-method change keeps both decisions (`frames_identical`), a stand-in decoder change sends both to review (`earlier_decoding`); nothing is recorded. The action (apply, undo, its screen) stays unbuilt until the owner answers Q55 and Q57 (E-Q6, E-Q8).
- **near-duplicate/0.2-proto, by rule 13** ([NEAR-DUPLICATE-0.2-PROTOCOL.md](../research/similarity/NEAR-DUPLICATE-0.2-PROTOCOL.md)): the protocol and the fresh seeds (F1 seed 601, F2 seed 602) committed and pushed first (`5b5cf1ac`), then the gate developed on DEV only (seed 201 and the bench's 20261215), frozen by the pre-stated rule at minRatio 0.70 and slack 0.15 s (`7b68a81b`), then each fresh set run once. Results: [RESULTS.md](../research/similarity/RESULTS.md) §7. **0.1 stays in the app**; replacing it is the lead's decision, then the reviewer's.

**Not done:**
- HNSW or USearch;
- real embeddings;
- any reference-Mac figure;
- B-13 beyond the prototypes: IVF search of the pitch-invariant vector, the tie margin (a new method version), real material;
- a map prototype;
- owner-judged sets;
- the carry-over action in the app (engine, storage and tests exist; waits for the scanner's audio-hash successions and for its screen, E-Q6);
- a library-wide list of near duplicates (E-Q3);
- the export of real embeddings (waits for D's model and the owner's permission).

**Open findings:**
- **L1.** Same-note tonal sounds are suggested as near duplicates. Quantified on 15 December in the app's own service, on 1,000 generated detuned-saw one-shots: precision 0.238 (0.331 at high confidence), recall 1.000 (RESULTS.md §6.4); proposal `near-duplicate/0.2` with a duration-consistency gate, to be evaluated on fresh seeds first.
- **L2.** Short hats under AAC are missed at the strict point.
- **L4.** Precision on real libraries is unknown.
- **L6.** Pitch variants: notes of the same patch (multisampled instruments) match as pitch variants; there is no operating point below about 1 % FPR on generated audio.
- **Recall.** IVF-PQ recall@10 at 1M is 0.82 to 0.88 on the flat generated space, below the draft 0.95.
- **Labels.** F-32's "similar" label collides with musically similar samples (owner decision); and whether pitch variants belong to "near duplicate" (decision 7).
- **Decoder changes.** A decoder change orphans pair decisions keyed by audio hash until the carry-over is adopted. Proposal: [DECODER-CHANGE-CARRY-OVER.md](../research/similarity/DECODER-CHANGE-CARRY-OVER.md).

**Waiting on:**
- Stream D: a model;
- the lead: the scanner hook for carry-over (Stream A), register rows;
- the owner: the decisions in ARCHITECTURE.md §13.
