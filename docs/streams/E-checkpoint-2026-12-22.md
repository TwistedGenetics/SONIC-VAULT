# Stream E checkpoint, 22 December 2026, 09:00 UTC (D-53: E becomes part of Stream 2)

Written when the lead stopped Stream E. Nothing below was running when this was committed: no queue entry, no job.

## Branches, commits, worktrees

| Branch | Head | State |
|---|---|---|
| `phase-5/similarity` | `02bd9516` | the stream's own branch up to 14 December; worktree `/home/claude/sv-wt/E`; not touched since |
| `integration-work/E-app` | `5e51c23b` | merged into integration (similarity in the app) |
| `integration-work/E-app2` | `2c885e5b` | merged (D-44/D-45 in the tab, near-duplicate/0.2 evaluation, D-46 preview) |
| `integration-work/E-app3` | `d31c8201` | merged (scale validation, threaded exact search, embeddings refusal test) |
| `integration-work/E-d52` | this commit | D-52 work in progress, from `origin/integration/2026-12-14` `e392b525`; worktree `/home/claude/sv-wt/int-E` |

Uncommitted changes: none. Build directories: only `build/local-gui` in `/home/claude/sv-wt/int-E` (built at E-app3; not
rebuilt on this branch). Generated datasets: none left (`/home/claude/e-scale` is empty; temporary libraries are removed by the benches).
Helper scripts outside the repository (not needed to resume): `/home/claude/e-scripts/`.

## The five D-52 tasks: what is established

