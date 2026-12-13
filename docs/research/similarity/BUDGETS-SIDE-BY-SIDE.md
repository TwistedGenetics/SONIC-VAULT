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
- **HNSW build and insert:** §3.9, the eleventh increment.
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
| HNSW, 1M | — | ERROR | ERROR | ERROR |
| End to end with SQL filters and rows | — | ERROR (draft 150 ms) | — | — |

### 2.2 Recall@10 (against exact float32 truth, generated vectors)

| Index | 100k | 1M | Draft and target ≥ 0.95 |
|---|---|---|---|
| IVF-Flat nprobe 16 / 32 / 64 | 0.963 / 0.979 / 0.986 | 0.956 at nprobe 32 (Python) | ✓ at 100k; ✓ at 1M (Python only) |
| IVF-PQ64 rr500 nprobe 16 / 32 / 64 | 0.942 / 0.956 / 0.963 | 0.815 / 0.855 / 0.873 (0.882 at 128) | ✓ at 100k (nprobe ≥ 32); **✗ at 1M** |
| HNSW ef 64 / 128 / 256 | 0.938 / 0.969 / 0.983 | ERROR | ✓ at 100k (ef ≥ 128); ERROR at 1M |

**The 1M results do not meet the 0.95 target** (IVF-PQ 0.815–0.882), on this deliberately flat generated space. That is said plainly, as Review 02 asks.

### 2.3 Memory at 1M

| Index | Measured or computed | Draft ≤ 256 MiB of structures | Target < 1 GB of additional engine memory |
|---|---|---|---|
| IVF-PQ64 rr500 | 118 MiB resident, measured; the re-rank reads rows from the memory-mapped file | ✓ | ✓ (118 MiB plus page cache, which the target's measure may count: ERROR until measured as the target defines it) |
| IVF-Flat | 982 MiB of arrays, measured in Python | ✗ | ✓ just under, if the float16 rows count once (C) |
| HNSW, M 16, float16 | C: 977 MiB of vectors plus about 120 MiB of graph | ✗ | ✗ (C: about 1.07 GiB); with int8 rows ✓ (C: about 620 MiB) |
| Exact float16 | C: 977 MiB, memory-mapped | ✗ unless page cache counts as reclaimable | ✓ just under (C) |

**Peak memory** measured so far: IVF-PQ at 1M, 403 MiB during training. At 1M with HNSW: ERROR.

### 2.4 Build, insert, storage

| Index, N | Build (sandbox, one thread) | Insert per item | Storage | Draft: build ≤ 15 min at 1M; insert ≤ 1 ms |
|---|---|---|---|---|
| IVF-PQ64, 1M | 277 s (training on 100k, then encoding) | 0.6–1.3 µs to the delta list; merge ≈ 50–58 µs per item | 8.8 MB index file at 100k; ≈ 71 MiB at 1M (C) | ✓ ✓ |
| IVF-Flat, 100k | 36 s | 1.7 µs, delta list; merge 68 µs per item | 1.8 MB plus the vector file | ✓ at 100k; 1M ERROR |
| HNSW, 100k | §3.9 of RESULTS.md (the eleventh increment's own implementation, before and after) | §3.9 | 113 MB file at 100k (rows in the file) | **✗ insert at 100k** (see §3.9); 1M build ERROR |

**Indexing throughput.** It is the inverse of the build time: IVF-PQ at 1M ≈ 3,600 items per second including training; HNSW at 100k, see §3.9. Embedding throughput (the model) is Stream D's and is not measured.

### 2.5 Threads, persistence and limits

| Requirement | State |
|---|---|
| Never on the GUI or audio threads | `sv_similarity` creates no threads and has no GUI or audio code (module rule; `test_kinds.cpp` scans the sources). Its callers run it in the analysis worker or a search thread. **ERROR until integrated:** no caller exists yet, so it cannot be shown on the running app |
| Persists across restarts | ✓ for every index: save and load, answers identical warm and cold (RESULTS.md §3.8) |
| Configurable background-indexing limits | **ERROR, not implemented.** Proposed in [MUSIC-PRODUCTION-MODE.md](MUSIC-PRODUCTION-MODE.md) §3 |
| 5M | **ERROR, not measured. Planned for the reference Mac** (§3) |

## 3. 5M: planned for the reference Mac, not the sandbox

**Why not here.** 5M × 512 float16 is 4.9 GiB of vectors (C), and the exact ground truth needs every query scored against all 5M. The sandbox has 7 GB shared by every agent, with a per-process guideline of about 1 GB. So 5M is not run here, and no 5M figure will come from the sandbox.

**The plan.** It is added to [REFERENCE-MAC-BENCHMARK-PLAN.md](REFERENCE-MAC-BENCHMARK-PLAN.md) §3.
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
