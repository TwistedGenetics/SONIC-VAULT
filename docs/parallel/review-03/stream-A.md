# Stream A: Review 03

**Branch** `phase-1/final-closeout` (draft PR #12). **Pushed and CI-tested code head: `86e906c`** (push
run 49330994091, all jobs green; round 4 below). Before it, `ae86f80` (run 49314961235, all jobs green; one
non-gating macOS timing failure, recorded in round 3) and `6220142` (run 49293946743, all green). The docs commit after it changes only this report. The session of 14 December 2026 (below) is the current record. Sections 1 to 10 are the
record of 2 December (reviewed code head then: `610323f`) and are kept as they were.

## Session of 14 December 2026 (recovery)

### Recovered
- From the handover (`handover/2026-12-13/A` at `5ffe994`):
  - the local head `5a99f3b`, a clean merge of `develop` `7477ae0` into `a73906d` (no conflict
    resolution; no Stream A code in it);
  - one uncommitted file, `tests/unit/test_discovery.cpp`. It adds `[print-on-pass]` to the four
    mounted-alias cases, so CI prints their `[SV-R44 mounted]` lines. Reviewed and completed unchanged.
- **Not recovered.** Two local proposal branches of 2 December were never pushed and are not in the
  handover:
  - `stream-a/ki71-sqlite-3.54.1-proposal` (`0d9ef94`);
  - `stream-a/ki66-stress` (`a13c3ec`).

  Their content is described in the KI-71 note §5 and the D-42 note §7. The KI-71 proposal is now a
  document with the exact change (below). The stress workflow can be recreated from D-42 §7 if the lead
  wants it.

### Tested in the sandbox
Linux x64, 2 cores shared with five other streams, system SQLite 3.45.1, `libs` build.

| Commit (code) | Command | Result |
|---|---|---|
| `971992f` | `svtest.sh A libs` (full suite) | **175 of 175 passed**, 67 s |
| `971992f` | SV-R26 in that run | slowest write 24.2 ms (limit 250, unchanged); the library's checkpoint run by a background connection (6.9 ms) |
| `971992f` | `[aliases]` in that run | `[SV-R44 mounted]` lines as in §6 |
| `971992f` | `svtest.sh A libs -R "Interface writes during a scan" --repeat until-fail:8` | 8 of 8 passed; slowest 20.0–23.3 ms; no checkpoint in an interface write |
| `7c22b24` | full suite | **176 of 176 passed**, 68 s (the new `test_db.cpp` test included) |
| `7c22b24` | SV-R26 and the new test, `--repeat until-fail:8` | 16 of 16 passed; SV-R26 slowest 18.9–23.7 ms; the interface ran no checkpoint |

KI-71 was reproduced outside the suite with GCC 13.3.0: see the KI-71 proposal, §7.

### Pushed
| Commit | What | CI |
|---|---|---|
| `df9388c` | SV-R44: the four mounted-alias tests print in CI (`[print-on-pass]`) | run 49189484628 |
| `971992f` | D-42: SV-R26 diagnostics name who ran each checkpoint, fsyncs under the write lock, and (macOS) the process's runnable time | run 49189484628 |
| `086ddae`, `3739e2d` `[skip ci]` | testing guide §20 completed; KI-71 upstream fix proposal; this section; D-42 note §8 | none (docs) |
| `7849f60` | D-42: the diagnostics tell a WAL-index recovery (at open) from a checkpoint | run 49198780859 |
| `7c22b24` | **D-42 fix:** `setInteractive()` turns automatic checkpoints off on every interface connection (the app already did; the SV-R03 and SV-R26 tests did not); regression test in `test_db.cpp`. **`sv_db` is the lead's module: for the lead's review** | run 49198780859 |

The merge of `develop` (`5a99f3b`) went out with `971992f`. That also brought `build.yml`'s print step
for `[print-on-pass]` tests to this branch, so this is the first macOS run of SV-R26 that printed its
diagnostics.

### CI: run 49189484628 (push, `971992f`)
The pull-request run 49189488210 was cancelled by the lead (the same code). It is not counted.

