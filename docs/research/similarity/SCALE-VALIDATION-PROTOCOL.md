# Similarity in the app at 10k, 100k and 1M: protocol and acceptance criteria (written before the runs)

Stream E, 22 December 2026, the lead's instruction. Committed before the scale bench is written or run.
**Every figure this produces is: cloud workspace (2 shared vCPU, Linux x86-64), generated data: not the reference Mac, not
real-world.** Missing data is ERROR, never a pass; a miss is reported as a miss.

## What is measured, through the app's own service (`sv_similarity_service`)

**A. End to end from audio, 10,000 generated WAV files** (`sv_tests_similarity_service "[.bench]"`, `SV_BENCH_FILES=10000`):
the real scanner, then the service's first pass (decode through C1, the three methods, writes, near-duplicate
candidates verified, grouping): seconds per decoded sound, comparisons, pairs, cache bytes, warm query latency.

**B. Seeded libraries of N = 10,000, 100,000 and 1,000,000 samples** (`"[.scale]"`, `SV_SCALE_N`). Decoding a million
generated files is not feasible here (about 36 ms each: 10 hours), so the library is seeded as the service would
have left it: `svault`'s synthetic sample rows; for each decoded audio the two stored vectors (a pool of 64 generated
sounds' real vectors, each perturbed with seeded noise and renormalised) and a cache entry with a real fingerprint of
the pool sound; N/100 seeded near pairs. The service must accept the seed as its own (nothing pending, nothing
recomputed), or the run is void. Then, with the files' pages dropped from the guest page cache (`posix_fadvise`,
Linux):
1. **start-up**: constructing the service until it is searchable (indexes built from the stored vectors);
2. **cold first query**: the first `findSimilar` + `duplicatesOf` after that start-up;
3. **warm queries**: 200 random samples, `findSimilar` (k 20, with rows) in both modes and `duplicatesOf`: p50, p95;
4. **a pass with nothing new** (what runs after every scan): the scan of the catalogue and the regrouping;
5. **new sounds at N**: 200 generated WAV files added in a second library, scanned, indexed: seconds per sound,
   comparisons (the near-duplicate pass per new sound against N);
6. **memory**: resident set before the service and after start-up (the difference), and the process peak;
7. **storage**: the library database with and without the vectors, and the cache file.
The first-time pass over N sounds from audio at 100k and 1M is not measured: it is **extrapolated** from 5 and
labelled so.

## Acceptance criteria (stated now)

| # | Measure | Criterion | Source |
|---|---|---|---|
| C1 | warm `findSimilar` p95, each mode, each N | ≤ 50 ms | draft budget (ARCHITECTURE §6.1); also inside the reviewer's < 100 ms |
| C2 | warm Similar-tab query (`findSimilar` + `duplicatesOf`) p95, each N | < 100 ms | reviewer's target (D-47) |
| C3 | cold first query, each N | < 500 ms | reviewer's target (D-47) |
| C4 | start-up until searchable | ≤ 2 s at 10k, ≤ 10 s at 100k, ≤ 60 s at 1M | Stream E, set here |
| C5 | added resident memory after start-up | < 1 GB at 1M (reviewer); ≤ 256 MiB at 1M (draft) | D-47, both reported |
| C6 | a new sound indexed at N (decode, methods, writes, candidates verified) | ≤ 100 ms per sound at 10k and 100k; ≤ 250 ms at 1M | Stream E, set here |
| C7 | a pass with nothing new (background) | ≤ 1 s at 10k, ≤ 10 s at 100k, ≤ 120 s at 1M | Stream E, set here |
| C8 | first pass from audio (A, 10k) | ≤ 60 ms per decoded sound | Stream E, set here |

D-47's own budgets stay provisional (the owner chooses, E-Q4); C4, C6, C7 and C8 are engineering criteria of this
validation, not owner budgets. No approximate index is used or chosen (D-47). What misses at 100k or more and matters
for the Similar tab is fixed afterwards with exact results unchanged, and measured again.
