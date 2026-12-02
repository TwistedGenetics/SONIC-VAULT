# Parallel Development Independent Review 03: evidence index

Prepared by the lead. Implementation evidence, not independent verification (D-29). Each stream writes its
package on its own branch as `docs/parallel/review-03/stream-X.md`; this index points to the exact commit of
each. Packages are updated as streams finish increments; the commit below is the one the package describes
only if the package says so (each package names its own head).

## Packages at the time of writing (2 December 2026, 14:10)

| Stream | Branch | Head | Package | PR |
|---|---|---|---|---|
| A Core | `phase-1/final-closeout` | `a73906d` | present | #12 (draft) |
| B Organisation | `phase-2/library-organisation` | `18abd0f` | **not yet written** (GUI increment in progress) | #4 (draft) |
| C Editor | `phase-3/sample-editor` | `46b276d` | **not yet written** (variant A window in progress) | #5 (draft) |
| D AI/DSP | `phase-4/ai-dsp` | `e9973d5` | present | #6 (draft) |
| E Similarity | `phase-5/similarity` | `f71b8a3` | present | #7 (draft) |
| F Export | `phase-6/export` | `7e3a134` | present | #8 (draft) |

Read a package at its commit with `git show <head>:docs/parallel/review-03/stream-X.md`.

## CI by exact commit

Generated with `tools/ci/ci_by_commit.py` (GitHub check runs for each branch's head SHA; "not run" means
the workflow does not run on that branch; "running" or "queued" means no result yet).

| Branch | Commit | Linux GUI build and screenshot regression | Linux x64 (all stream tests) | Linux x64 | Python prototypes | Schema and recipe checks (macos-latest) | Schema and recipe checks (ubuntu-24.04) | Windows x64 | macOS arm64 (app + tests) | macOS arm64 ThreadSanitizer |
|---|---|---|---|---|---|---|---|---|---|---|
| `develop` | `7477ae0` | running | not run | running | not run | queued | pass | running | queued | queued |
| `phase-1/final-closeout` | `a73906d` | pass | not run | pass | not run | pass | pass | pass | pass | pass |
| `phase-2/library-organisation` | `18abd0f` | pass | pass | pass | pass | pass | pass | pass | pass | running |
| `phase-3/sample-editor` | `46b276d` | pass | running | running | pass | pass | pass | **FAIL** | running | running |
| `phase-4/ai-dsp` | `e9973d5` | pass | **FAIL** | **FAIL** | pass | pass | pass | **FAIL** | **FAIL** | **FAIL** |
| `phase-5/similarity` | `f71b8a3` | pass | pass | pass | pass | pass | pass | pass | running | running |
| `phase-6/export` | `7e3a134` | pass | pass | pass | pass | pass | pass | **FAIL** | **FAIL** | **FAIL** |
| `beta/0.1.0-phase1` | `5676219` | cancelled | not run | cancelled | not run | pass | pass | cancelled | cancelled | not run |

**Reading the failures (lead-checked from the logs):**
- **D `e9973d5`:** on every platform exactly two failures, both intended and reported, not hidden: the
  restored gating key/0.3.0 test (F-D12, Reese MIDI 29 read as F major) and `ai_dsp_port_validation_report`
  (319 of 320 gating rows; the FAIL is the same case). Review 02: not to be reclassified.
- **F `7e3a134`:** two real defects in new tests, sent back to F: Windows build (`fopen` given a
  `std::filesystem::path` in `test_real_disk_full.cpp`) and macOS previews path check (`/private/var` against
  `/var`). Not weakened.
- **C:** the intended S-5 failure (the 4 dB guard, Review 02) is expected on its full matrix.
- **Stable beta `5676219`:** unchanged; its old CI jobs show cancelled (superseded at the time), not failed.

## Inter-stream integration tests (checkpoint item)

Planned in [../INTEGRATION-TESTS.md](../INTEGRATION-TESTS.md). An integration rehearsal of all six streams in a
scratch worktree (Stream F, not pushed) is running; its result feeds that plan.
