# D-42: the macOS SV-R26 write wait of 1,092.92 ms (KI-66): investigation note

Stream A, 2 December 2026; **updated 14 December 2026 (section 8)**. **Status: the cause of the one
1,092.92 ms wait cannot be established from its run, which recorded only that figure. Section 8 gives
what the code and the first macOS run with the diagnostics establish, and the one defect of ours found
(the tests' interface connection ran checkpoints the app's never runs), with its fix.** This note gives the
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

## 8. 14 December 2026: what the code and the first macOS diagnostics establish

### 8.1 What the failed run can and cannot say

- **What the log of attempt 1 records.**
  - "1092.92 ms over 320 writes".
  - Four of the test's five assertions passed, including `interactiveYieldStats().count > 0`: background
    transactions did hold back.
- **Why it cannot say more.**
  - The run was at `e9515ab`, before the diagnostics (`df8b517`).
  - Until `971992f`, no macOS run of SV-R26 had printed them. `build.yml`'s step that prints
    `[print-on-pass]` tests reached this branch only with the merge of `develop` first pushed in
    `971992f`. At `a73906d`, SV-R26 passed on macOS but printed nothing.

**So the cause of that one wait cannot be read from any record.** What follows narrows it down from the
code and from the first macOS run with the diagnostics.

### 8.2 Everything that can be inside the measured interval (code reading)

The interval runs from `BEGIN IMMEDIATE` to the end of `COMMIT` on the test's interface connection.
Read for it:
- `modules/sv_db/src/Database.cpp` and `modules/sv_library/src/Scanner.cpp`;
- SQLite 3.50.4's `wal.c`, `pager.c`, `os_unix.c` and `main.c`, from SQLite's Git mirror, tag
  `version-3.50.4`.

