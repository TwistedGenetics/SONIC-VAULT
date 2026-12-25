# Vector index trade-off study (Stream E, second increment; HNSW added in the tenth)

**Purpose.** Independent Review 01 asked for a trade-off study across the index options:
- accuracy;
- query latency;
- index size;
- memory;
- build time;
- incremental updates.

It uses the data measured so far, and it informs ADR draft E2.

**Status: provisional.** The production choice is **not** made here. It waits for the reference-Mac benchmark on real embeddings ([REFERENCE-MAC-BENCHMARK-PLAN.md](REFERENCE-MAC-BENCHMARK-PLAN.md)). Until then, generated vectors only.

**What each cell is.** Every figure is one of four kinds:
- **M**: measured once on the sandbox, with the result file named. The sandbox is a shared 2-core x86-64 VM; one core was used, other agents were running, and it is not the reference Mac.
- **C**: computed from array sizes.
- **E**: extrapolated, with the rule given.
- **—**: not measured.

**The data.** 512-d generated unit vectors with families and planted near neighbours ([RESULTS.md](RESULTS.md) §2). This space is deliberately **flat**: at 1M the mean cosine of the 10th and 100th exact neighbours differs by only 0.03. That makes exact recall@10 a harsh test, and real CLAP-family embeddings may behave better or worse. The 1M figures come from one run each.

## 1. The options

| Option | What it stores | Exact scores from |
|---|---|---|
| **BF-f16**: brute force over float16 | the float16 vector file only (needed by every option) | the vectors themselves |
| **BF-f32**: brute force over float32 | a float32 copy | itself |
| **IVF-Flat**: inverted lists over float16 | the float16 vectors reordered by list, plus ids | itself |
| **IVF-PQ64 + re-rank**: inverted lists, 64-byte PQ codes, exact re-rank of the best R candidates | codes, ids, centroids and codebooks; re-rank reads R rows from the float16 file | the float16 file |
| **IVF-PQ32 + re-rank** | the same, with 32-byte codes | the float16 file |
| **HNSW** (USearch, Apache-2.0 ✔ in the register) | vectors (float16 or int8) plus a neighbour graph | the stored vectors, or a re-rank |

## 2. At 1,000,000 vectors (provisional)