1. **Root cause of adjacent-note matches: NOT established.** Written and committed: `prototypes/similarity/study_adjacent_notes.py`
   (development seed 701 only). It was queued once and removed from the queue before it ran: **it has never run; there is
   no result.** Hypothesis to test with it, not a finding: `fingerprint/0.1-proto` scores agreement only over cells masked
   in *both* items (within 35 dB of each item's loudest cell); for a tonal sound those cells are mostly spectral peaks,
   whose fine-structure sign is positive, so two different notes agree wherever their masks happen to overlap, and only
   the coverage rule (overlap at least half of the smaller mask and a quarter of the larger) stands in the way. The
   script records, per class and semitone distance, the score, the cells in both, the cells in either and the share of
   positive signs, and two prototype candidates (`union`: agreeing cells over cells masked in either; `gate02`). Run:
   `svrun.sh E-d52-study bash -c "cd /tmp && OPENBLAS_NUM_THREADS=1 python3 -I <worktree>/prototypes/similarity/study_adjacent_notes.py --out <worktree>/prototypes/similarity/results/d52_adjacent_notes_dev701.json"` (needs FFmpeg; a few minutes).
2. **Taxonomy and decision procedure: not written for D-52.** What exists: the six classifications in code
   (`Classification.h`, `classify()`: identical file, same audio, then a pitch relationship if the shift explains the
   pair better, then near duplicate, then similar sound), with unit tests (`test_classification.cpp`) and deterministic
   service tests per class (`test_library_similarity.cpp`). Duplicates and Find Similar are already separate outputs
   (`duplicatesOf`, `pitchRelationsOf`, `findSimilar`). The per-class deterministic set for D-52 is defined (class set below), not generated.
3. **Proposal and validation specification: only the datasets.** `docs/parallel/review-04/stream-E.md` holds a status
   paragraph and nothing for the reviewer yet. No acceptance threshold, test or app behaviour was changed.
   Known measurements to carry into it (all generated data, implementation-reported): RESULTS.md §6.4, §7, §8.1
   (precision 0.238 at 1,000 and 0.071 at 10,000 tonal one-shots, recall 1.000; the 0.2 duration gate on fresh sets:
   F1 false positives 242 to 103, F2 precision 0.247 to 0.396).
4. **Memory above 1 GB at 1M: measured, options not measured.** RESULTS.md §8.2: added resident memory 1,120 MiB after
   start-up and 1,453 after a pass (864 to 952 MiB heap); the two exact indexes are about 675 MiB. A bench for the
   options (memory-mapped float16 rows, int8 first scan with exact re-ranking, build time of one index) was drafted
   but **not saved or committed**: design in "To resume" below. Nothing was built into the app.
5. **Nothing deletes, moves or modifies: covered by existing tests, no new test added.** `test_kinds.cpp` and
   `test_service_invariants.cpp` scan the two modules' sources; `test_library_similarity.cpp` and the app self-test hash
   every library file before and after. A planned extra check (the `sample_files` rows unchanged across indexing,
   decisions, regrouping and the pitch query) is not written.

## Seeds

- **Development (free to use):** 98, 99, 201, 398, 399, 498, 499, **701** (D-52 class set), 20261215 (app-style tonal set, 1k and 10k).
- **Already spent as evaluation, never reuse as fresh:** 202, 302, 501, 502, 601 (F1), 602 (F2).
- **Untouched, reserved for D-52's evaluation, run once after the reviewer answers and a candidate is frozen:** **801**
  (class set), **811, 812, 813** (app-style tonal set at 1k, 10k, 100k).
- Other seeds used inside benches: 3, 7, 11, 99, 20261222, 20261223 (planned). The list is in
  `prototypes/similarity/fresh_sets.json`, checked by `test_fresh_sets.py`.

## Dependencies

- Reviewer (ChatGPT): the validation specification, before any threshold or method change; RESULTS.md §7 (0.2) is with the lead for review.
- Owner: E-Q1 (experimental methods in the beta; likely off by default, D-53 §8.5), E-Q3 (library-wide list), E-Q4 (budget), E-Q5 (judged pairs: the only route to real-world accuracy), E-Q6 and E-Q8 (the D-46 action), E-Q9 (reference Mac).
- D-13: no verified embedding model; `embeddings` accepts nothing else (tested). Embedding integration not started.
- Evaluation at 100k from audio (seed 813) needs about 40 minutes of slot time in pieces of 15 (extrapolated, RESULTS.md §8.1).

## Traps in these modules

- `sv_similarity` must not contain the words `rename`, `unlink`, `remove_all`, `DELETE FROM`, `sv/db/` (a source scan in `test_kinds.cpp`, comments included); `sv_similarity_service` has its own scan (`test_service_invariants.cpp`: exactly one DELETE, of near groups, and two UPDATEs that end decisions).
- The fingerprint, both vectors and `VectorStore.cpp` must stay bit-exact with the Python prototypes: no `-ffast-math`, no FP contraction; change a method only under a new version name.
- `BruteForceIndex::search` is not safe against concurrent `add`/`remove`: the service's shared lock protects it. glibc's reader preference starves a writer if readers re-lock in a tight loop (a test timed out that way under ThreadSanitizer).
- The service's cache layout (`similarity-cache/1`) is duplicated in `bench_scale.cpp`'s seeding; change both together, or the scale bench's "nothing recomputed" check fails.
- `feature_vectors` rows of audio no sample has any more are never removed (by design, migration 0011); the indexes drop them at the next pass.
- The scale bench's 1M case needs about 5 GB of disk and 1.6 GB of memory for four minutes; run it only on a quiet queue. A workspace restart kills detached jobs: use a resumable script and discard interrupted runs.
- `test_fresh_sets.py` fails if an evaluation seed appears in the used list: add a seed to `seeds_used_before` only when it is run.
- Near-duplicate thresholds (0.8748, 0.9726) live in `Classification.h`, `Kinds.h`, `NearDuplicates.h` and the Python scripts; they are not to change before the reviewer answers.

## To resume

1. Run the study (task 1) on seed 701; write the root cause with its score distributions into `docs/parallel/review-04/stream-E.md`.
2. Write the taxonomy with its decision procedure and the validation specification there (datasets above; precision, recall and false positives per 1,000 sounds per class at 1k, 10k, 100k; budgets; proposed thresholds as proposals only).
3. Memory bench (hidden `[.memory]` in `tests/streams/similarity/`): N unit vectors at 66 and 160 values; A the in-memory index; B the same float16 rows memory-mapped and scanned with `dotHalf` (answers must be bit-identical); C int8 rows with exact re-ranking of the best 200, 1,000 and 5,000 (count the queries whose top 20 are identical; never assume); D the build time of one index.
4. The suggestions-only test of task 5.

## Update, 22 December 2026, 10:00 UTC (resumed as Stream 2's worker; then stopped again)

- `origin/integration-work/C-d52` merged; the reviewer file is `docs/parallel/review-04/stream-2.md`, section "Near
  duplicates and similarity" (N.1 to N.7); `stream-E.md` removed.
- Task 1 done on the development seed: the study ran once (results in `prototypes/similarity/results/d52_adjacent_notes_dev701.*`).
  Cause 1 (the score ignores cells only one sound has) is established on seed 701; cause 2 (near-unison tonal sounds)
  is still a hypothesis.
- Tasks 2, 3 and 5 written and tested; the experimental switch is in the service and the tab, default on in one
  constant (`service::experimentalNearDuplicatesDefault`).
- Evaluation seeds 801, 811, 812, 813 are still untouched. No threshold or test criterion changed; 0.1 stays.
- Task 4 (memory options) not started: P2. The bench design above stands.
- Tests on this branch: gui build, `-R similarity` 86/86, the four app self-tests pass. The whole suite was not run here.

