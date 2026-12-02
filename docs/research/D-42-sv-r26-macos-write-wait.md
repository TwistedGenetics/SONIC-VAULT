# D-42: the macOS SV-R26 write wait of 1,092.92 ms (KI-66): investigation note

Stream A, 2 December 2026. **Status: open. The cause is not established yet.** This note gives the
evidence so far, what it rules out and what it does not, the diagnostics now in the test, and the CI
stress run prepared to separate the four candidates D-42 names. The 250 ms limit is unchanged and
nothing is excluded or suppressed.

## 1. The failure

| | |
|---|---|
| Run | 46836604776, attempt 1, job 143306488126 ("macOS arm64 (app + tests)"), 07:55–08:02 UTC |
| Commit | `e9515ab` (PR #8, Stream F). Checked: against its merge base with `develop` (`c0c96bb`) it changes only `modules/sv_export`, `tests/streams`, `schema/export-profiles`, `schema/proposed`, `prototypes/export` and docs. No database, library, core, third-party, CMake or `test_scanning.cpp` change |
| Check | `tests/unit/test_scanning.cpp:372`, `CHECK (longestWaitMs < 250.0)`: **1092.92 ms over 320 writes** |
| Attempt 2 | job 143403305349, 10:48–11:03 UTC, same commit: the macOS job passed. Only the macOS job was run again; the other four jobs of attempt 2 are attempt 1's results carried over (same start and end times) |

## 2. What the two logs show

Both attempts ran on the same image and machine type:

| | Attempt 1 (failed) | Attempt 2 (passed) |
|---|---|---|
| Image | `macos-26-arm64` 20261123.0526.1 | the same |
| System | macOS 26.7.2 (25G332), arm64 | the same |
| Machine | Apple M1 (Virtual), 3 logical CPUs, 7,516,192,768 bytes | the same |
| ctest | `--parallel 3`; SV-R26 has `RUN_SERIAL` | the same |
| SV-R26 | test #152, **ran alone, last of 272**; 10.15 s | test #152, ran alone, last of 272; 9.83 s |
| Just before it, alone too | SV-R03 (#150) passed, 26.20 s; #151 passed, 0.08 s | SV-R03 passed, 27.70 s; #151 passed, 0.09 s |

So no other test of ours was running when the wait happened: `RUN_SERIAL` makes ctest wait for the
running tests to finish and start nothing beside it. What else ran on the virtual machine (system
services, indexing) is not in the log.

**History** (the last 60 "Build and test" runs, 00:54–11:13 UTC on 2 December, every attempt, a job
counted once when an attempt carried it over):

| Job | SV-R26 runs | SV-R26 failed | SV-R26 duration, min / median / p90 / max | SV-R03 failed |
|---|---|---|---|---|
| macOS arm64 | 59 | 1 (this one) | 6.10 / 8.39 / 9.43 / 11.79 s | 0 |
| Windows x64 | 59 | 0 | 2.93 / 5.88 / 6.27 / 11.37 s | 4 (46828740808, 46817197164, 46804165979, 46804146822) |
| Linux x64 (sanitizers) | 60 | 2 | 3.16 / 3.46 / 4.21 / 4.48 s | 1 |

Both Linux failures were on `lead/ubsan-halt` (runs 46800292841 and 46802680918, 389.11 ms over 400
writes), with `print_stacktrace=1`, whose symbolisation inside a write is the cause KI-70 records.
They are not comparable with this one.

The failing test's duration, 10.15 s, is inside macOS's ordinary range. The run was not slow overall;
one write waited about 1.1 s.

## 3. What the test recorded, and why that cannot decide

Before this change the test kept only the longest wall-clock time from `BEGIN IMMEDIATE` to the end
of `COMMIT` on the interface connection, and the number of writes. Each of the four candidates
fits a 1.09 s interval like that:

- **Application contention.** The interface waits for the background transaction that holds the
  write lock. That is an analysis batch of at most 16 files (`Scanner.cpp`), a discovery flush, or a
  "missing" update of at most 500 rows. The test needs only one of them to take about 1 s.
- **File-system activity.** Commits do not `fsync` (WAL, `synchronous = NORMAL`). A checkpoint does,
  and the automatic checkpoint runs in whichever connection's commit takes the WAL over 1,000 pages.
  That can be the interface's own `COMMIT`. A slow `fsync`, or a slow read or write inside the
  holder's transaction, would stretch it.
- **Operating-system scheduling.** The holder, or the interface thread, may be ready to run but not
  given a processor.
- **Hosted infrastructure.** The hypervisor may pause the virtual machine's CPUs for about 1 s.
  Every interval that includes the pause gets longer.

None of these can be read from attempt 1's log. The evidence needed was not recorded.

## 4. Diagnostics now in the test (`df8b517` on `phase-1/final-closeout`)

The check and its 250 ms limit are unchanged. On every run the test now prints `[SV-R26 timing]`
lines. They are also attached to a failure, and the test is tagged `[print-on-pass]`, so on
`develop` the print-on-pass step shows a baseline from every passing run.

- **Every write in parts.** `BEGIN IMMEDIATE`, `UPDATE` and `COMMIT` are timed separately. Also
  recorded: when the write lock was taken, the failed attempts to take it (one busy-handler call
  each; first, last, and the longest gap between attempts), and the interface thread's time inside
  SQLite's reads, writes, `fsync` and SQLite's own sleeps. For the duration of the write it records
  the process CPU time, the interface thread's CPU time and, on Linux, the thread's wait for a
  processor (`/proc/thread-self/schedstat`).
- **Every hold of the write lock by every connection.** `tests/unit/LockTiming.h` is a pass-through
  SQLite VFS, registered as the default for this test only. It records when each connection takes
  and releases the WAL write lock (WAL-index lock slot 0), and on which database file. For each hold
  it records the holding thread's CPU time, its time in SQLite file calls (and `fsync`) and SQLite
  sleeps, and on Linux its wait for a processor. It also records checkpoints (slot 1) and every
  `fsync`. For the slowest write the test prints the holds that overlapped its wait and how much of
  the wait they cover.
- **A control thread.** A separate thread sleeps 5 ms at a time and records how late it wakes. The
  test prints the lateness during the slowest write and over the whole run, with the whole run's
  wall time against its process CPU time.

The four candidates should then show differently:

| Cause | Expected signature in the printed lines |
|---|---|
| Our contention (a long transaction) | a background hold covers the wait; the holder's CPU ≈ the hold; control thread on time |
| File system | the holder's file calls or `fsync` ≈ the hold; or the interface's `COMMIT` long, with a checkpoint and `fsync` in it |
| OS scheduling | hold or wait long; the thread's CPU and file calls small; on Linux its wait for a processor ≈ the gap; control thread late |
| Hosted infrastructure (VM pause) | everything stretched together: control thread late by ≈ the wait; process CPU ≪ wall in the window; no hold or file call explains it |

## 5. Sandbox baseline (Linux, 2 hardware threads shared with other agents' builds; system SQLite 3.45.1)

Three runs with the complete diagnostics, all passing:

| Slowest write | Lock taken after | Held meanwhile by | Holder: CPU / SQLite file calls / waiting for a processor | `fsync` or checkpoint in it | Control thread late (max) |
|---|---|---|---|---|---|
| 55.3 ms | 55.2 ms | one background analysis transaction, 54.7 ms | 24.4 / 0.2 / 30.3 ms | none | 8.1 ms |
| 39.0 ms | 38.9 ms | one, 42.7 ms | 20.6 / 0.2 / 22.0 ms | none | 1.0 ms |
| 66.2 ms | 66.1 ms | one, 66.0 ms | 31.2 / 0.3 / 34.8 ms | none | 8.4 ms |

In every run the slowest write waited for one background analysis transaction (a 16-file batch,
during analysis). That transaction needed 20–31 ms of CPU while it held the write lock. On this
shared 2-core machine it also waited about as long again for a processor. In the sandbox that is
contention from our own transaction, stretched by CPU scheduling. Here a hold's CPU time, file-call
time and processor wait add up to the hold (54.9 against 54.7 ms; 42.8 against 42.7; 66.3 against
66.0), so the breakdown is complete on Linux. On macOS and Windows the processor wait is not
available, so that part shows only as the gap.

**The sandbox ASan build failed the check once** (one run, `build/asan`, AddressSanitizer +
UBSan with `halt_on_error=1`, system SQLite 3.45.1; another agent's ASan build and a GUI build were
running on the same 2 cores). The slowest write took **303.9 ms** against 250 ms. One background
analysis transaction held the write lock for 307.4 ms. Of that, its thread spent 101.9 ms on CPU,
205.2 ms waiting for a processor and 0.2 ms in SQLite file calls, with no `fsync` and no
checkpoint. The interface thread made 135 failed lock attempts, and the longest gap between them
was 23.2 ms. It also waited 150.6 ms for a processor itself. The control thread woke up to 21.6 ms
late. The run had 10 background holds of 100 ms or more. No sanitizer report was produced; the
`LockTiming.h` shim was clean under ASan and UBSan. This is the KI-66 mechanism reproduced on a
small scale: **a CPU-bound transaction of ours holds the write lock, and processor scarcity
stretches the hold.** The CPU inside the transaction includes, for each file, content
classification, sample resolution, search-text (FTS5) refresh and the preparation of each
statement (`writeResult`, `Scanner.cpp`). Under ASan it is roughly 4 times the optimised build's.

## 6. Assessment so far

| Statement | Supported by | Confidence |
|---|---|---|
| No other test of ours ran beside the failing test | ctest `RUN_SERIAL`; ctest's log order and timestamps in both attempts | High |
| No code change caused it | `e9515ab` changes only Stream F's export paths and docs (§1); attempt 2 of the same commit passed | High |
| It was an isolated stall of about 1.1 s, not a slow run | the test took 10.15 s, inside the macOS range of 6.10–11.79 s (59 runs) | Medium: total duration is a coarse signal |
| Which of the four candidates caused it | **not established**: attempt 1 recorded only the longest wait and the count | — |

Not shown: what else was running on the virtual machine; whether the hosted Mac's `fsync` or
scheduling had a stall at 08:02 UTC; and whether our longest analysis transaction can reach 1 s on
that machine. In the sandbox the longest hold is 20–31 ms of CPU in the optimised build (102 ms
under ASan), and the hosted Mac's processor is faster. So reaching 1 s there would need the holder
or the interface thread to be kept off a processor for most of a second, or a file-system stall.
That is an inference to be tested, not a finding.

What the sandbox does show about our code: an interface write's worst case is "one background
transaction's CPU time, multiplied by however scarce processors are". The test does not bound that
product. The 16-file batch was chosen for a bounded number of rows, not for a bounded CPU time.

## 7. Next: the CI stress run (prepared, not run; the lead pushes it)

The workflow is `.github/workflows/ki66-stress.yml`. It is on the local branch `stream-a/ki66-stress`
(`a13c3ec`), which is `develop` at `afe8f13` plus the diagnostics commit (`df8b517` with `610323f`'s
`tests/CMakeLists.txt` line, as `f58027e`) plus the workflow. Pushed as `lead/ki66-stress`
(`git push origin stream-a/ki66-stress:lead/ki66-stress`), it starts no other workflow and runs
**9 jobs**: macOS arm64,
Linux x64 (sanitizer build, as in CI) and Windows x64, each in three conditions:

- **alone**: SV-R26 20 times, by itself;
- **ci**: the whole suite exactly as `build.yml` runs it, 3 times;
- **loaded**: SV-R26 20 times while a parallel ctest of the other tests runs beside it.

Every repetition prints its `[SV-R26 timing]` lines in the job log, so nothing depends on artefact
downloads. A failing repetition is counted and fails its job at the end. Estimated runner time:
about 100 minutes in total, about 30 of them on macOS. On a private repository GitHub bills macOS
minutes at 10 times and Windows at 2 times Linux, so about 400 billed minutes. To reduce this, drop
`loaded` on Linux and Windows (7 jobs).

**How the result will be read and acted on:**

- **Our contention:** a background hold of 250 ms or more, with the holder's CPU close to the hold,
  or its CPU plus its wait for a processor close to it. Proposal, not implemented until the lead
  agrees:
  1. Between two files of an analysis batch, the writer commits early when an interface write is
     waiting. The signal already exists: `interactiveWaitingAt` in `sv_db`, the lead's module. An
     interface write would then wait for at most one file's work, not sixteen files'.
  2. Less CPU inside the transaction: statements prepared once per batch rather than once per file,
     and the content classification computed before the transaction.

  Regression test: with the writer's CPU per file made artificially high, the interface's longest
  wait stays bounded by one file, not by the batch. The limit stays.
- **File system:** the hold or the `COMMIT` is mostly `fsync` or a checkpoint. Proposal: no automatic
  checkpoint on the interface connection, so checkpoints run on a background connection. Add a
  regression test that the interface's commit never checkpoints.
- **Scheduling or infrastructure:** the control thread is late by about the wait, and neither the
  holder nor the interface was running or doing file work. Then this is outside our code. **The
  limit and the gating stay.** Proposal: the failure stays a failure. Its printed evidence classifies
  it as KI-66 without guesswork. The product responsiveness acceptance stays on the reference Mac
  (A-02). No automatic retry is proposed, because a retry would hide a real regression.
