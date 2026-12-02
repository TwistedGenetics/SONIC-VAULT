# Stream E: similarity

**Branch:** `phase-5/similarity`, head `73bcec1`. Pull request into `develop`: see the dashboard (draft until this review).

The stream's documents (on its branch, under `docs/research/similarity/`):
- `ARCHITECTURE.md`;
- `RESULTS.md`;
- `TRADEOFFS.md`;
- `REFERENCE-MAC-BENCHMARK-PLAN.md`;
- `SIMILARITY-MAP.md`;
- the ADR drafts E1 and E2.

## Delivered (stream-reported)

- **`sv_similarity` in C++**, linking `sv_core` only:
  - an exact float16 store with fixed-order dot kernels, vectorised by the compiler with no intrinsics;
  - brute-force and IVF-PQ indexes with exact re-ranking, a delta list, tombstones and merge.
- **Near-duplicate fingerprint** ported from the Python reference. It is bit-exact on 9 test signals, and its resampler agrees within 2.3e-15.
- **Star grouping.** The user's pair decisions, keyed by audio hash, override scores.
- **Mock C2 provider in C++.** Its golden float32 bit patterns and the SHA-256 of 4,000 vectors match Python.
- **Review 01 duplicate kinds.** Four kinds are kept apart in code (`Kinds.h`) and in the schema proposal:
  - identical file;
  - same audio;
  - near duplicate;
  - similar sound.

  Each pair gets at most one kind, the most specific its evidence supports. An embedding never makes a near duplicate. "Similar" is never a duplicate group.
- **The invariant "nothing is deleted, moved or merged automatically"** is stated and tested in C++ and in the schema proposal tests.
- **Trade-off study and reference-Mac benchmark plan.**

## Tests (stream-reported)

- **C++:** 31/31; also under ASan and UBSan (441,268 assertions).
- **Python:** 35/35.
- **Parity:**
  - brute-force neighbours: 0 differences in 40 × top-10;
  - IVF-PQ recall@10 against Python within 0.002;
  - float16 bytes identical to NumPy's.
- **CI stream checks** at `22c20bb` were green. The `73bcec1` run is on the dashboard.

## Measurements: provisional, sandbox, run once, generated data, not the reference Mac

| Measurement | Result |
|---|---|
| 100k, IVF-PQ64 with re-rank 500, nprobe 32 | 1.31 ms p50, recall@10 0.956, 142 MiB |
| 100k, brute force (float16) | 29.0 ms, exact |
| 1M, re-rank 500 | nprobe 16: 1.74 ms, recall 0.815. nprobe 128: 7.96 ms, recall 0.882. 118 MiB resident, peak RSS 403 MiB |
| Incremental, 100k | add 0.61 µs each; merge 0.495 s; recall after the merge equal to a full build |
| Fingerprint | 1.79 ms per audio second; 9,964 bytes per audio second |

## Findings and limitations

- **Recall@10 at 1M is 0.82–0.88**, below the draft 0.95. No option meets every draft budget (TRADEOFFS §4).
- **About 40 MiB of the 1M index is an id map.** This is estimated, not measured. A sorted array is next.
- **Not run:**
  - macOS;
  - C++ brute force at 1M (too large for the sandbox);
  - cold cache;
  - repeat-run spread;
  - HNSW;
  - IVF-Flat in C++;
  - index persistence (next).

## C2 and the PCM identity

E agrees with the switch to the PCM hash. Consequence, decided by the lead: the index holds one row per distinct PCM hash, and results are expanded to every sample with that audio.

Open risk: a decoder change alters the PCM hash and orphans pair decisions. A carry-over design is requested, as a proposal only.

## Owner decisions

1. Labels for the four kinds: "Identical file", "Same audio", "Near duplicate", "Similar sound". This changes F-32's approved wording.
2. Recall against memory at 1M.
3. Running part A of the reference-Mac plan now. It uses generated vectors only.
4. The earlier questions in `ARCHITECTURE.md` §13.
