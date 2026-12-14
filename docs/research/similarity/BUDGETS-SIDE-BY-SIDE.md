# Two budget sets, side by side (owner decision D-47)

**Status.** Both sets are **provisional**, and neither replaces or relaxes the other (D-47). Every result is reported against both until the owner chooses.
- **Draft budgets:** Stream E's, in [ARCHITECTURE.md](ARCHITECTURE.md) §6.1.
- **Reviewer's targets:** the independent engineering reviewer's proposed targets, recorded in D-47.
- **The sandbox runs** use **generated vectors**, on a shared 2-core x86-64 VM with one thread used. They are synthetic results, kept apart from real-world accuracy, and are not reference-Mac numbers.
- **No production index is chosen from them** (D-47; Review 02; E-115).

**Legend:**
- **✓ / ✗:** measured on the sandbox and within or outside the budget;
- **E:** extrapolated, with the rule given;
- **ERROR:** not measured. Missing data is never a pass.

## 1. The two sets and where they conflict

| Axis | Draft budget (E §6.1) | Reviewer's target (D-47) | Conflict, as recorded by the lead |
|---|---|---|---|
| Query latency | ANN plus exact re-rank, one query at 1M: **p95 ≤ 50 ms**; end to end with SQL filters and rows: **p95 ≤ 150 ms** | warm search **p95 < 100 ms**; cold search **p95 < 500 ms** | The draft is stricter on warm latency. Only the targets have a cold-search requirement |
| Recall | recall@10 against exact **≥ 0.95**, on real embeddings | recall@10 **≥ 0.95** | the same value |
| Memory | **≤ 256 MiB** resident of similarity structures per model at 1M; memory-mapped vector files may also occupy reclaimable page cache | **< 1 GB** of additional similarity-engine memory at 1M | Different measures: structures only, against the whole engine. The draft is stricter |
| Sizes | 1M | **10k, 100k, 1M and 5M** | The targets add 5M (and 10k) |
| Build | full build at 1M **≤ 15 min**, background, low priority | indexing throughput measured | The draft has a number; the targets ask for a measurement |
| Incremental | **≤ 1 ms** amortised per insert | incremental update cost measured | as above |
| Peak memory, storage | — | measured | targets only |
| Threads | off the interface thread (SV-R26) | never on the GUI or real-time audio threads | the targets add the audio thread explicitly (CLAUDE.md rule 3 already requires it) |
| Persistence | index files (SVHN, IVF files) | indexes persist across restarts | — |
| Resource limits | — | configurable background-indexing limits | targets only |

## 2. Every result so far, against both

**Sources.**
- **100k:** [RESULTS.md](RESULTS.md) §3.8, the tenth increment, one run, 5 repeats, loaded sandbox.
- **HNSW build, insert and 1M:** §3.9, measured on 14 December 2026 in the Linux cloud workspace (2 vCPU, shared, every run under the shared build lock so no other stream compiled at the same time).
- **1M:** §3.2, the second increment, one run, IVF-PQ only.
- **Warm and cold.** "Warm" means the files are in the page cache. "Cold" means the files were dropped from the guest page cache (`posix_fadvise`, checked with `mincore`), not the hypervisor's.

### 2.1 Latency