| Option | recall@10 against exact | Query p50 / p95, one core | Index size (beyond the shared 977 MiB float16 file) | Resident memory | Build time, one core | Incremental updates |
|---|---|---|---|---|---|---|
| BF-f16 | 1.0 (exact by construction) | C++: **E ≈ 290 ms** (linear from 29.0 ms at 100k, M). NumPy: M 1,141 / 1,171 ms (`index_clustered_1000000.json`) | 0 | 977 MiB (C) if loaded; with the file memory-mapped, page cache instead of heap, but every query touches all of it | none | append a row; tombstone. O(1) by construction; — not timed |
| BF-f32 | 1.0 | E ≈ 155 ms (linear from NumPy's 15.5 ms at 100k, M) | 977 MiB extra copy (C) | 1,953 MiB (C) | none | as BF-f16 |
| IVF-Flat, nlist 1,024 (Python) | M 0.807 (nprobe 8), **0.956** (32), 0.991 (64) | M 10.8 / 21.0 (nprobe 8), **33.8 / 72.0** (32), 67.5 / 122.9 (64); C++ at 1M —, not run (C++ at 100k: §3) | about 4 MiB ids and centroids (C); the vectors are the reordered float16 file | M 982 MiB of arrays | M: coarse k-means 12.1 s + assignment 10.3 s + fill 2.1 s ≈ 24.5 s | as IVF-PQ: assignment only; — not measured |
| **IVF-PQ64 + re-rank 500**, nlist 1,024, C++ | M 0.815 (nprobe 16), 0.855 (32), 0.873 (64), 0.882 (128) (`cpp_index_clustered_1000000.json`) | M **1.74 / 2.60** (16), 2.62 / 3.90 (32), 4.56 / 12.49 (64), 7.96 / 13.94 (128); re-rank rows read with `pread`, cache state not controlled | codes 61 MiB + ids 4–8 MiB + centroids and codebooks 3 MiB ≈ **71 MiB** (C). Index files are implemented since the third increment: M 8.75 MB at 100k (`cpp_persistence_clustered_100000.json`) | M **118 MiB** with the id hash map of the second increment. The sorted arrays that replaced it save ≈ 28 MB (C; not re-measured at 1M, see RESULTS.md §3.5) | M: training on 100k 159 s + assignment and encoding 118 s = **277 s** (Python: 111 s; its k-means uses BLAS) | M at 100k (below): add 0.6 µs, merge 50 µs per item, remove 0.1 µs |
| IVF-PQ64, no re-rank (Python) | M 0.26 (nprobe 32 and above) | M 10.0 / 23.5 (32) | as above | M 67 MiB | as above | as above |
| IVF-PQ32 + re-rank 500 (Python) | M 0.656 (nprobe 64) | M 10.1 / 17.8 (64) | ≈ 41 MiB (C) | M 37 MiB + re-rank reads | M: coarse training and assignment 22.4 s + PQ training 33.5 s + encoding 20.7 s ≈ 77 s | as above |
| HNSW, M = 16, float16 | — | — | graph ≈ 130 MiB (C: 32 ids × 4 B per item on level 0, plus about 4 MiB above), plus its own vector copy unless it shares the file | ≈ 1.1 GiB float16, ≈ 620 MiB int8 (C) | — | insert supported; deletion by tombstones in typical implementations; — not measured |

**Planted near neighbours** are pairs with cosine ≥ 0.94, as for near-duplicate candidates. The Python runs find them with every option at nprobe ≥ 16: planted recall 1.000 at 1M. The C++ bench does not compute planted recall yet: —.

## 3. At 100,000 vectors (provisional)

| Option | recall@10 | p50 / p95 (ms) | Resident memory | Build | Source |
|---|---|---|---|---|---|
| BF-f16, C++ | 1.000 | **29.0 / 31.4** | 103 MiB | none | M `cpp_index_clustered_100000.json` |
| BF-f32, NumPy | 1.000 | 15.5 / 17.6 | 195 MiB | none | M `index_clustered_100000.json` |
| IVF-Flat, nprobe 16 / 64 (Python) | 0.951 / 0.987 | 4.2 / 7.7; 23.7 / 32.8 | 99 MiB | ≈ 4 s | M `index_clustered_100000.json` |
| **IVF-Flat, C++, nprobe 16 / 32 / 64** (fourth increment) | **0.963 / 0.979 / 0.986** | **2.28 / 3.91; 4.49 / 6.22; 8.69 / 10.92** | **106.1 MB heap (measured)** | training 18.5 s + assignment 1.4 s | M `cpp_flat_vs_pq_clustered_100000.json` |
| IVF-PQ64 + re-rank 500, C++, nprobe 16 / 32 / 64 (same run) | 0.942 / 0.956 / 0.963 | 1.00 / 1.28; 1.29 / 1.54; 1.83 / 2.06 | 10.76 MB heap (measured) + re-rank rows read from the file | training 75.4 s + encoding 4.4 s | M (same file) |
| IVF-PQ64 + re-rank 500, C++, nprobe 16 / 32 / 64 | 0.942 / **0.956** / 0.963 | 1.06 / 1.47; **1.31 / 1.61**; 1.77 / 2.05 | 142 MiB (129 MiB of it float16 rows in memory) | training 70.6 s + encoding 4.3 s | M `cpp_index_clustered_100000.json` |
| IVF-PQ64 + re-rank 100, C++, nprobe 32 | 0.833 | 0.80 / 1.07 | same | same | M |

**Incremental updates** (IVF-PQ64 + re-rank 500, nprobe 32, C++, M, `cpp_incremental_clustered_100000.json`):

| Step | Result |
|---|---|
| Build | on 90,000 vectors |
| Add 10,000 to the exact delta list | 0.61 µs p50 each |
| Search with the delta list | 3.88 ms p50, recall@10 0.963 |
| Merge | 0.495 s (≈ 50 µs per item) |
| Search after the merge | 1.88 ms p50, recall@10 0.9557 (the full build's value) |
| 936 removals | 0.11 µs p50 each; recall unchanged |

Quantiser drift was not measured: the quantiser was trained on data that included the added items.

## 4. Against the draft budgets (ARCHITECTURE.md §6.1, for the reference Mac)

The draft budgets are goals for the owner's approval, not claims. The ticks compare this sandbox's provisional figures with them:

| Option | ≤ 256 MiB resident at 1M | ANN p95 ≤ 50 ms at 1M | recall@10 ≥ 0.95 | Build ≤ 15 min | Insert ≤ 1 ms |
|---|---|---|---|---|---|
| BF-f16 | only if memory-mapped pages count as reclaimable cache | ✗ on the sandbox (E 290 ms); **—** on Apple Silicon (NEON, native float16) | ✓ | ✓ | ✓ |
| IVF-Flat | ✗ (982 MiB) | ✗ for Python (72 ms p95 at nprobe 32); C++ — | ✓ (0.956) | ✓ | ✓ |
| IVF-PQ64 + re-rank 500 | ✓ (118 MiB) | ✓ (2.6–13.9 ms) | **✗ (0.815–0.882 on this flat space)** | ✓ (277 s) | ✓ (0.6 µs to the delta list) |
| HNSW (own, M 16) | ✗ unless int8 or memory-mapped (C: 977 MiB of float16 plus about 120 MiB of graph at 1M) | — at 1M; 100k p95 9.5 ms at ef 128 (M, loaded sandbox) | — at 1M; 100k 0.969 at ef 128, 0.983 at ef 256 (M) | — at 1M; 100k took 10-11 min (M), so 1M is likely to miss it | **✗** at 100k: 6.3 ms per insert at efConstruction 200 (M) |

**What the trade-off is, on present evidence:**
1. **No option meets every draft budget** on this generated space and this machine.
   - **IVF-PQ meets memory and latency, not recall.** It is the only option inside the resident-memory budget at 1M.
   - **IVF-Flat and brute force meet recall, not memory.** Brute force also misses latency, at least on the sandbox.
2. **Ways to raise IVF-PQ's recall at a small latency cost** (all — not measured):
   - deeper re-rank (1,000 to 2,000 rows read from the file, about 1 to 2 MiB per query);
   - 128-byte codes (122 MiB of codes at 1M);
   - a learned rotation before PQ (OPQ);
   - reducing 512 dimensions to 256 by PCA before indexing.
3. **Brute force depends most on the platform.** Apple Silicon's NEON with native float16 arithmetic, and memory bandwidth, are not represented by an SSE2 x86 VM. Brute force could meet the latency budget up to some N on the reference Mac. That N is the breakpoint ADR draft E2 needs.
4. **HNSW, measured at 100k in the tenth increment** with an own implementation, no dependency ([RESULTS.md](RESULTS.md) §3.8):
   - **recall:** 0.938, 0.969 and 0.983 at ef 64, 128 and 256;
   - **latency:** p50 2 to 8 ms;
   - **memory:** 119 MiB;
   - **build:** about 10 minutes, with **6 ms per insert**.

   At 100k, IVF-PQ is faster and 12 times smaller at similar recall, and HNSW keeps its recall through inserts. A library HNSW (USearch, hnswlib) may build faster. Its licence and register steps come first (LICENCES.md §3.1).
5. **Close neighbours are found by every option.** This is near-duplicate candidate generation, and every option achieves it in Python at nprobe ≥ 16. The trade-off therefore matters for "Find Similar Sounds" (musically similar, kind 4), not for near-duplicate candidates (kind 3).

**The draft target is not met.** The draft 95 % recall@10 target stays (Review 02). The provisional one-million-vector results do **not** meet it: IVF-PQ reaches 0.815 to 0.882 at 1M on this generated space, and no other index has been run at 1M. **The production index is not chosen from synthetic-vector results** (Review 02; E-115).

**Provisional recommendation, unchanged from ADR draft E2:**
- **Interface.** One `VectorIndex` interface. Every displayed score is exact.
- **Small libraries.** Brute force up to a breakpoint, to be measured on the reference Mac.
- **Above the breakpoint.** IVF-PQ with exact re-ranking from a memory-mapped float16 file, as the dependency-free default.
- **USearch HNSW** is measured alongside it before the production choice.
- **Recall budget.** Real embeddings decide whether 0.95 recall@10 is reachable within the memory budget. If it is not, the budget is the owner's decision.