| What | Whose | Bounded by |
|---|---|---|
| Waiting for a background transaction that holds the write lock. Kinds: a discovery flush (at most 200 changes or 50 ms of them), an analysis batch (at most 16 files), missing-file updates (at most 500), scan-job updates | Ours (its work) and the platform's (its file calls, its thread's scheduling) | rows, not time (§6) |
| The interface's busy handler: one attempt, then a 1 ms sleep, repeated | ours | the platform's wake-up latency |
| A background writer restarting the WAL: it writes and syncs the WAL header inside its transaction, under the write lock (`wal.c`, `syncHeader`, with `synchronous = NORMAL`) | SQLite | one small fsync per WAL cycle |
| **An automatic checkpoint inside the interface's own `COMMIT`.** SQLite's WAL hook runs one after any commit that leaves the WAL at 1,000 frames or more: an fsync of the WAL, its pages copied into the database file, an fsync of that | **ours: the tests' interface connection is not configured as the app's (8.3)** | nothing: as long as the disk takes |
| The interface restarting the WAL itself, when it writes first after a complete checkpoint (the header fsync) | SQLite | one small fsync |
| Reader retries in `walTryBeginRead` (SQLite's own sleeps) | SQLite | recorded as "SQLite sleeps"; none seen |
| The process not being run (OS scheduling, the virtual machine paused) | platform | nothing |

**Ruled out by the source:**
- **Whole-second sleeps.** SQLite built without `nanosleep` or `usleep` sleeps in whole seconds, both in
  its default busy handler and in `unixSleep`. That is a classic cause of waits of about 1 s.
  - 3.50.4 uses `nanosleep` unless `HAVE_NANOSLEEP=0` (`os_unix.c` 6849, `main.c` 1713). Our build does
    not set that.
  - Both our connections replace SQLite's busy handler with 1 ms sleeps (`Database.cpp`).
- **`F_FULLFSYNC` on macOS.** SQLite uses it only with `PRAGMA fullfsync`, `PRAGMA checkpoint_fullfsync`
  or `SQLITE_DEFAULT_CKPTFULLFSYNC` (`os_unix.c` `full_fsync`; `main.c` 3419; `pager.c` 3631). None is
  set, so checkpoints and WAL-header syncs use plain `fsync()`.

### 8.3 The defect found: the tests' interface connection runs checkpoints, the app's never does

- **The app.** `AppModel.cpp` sets `PRAGMA wal_autocheckpoint = 0` on the interface's connection, then
  calls `setInteractive()`. This dates from round 6 (`d4a1f8f`): "a commit on this (the interface's)
  connection must not run a WAL checkpoint, which copies pages into the database file and can take tens
  of milliseconds".
- **The tests.** SV-R26 (`test_scanning.cpp`, "as the interface's connection is") and SV-R03
  (`test_library.cpp`, "as the app marks it") call only `setInteractive()`. Their interface connection
  keeps SQLite's automatic checkpoint at 1,000 frames.
- **The consequence.** In a run where an interface commit is the one that takes the WAL to 1,000 frames
  (or comes after a checkpoint that could not finish), the interface's write contains a whole
  checkpoint: two fsyncs and the page copy. In WAL mode with `synchronous = NORMAL`, nothing else can
  bring an fsync of that size into an interface write.
- **How long a checkpoint takes on the hosted runners.** In run 49189484628 they were run by background
  connections:
  - macOS: longest 26.6 ms, with an fsync of 24.7 ms;
  - Windows: 79.5 ms, with an fsync of 68.2 ms;
  - Linux (sanitizer job): 2.3 ms.
- **How often the interface runs one.** In run 49189484628 it ran none, on any of the three systems.
  The sandbox count is in 8.7.
- **What this does not show.** That attempt 1 was this. This is the only mechanism found by which the
  interface's own write makes file-system syncs the size of a checkpoint, and the only one the app does
  not have.

### 8.4 The macOS baseline

Run 49189484628, job "macOS arm64 (app + tests)", print step, `971992f`. The run passed; the limit is
unchanged.

| | |
|---|---|
| Machine | hosted macOS arm64 virtual machine, 3 logical CPUs |
| Writes; wait p50 / p95 / p99 / max | 344; 0.1 / 9.2 / 24.8 / **61.4 ms** |
| Slowest write | `BEGIN IMMEDIATE` 61.3 ms. The write lock was held by one background analysis transaction for 49.7 ms: **its CPU 14.8 ms**, SQLite file calls 0.2 ms, the process's threads runnable but not running 75.5 ms (summed over threads). The interface then took the lock 11.6 ms after it was released: its 1 ms busy-handler sleeps came back up to **18.0 ms** apart |
| Longest background hold of the run | 68.9 ms: **CPU 2.0 ms, SQLite file calls 67.9 ms**, no fsync |
| Checkpoints of the library | 2, by background connections, longest 26.6 ms; none in an interface write |
| fsyncs under the write lock | 3 (WAL headers), longest 0.3 ms; none by the interface |
| Control thread (5 ms sleeps) | woke late by p50 **17.6** / p99 43.0 / max 59.4 ms (Linux: 0.1 / 0.4 / 3.1) |
| Whole test | wall 9,232 ms; process CPU 436.6 ms (0.05 of a processor on average); **the process's threads runnable but not running: 1,024.5 ms in total** |

**What it shows:**
- On the hosted Mac, a write's wait is dominated by the platform, not by our CPU. Inside the holder's
  transaction, the platform's file-call latency was up to 67.9 ms for ordinary reads and writes. Wake-ups
  were 17.6 ms late at the median. Threads of an almost idle process often waited to be run.
- Our CPU inside a transaction was at most 14.8 ms.
- The failed run's 1,092.92 ms is about 18 times this run's slowest write. Under this reading, it needs a
  stall of about a second in the platform's file calls or in running the process's threads, possibly
  inside a checkpoint the interface ran (8.3).
- Each of these is now printed separately: the interface's own checkpoints, file calls and fsyncs; the
  holder's CPU and file calls; the process's runnable time; the control thread. So the next such failure
  on macOS classifies itself.

### 8.5 Windows and Linux in the same run (KI-66)

- **Windows.**
  - Slowest write 32.0 ms. It waited for a hold of 22.8 ms: CPU 15.6 ms and a WAL-header fsync of 3.6 ms.
  - Background checkpoints took up to **79.5 ms** (fsync 68.2 ms): the longest file-system operations
    recorded.
  - 5 ms sleeps woke 10.6 ms late (the system timer's resolution).
- **Linux (ASan + UBSan).** Slowest write 64.7 ms, waiting for a hold of 68.4 ms that was entirely CPU (a
  sanitized build). The control thread was on time.
- **SV-R03 (KI-66's Windows failures) has no diagnostics.** Its interface connection also ran
  checkpoints, and on Windows those were the longest operations seen. Whether that explains any of the
  four Windows SV-R03 failures is not established. The fix removes the path. Later runs will show
  whether the failures stop; four in 59 runs gives no quick answer.

### 8.6 The fix (in `sv_db`, the lead's module, put forward in PR #12 for the lead's review)

- **The change.** `Database::setInteractive()` also sets `PRAGMA wal_autocheckpoint = 0`, so every
  interface connection gets the same configuration from one place: the app's and the tests'. The app's
  behaviour is unchanged; it already set the pragma, and its now redundant line is left as it is.
- **Regression test** (`test_db.cpp`): after 1,200 one-page commits on an interface connection, at least
  1,200 frames are still in the WAL. The same commits on a background connection leave fewer than 1,000:
  that is the control in the same test.
- **What stays the same.** The SV-R26 check, its 250 ms limit and the interval it measures. What changes
  is that SV-R26's and SV-R03's interface connections now have the app's configuration. That corrects
  what the tests exercise; it relaxes nothing. **The reviewer is asked to confirm this reading.**
- **Residual exposure, unchanged.** An interface write can still contain one WAL-header fsync, when it is
  the first write after a complete checkpoint. It still waits for whatever the holder's file calls take.
- **SQLite's WAL-reset race** involves concurrent checkpoints and WAL restarts by several connections
  (KI-71 proposal, §3). With this fix the interface's connection no longer checkpoints, so one fewer
  connection checkpoints. Only the SQLite update removes the race.

### 8.7 Sandbox measurements and the fix's CI run

Sandbox: Linux x64, 2 cores shared with five other streams' builds, system SQLite 3.45.1, `libs`
build. Every run passed.

| Code | Runs | Slowest write per run | The library's checkpoints | In an interface write |
|---|---|---|---|---|
| `971992f` (before the fix) | full suite, 1 run | 24.2 ms | 1, background, 6.9 ms | 0 |
| `971992f` | `--repeat until-fail:8` | 20.0–23.3 ms | 1 per run (2 in one), all background, 6.1–7.5 ms | **0 of 8** |
| `7c22b24` (the fix) | full suite (176 of 176), 1 run | 19.0 ms | 1, background, 6.0 ms; one WAL-index recovery, now counted apart | 0 |
| `7c22b24` | `--repeat until-fail:8`, with the new `test_db.cpp` test (8 of 8 each) | 18.9–23.7 ms | 1 per run, all background, 5.4–6.4 ms | 0 of 8 |

- **Correction to the first record.** The "checkpoint by the interface's connection, 0.0 ms" in
  `971992f`'s runs, on all three systems, was the WAL-index recovery when a connection opens. A
  recovery locks WAL-index slots 1 and 2; a checkpoint locks slot 1 alone. `7849f60` records them
  separately.
- **How often the path was taken before the fix.** The interface's write contained a checkpoint in none
  of the 12 recorded runs: 9 in the sandbox, 3 in CI.
  - Each run takes the WAL to 1,000 frames about once.
  - The commit that crosses that line was a background one every time. Background commits add many
    frames at once; an interface commit adds one.
  - So the path is real but rare in this test. 12 runs cannot give its frequency. One in 59 would fit,
    but that is not evidence that it was the cause.

**The fix in CI: push run 49198780859 at `7c22b24`.** All jobs passed: macOS 184 of 184, macOS
ThreadSanitizer 181 of 181, Windows 168 of 168, Linux sanitizers 176 of 176, Linux GUI with the screenshot
comparison passing. SV-R26 in the print step:

| | macOS arm64 | Windows x64 | Linux (ASan + UBSan) |
|---|---|---|---|
| Writes; slowest | 303; **13.8 ms** | 391; 31.9 ms | 385; 68.8 ms |
| Checkpoints of the library | 2, background, longest 6.2 ms | 2, background, longest **102.0 ms** (fsync 75.8 ms) | 1, background, 2.9 ms |
| By the interface / inside an interface write | 0 / 0 | 0 / 0 | 0 / 0 |
| fsyncs under the write lock (WAL headers) | 3, longest 0.1 ms, none by the interface | 3, longest 5.6 ms, none by the interface | 2, longest 0.4 ms |
| 5 ms sleeps woke late, p50 / max | 21.8 / 50.1 ms | 10.6 / 11.6 ms | 0.1 / 0.3 ms |
| Process runnable but not running, whole test | 976.4 ms (CPU use 0.04 of a processor) | n/a | n/a |

**Two readings:**
- **macOS.** The slowest write (13.8 ms) waited for a hold of only 0.9 ms. The rest was the interface's
  single 1 ms busy-handler sleep, which returned about 13 ms later. On the hosted Mac, each lost race
  for the lock costs the platform's wake-up latency (13–22 ms here), not our work. This is recorded,
  not changed: a design without polling sleeps would be a separate proposal.
- **Windows.** A checkpoint took 102.0 ms. Before the fix, the SV-R03 and SV-R26 interface connections
  could have run such a checkpoint inside their own write. The app's never could.

### 8.8 What is established

| Statement | Evidence | Confidence |
|---|---|---|
| The cause of attempt 1's 1,092.92 ms wait | not recorded in that run | **not established** |
| Whole-second sleeps and `F_FULLFSYNC` are not involved | SQLite 3.50.4 source; our build flags | High |
| The tests' interface connection could run checkpoints inside its writes; the app's cannot | `AppModel.cpp`, `test_scanning.cpp`, `test_library.cpp`; SQLite's WAL hook | High (code) |
| That path is rare in SV-R26 | taken in 0 of 12 recorded runs (8.7) | Medium |
| The fix removes it | `test_db.cpp` regression test with its control; SV-R26 after the fix: no interface checkpoint | High |
| On hosted macOS, a write's wait is mostly platform latency (file calls, wake-ups, runnable threads not run); our CPU per transaction is under 15 ms | one passing run, 49189484628 | Medium: one run |
| A wait of about 1 s on macOS needs a platform stall of about 1 s | 8.4 | Medium: inference from one baseline |

- **The stress workflow (§7)** remains the way to catch a recurrence on purpose. Its branch was not
  recovered and would have to be recreated from §7; whether to run it is the lead's decision.
- **Without it,** every push of this branch now prints the diagnostics on all three systems.

## 9. 15 December 2026: eight hosted macOS runs with the diagnostics

Since PR #12 every CI run prints the SV-R26 test's `[SV-R26 timing]` lines on all three systems. Read on 15 December
from the "macOS arm64 (app + tests)" job logs of the "Build and test" runs below, through the GitHub API (no run was
started for this). Hosted runner: Apple M1 (Virtual), 3 logical CPUs; SQLite 3.50.4 (all these runs predate the
3.55.0 pin in the integration branch). The limit (250 ms) is unchanged.

| Run | Branch, head | Interface writes | Wait p50 / p95 / p99 / max (ms) | Interface checkpoints / writes with one | Writes ≥ 100 ms | Control thread (5 ms sleeps) woke late p50 / p99 / max (ms) | Wall (ms) / runnable, not running (ms) |
|---|---|---|---|---|---|---|---|
| 49331013196 | phase-1/final-closeout `86e906c8` | 310 | 0.1 / 11.8 / 13.7 / 15.3 | 0 / 0 | 0 | 24.0 / 84.2 / **375.7** | 9,681 / 2,425 |
| 49342101090 | integration `a68194ec` | 301 | 0.1 / 10.0 / 13.7 / 14.9 | 0 / 0 | 0 | 32.8 / 50.1 / 50.6 | 10,976 / 432 |
| 49368937753 | integration `a727640b` | 314 | 0.1 / 9.1 / 13.1 / 15.2 | 0 / 0 | 0 | 18.5 / 44.9 / 50.1 | 8,736 / 451 |
| 49380060874 | integration `357b47c6` | 300 | 0.1 / 12.3 / 13.8 / 21.9 | 0 / 0 | 0 | 20.7 / 49.1 / 50.2 | 9,061 / 543 |
| 49389626253 | integration `40f51982` | 296 | 0.1 / 11.6 / 20.5 / 27.1 | 0 / 0 | 0 | 26.8 / 50.1 / 50.1 | 9,845 / 584 |
| 49400906840 | integration `f7f66b83` | 318 | 0.1 / 10.1 / 13.7 / 13.8 | 0 / 0 | 0 | 33.7 / 50.1 / 50.1 | 10,632 / 461 |
| 49409370350 | integration `a28d83f0` | 330 | 0.1 / 13.3 / 14.5 / **44.4** | 0 / 0 | 0 | 21.4 / 50.1 / 50.2 | 9,266 / 541 |
| 49419322945 | integration `04dfa964` | 312 | 0.1 / 9.3 / 12.8 / 15.4 | 0 / 0 | 0 | 21.3 / 48.9 / 50.1 | 9,682 / 646 |

**What the eight runs add to section 8.8.**
- **The interface connection's checkpoint path (8.3) did not occur in any of them.** The fix (8.6) is in every head
  above.
- **Two kinds of platform latency are seen, both independent of our code's CPU:**
  - **Scheduling stalls.** A thread that only sleeps 5 ms woke late by up to 50 ms in every run, and once by
    **375.7 ms** (`49331013196`). That stall fell outside every interface write: the slowest write of that run took
    15.3 ms.
  - **File-call latency inside a background transaction.** The slowest write of all, 44.4 ms (`49409370350`),
    waited for a scanner transaction that held the write lock for 40.1 ms. Of those 40.1 ms, **39.7 ms were SQLite's
    file calls** (reads and writes, no fsync) and 0.7 ms were CPU, during discovery (32 files found, none analysed).
- **So the mechanism for a long wait is shown, at a smaller scale.** A platform stall (scheduling, or file I/O) that
  falls inside a background transaction is passed on in full to the interface write waiting for the lock. Attempt
  1's 1,092.92 ms would need such a stall of about 1 s at that moment. The runs show stalls of 375.7 ms (scheduling)
  and 39.7 ms (file calls) on this runner. Nothing in them points to our code (CPU per transaction stays under
  25 ms; no interface checkpoint; no fsync under the lock longer than 9.6 ms).
- **Still not established:** the cause of attempt 1's wait (not recorded in that run); whether a 1 s stall happens
  often enough on hosted macOS to fail again. Eight passing runs are not evidence of absence.

**Options that would lower the exposure without changing the limit** (for the lead; none applied):
- (a) The open question in Stream A's review package (§9): the background writer commits between files as soon as an interface write is
  waiting (`interactiveWaitingAt` in `sv_db`). That shortens the scanner's transactions, but not a stall inside a
  single file call.
- (b) The stress workflow (section 7), to catch a recurrence on purpose with these diagnostics.