| Job | Result |
|---|---|
| macOS arm64 (app + tests) | **183 of 183 passed**; print step 11 of 11 |
| macOS arm64 ThreadSanitizer | **180 of 180 passed** |
| Windows x64 | **167 of 167 passed**; print step 6 of 6 |
| Linux x64 (sanitizers) | **175 of 175 passed**; "No sanitizer reports in Sonic Vault code"; KI-71 listed (third party), as before |
| Linux GUI build and screenshot regression | Attempt 1: **failed before building.** `apt-get update` got HTTP 403 from `packages.microsoft.com` (the runner image's Microsoft repository; "no longer signed"). Nothing of ours ran. Stream F's run 49189425402, 35 s earlier, passed the same job, so the failure is intermittent. **The lead re-ran that job (attempt 2, job 151333676943): passed.** The lead hardens the workflow on `develop` |

**Review 03 criterion 1 (SV-R44 with real Finder aliases, macOS):** all four mounted cases passed on
macOS with real aliases. Their lines:
- moved, renamed and moved-into-a-subfolder targets: found again;
- a folder moved into its own library: `target_broken`, with the reason;
- **a target replaced by a different file or folder of the same name: "available", "changed since
  scanned: yes", found at the same path and marked changed, not broken and not missing.**

That is the outcome the test leaves open (§6.2), now seen on macOS.

**SV-R26 diagnostics, first record on each system** (print step; all passed; limit 250 ms unchanged):

| | macOS arm64 | Windows x64 | Linux (ASan+UBSan) |
|---|---|---|---|
| Writes; slowest | 344; 61.4 ms | 391; 32.0 ms | 390; 64.7 ms |
| The hold the slowest write waited for | 49.7 ms: CPU 14.8, file calls 0.2 | 22.8 ms: CPU 15.6, fsync 3.6 | 68.4 ms: CPU 68.4 |
| Longest background hold | 68.9 ms: CPU 2.0, **file calls 67.9 (no fsync)** | 28.6 ms | 68.4 ms |
| Checkpoints of the library (all by background connections) | 2, longest 26.6 ms | 2, longest **79.5 ms** (fsync 68.2) | 2, longest 2.3 ms |
| Checkpoints inside an interface write | 0 | 0 | 0 |
| 5 ms sleeps woke late, p50 / max | **17.6 / 59.4 ms** | 10.6 / 11.5 ms | 0.1 / 0.2 ms |
| Process runnable but not running | **1,024.5 ms over the 9.2 s test** (CPU use 0.05 of a processor) | n/a | per thread: 0.0 ms in the slowest write |

What this establishes is in the D-42 note, section 8.

### CI: run 49198780859 (push, `7c22b24`)
The pull-request run 49198785963 was cancelled (the same code). It is not counted.

| Job | Result |
|---|---|
| macOS arm64 (app + tests) | **184 of 184 passed**; print step 11 of 11 |
| macOS arm64 ThreadSanitizer | **181 of 181 passed** |
| Windows x64 | **168 of 168 passed**; print step 6 of 6 |
| Linux x64 (sanitizers) | **176 of 176 passed**; "No sanitizer reports in Sonic Vault code"; KI-71 listed, as before |
| Linux GUI build and screenshot regression | passed; screenshot comparison PASS (baselines unchanged) |

SV-R26 after the fix (print step): slowest write macOS 13.8 ms, Windows 31.9 ms, Linux 68.8 ms. The
interface's connection ran no checkpoint on any system. Background checkpoints: Windows up to 102.0 ms,
macOS 6.2 ms. Details: D-42 note §8.7.

### Open defects
- **D-42 (High, lead's classification): partly resolved.**
  - **Not established:** the cause of the 1,092.92 ms macOS wait; its run recorded nothing more (D-42 §8).
  - **Found and fixed (`7c22b24`):** the SV-R03 and SV-R26 tests' interface connection ran automatic
    checkpoints, which the app's never does. Before the fix the path was taken in 0 of 12 recorded runs,
    so it is not shown to be the cause.
  - **On hosted macOS:** the wait is mostly platform latency (file calls, 13–22 ms wake-ups, runnable
    threads not run); our CPU per transaction is under 15 ms. A recurrence now classifies itself from
    the printed diagnostics.
  - **Reviewer:** please confirm that the fix corrects what SV-R03 and SV-R26 exercise and weakens
    neither.
- **KI-71 (Medium).** Reproduced and shown fixed upstream. The SQLite update is the lead's decision
  (proposal).
- **New: SQLite WAL-reset race in the pinned 3.50.4.** Proposed severity high impact, low likelihood.
  The same SQLite update fixes it (proposal §3).
- **KI-69 (Medium).** Unchanged: the file watcher does not watch alias targets.
- **CI infrastructure.** The intermittent apt 403 on the Linux GUI job. The lead hardens the workflow on
  `develop`.

### Next
1. The lead: review `7c22b24` (`sv_db`); decide on the SQLite update (KI-71 proposal, which also fixes the
   WAL-reset race); decide whether to recreate and run the stress workflow (D-42 §7).
2. The owner's SV-R44 runtime test, testing guide §20, with PR #12's macOS build (owner hardware test,
   not run by us). §19 (the SV-R38 notes) needs only his existing report.

## Round 4: the libraries' disk checks on a worker (14 December 2026)

At the lead's request; this is the open Medium-Low item recorded earlier in this file. The owner's libraries
are on external drives. `library::listLibraries` checked every library's root (`fs::is_directory`)
on the calling thread. The interface called it on the message thread at each sidebar rebuild and for
the result summary, a library's details and file watching. On the integration branch, B's
organisation sidebar, the drag from the Finder (on every mouse move) and the smart folder editor
called it too. A sleeping, slow or stale drive therefore stalled the interface.

**Code: `86e906c`** (CI push 6), merged into `integration-work/A` as `39dc49f`, on the integration
head `90ca30d`.
- **sv_library:**
  - `listLibraries (db, checkDisk = true)`: without the disk, `online` is the recorded state (not
    'offline', kept by `refreshVolumeStates`), and nothing on disk is touched.
  - `rootOnline (root)` is the disk check.
  - `setRootCheckDelayForTests` simulates a slow drive.
- **AppModel:**
  - `libraries()` lists them without the disk, with `online` from the last check.
  - `checkLibrariesLater` makes that check on a worker with its own read-only connection, at each
    sidebar rebuild (Phase 1 or organisation).
  - Same pattern as the counts: one check at a time, and a rebuild meanwhile asks for one more.
    The result arrives through `callAsync`, checked against `alive`.
  - **Exit rule:** it stops between libraries once `alive` is false, and the root check in
    progress is waited for (`background`, `TeardownCheck`). A drive that blocks a single `stat`
    therefore holds up quitting by that one check. I preferred this to abandoning a thread that
    could post after shutdown.
  - A change of state redraws the sidebar and watches the reachable libraries again.
  - Screenshots and measurements check on the calling thread, as Phase 1 did.
- **Integration (`39dc49f`):**
  - B's organisation sidebar and `sampleIdForPath` use `libraries()`. This also closes Low
    finding 5 of my review of B's hooks: a Finder drag no longer checks every root on each mouse
    move.
  - The smart folder editor uses `model.libraries()`.
  - Its preview names offline libraries by the recorded state, as its rows do.
- **Left as it is:** `evidenceFolder()` (Save report, a user action) still resolves each root with
  `weakly_canonical`. It is the check that never writes the report inside a library (rule 1); a
  sleeping drive can delay that one action.

**Tests**

| What | Tree | Result |
|---|---|---|
| New unit test [library][volumes] (#41) | `86e906c` libs | **Passed** (1.26 s). With a 300 ms delay per root, listing without the disk takes under 150 ms and gives the recorded state. The disk check takes the delay for two roots and sees a removed root as offline |
| Full libs suite | `86e906c` | **179 of 179 passed** |
| Full libs suite | `39dc49f` (integration) | **559 of 562 passed.** The 3 failures are the intended gating ones (key/0.3.0 F-D12 and `ai_dsp_port_validation_report` (D), S-5 (C)) |
| Evidence self-test, slow drive (1.5 s per root) | `86e906c` | "the sidebar, the summary and 1 libraries' details took **1.8 ms** on the message thread; the roots' check took 1505.4 ms on the worker". Limit 83 ms, unchanged |
| Same | `39dc49f` (organisation sidebar) | **2.3 ms** on the message thread; the check took 1511.5 ms on the worker |
| Linux GUI job locally | `86e906c` | screenshots rc 0, self-test rc 0, **baselines 7 of 7 PASS, mean 0.0**, no exit warning |
| `gui_sanitizer_runs.sh` on the normal GUI build, and the baselines | `39dc49f` | All exit 0: editor (17 ok), evidence (counts, slow drive, write-guard lines), integration (24 ok), B's organisation screenshots (25), Phase 1 screenshots. **Baselines 7 of 7 PASS.** No exit warning or abort |
| Measurement, 214,388 rows | both | Unchanged from round 3: refresh after 2.5–6.8 ms, sidebar after 0.2–2.0 ms |
| CI push 6 | `86e906c` | **run 49330994091, all five jobs green**, the print steps too. macOS arm64 187 of 187 (and 11 of 11); TSan 184 of 184; Windows 171 of 171 (and 6); Linux ASan+UBSan 179 of 179 (and 6). Slow drive on CI: Linux 0.3 ms, macOS 0.4 and 0.7 ms on the message thread (the check 1,501–1,537 ms on the worker). Baselines 7 of 7 PASS on Linux and on macOS. No "mutex lock failed" or "still running" line |

The "before" was not measured with the delay. By construction each of those calls checked every root
on the message thread, so each waited 1.5 s per library with this delay.

## Round 3: interface writes during an organisation job, and the refresh's result count on a worker (14 December 2026)

At the lead's request (continuous mode). Two items:
1. My Medium finding on B's second round: refuse every other interface write while an organisation
   job runs.
2. My open item 1: the browser's result count on a worker.

### 1. No interface write waits for an organisation job (`integration-work/A`, `dca042a`)

**Where it lives:** `integration-work/A`, on top of the integration head `2f4302c`. B's
`OrganisationWorker` exists only there and on B's branch. A hook on this branch would be dead code
that nothing could test. The guard sits next to B's own refusal, so the rule has one place.

**What changed:**
- `AppModel::writesBlocked()` (public) gives the reason while a job runs: a backup check, restore
  or backup, or a large undo or redo. It names the large undo or redo when that is what runs.
- B's `refuseWhileOrganisationJob` now uses that reason.

Refused meanwhile, in addition to B's organisation edits and undo:
- sidebar folds (`toggleCollapsed`);
- new nodes, and new or changed smart folders;
- every metadata edit (`recordEdit`): rating, favourite, numbers, texts, category, tags, notes,
  reset and clear;
- Library Health decisions;
- adding, renaming, enabling, re-purposing, removing and moving a library (a move still runs its
  check, which only reads);
- retrying analysis;
- C's editor: Save, Save as variation, and the save offered on close. The editor shows the reason
  and stays open.

The rule is B's, kept as it is: any running job blocks writes, including the read-only check and
backup. A scan is not refused: its writes wait on its own thread.

**Regression check:** the evidence self-test starts a backup (the job flag is set at once; its end
arrives through the message loop, after the step). It then tries a rating and a library fold:
neither may change the database. The model is then closed with the job running, which exercises the
exit rule. Result: "writes during an organisation job: a rating and a fold refused (a backup check
or restore is running. Wait for it to finish, or stop it.)".

### 2. A refresh's result count on a worker (`e917f83`, `ae86f80`; merged as `f5f64f9`, `1867bcf`)

`AppModel::startResultCount` makes the refresh's count of the browser's results, and the selected
sample's place in them (`indexOf`), on a worker with its own read-only connection.
- One count runs at a time, and a refresh while it runs asks for one more.
- The browser keeps its rows and count until the new ones arrive. Then the pages are reloaded and
  the selection moves with its sample, as before.
- A new search or source (`runQuery`) still counts at once: it is the user's search, measured
  under SV-R21. It drops a running count; its generation is advanced first, before B's early
  returns.
- If the user moved the selection meanwhile, only the count is taken. The rows and selection stay
  as the user sees them until the next refresh.
- Integration: B's manual-order and Any paths keep their own rows; only the engine's path uses the
  worker.

**"Counting…" not shown, a change from my proposal:** on this path the count is never unknown;
the last one stays until the new one arrives, as the sidebar's numbers do. "Counting…" every 1.5 s
during a scan would make the toolbar flicker, and would be a visible change to the approved design
(rule 8). B's "Counting…" for Any folders is unchanged. The lead may overrule.

**Measurement** (cloud workspace, GUI builds of 14:53, 214,388 rows, method as in the SV-R26
section; message-thread time):

| Tree | Sidebar | Refresh, before (of which the result count) | Refresh, after | Sidebar rebuild, before → after | Numbers shown after |
|---|---|---|---|---|---|
| `ae86f80` (schema 8) | Phase 1 | 257.8–266.8 ms (74.8–76.0 ms) | **2.6–2.9 ms** | 307.0–316.9 → 0.6–1.1 ms | 522–532 ms |
| `1867bcf` (integration, schema 12) | organisation | 257.0–260.0 ms (71.5–78.0 ms) | **2.6–8.7 ms** | 0.3 → 0.2 ms | 243–263 ms |
| `1867bcf` (integration, schema 12) | Phase 1 | 246.4–249.0 ms (71.1–74.2 ms) | **2.5–2.9 ms** | 293.6–300.0 → 0.9–1.3 ms | 502–525 ms |

What remains of the refresh "after" is loading the selected sample's page (one page query). The
user's own search (`runQuery`, SV-R21) is unchanged and still counts on the message thread: over all
samples that is the same count as the "result count" column (71–78 ms here, not measured separately).
The SV-R26 limits are unchanged.

**Tests**

| What | Tree | Result |
|---|---|---|
| Linux GUI job locally: screenshots, evidence self-test, baselines | `ae86f80` | rc 0. "interface counts: 3 from the worker (and 3 result counts), 0 on the message thread; the Review badge (0), 16 sidebar numbers and 12 results as counted directly". The selected sample stayed selected. **Baselines 7 of 7 PASS, mean 0.0** |
| `gui_sanitizer_runs.sh` on the normal GUI build | `1867bcf` | All exit 0: editor self-test (17 ok), evidence self-test (with the line above, the write-guard line, and the collapse check), integration self-test (24 ok), B's organisation screenshots (25 files), Phase 1 screenshots |
| Phase 1 baselines | `1867bcf` | **7 of 7 PASS, mean 0.0** |
| Exit | both | No "still running" line and no "mutex lock failed" |
| CI push 5 | `ae86f80` | **run 49314961235, all five jobs green.** Test step: macOS arm64 186 of 186; TSan 183 of 183; Windows 170 of 170 (and 6); Linux ASan+UBSan 178 of 178 (and 6). Linux GUI: baselines 7 of 7 PASS, mean 0.0, and the self-test line above. macOS: the same self-test line, baselines 7 of 7 PASS. No "mutex lock failed" or "still running" line. **One failure, reported (not gating by design):** macOS "Print evidence" step, see below |

The libraries are unchanged in this round (`app/` only). The full libs suite of `6220142` (178 of
178) and of `b9e808e` (543 of 546, the three intended gating failures) still applies.

**A timing failure in run 49314961235 (macOS, not gating, reported).** The macOS job runs the
print-on-pass tests a second time to print their evidence; that step does not gate, because the Test
step reports failures. In that second run, the SV-R26 write test (`test_scanning.cpp:608`, "Interface
writes during a scan wait only for the current short transaction") **failed:**
- **The wait:** the slowest write waited 740.8 ms (limit 250 ms, unchanged). Its `BEGIN IMMEDIATE`
  waited 740.7 ms while background thread #2 held the write lock for 739.4 ms. Of that, 681.2 ms
  were in SQLite's file calls with no fsync, and that thread used 25.0 ms of CPU.
- **The process:** it used 745.6 ms of CPU in 10.4 s (0.07 threads busy), with 2,258.5 ms of
  runnable time not running during the wait. The control thread woke up to 193.3 ms late.

The same test passed in the gating Test step of the same job (Test #159, 8.23 s). The libraries
tested are byte-identical to push 4's, which passed both runs: this round changed only `app/`.
This is the D-42 pattern on the hosted macOS runner: a background lock holder stalled in file I/O
while the process was starved. It is the second recorded macOS wait over 250 ms, after D-42's
1,092.92 ms. It is recorded as a failure, not explained away. It is not re-run here (CI budget).
The KI-71 SQLite update and the stress workflow (D-42 §7) remain the lead's decisions.

## Integration merge of this branch and stream B's 184a0e2 (integration-work/A, 14 December 2026)

At the lead's request, in `/home/claude/sv-wt/int-A` from the integration head `33a54f6`. **Not pushed.**
- `182f6d0` merges `8b3f863` (this branch).
- `b9e808e` merges B's `184a0e2`.

They were built and tested once, together, on the tree of `b9e808e`.

**Conflicts and how each was resolved**

| Where | Resolution |
|---|---|
| `AppModel.h` | B's manual-order and Any declarations are kept. `TeardownCheck` stays the last member |
| `AppModel::refresh` | B's manual, Any and engine branches are kept. The sidebar counts are asked of the worker |
| `AppModel::toggleCollapsed` | **B's Organiser stays the single writer of collapsed state, with undo.** Folding a library asks for new Phase 1 counts; so does `afterOrganisationChange`, which covers an undone fold and changed collections |
| `Main.cpp` | C's `EditorSelfTest` and `IntegrationSelfTest` and B's organisation screenshots are kept, and `InterfaceMeasurement` is added beside them. The Phase 1 screenshots set both `setOrganisationSidebar(false)` and `setCountsOnCallingThread(true)` |
| `AppModel.h`, second merge | B's `setSynchronousCounts` is kept with my addition (below), and B's screen-08 API is kept |

**Behaviour I chose** (for the lead's review):
1. **One counter per sidebar.** With the organisation sidebar on (the application), its numbers come
   from B's `countNodesLater`. My worker then counts only the Review badge, so the Phase 1 sidebar
   counts are not made twice. With the Phase 1 sidebar (the baselines), my worker counts it as on this
   branch.
2. `allSamplesCount` (the scope menu) takes B's count when the organisation sidebar is on.
3. B's `setSynchronousCounts(on)` also makes the Review count on the calling thread. B's screenshots
   and measure-any therefore keep the badge and their "before".
4. The evidence self-test always compares the Review badge. It compares the sidebar rows only when
   the Phase 1 sidebar is shown; with B's sidebar it says that its numbers are B's.
5. **Exit rule:** `~AppModel` also stops and waits for B's `SmartEvaluator` and `OrganisationWorker`
   before anything is torn down. `TeardownCheck` counts a running organisation job.
6. `--measure-interface` measures the application's organisation sidebar by default. It takes
   `--phase1-sidebar` for the Phase 1 one.

**Verified** on the tree of `b9e808e`: cloud workspace, high lane, GUI build of 14:19. The libs suite
used the same tree.

| What | Result |
|---|---|
| Full libs suite | **543 of 546 passed.** The 3 failures are the intended gating ones (INTEGRATION-TESTS.md): key/0.3.0 F-D12 (D), `ai_dsp_port_validation_report` (D) and S-5 (C). They fail the same way at the earlier integration heads |
| `tools/integration/gui_sanitizer_runs.sh asan` on the normal GUI build, so there is no sanitizer | All exit 0: the editor self-test (17 ok, 0 failed), the evidence self-test, the integration self-test (24 ok, 0 failed), B's organisation screenshots (25 files) and the Phase 1 screenshots |
| Phase 1 baselines (`make_screenshots.sh`, `compare_screenshots.py`) | **7 of 7 PASS, mean 0.0** |
| Exit | No "still running" line and no "mutex lock failed" in any output |

**Measurement** at 214,388 rows (schema 12), by the method of the SV-R26 section below:

| Sidebar | Refresh, before | of which the Review count | Refresh, after | Sidebar rebuild, before | Sidebar rebuild, after | Numbers shown after |
|---|---|---|---|---|---|---|
| Organisation (the application) | 260.2–265.4 ms | 182.5–188.6 ms | 74.6–82.5 ms | 0.3 ms (B's counts on B's worker) | 0.2 ms | 282–304 ms (the Review count only) |
| Phase 1 (the baselines) | 255.7–261.0 ms | 179.7–184.3 ms | 75.7–77.2 ms | 298.7–302.1 ms | 0.3 ms | 583–592 ms |

The worker's own time is 475–493 ms. Open item 1 of the SV-R26 section below (the browser's own count, 75–83 ms) is
unchanged.

## Ownership review of stream B's second round: c3dfafa0 and 91231721 (14 December 2026)

At the lead's request, as owner of `app/`. **Reviewed:** `origin/phase-2/library-organisation` at
`184a0e2`:
- `c3dfafa0`: Inspector node tab (component 9), AppModel (screen 08 on the organisation worker, screen
  07's virtual and pending rows, guards for non-catalogue rows), MainComponent, Panels, Organisation,
  and the screenshot driver;
- `91231721`: `virt::OrganisationWorker` and `UndoSession`, read for how the app calls them.

**Method:** source reading, and the merge into `integration-work/A` (below), built and tested there.
B's CI run 49295087344 is green (lead). B's branch was not changed.

| # | Area | Finding | Severity |
|---|---|---|---|
| 1 | SV-R26: interface writes while an organisation job runs | A restore, or the undo or redo of a step over 256 KiB, runs on the worker as one write transaction (seconds at 50,000 references). Organisation edits and undo are refused meanwhile (`refuseWhileOrganisationJob`). The interface's other writes are not: a fold in the sidebar (`toggleCollapsed`, through the Organiser), metadata edits from the inspector (`recordEdit`: rating, favourite, fields), adding a library. Such a write waits on the message thread for the worker's lock, up to the 5 s busy timeout, then fails. The yield to interface writers (E-57) acts only before a background transaction starts. Fix: refuse them with the same message while `organisationJob`. `toggleCollapsed` is B's rule (an organisation edit with undo); `recordEdit` is mine. I propose to do both in my next increment unless B prefers to take the fold | Medium |
| 2 | Exit rule | B's worker-side callbacks touch only the shared `jobProgress` and post through `callAsync`, checked against `alive`. **Consistent.** In the integration merge, `~AppModel` now also stops and waits for `worker` (cancel, then join, by its destructor) and `smartEvaluator` before anything is torn down. `TeardownCheck` counts a running organisation job | — |
| 3 | Non-catalogue rows (negative ids) | **Guarded:** `selectedId()` (so audition, the inspector's edits and the shortcuts), prefetch, waveforms, the sample menu and the drag out of the browser. The browser's heart and stars are drawn only; edits go through the inspector's `selectedId()`. No Phase 1 path takes `row(i)->id` unguarded | — |
| 4 | SV-R26: screen 07's rows | `buildManualOrder` now prepares one query per virtual item (`virtualRow`) and reads every pending reference, on the message thread, at every refresh while a collection is shown. Bounded by the collection, not the catalogue. Extends finding 3 of my review of B's hooks since `f936edf` (below) | Low |
| 5 | SV-R26: the inspector's node tab | `NodeInspector::update` runs five indexed queries for the shown node at every `onData` (also every 1.5 s during a scan, and when the worker's counts arrive). Bounded by one node | Low |
| 6 | Phase 1 inspector | **Kept.** Without an organisation node there are four tabs, as before. `setTab` keeps Phase 1's indices. The node tab comes first only while a node is the source | — |
| 7 | Screenshot driver | It writes screen 07's example rows (a recipe, a virtual sample and a pending reference) into the database it is given. They are written only when the seeded nodes "Warm-up set" and "Rollers set" exist, so in practice only in a scratch showcase | Low (note) |
| 8 | Baselines | No change under `tests/gui/baselines`. In the merge they are checked again (below) | — |

## SV-R26: the Review badge and the Phase 1 sidebar counts off the message thread (14 December 2026)

At the lead's request (D-49 priority 1, SV-R26), as owner of `app/`. Stream B had measured, on a
214,388-row catalogue (B's package §7):
- the Review badge's count: 184–250 ms on the message thread, at every refresh (every 1.5 s during a
  scan);
- the Phase 1 sidebar rebuild: 395–407 ms.

**Code: `6220142`** (CI push 4).

| Part | What it does |
|---|---|
| `sv_search::countForInterface` (new, `InterfaceCounts.{h,cpp}`) | Makes the Review badge's count and every number of the Phase 1 sidebar: All Samples, collections and smart folders, libraries, and the folders of libraries not folded in the sidebar. It uses the Phase 1 queries, on any connection. `stop` is checked between queries. A folded library's folders are not counted, as in Phase 1 (library roots are folded by default: `folders.collapsed DEFAULT 1`, migration 0002) |
| `AppModel::startCounts` | Runs it on a worker with its own read-only connection, the pattern of B's `startBackgroundJob`. One count at a time. A change while it runs (a refresh, an edit, a library expanded, added or relocated) asks for one more: coalesced, not restarted, so a scan's refresh every 1.5 s cannot starve it (B's `countNodesLater` does the same). The results arrive through `callAsync`, checked against `alive`. The badge and sidebar show the last counts, and no number before the first count |
| Screenshots and `--measure-interface` | `setCountsOnCallingThread`: the counts are made where Phase 1 made them (the Review count in the refresh, the sidebar's in its rebuild). This is the measurement's "before" |
| Exit rule (lead's request after integration run 49264623351) | `~AppModel` sets `alive` false and asks the scan to stop. It then waits for every `background` future, the change and volume checks and the performance thread, before `waveforms` or anything else is torn down. `TeardownCheck`, the last member and so the first destroyed, logs (and asserts in debug builds) if a job is still running when the members go. The counts worker uses no member of the model on its thread. **For integration:** `TeardownCheck` must stay the last member |

**The SV-R26 limits are unchanged**: 83 ms on the message thread while scanning, A-02's 50 ms, and the
250 ms write wait. No test or criterion changed, and no baseline.

**Measurement.** Method:
- `SonicVault --measure-interface --rounds 3`: wall time on the message thread around `refresh(true)`
  and the sidebar rebuild that follows it, plus the time inside the stall monitor's scopes;
- "before": the counts on the calling thread, where Phase 1 made them;
- "after": the worker. An "after" round ends only when the worker's counts have been applied on the
  message thread (scope `interface counts arrived`).

Catalogue: built as in B's §7 (`/home/claude/A-measure/make-db.sh`): the showcase library plus three
break copies, the Archive HDD library taken offline, `seed-showcase`, then `gen-rows --seed 1`. It has
214,388 rows, 2,814 folders, 3 libraries (all folded, as after a scan) and 18 organisation nodes, at
schema 8. B's database had the migration-9 proposal.

Environment: the cloud workspace, x86_64 Linux, 2 shared cores, GCC 13.3, RelWithDebInfo, system
SQLite 3.45.1, Xvfb. GUI build of 13:01 (the tree of `6220142`), run through `svrun.sh` in the high
lane (lead). Not the reference Mac.

| Round | Before: refresh | of which the Review count | Before: sidebar rebuild | of which its counts | After: refresh | After: sidebar rebuild | After: counts applied | After: numbers shown |
|---|---|---|---|---|---|---|---|---|
| 1 | 266.6 ms | 187.9 ms | 314.2 ms | 313.9 ms | 78.4 ms | 0.3 ms | 0.0 ms | 622.2 ms after the refresh |
| 2 | 256.9 ms | 180.6 ms | 306.2 ms | 305.9 ms | 75.5 ms | 0.3 ms | 0.0 ms | 621.3 ms |
| 3 | 258.5 ms | 182.0 ms | 305.9 ms | 305.6 ms | 82.9 ms | 0.3 ms | 0.0 ms | 606.6 ms |

Further figures:
- **Worker's own time:** 494.7–516.4 ms per count (Review, All Samples, 3 libraries, no folder counted).
- **Review count:** 180.6–187.9 ms, in line with B's 183–189 ms.
- **Phase 1 sidebar rebuild:** 305.6–313.9 ms here, against B's 395–407 ms. The cause of the
  difference was not investigated.
- **First run (head `d002974` with the change before the fold rule, `/home/claude/A-measure/run1`):**
  the worker counted the 2,811 folders of the folded libraries too and took 2,134.5–2,229.7 ms. The
  fold rule (as in Phase 1) brought it to the figure above.

**Tests**

| What | Code | Result |
|---|---|---|
| New unit test `[search][counts]` (#45) | libs build of 11:02 | Checks the counts on a read-only connection against independent tallies: All Samples, libraries, folders, collections, smart folder and Review. Also checks the parts asked for, a folded library and a stop between queries. **Passed.** An earlier run failed (177/178): the fixture had not expanded its libraries, whose roots are folded by default. The test was corrected; the code was not changed for it |
| Full libs suite, `svtest.sh A libs` (high lane) | the same build (the libs part of `6220142`) | **178 of 178 passed** (69.5 s) |
| Linux GUI job locally: screenshots, `--evidence-selftest`, `compare_screenshots.py` | GUI build of 13:01 | Screenshots rc 0. Self-test rc 0, with its new check: "interface counts: 3 from the worker, 0 on the message thread; the Review badge (0) and 16 sidebar numbers as counted directly". **Baselines 7 of 7 PASS, mean 0.0.** No "still running" line in the output of the screenshots, the self-test or the measurement |
| CI push 4 | `6220142` | **run 49293946743, all five jobs green.** macOS arm64 186 of 186 (and 11 of 11 more); TSan 183 of 183; Windows 170 of 170 (and 6); Linux ASan+UBSan 178 of 178 (and 6); Linux GUI: baselines 7 of 7 PASS, mean 0.0. The new self-test line on Linux and macOS: "interface counts: 3 from the worker, 0 on the message thread". macOS baselines 7 of 7 PASS. No "still running" or "mutex lock failed" line in the run's log |

**Open after this change**
1. **The rest of the refresh, 75.5–82.9 ms on the message thread at this scale (Medium-High for the
   beta).** This is the browser's own result count and the selection's position, not changed here. It
   is just under SV-R26's 83 ms and over A-02's 50 ms, and it runs every 1.5 s during a scan. Next step:
   count the browser's results on a worker as well, showing "Counting…" as B's Any folders do.
2. **No interrupt inside a query.** A stopped count ends after the query in progress; at this scale
   the longest single query is the Review count (about 0.2 s). B's `QueryInterrupt` stops a query at
   once; I will reuse it when it is on `develop`, rather than add a second copy.
3. **Integration.** `startCounts` (private) and B's `startBackgroundJob` follow the same pattern and do
   not clash. The lead may merge them.
4. **Weak Review check.** The showcase's Review count is 0, so the self-test compares 0 with 0. The
   unit test's Review value goes through the same SV-R28 query as the app, so it checks the plumbing,
   not the query.

## Ownership review of stream B's app/ hooks since f936edf (14 December 2026)

At the lead's request, as owner of `app/`.

**Reviewed:** `origin/phase-2/library-organisation` commits
- `6c473ae`: screens 02, 03/09, 04, 06, 07 and 08; smart folders and sidebar counts off the interface
  thread;
- `8d5991e`: ten colour tokens;
- `d091357`: comparisons only;
- `8d22e50`: the macOS flag.

Plus the `sv_virtual` and `sv_search` code those hooks call on the message thread. **Method:** source
reading and B's PR run 49244901420 (`d091357`). Nothing was built or run here, and B's branch was not
changed.

| # | Area | Finding | Severity |
|---|---|---|---|
| 1 | SV-R26: Any smart folders | **Resolved.** My High finding of `f936edf` is fixed. `evaluateSmartAny` runs `search::SmartEvaluator` on its own read-only connection. A newer folder or new rules supersede it, and a progress-handler `QueryInterrupt` stops the superseded query at once. A data change does not restart it: one more evaluation follows, so a scan cannot starve it. The rows arrive through `callAsync`, checked against the `alive` flag and the generation. The browser shows "Counting…" meanwhile. The destructor cancels and waits. B measured 0.6–0.7 ms on the message thread to open an Any folder over 214,388 rows (2.7–3.3 s before) | — |
| 2 | SV-R26: the organisation sidebar's counts | **Resolved.** `countNodesLater` runs `computeNodeCounts` through `startBackgroundJob`, on its own read-only connection: one job at a time, a change meanwhile asks for one more, and closing interrupts it. The sidebar shows the last counts until new ones arrive. Library and folder counts use the Phase 1 queries. B measured 0.2–0.4 ms per rebuild (4.8–5.5 s before). `database()` now asserts that it is called on the message thread | — |
| 3 | SV-R26: manual order (screens 01 and 07) | `buildManualOrder` runs the collection's search on the message thread, in `runQuery`, `refresh` (every 1.5 s during a scan while such a collection is shown) and `afterEdit`. Bounded by the collection's size, not the catalogue's | Low |
| 4 | SV-R26: disk on the message thread | These read or write files on the message thread, always after a user action, with bounded sizes: screen 09 reads a chosen PNG (2 MB limit) and re-encodes it; the backup is written; a restore writes its safety backup and the icons. **E-56 holds:** files are written before the database records them, never inside a write transaction (`importIconBytes` stores the icon before it inserts the row; `restore` writes the safety backup and icons before it changes anything) | Low |
| 5 | SV-R26: dragging files from the Finder onto the sidebar | `fileDragMove` matches each dragged file to the catalogue (`sampleIdForPath`) while no file has matched yet, so it repeats on every mouse move for files outside the libraries. Each match runs Phase 1's `library::listLibraries`, which stats every library root (`fs::is_directory`) on the calling thread. Fix: match once per drag (on enter), and use the volume worker's last online state (see below) | Low (Medium with a stale network mount) |
| 6 | Threads and D-42 | **Consistent.** Every new worker opens its own read-only connection, so none checkpoints. Organisation writes use the interface's connection (interactive, no automatic checkpoint; `7c22b24`) | — |
| 7 | Phase 1 behaviour | **Kept.** The new shortcuts (⇧⌘N, ⌘D, ⌥←) apply only while an organisation node is the source, and collide with nothing in Phase 1 (its browser binds plain ← only) or with C's ⌘E. The Phase 1 sidebar is unchanged in B's branch: it is what my own change of today moves to the worker | — |
| 8 | Baselines | **Untouched.** No diff in `tests/gui/baselines` (`6c473ae^..8d22e50`). B's run 49244901420: 7 of 7 PASS, mean 0.0; collapse self-test passed; all five jobs green | — |
| 9 | Tokens and build | `8d5991e` adds ten colour tokens (`dangerBg`, `dangerBorder`, `dangerInk`, `safeBg`, `safeBorder`, `safeInk`, `swatchGreen`, `swatchPink`, `dropFill`, `denyFill`). None changed, and none overlaps C's eleven. `8d22e50` adds `gui/Organisation.cpp` to the macOS `-Werror=unguarded-availability-new` list: my integration finding is closed (CI evidence comes with the next integration run, as B says) | — |

**Open, in Phase 1 code (mine), found in this review** (resolved in round 4, `86e906c`). `library::listLibraries` decides "online" with an
`fs::is_directory` on each library root. It is called on the message thread by:
- the Phase 1 sidebar rebuild;
- `resultSummary`;
- B's organisation sidebar and `sampleIdForPath`.

Local and USB drives answer at once. A stale network mount can block for seconds. The volume check
already runs on a worker (`handleVolumeChanges`), so the interface could use its last state.
**Not changed today; recorded for the next increment (Medium-Low).**

## Ownership review of stream C's app/ changes and the B+C integration (14 December 2026)

At the lead's request, as owner of `app/`.

**Reviewed:**
- `origin/phase-3/sample-editor` commits `8cf7e4a`, `1381d67`, `0527cd8`, `e4a1e1e` and `f1f7dd1` (head
  `f71a304`). The `app/` files: `EditorHost.{h,cpp}` (new), `Main.cpp`, `MainComponent.{h,cpp}`,
  `AppModel.h`, `app/CMakeLists.txt`. Plus the `sv_editor` code they call on the message thread.
- `integration/2026-12-14` (`/home/claude/sv-wt/int3`): the union merge `40ecef5` and its head `bf3d4f9`.

**Method:** source reading; C's PR run 49241288066; the int3 build logs. Nothing was built or run here,
and no branch was changed.

| # | Area | Finding | Severity |
|---|---|---|---|
| 1 | SV-R26 | **Opening the editor does work proportional to the source's length on the message thread.** `render::pcmHash` passes over the whole decoded PCM: in the `EditorController` constructor on every open, and in `EditorDocument::open` (`makeNeutral`) on a first open. That is two full passes, in the `callAsync` after the worker's decode. Fix: hash on the decode worker, which already holds the PCM, and pass the hash in | Medium |
| 2 | SV-R26 / SV-R35 | **The editor's waveforms are drawn from the raw PCM on every paint, with no peaks cache.** `WaveformView::columnRange` (`EditorGui.cpp:89`) scans every frame in view. `OverviewStrip::paint` scans the whole source. A zoomed-out track, or any drag or zoom, means full scans on the message thread. Not measured. Phase 1's multiresolution waveform service (SV-R32) exists for this. Short samples are not affected | Medium (long files) |
| 3 | SV-R26 | `showIdentity()` runs on every recipe change: one `RecipeStore` read and one `recipeHash` per saved version, on the message thread. Grows with the number of versions | Low |
| 4 | SV-R26: database and disk | Save, Save as new variation and opening a version write through `EditorDocument` / `RecipeStore` on the interface's connection, like Phase 1's edits: short transactions, interactive, no automatic checkpoint (E-57, E-58; `7c22b24` is in int3). **No disk access on the message thread:** fonts come from memory; the source is decoded, and auditions rendered, on workers | — |
| 5 | Rule 3 (audio thread) | **Holds.** Editor clips are made on workers, so their allocation is off the audio thread. `AppModel::playEditorClip` hands them to `AuditionEngine::play`, the same path as Phase 1's auditions (`AppModel.cpp` 1493, 1545). A replaced clip's last reference is dropped from the retire queue on the message thread (`Audition.cpp:32`). No code of C's runs on the audio thread. C's macOS ThreadSanitizer job (run 49241288066): 257 of 258, only S-5, no ThreadSanitizer warning in the log | — |
| 6 | Thread lifetime | **Detached threads.** Both `openAsync` and `play` use detached `std::thread`s, which Phase 1 never does. `openAsync`'s callback captures `&model` and calls `model.database()` before anything checks that the window or model still exists. Phase 1's rule is background futures that exit waits for (`background`) and an `alive` flag checked in `callAsync`. In the integrated tree, B's `AppModel::startBackgroundJob` provides that. Renders stay cancellable through `renderGeneration` | Medium |
| 7 | Phase 1 behaviour | **Kept.** ⌘E and menu item 95 are new and collide with nothing (Phase 1 uses 90, 91 and ⌘Z); nothing was removed. **New: quitting discards unsaved editor changes without a prompt.** `systemRequestedQuit()` calls `quit()` and `~MainWindow` clears the editors, while the editor's own close button asks first. Fix: on quit, run each modified editor's prompt first | Medium |
| 8 | Baselines | **Untouched.** No diff in `tests/gui/baselines` (`8cf7e4a^..f71a304`). C's run 49241288066: 7 of 7 PASS, mean difference 0.0. That run's test jobs fail only on the intended S-5 test, on all three systems | — |
| 9 | CI coverage | `--editor-selftest` (the editor run inside the app) is not run by CI; C says so and runs it by hand (10 of 10 at `0527cd8` and at `f1f7dd1`). Proposed: run it in the Linux GUI job beside the evidence self-test | Low |
| 10 | D-42 | **Consistent.** No editor worker opens a database connection. The editor's database work uses the interface's connection | — |

**The B+C integration.**
- **`app/CMakeLists.txt`: the union is right.** `target_sources` has both `gui/Organisation.cpp` and
  `gui/EditorHost.cpp`. The link line has B's `sv_virtual` and C's `sv_editor` and `sv_editor_gui`.
  - One gap, B's and carried over, not made by the merge: `gui/Organisation.cpp` is missing from the macOS
    `-Werror=unguarded-availability-new` list. C added `EditorHost.cpp` to it. Proposed: add Organisation.cpp
    (SV-R01's macOS 13 guard). Low.
- **`design/tokens/modular-dark.json`: the union is right.** Checked by script against the merge base and
  both parents:
  - merged = base + B's 5 (`chipGenreBg`, `chipGenreInk`, `chipNoteBg`, `chipNoteInk`, `scrim`) + C's 11
    (`keyOutOfZone`, `labelBackplate`, `outsideShade`, `primaryShortcut`, `rulerBar`, `sliceKeyBlack`,
    `sliceKeyWhite`, `sliceTab`, `titleBar`, `titleBarBorder`, `waveOutsideRegion`);
  - no key in both, no duplicate key, nothing removed or changed.
- **B's Organisation and C's EditorHost coexist** at `bf3d4f9`:
  - `MainComponent.h` has both `sidebarView()` and `onOpenEditor`. In `MainComponent.cpp`, ⌘Z (B's one
    Edit › Undo) and ⌘E are separate branches.
  - `AppModel.h` has both sets: the organisation, `startBackgroundJob`, `setOrganisationSidebar`; and
    `playEditorClip`, `auditionDeviceRate`, `canAudition`.
  - `Main.cpp` dispatches B's `--organisation` screenshots and collapse self-test, and C's
    `--editor-selftest`. Menu ids 90, 91 and 95 are distinct.
  - The merged GUI build (`int3/build/local-gui.build.log`, 08:05 UTC, Linux GCC) compiled both files and
    linked the app, with no warning in `app/`. There is no record of the app being run there.
- **For the integrated build (Low):**
  - C's unavailable-feature reasons say Stream B's organisation is "not in this build" ("No collections in
    this build", the WAV-tile reason). That is no longer true once B is merged: wire the features or
    change the text.
  - With an editor window in front, check by running which window receives ⌘Z (the editor's own history,
    or B's library-wide Edit › Undo) and ⌘E. Reading the code cannot settle it.

## Migration tests independent of later migrations (rehearsal 2, 14 December 2026)

**At the lead's request.** Rehearsal 2 (`integration/rehearsal-2-migrations`, `e6da783`) wires 0009 to 0012
into `builtinMigrations()`. Two Stream A tests then failed because they assumed 8 is the newest schema:
- #120 asserted `currentSchema() == 8`;
- #121 built its "newer" library at 9, which became a valid schema.

**The change (`tests/unit/test_upgrade.cpp` only).**
- **#120.** It requires that migration 8 is built in, and that the newest is at least 8. It already applied
  0008 by migrating to 8 explicitly and asserted exactly what 0008 adds.
- **#121.**
  - Each recovery first migrates to 8 explicitly and asserts exactly 0008's objects (a snapshot of
    everything else unchanged). Then it opens the library as the app does and asserts the newest
    built-in schema.
  - The failing attempts still go through the app's open (all pending migrations in one transaction),
    so "the file is unchanged" is still shown on the real path.
  - The "newer" library is built at `builtinMigrations().back().version + 1`. The error is checked for
    that version and this build's newest.
- **New #122, the whole chain.** For every released schema (2 to 7), the app's open brings it to the
  newest schema. It asserts:
  - every built-in version is recorded;
  - the backup was made first: `-vN-`, at schema N, and identical to the library as it was;
  - `integrity_check` is `ok`;
  - there are 0 foreign-key violations;
  - your rows are unchanged, compared value by value in the columns every schema has: user metadata,
    tags, your attributes and labels, collections and their items, virtual samples, recipes, saved
    searches, libraries, folder colours and folding, content types you set (schema 3 and later), and
    warning acknowledgements (schema 5 and later).

  It names no version beyond the fixtures' own, so it holds as migrations are added.
- **Nothing is weakened.** Every earlier assertion is kept or made exact. The one removed,
  `currentSchema() == 8`, is replaced by explicit migration to 8.

**Verified both ways** (sandbox, `libs` builds, `-R "0008|Every released schema|every released test build|A failed upgrade"`):

| Tree | Newest schema | Result |
|---|---|---|
| `phase-1/final-closeout` with the change | 8 | 5 of 5 passed (#118, #119, #120, #121, #122) |
| `/home/claude/sv-wt/int-mig-A` (`e6da783` plus this file) | 12 | the same 5 passed; every released schema reached 12 with the checks above |

**Pushed:** `84c36dd` (CI push 3, approved by the lead). **Push run 49227710174: all jobs green.**
- macOS 185 of 185;
- macOS ThreadSanitizer 182 of 182;
- Windows 169 of 169;
- Linux sanitizers 177 of 177;
- Linux GUI with the screenshot comparison.

The pull-request run 49227717591 was cancelled (the same code). Sandbox full suite at `84c36dd`: 177 of
177.

**For the lead.** The same `-R` also matched Stream B's
`tests/streams/organisation/test_schema.cpp:138`. Its `REQUIRE (builtinMigrations().back().version == 8)`
fails with 0009 to 0012 wired (#447 here, #446 in the rehearsal log). That is B's file; the same change
applies there (migrate to the version under test explicitly).

## Ownership review of stream B's app/ changes (14 December 2026)

At the lead's request, as owner of `app/`. **Reviewed:** `origin/phase-2/library-organisation`,
`79fa53c` to `a2330d8`.
- Only `79fa53c` changes `app/`: `AppModel.{h,cpp}`, `Main.cpp`, `Panels.{h,cpp}`, the new
  `Organisation.{h,cpp}`, `Theme.{h,cpp}`, `MainComponent.h`, `app/CMakeLists.txt`, and
  `design/tokens/modular-dark.json`.
- The other four commits are library, fuzzing and test changes.
- Method: source reading against Phase 1 (`79fa53c^`), and B's PR run 49206224479 at `a2330d8`. Nothing
  was built or run here. B's branch was not changed.

| # | Area | Finding | Severity |
|---|---|---|---|
| 1 | SV-R26 | **Smart folders that match Any are evaluated on the interface thread, with no bound.** Both `search::resultRows` and `search::resultCount` fetch every row of every rule and of the scope query, which can be the whole library. They run in four places (details below). | **High** (known: B is moving this off the interface thread) |
| 2 | SV-R26 | **All-folder and collection counts still run on the interface thread at each sidebar rebuild.** Phase 1 did the same, uncached, so this is not a regression: B's cache is an improvement between data changes. During a scan, though, the cache is cleared every 1.5 s, so it gives no relief then | Medium |
| 3 | Thread use | **Screen 05's preview is done right** (details below). Two small gaps remain (details below) | Low |
| 4 | Phase 1 behaviour | **Kept.** Changes by design (D-34, D-38, D-39), and one point for awareness, below | Low (the undo granularity only) |
| 5 | Baselines | **Untouched.** `tests/gui/baselines` has no diff across `79fa53c^..a2330d8`. B's PR run 49206224479: 7 of 7 PASS, mean difference 0.0 | — |
| 6 | Baseline coverage | **The default sidebar has no gating screenshot.** Baselines are rendered with `setOrganisationSidebar (false)`, while the app runs with it on. Until the owner approves new baselines (D-34), the sidebar the app shows has none. The comparisons in `design/organisation/compare/` do not gate | Medium (by design; for the lead's plan) |
| 7 | Tokens | **Fine.** Five new colour tokens (genre and note chips, the dialogue scrim); no existing token changed. The theme parser reads the scrim's `#RRGGBBAA` (`Theme.cpp`). B's CI passes the no-literal-colour check | — |
| 8 | D-42 consistency | **Consistent.** Details below | — |

**1. Where Any folders are evaluated on the interface thread:**
- in `runQuery` (opening the folder; after `createSmartFolder`);
- in `refresh`: every 1.5 s during a scan while an Any folder is the source;
- in `afterEdit`: every rating, tag or field edit;
- in `afterOrganisationChange`;
- in `buildOrganisationTree`, for the sidebar count. That count is recomputed after every `refresh()`
  (every 1.5 s during a scan) and every edit, because both clear `smartCounts`.

The memory cost is library-sized `Row` vectors. **Asks:**
- the move off the interface thread covers the **sidebar counts** as well as the listing;
- then a measurement on the message thread with an Any folder over a 100k library, SV-R26-style. The
  `StallScope`s "count smart folder" and "refresh results during scan" already attribute it (SV-R35).

**2. Suggestion:** keep counts across scan refreshes until the scan's batch has been written, or move all
sidebar counting to a worker.

**3. Thread use.** The screen 05 preview:
- runs on a worker with its own read-only connection;
- is debounced (250 ms);
- has a shared generation counter that drops stale results;
- reaches back through a `SafePointer` and `callAsync`.

Organisation writes use the interface's connection on the message thread, like Phase 1's edits.

The two gaps:
- `startBackgroundJob` depends on its documented rule (the job opens its own connection; connections are
  `SQLITE_OPEN_NOMUTEX`). Nothing enforces it.
- Superseded previews are not cancelled, and the app waits for them on exit. That costs little for All
  folders but can be heavy for Any folders over 100k.

**4. Phase 1 behaviour.**
- **Kept:**
  - the sidebar's entries (All Samples, the organisation nodes, the Libraries heading);
  - the library and folder queries, which are identical to Phase 1's;
  - metadata undo, now one Edit › Undo together with organisation steps;
  - collapse stays outside the undo history (D-39; the self-test passed in run 49206224479).
- **Changed by design:**
  - collection counts are also shown when 0;
  - the Libraries heading folds (interface state, not stored);
  - a smart folder lists what its stored rules give. That fixes the words-only listing.
- **For awareness:** saving an edited smart folder can make up to four undo steps (rules, name, place,
  colour), and creating one with a colour makes two. This is documented in `AppModel.h`.

**8. D-42 consistency.**
- `AppModel` keeps `wal_autocheckpoint = 0` and `setInteractive()` (E-57, E-58). From `7c22b24`,
  `setInteractive()` sets the pragma itself, so the line is redundant and harmless.
- The preview's read-only connection never checkpoints. Organisation writes take the interactive path.
- B does not change `sv_db`. `git merge-tree` of `106eff2` (this branch) with `a2330d8`: no conflict.
- Finding 1 is CPU and database reads on the message thread. It is not the write wait that SV-R26's test
  measures, so that test would not catch it. The stall monitor would.

## Record of 2 December 2026

**Branch** `phase-1/final-closeout`. **Reviewed code head: `610323f`**; the commit after it changes
only this report.

- The lead pushed `4ab83e0` at 12:30 and opened draft PR #12 into `develop` for the full CI matrix.
  Its runs were cancelled when Stream A pushed `442de07` (this report's first version).
- The Windows job of `442de07` (push run 46882066032, job 143463657033) **failed to build**:
  `LockTiming.h` could not open `sqlite3.h` (C1083).
- `610323f` fixes the build. The test target now links the SQLite target that `sv_db` is built
  with; on Linux and macOS a system `sqlite3.h` had been found instead.
- Stream A now pushes this branch itself. `origin/phase-1/core-library` (PR #2) is at `c1707bd`.

**Local branches prepared for the lead.** These are proposals. Stream A neither pushes nor merges
them.

- `stream-a/ki66-stress` (`a13c3ec`): the D-42 stress workflow.
- `stream-a/ki71-sqlite-3.54.1-proposal` (`0d9ef94`): the SQLite update.

## 1. What changed since Review 01 (head then: `0daa8c4`)

| Commit | Change | Item |
|---|---|---|
| `5b3beec` | Search: status and content-type values bound as parameters, never written into SQL (Stream B's finding) | Review 02 item 3 |
| `990487a` | `Readers.cpp`: no `memcpy` from an empty in-memory file's buffer (UBSan report at line 594), with a regression test | item 3 |
| `17bfe7b`, `45b4d69` (lead), `cd5a877`, `cceb71d` | STAT4 plan test: bound and literal values must run the same executed plan; prints plans (`[print-on-pass]`); 100k timings skipped under sanitizers only | item 3 |
| `b8aa4ca` | Search: one value `= ?N`, several `IN (?N, …)` (E-109), so STAT4 re-plans with the bound value | item 3 |
| `76aead2`, `c1707bd` | KI-72: every macOS disk-image test lists who holds the image before each detach (`tests/unit/DiskImages.h`); our process holding anything fails the test; retry only for system processes | KI-72 |
| `69731b5` | `revalidateSamplePath`; `refreshLibraryLinks (db, libraryId = 0)` | item 2 (KI-69) |
| `46b028d` | Four regression tests: target moved, renamed, moved into a subfolder, replaced, all while mounted | item 2 |
| `f1dff41` | App: aliases looked for again when the app comes to the front, on new "not available" waveforms, and after a failed load (once per selection, not during a scan) | item 2 |
| `df8b517` | SV-R26 test records what the slowest write waited for (`tests/unit/LockTiming.h`); limit unchanged | items 5, D-42 |
| `36c1444` | Phase 1 README: SV-R38 attribution cause stated as not established | item 6 |
| `d4f7220` | D-42 investigation note | D-42 |
| `4ab83e0` | KI-71 analysis | item 4 |
| `610323f` | The test target links SQLite (`tests/CMakeLists.txt`, at the lead's request), so `LockTiming.h` builds on Windows | D-42 |

## 2. Source paths

- **SV-R44 resolver (ADR-0010, migration 0008).**
  - `modules/sv_library/include/sv/library/SamplePaths.h` and `modules/sv_library/src/SamplePaths.cpp`:
    `resolveSamplePath`, `updateLibraryLinks`, `refreshLibraryLinks`, and the new `revalidateSamplePath`.
  - `modules/sv_library/src/Discovery.cpp` (`discovery/3`).
  - `schema/migrations/0008_library_links.sql`.
  - `app/gui/AppModel.cpp`: `handleVolumeChanges`, `revalidateAfterFailedLoad`, `auditionSelected`.
  - Tests: `tests/unit/test_discovery.cpp` (`[aliases]`) and `tests/unit/test_upgrade.cpp`.
- **Search binding (E-109).** `modules/sv_search/src/Search.cpp`; tests in `tests/unit/test_search.cpp`
  and `tests/unit/test_benchmark.cpp`.
- **Readers fix.** `modules/sv_audio_io/src/Readers.cpp`.
- **KI-72.** `tests/unit/DiskImages.h`.
- **D-42 diagnostics.**
  - `tests/unit/LockTiming.h` and `tests/unit/test_scanning.cpp` (SV-R26 test); `tests/CMakeLists.txt` (`sv_tests` links `sv_tp_sqlite`).
  - `docs/research/D-42-sv-r26-macos-write-wait.md`.
- **KI-71.** `docs/research/KI-71-sqlite-balance-nonroot-ubsan.md`, plus the proposal branch above.

## 3. CI

- **Latest run on this branch:** 46815359731 at `c1707bd` (push), every job green.
  - macOS 154 of 154, Windows 139 of 139, Linux ASan and UBSan 146 of 146; Linux GUI job green.
  - Phase 0 checks: 46815359599, green.
- **PR #2 at the same commit:**
  - push run 46817188914, green;
  - pull-request run 46817197164 **failed on Windows SV-R03** (KI-66): p99 725.37 ms against 250, maximum 2,959.32 ms against 1,000. Its other jobs passed.
- **This increment:**
  - `4ab83e0`: runs cancelled.
  - `442de07`: the Windows build failed (above).
  - `610323f` and this report's commit: their runs had not finished when this was written.
  Results are in the final report to the lead. No figure below comes from CI unless it names a run.

## 4. Tests run for this increment (sandbox: Linux x64, 2 cores shared with other agents, system SQLite 3.45.1)

- **Full suite, optimised build (`build/local`) at `4ab83e0`'s code:** ctest **150 of 150 passed**.
  Rebuilt after `610323f`: every target builds; the full suite was run again (see the final report).
- **`[aliases]`:** 10 test cases, 264 assertions, all passed. That includes the four new ones. What
  the resolver did in each case is in §6.
- **Mutation check:** with re-resolution disabled, 3 of the 4 new cases fail. The fourth, a target
  replaced at the same path, needs no re-resolution.
- **SV-R26 with the new diagnostics.**
  - Optimised build: passed in all 9 runs this increment, as the diagnostics were built up. Slowest
    writes 39.0–67.6 ms. The breakdown for the three runs with the complete diagnostics is in the
    D-42 note.
  - ASan build, fatal UBSan, one run: **failed, 303.9 ms against 250**. The diagnostics explain it:
    one analysis transaction held the write lock for 307.4 ms, of which 101.9 ms was CPU and 205.2 ms
    waiting for a processor.
  - The sandbox is shared, and other agents' builds were running.
  - No sanitizer report came from `LockTiming.h`.
- **Full suite under ASan and fatal UBSan:** 150 of 150 passed, with no sanitizer report (§10).
- **GUI build (`build/local-gui-dev`, Linux) with the AppModel changes:** builds, with no warning in
  `AppModel`. It was not run interactively.
- **Not run here:**
  - macOS: real Finder aliases, disk images, Core Audio;
  - Windows;
  - the bundled SQLite 3.50.4, with or without STAT4 (the sandbox cannot download it);
  - TSan.

## 5. Failures, exclusions and skips

- **Failures.**
  - In CI: the Windows SV-R03 failure in 46817197164 (above, KI-66).
  - In the sandbox: the one ASan SV-R26 failure (above).
  - No other failure is known.
- **Exclusions.**
  - The macOS TSan job excludes, by name, SV-R03, SV-R26 and the long-MP3 start-time check (SV-R18), because TSan slows code 5 to 15 times (KI-44). They run unchanged in every other job.
  - Platform-only tests are compiled only where they can run. macOS-only examples: disk images, real aliases, Core Audio. Hence the counts at `c1707bd`: 154 on macOS, 146 on Linux, 139 on Windows.
- **Skips.**
  - No Catch2 `SKIP` is used.
  - The STAT4 plan test skips only its 100k timing measurements under sanitizers (`SV_TEST_SANITIZED`). Its plan checks run everywhere.
- **Listed, not suppressed.** KI-71, the third-party UBSan report in SQLite, in every Linux sanitizer run.

## 6. Review 02 items

1. **SV-R44 and migration 0008.**
   - No schema change since Review 01; the source paths are in §2.
   - The owner's runtime test (§20) is still outstanding.
2. **KI-69: targets moved or renamed while the drive stays mounted.**
   - **The new path.** At use, a file reached through an alias is checked at its recorded path. If it
     is not there, every alias of its library is looked for again, then the file is resolved again
     (`revalidateSamplePath`).
   - **When the app does this.** It also refreshes links, with no volume change, when it comes to the
     front and when the waveform service newly reports a file not available.
   - **The bookmark re-resolution is shared.** One refresh updates every alias of the library, so in
     each test the second alias checked is found already updated.
   - What the resolver did, in the sandbox, where aliases are simulated by the platform hooks
     (`TestAliases`):

   | Case | Result |
   |---|---|
   | Folder alias target moved on the same volume | available; aliases looked for again; 2 records changed; same ids, user data kept |
   | File alias target moved | available (already updated by the folder's refresh) |
   | File alias target renamed | available; aliases looked for again; 2 records changed |
   | Folder alias target renamed | available (already updated) |
   | Folder target moved into a subfolder | available; looked for again; 2 records changed |
   | File target moved into a subfolder | available (already updated) |
   | Folder target moved **into its own library** | `target_broken`: "the Finder alias it was found through now leads into this library; the next scan finds those files at their own place". After the rescan, the files have new rows at their own place, and the alias rows are missing with their rating kept |
   | File and folder replaced by different ones with the same name | available at the same path, **"changed since scanned: yes"**; the rescan updates size and measurements under the same ids, keeping tag and rating; nothing missing |

   - **On macOS** the same four tests use real Finder aliases, resolved by the system. They have
     **not run there yet**.
   - **When a target is replaced on macOS.** The test accepts either outcome: found at the same path
     and marked changed, or reported broken. Never missing. Which one the system's bookmark gives is
     what the macOS CI run will show.
   - **KI-69 is retained.** The file watcher still does not watch alias targets. Changes inside them
     are found at use, at the next scan, or by these checks.
3. **SQL binding, strict STAT4 checks, `Readers.cpp` fix.** All are retained and unchanged in this
   increment.
4. **KI-71.** See `docs/research/KI-71-sqlite-balance-nonroot-ubsan.md`.
   - **What is undefined.** It is GCC's, not SQLite's: GCC PR c/120837, a front-end rewrite of
     `(c ? apNew : apOld)[nOld-1]` into out-of-bounds pointer arithmetic. Fixed in GCC in July 2025.
     CI uses GCC 13.3.0.
   - **Reachable.** Yes, in ordinary writes, when interior B-tree pages are rebalanced. No shipped
     binary is built with GCC: macOS uses Apple Clang, Windows uses MSVC.
   - **Corrected upstream.** SQLite trunk check-in `23056532e5` (2025-06-26) works around it. That it
     is in 3.51.0 and later is inferred, not verified against the source.
   - **Proposal.** Pin 3.54.1, verified by the SHA3-256 sqlite.org publishes for the zip. It is on a
     local branch and not merged. It has not been built: the sandbox cannot reach sqlite.org. The
     full CI run is still needed.
   - No sanitizer setting was changed and no exception was made.
5. **SV-R35 and KI-66.**
   - The D-42 note and the diagnostics are described above.
   - **KI-66's description must change: it is no longer Windows-only.** Proposed text for the lead's
     register:

     > The interface-wait timing checks (SV-R03, SV-R26) fail occasionally on hosted CI runners and
     > pass on re-run; limits unchanged. In the last 60 "Build and test" runs (2 December, 00:54–11:13
     > UTC): Windows x64, SV-R03 four times (runs 46828740808, 46817197164, 46804165979, 46804146822;
     > p99 188.8–725.4 ms against 250; maximum 793–2,959 ms against 1,000); macOS arm64, SV-R26 once
     > (46836604776 attempt 1, 1,092.92 ms against 250; D-42). On the Linux sanitizer job only on
     > `lead/ubsan-halt` with `print_stacktrace=1` (KI-70), which is not comparable. Not a product
     > threshold; responsiveness is measured on the reference Mac (A-02). Cause under investigation
     > (D-42).

   - SV-R35: there is no new interval evidence this increment; nothing has changed since Review 02.
6. **SV-R38.**
   - The README now states it exactly: the owner's report establishes correct physical-volume
     classification but not why all auditions were attributed to internal storage.
   - The engineering-issues register row (the lead's) gives the mechanisms without saying which one
     applied. The closeout section's step 1 already says "not established". The same sentence is
     suggested for the row.

## 7. Contract versions and migration compatibility

- **Contracts.**
  - Stream A implements and consumes none of C1–C7 (`docs/architecture/INTEGRATION-CONTRACTS.md` on
    `develop`: pcm-access/1.1, embedding/1.1, collections/1.1, render/1.2, provenance/1.0,
    render-cache/1.0, organisation-backup/1.0). `sv_contracts` is not on this branch.
  - `git merge-tree` of this head with `develop` `138e046` reports **no conflict**. The merged tree
    was not built this increment. The lead's merged check at `0daa8c4` was 164 of 164.
- **Internal interfaces.**
  - `discovery/3` is unchanged.
  - `refreshLibraryLinks` gains an optional library filter (default: all), so existing calls are
    unchanged. `Revalidation` and `revalidateSamplePath` are new.
  - No method version changed.
- **Migrations.**
  - None added. Schema 8 (0008) is unchanged since Review 01, and the new code uses only
    `library_links` columns that 0008 created.
  - Schemas 2 to 7 upgrade as in Review 01 (`test_upgrade.cpp`, passing in the 150 above).
  - Stream B's 0009 on top of 8 is as reported at Review 01; it was not re-run.

## 8. Limitations and independent acceptance criteria

**Limitations.**
- The CI runs of `610323f` had not finished when this was written. Windows has not yet built `LockTiming.h`.
- macOS behaviour with real aliases is not yet seen, for the four new cases.
- The app's front-most and failed-load triggers are built but have no automated test of the timing
  in the GUI; the library function they call is tested.
- D-42's cause is not established.
- The KI-71 proposal is unbuilt.
- The stress workflow is untested on GitHub; its script was dry-run here with a stub `ctest`.

**Independent acceptance criteria (not green CI alone).**
1. **CI at the pushed head.** All jobs pass, and on macOS the four new `[aliases]` cases pass with
   real Finder aliases. The replaced-target outcome is read from the `[SV-R44 mounted]` lines.
2. **The owner's §20 check of SV-R44,** plus: move and rename an alias target in Finder while the
   drive stays mounted, then audition it without rescanning.
3. **Source review** of `revalidateSamplePath`:
   - no file-system call inside a transaction (`refreshLibraryLinks` keeps its query-then-write
     structure);
   - interface-thread use limited to database reads (`samplePath`).
4. **D-42.** The stress run's diagnostics classify the macOS wait, or the note states why they
   cannot.
5. **KI-71 proposal.** Full CI matrix green; no third-party UBSan report; downgrade open by 3.50.4
   checked.

## 9. Open questions

**Engineering (lead or reviewer):**
- Push `stream-a/ki66-stress` to `lead/ki66-stress`? It runs 9 jobs, about 100 runner minutes, of
  which about 30 are macOS (about 400 billed minutes). Dropping `loaded` on Linux and Windows gives
  7 jobs.
- Take the KI-71 proposal through a pull request into `develop` for its full CI run, or keep 3.50.4
  with the report listed?
- In the sandbox, an analysis transaction holds the write lock for 20–31 ms of CPU, and about 100 ms
  under ASan. Should the writer commit early between files when an interface write is waiting? That
  uses `interactiveWaitingAt` in `sv_db`, the lead's module. Proposed in the D-42 note and not
  implemented.
- Adopt the KI-66 wording in §6.5, and the SV-R38 sentence for the register row?

**Owner:**
- SV-R44 §20 on the reference Mac, including a target moved or renamed in Finder while its drive
  stays mounted.
- If KI-71 is not resolved by the SQLite update: is listing a third-party report in every Linux
  sanitizer run acceptable until it is?

## 10. Full suite under ASan and UBSan (sandbox)

`build/asan` (AddressSanitizer + UBSan, `ASAN_OPTIONS=halt_on_error=1`,
`UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`, system SQLite 3.45.1), code as at `4ab83e0`:
**150 of 150 passed** in 249.6 s. ctest's output and `LastTest.log` contain no `runtime error` and no
AddressSanitizer or LeakSanitizer report.

In this run SV-R26 passed, with a slowest write of 160.4 ms. Its longest background hold was
165.9 ms, the first analysis batch: 150.6 ms of CPU, 15.0 ms waiting for a processor, 0.2 ms of
SQLite file calls. That is the same mechanism as the failed ASan run in §4, with less processor
scarcity.