| Index, N | p95 measured | Draft ANN p95 ≤ 50 ms (1M) | Target warm p95 < 100 ms | Target cold p95 < 500 ms |
|---|---|---|---|---|
| Exact float16, 100k | 120 ms (warm) | ✗ at 100k already (the draft is for 1M) | ✗ (120 ms) | ERROR (cold query pass not measured for exact) |
| Exact float16, 1M | E ≈ 1.2 s (linear from 100k) | ✗ E | ✗ E | ERROR |
| IVF-Flat nprobe 32, 100k | 17.0 ms | ✓ (at 100k) | ✓ | ERROR (cold load 0.29 s measured; cold query pass not measured) |
| IVF-PQ64 rr500 nprobe 32, 100k | 5.8 ms warm; first pass after a cold load 12.4 ms | ✓ (at 100k) | ✓ | ✓ (12.4 ms) |
| IVF-PQ64 rr500 nprobe 16–128, 1M | 2.6–13.9 ms (cache state not controlled) | ✓ | ✓ | ERROR (not controlled) |
| HNSW ef 128, 100k | 9.5 ms | ✓ (at 100k) | ✓ | ERROR (cold load 0.58 s measured; cold query pass not measured) |
| HNSW ef 128, 100k, C++ space `/2` (14 Dec, quiet slot) | 0.72–1.20 ms | ✓ (at 100k) | ✓ | ERROR (cold not measured) |
| IVF-PQ64 re-rank 2000, nprobe 64 / 128, 1M, `/2` (14 Dec, quiet slot) | 10.2 / 12.9 ms | ✓ | ✓ | ERROR (cold not measured) |
| IVF-Flat nprobe 64, 1M, `/2` (14 Dec) | 18.5 ms | ✓ | ✓ | ERROR (cold not measured) |
| HNSW ef 64 / 128 / 256 / 512, 1M, `/2` (14 Dec) | 0.85 / 1.48 / 2.32 / 4.34 ms | ✓ on latency, but recall ✗ (§2.2) | ✓ on latency, recall ✗ | ERROR (cold not measured) |
| End to end with SQL filters and rows | — | ERROR (draft 150 ms) | — | — |

### 2.2 Recall@10 (against exact float32 truth, generated vectors)

| Index | 100k | 1M | Draft and target ≥ 0.95 |
|---|---|---|---|
| IVF-Flat nprobe 16 / 32 / 64 | 0.963 / 0.979 / 0.986 | 0.956 at nprobe 32 (Python) | ✓ at 100k; ✓ at 1M (Python only) |
| IVF-PQ64 rr500 nprobe 16 / 32 / 64 | 0.942 / 0.956 / 0.963 | 0.815 / 0.855 / 0.873 (0.882 at 128) | ✓ at 100k (nprobe ≥ 32); **✗ at 1M** |
| IVF-PQ64, C++ space `/2`, 1M (14 Dec): rr500 / rr1000 / rr2000 at nprobe 64 (and rr2000 at 128) | — | 0.883 / 0.933 / **0.962** (**0.969**) | **✓ at 1M with re-rank 2,000, nprobe ≥ 64** (generated vectors only) |
| IVF-Flat, `/2`, 1M (14 Dec), nprobe 16 / 32 / 64 / 128 | — | 0.892 / 0.946 / **0.985** / **0.995** | ✓ at 1M from nprobe 64 (generated vectors only) |
| HNSW ef 64 / 128 / 256 | 0.938 / 0.969 / 0.983 | ERROR | ✓ at 100k (ef ≥ 128); ERROR at 1M |
| HNSW (0.1), C++ space `/2`, ef 64 / 128 / 256 (/ 512 at 1M) (14 Dec) | 0.941 / 0.968 / 0.983 | 0.628 / 0.735 / 0.817 / 0.882 | ✓ at 100k (ef ≥ 128); **✗ at 1M** (0.88 at ef 512) |
| HNSW 0.2-proto (keepPrunedConnections), `/2`, ef 64 / 128 / 256 (/ 512 at 1M) (14 Dec) | 0.943 / 0.972 / 0.987 | 0.690 / 0.783 / 0.858 / 0.913 | ✓ at 100k; **✗ at 1M** (0.91 at ef 512) |

**The 1M results of Review 01 do not meet the 0.95 target** (IVF-PQ re-rank 500: 0.815–0.882), on this deliberately flat generated space. **On 14 December, on the same space regenerated in C++ (`/2`), IVF-PQ64 with re-rank 2,000 reaches 0.962 to 0.969 (nprobe 64 to 128, p95 10 to 13 ms) and IVF-Flat 0.985 (nprobe 64).** This is generated data: the gate itself (real embeddings, reference Mac) stays open.

### 2.3 Memory at 1M

| Index | Measured or computed | Draft ≤ 256 MiB of structures | Target < 1 GB of additional engine memory |
|---|---|---|---|
| IVF-PQ64 rr500 | 118 MiB resident, measured; the re-rank reads rows from the memory-mapped file | ✓ | ✓ (118 MiB plus page cache, which the target's measure may count: ERROR until measured as the target defines it) |
| IVF-PQ64 (any re-rank), `/2`, 14 Dec | index 88.3 MiB; resident 119 MiB after the build; rows read from the vector file | ✓ | ✓ on structures; the page cache the re-rank uses (up to 977 MiB) not measured as the target defines it: ERROR |
| IVF-Flat, `/2`, 14 Dec | **measured 1,007 MiB** in C++ (the rows are held in the lists) | ✗ | ✗ (1,056 MB > 1 GB) |
| IVF-Flat | 982 MiB of arrays, measured in Python | ✗ | ✓ just under, if the float16 rows count once (C) |
| HNSW, M 16, float16 | **measured 14 Dec: index 1,209 MiB, resident 1,251 MiB** (977 MiB of rows plus the graph) | ✗ | ✗ (1,251 MiB > 1 GB); with int8 rows (C: about 620 MiB), not measured |
| HNSW, rows read from the mapped vector file (`c054ab2`) | **measured at 100k: index 23.6 MiB, heap 30.6 MiB** (in memory: 121.2 and 128.3 MiB), identical answers; at 1M C: about 0.27 GiB of heap plus up to 977 MiB of page cache | ✗ just above at 1M (C), page cache allowed | depends on whether page cache counts: ERROR until measured as the target defines it |
| Exact float16 | C: 977 MiB, memory-mapped | ✗ unless page cache counts as reclaimable | ✓ just under (C) |

**Peak memory** measured so far: IVF-PQ at 1M, 403 MiB during training (Review 01); HNSW at 1M, 1,251 MiB (14 Dec, the build's peak).

### 2.4 Build, insert, storage

| Index, N | Build (sandbox, one thread) | Insert per item | Storage | Draft: build ≤ 15 min at 1M; insert ≤ 1 ms |
|---|---|---|---|---|
| IVF-PQ64, 1M | 277 s (training on 100k, then encoding) | 0.6–1.3 µs to the delta list; merge ≈ 50–58 µs per item | 8.8 MB index file at 100k; ≈ 71 MiB at 1M (C) | ✓ ✓ |
| IVF-Flat, 100k | 36 s | 1.7 µs, delta list; merge 68 µs per item | 1.8 MB plus the vector file | ✓ at 100k; 1M ERROR |
| IVF-PQ64, 1M, `/2` (14 Dec) | 305 s (training 185 s) | not measured at 1M this time | index 88 MiB | ✓ build |
| IVF-Flat, 1M, `/2` (14 Dec) | 179 s | not measured at 1M | 1,007 MiB in memory | ✓ build |
| HNSW, 100k (14 Dec, RESULTS.md §3.9) | before 428–433 s; after (F16C) 68–85 s | before: mean 4.3 ms; after: mean 0.68–0.85 ms (portable kernels, Apple Silicon's path today: 3.3 ms) | 113 MB file at 100k (rows in the file) | after: ✓ insert at 100k on x86-64; portable ✗ |
| HNSW, 1M (14 Dec) | **1,363 s (22.7 min)** | mean 1.36 ms; p50 of the last 10 % 1.67 ms | ≈ 1.2 GB file (C) | **✗ ✗** (build over 15 min; insert over 1 ms) |
| HNSW 0.2-proto, 1M (14 Dec) | 1,637 s (27.3 min) | mean 1.64 ms | ≈ 1.2 GB (C; not savable in SVHN v1) | **✗ ✗** |

**Indexing throughput.** It is the inverse of the build time: IVF-PQ at 1M ≈ 3,600 items per second including training; HNSW 1,200 to 1,500 items per second at 100k and 730 at 1M (14 Dec, one thread, F16C). Embedding throughput (the model) is Stream D's and is not measured.

### 2.5 Threads, persistence and limits

| Requirement | State |
|---|---|
| Never on the GUI or audio threads | `sv_similarity` creates no threads and has no GUI or audio code (module rule; `test_kinds.cpp` scans the sources). Its callers run it in the analysis worker or a search thread. **ERROR until integrated:** no caller exists yet, so it cannot be shown on the running app |
| Persists across restarts | ✓ for every index: save and load, answers identical warm and cold (RESULTS.md §3.8) |
| Configurable background-indexing limits | **ERROR, not implemented.** Proposed in [MUSIC-PRODUCTION-MODE.md](MUSIC-PRODUCTION-MODE.md) §3 |
| 5M | **ERROR, not measured. Planned for the reference Mac** (§3) |

## 3. 5M: planned for the reference Mac, not the sandbox

**Why not here.** 5M × 512 float16 is 4.9 GiB of vectors (C), and the exact ground truth needs every query scored against all 5M. The sandbox has 7 GB shared by every agent, with a per-process guideline of about 1 GB. So 5M is not run here, and no 5M figure will come from the sandbox.

**The plan.** It is [REFERENCE-MAC-BENCHMARK-PLAN.md](REFERENCE-MAC-BENCHMARK-PLAN.md) §3.1.
- **A further stage of the part A package,** run only when the Mac has at least 32 GB of memory and 40 GB of free disk:
  - vectors 4.9 GiB;
  - IVF-PQ codes about 0.35 GiB;
  - HNSW graph about 0.6 GiB;
  - working files.
- **It is added only after** the 1M stage has run on that Mac once, so that its duration can be estimated from a measurement rather than guessed.
- **What it records:** IVF-PQ64 and HNSW, as the checkpoint asks:
  - recall against exact;
  - warm and cold p95;
  - memory (peak RSS and index bytes);
  - build time and insert cost;
  - file sizes.

## 4. What the independent checkpoint asks next, and where it stands

**Focus: IVF-PQ64 and HNSW.** Measure recall against exact, latency, memory, build and insert, against both sets:
- at 100k: both measured (§2);
- at 1M: IVF-PQ only (HNSW ERROR);
- at 5M: the reference Mac (§3).

**Independent accuracy measurements.** Recall is always against an exact float32 truth computed independently of the index code. Real-world accuracy (owner-judged pairs on real embeddings) is not measured and is kept separate.

## 5. Which set applies, and what "Similar sound" depends on

**Which set applies is the owner's decision** (D-47). Until he chooses, every result is reported against both, and neither set is relaxed to make a result pass. Where they differ:
- **Latency:** the draft's p95 ≤ 50 ms at 1M (ANN plus re-rank) and ≤ 150 ms end to end, against the target's warm p95 < 100 ms and cold p95 < 500 ms.
- **Memory:** the draft's ≤ 256 MiB of similarity structures per model at 1M, against the target's < 1 GB of additional engine memory. These measure different things; the draft is stricter.
- **Scope:** the target adds 10k and 5M sizes, cold search, peak memory, storage and configurable background-indexing limits.

**"Similar sound" depends on Stream D's model choice (D-13: LAION-CLAP against Microsoft CLAP, evaluated head to head).**
- Every figure on this page uses **generated vectors**: the Python space (`vectors.py`, Review 01 and §3.8 of RESULTS.md) or the C++ space `sv-e-cpp-space/2` (14 December; `/1` sets repeated their rows and are not used). Real embeddings have another dimension, another neighbourhood structure and possibly another metric scale, so recall, latency and memory all move with the model.
- The recall gate (≥ 0.95 at 1M on real embeddings), the memory gates (bytes per vector) and the "Similar sound" threshold (a placeholder, 0.8, never shown as a confidence; [CLASSIFICATIONS.md](CLASSIFICATIONS.md) §2) all stay **open** until D's chosen model produces embeddings and owner-judged pairs exist.
- No production index is chosen before then (D-47, E-115).

