# SQLite 3.55.0 (ADR-0029): evidence package for independent acceptance

Stream A, 15 December 2026, for D-51 ("prioritise the WAL-reset fix for independent acceptance"). The change
pins the SQLite amalgamation **3.55.0** instead of **3.50.4** (`cmake/SvDependencies.cmake`, branch
`lead/sqlite-3.55.0` at `1b693c2b`, draft PR #14; in the beta's integration branch since `98750919`). ADR-0029 is
**proposed**; this package is what a reviewer needs to accept or reject it. Every statement below names its source;
what was not run is said.

## 1. What KI-73 is

SQLite's "WAL-reset bug" (sqlite.org `wal.html` §11 and `howtocorrupt.html` §8.1, read 13 December 2026):

- **Effect.** It can corrupt a database in WAL mode.
- **Trigger.** Two or more connections to the same database, in separate threads or processes, writing or
  checkpointing at the same instant. The documented sequence: one checkpoint completes; a second starts; another
  connection commits and restarts the WAL; the second checkpoint misses the restart, and a later checkpoint skips
  part of that transaction.
- **SQLite's assessment.** Rare (it needs a data race and an unusual usage pattern), "not an emergency"; upgrading
  is recommended.
- **Why it concerns Sonic Vault.** Its library database is in WAL mode and is written by several connections in
  separate threads, more than one of which checkpoints: the interface's connection (`wal_autocheckpoint = 0`,
  never checkpoints itself), the scanner's (automatic checkpoints after its commits), the idle checkpoint every 30 s
  on its own connection (`PRAGMA wal_checkpoint(PASSIVE)`, `AppModel.cpp`), and other background writers. That is
  the trigger's pattern. (`docs/research/KI-71-sqlite-upstream-fix-proposal.md` §3.)
- **Observed.** No corruption attributed to it has been recorded: our integrity checks pass in CI, and the owner has
  reported none. For a narrow race that is absence of evidence, not evidence of absence.
- **Register.** `docs/registers/known-issues.md` KI-73 (open: fix proposed); KI-17 (local development uses the
  system SQLite, also affected).

## 2. Affected versions

| SQLite | WAL-reset fix | Where it is used | Source |
|---|---|---|---|
| 3.7.0 (2010) to 3.51.2 (2026-01-09) | **absent** | | sqlite.org `wal.html` §11 |
| **3.50.4** | **absent** | pinned for CI and releases until `98750919`; the approved Phase 1 build `beta/0.1.0-phase1` | read in `src/wal.c` at tag `version-3.50.4` (proposal §2) |
| 3.45.1 | absent | the system SQLite of this cloud workspace (local development only, KI-17) | in the range above |
| 3.51.3 (2026-03-13) and later | **present** | | `git diff version-3.51.2 version-3.51.3 -- src/wal.c`: `walCheckpoint` re-checks the WAL salt after taking read-lock 0 and stops if the WAL was restarted |
| **3.55.0** (2026-12-07) | **present** (`src/wal.c` line 2360) | the proposed pin | read at tag `version-3.55.0` (proposal §2) |
| 3.44.6, 3.50.7 | present according to sqlite.org (backports) | not used | not verified: the Git mirror has no `version-3.50.7` tag |

macOS 13's own SQLite (3.39) is not used: the app bundles the amalgamation.

## 3. Is there a test that reproduces it? No.

It is a timing race between threads; it was not reproduced, and no test reproduces it. Saying otherwise would be an
invented claim. What exists instead:

1. **The fix is shown in the source**, by the diff in section 2, on the released tags.
2. **A guard test, new on this branch** (`integration-work/A-beta`, `1f7ef1ae`, `tests/unit/test_db.cpp`, "The pinned
   SQLite has the WAL-reset fix: 3.51.3 or later (KI-73)"):
   - in a build with the pinned amalgamation it requires `sqlite3_libversion_number() >= 3051003`, and checks that
     the header compiled against is the library linked;
   - with the system SQLite it is **skipped**, never passed (it says why);
   - it does not reproduce the race. It fails if a later pin goes back into the affected range.
3. **Concurrency tests with integrity checks**, which pass but cannot show the race's absence:
   - SV-R03, "Edits stay responsive while scanning, cancelling and backing up concurrently";
   - SV-R26, "Interface writes during a scan wait only for the current short transaction".

## 4. KI-71, fixed by the same pin

KI-71 is a UBSan report in SQLite's `balance_nonroot` under GCC: GCC's defect (PR c/120837), worked around upstream
in SQLite check-in `23056532e5` (3.51.0 and later).
- **Reproduced locally on 14 December** with the released sources regenerated from SQLite's Git mirror (`sqlite3.c`
  SHA3-256 identical to the release logs) and GCC 13.3.0, CI's compiler.
- **3.50.4** gives `sqlite3.c:80248:14: runtime error: load of address … 'struct MemPage *'`, CI's exact line and
  column.
- **3.55.0** gives no error on the same workload, with the workaround's branch hit 170 times.
- Full record: the proposal §7.

## 5. CI evidence: PR #14, run 49201733924

`Build and test`, event `pull_request`, branch `lead/sqlite-3.55.0`, head `1b693c2b` (the branch commit itself, not
GitHub's merge commit), 14 December 2026 02:55 to 03:12 UTC. **All five jobs succeeded.** Read from the job logs on
15 December through the GitHub API:

| Job | Result | Tests | SQLite reported by the STAT4 test |
|---|---|---|---|
| Linux x64 (libraries + tests, sanitizers) | success | 171 of 171 passed | "SQLite 3.55.0" |
| macOS arm64 (app + tests) | success | 179 of 179 passed | "SQLite 3.55.0" |
| macOS arm64 ThreadSanitizer (libraries + tests) | success | 176 of 176 passed | not printed in this job |
| Windows x64 (libraries + tests, D-08) | success | 163 of 163 passed | "SQLite 3.55.0" |
| Linux GUI build and screenshot regression | success | (screenshots) | — |

- **The archive.** CMake checked the download against the pinned SHA3-256 (`URL_HASH`), or the build would have
  stopped. The macOS step printed the zip's SHA-256:
  `c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782  …/sqlite-amalgamation-3550000.zip`.
- **KI-71 in the Linux sanitizer job:** the step that lists third-party UBSan reports printed none (its only
  "runtime error" match in the log is the script's own text).
- **What this run is not.** It tested the pin on the code of `lead/sqlite-3.55.0` at the time (`develop` plus the
  pin: 163 to 179 tests per system), not the integrated beta (about 600 tests). The beta carries the pin since
  `98750919`.

**The integrated beta on 3.55.0: integration run 17**, `Build and test` 49446656675, event `pull_request`, head
`e1db3339` (`integration/2026-12-14` with this branch at `afe68c80`), 15 December 2026 from 02:25 UTC. Counts from
the lead (03:25 UTC); Stream A read the job logs through the GitHub API at 03:55 UTC and found the same:

| Job | Tests | Failed (the three intended: key/0.3.0, S-5 harness, ai_dsp_port_validation_report) | Skipped | Guard test (KI-73) | SQLite reported |
|---|---|---|---|---|---|
| macOS arm64 (app + tests) | 612 | 3 | 1 | Passed | "SQLite 3.55.0" |
| Linux x64 (libraries + tests, sanitizers) | 607 | 3 | 0 | Passed | "SQLite 3.55.0" |
| Windows x64 (libraries + tests, D-08) | 595 | 3 | 4 | Passed | "SQLite 3.55.0" |
| macOS arm64 ThreadSanitizer | 609 | 3 | 1 | Passed | not printed in this job |
| Linux GUI build and screenshot regression | (screenshots) | success | | | |

- The four test jobs are marked failed by the three intended failures alone; nothing else failed.
- The Linux job's step that lists third-party UBSan reports printed none (KI-71).
- The guard test passed in all four test jobs. That shows the linked SQLite is 3.51.3 or later on every system;
  it is not a test of the race (section 3).

**Which SQLite each platform's job linked: integration run 50951330923** (`Build and test`, head `b04b31bd`, 22 December
2026; read from the job logs through the GitHub API at 02:50 UTC, no extra run started). The version is the one the linked
library reports at run time (`sqlite3_libversion()`, printed by the STAT4 test); the guard test requires 3.51.3 or later and
that the header compiled against is the library linked.

| Job (id) | Linked SQLite, as reported at run time | Guard test (KI-73) | Other evidence in the log |
|---|---|---|---|
| macOS arm64, app + tests (157291189305) | "SQLite 3.55.0" | Passed | the downloaded archive is `sqlite-amalgamation-3550000` |
| Windows x64 (157291189321) | "SQLite 3.55.0" | Passed | |
| Linux x64, ASan + UBSan (157291189259) | "SQLite 3.55.0" | Passed | `sqlite-src/sqlite3.c` compiled as `sv_tp_sqlite`; no third-party UBSan report |
| Linux GUI (157291188911) | not printed (the job runs no unit tests) | not run | `_deps/sqlite-src/sqlite3.c` compiled and linked as `libsv_tp_sqlite.a`: the pinned amalgamation, not the system library |
| macOS arm64 ThreadSanitizer (157291189299) | version text not printed in this job (the STAT4 test does not print it there) | Passed (test #12): 3.51.3 or later, and the header compiled against is the library linked | read 22 December 10:35 UTC, the job complete (02:10 to 02:58 UTC): 698 tests, 4 failed, the four intended |

- The run's other results are not this document's subject; its test jobs end "failure" because of the intended failing tests
  (and, on Windows, four export tests: reported to the lead).
- Not shown by any log: the SQLite inside the packaged app of the disk image is the same build's static library (one
  link), but no step prints its version from the packaged executable.

## 6. What was run on 3.55.0 in this workspace, and what was not

This workspace cannot reach sqlite.org, and its builds normally link the system SQLite 3.45.1
(`SV_USE_SYSTEM_SQLITE`, KI-17). Every local run of Sonic Vault's tests was on **3.45.1**, not 3.55.0.

**The only local use of 3.55.0** was SQLite's own shell, built from the amalgamation regenerated on 14 December
from SQLite's Git mirror (tag `version-3.55.0`): `sqlite3.c` SHA3-256
`0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156`, identical to the release log; source id
`2026-12-07 14:18:39 c63252be…a985`. It was used for the KI-71 reproduction (section 4), not for Sonic Vault's code.

**A local build of Sonic Vault on 3.55.0 was planned for 15 December and not run then** (it was run on 22 December, below)**.** The plan was an `asan` build
through `-DSV_USE_SYSTEM_SQLITE=OFF -DFETCHCONTENT_SOURCE_DIR_SQLITE=…`. It was dropped under the lead's throughput
rule of 03:25 UTC: the build queue held 18 jobs on two cores, this branch changes no threading, and run 17's Linux
job had already run the whole suite under ASan and UBSan on 3.55.0 (section 5).
**22 December 2026: a local build on 3.55.0, and the downgrade check (section 7, item 4). Result: passed.**
- **Commit and build.** `integration-work/A-beta5` at `bbf1cbae`'s code (integration `1a58ba3b`, schema 14); the `asan`
  kind (libraries and `svault`, ASan and UBSan, GCC 13.3.0, cloud VM, 2 cores) with
  `-DSV_USE_SYSTEM_SQLITE=OFF -DFETCHCONTENT_SOURCE_DIR_SQLITE=<the amalgamation above>`. The built `svault` contains
  "3.55.0" and the source id `2026-12-07 14:18:39 c63252be…a985`. The build was deleted afterwards (disk rule).
- **Method** (`svrun`, one job):
  1. `tests/fixtures/legacy/library-532f7f9-schema7.sqlite` (the schema-7 fixture, as written by build
     `532f7f9`) copied to a scratch folder.
  2. `svault --db … libraries` with the 3.55.0 build: it migrated the library from schema 7 to 14 and wrote
     `backups/library-v7-2026-12-22T01-22-00.596Z.sqlite` first. Exit 0.
  3. Both files opened with SQLite **3.50.4**'s own shell (built 14 December from the released sources, GCC, UBSan).
- **Results.**

| File | Opened by 3.50.4 | `PRAGMA integrity_check` | journal mode | Tables | `sample_files` | `sample_user` |
|---|---|---|---|---|---|---|
| The migrated library (schema 14, written by 3.55.0) | yes, exit 0 | ok | wal | 60 | 13 | 4 |
| The backup (schema 7, copied by 3.55.0) | yes, exit 0 | ok | wal | 49 | 13 | 4 |

  - Then 3.50.4 wrote to the migrated library (a table created, a row inserted, the table dropped; integrity ok), the
    3.55.0 `svault` opened it again (exit 0), and 3.50.4's integrity check was ok again. No UBSan report from the shell.
  - So a library and a backup written by the 3.55.0 build are readable and writable by 3.50.4's SQLite. Going back to the
    Phase 1 build still means restoring the backup or the copied folder: that build refuses schema 14 by design.
- **Tests on this 3.55.0 build** (`svtest … -R "sqlite|SQLite|WAL|upgrade|Upgrade|migration|schema|SV-R03|backup"`): 39 of
  39 passed under ASan and UBSan, among them the guard test (passed, not skipped), SV-R03 and the upgrade chain; no
  sanitizer report. The whole suite was not run locally on 3.55.0 (CI's Linux job does that on every integration run).
- **Not covered:** macOS and Windows (CI only); the Phase 1 application itself opening the backup on a Mac (a reviewer or
  the owner can: section 7).


**Run locally on the system SQLite 3.45.1 (KI-17), not on 3.55.0:** the gui configuration's whole suite at
`38a54b92`'s code. 607 tests: 601 passed, 3 skipped, 3 failed (the intended three). The guard test was skipped, as
designed. The app's editor, integration and evidence self-tests also ran on 3.45.1.

**Not run on 3.55.0 here:** the app and its self-tests, and the whole suite (39 tests and the downgrade check were, on 22 December). On 3.55.0 the integrated beta
ran only in CI (run 17), including ThreadSanitizer, macOS and Windows.

## 7. What a reviewer checks

1. **The archive.** Compare the pinned SHA3-256 in `cmake/SvDependencies.cmake`
   (`d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214`) and the URL's `2026/` path with sqlite.org's
   download page, character by character. It was read there through a page summary, not by downloading the file.
2. **The source.** `sqlite3.c` in a CI build (`build/*/_deps/sqlite-src/sqlite3.c`) has SHA3-256 `0ec0baba…3156`,
   as in the 3.55.0 release log. The `walCheckpoint` change is present (section 2), as is the KI-71 workaround
   (`balance_nonroot`, `if (nNew>nOld) …`).
3. **CI.** Run 49201733924 and integration run 17, 49446656675 (section 5): all jobs pass apart from the three
   intended failures. The guard test passes on every system. No third-party UBSan report.
4. **Downgrade (ADR-0029 / proposal §8 item 4).** A library written by the new build, and its migration backup,
   open in SQLite 3.50.4 and pass `PRAGMA integrity_check`. Section 6 gives this workspace's check; a reviewer may
   repeat it on a Mac.
5. **Unchanged limits.** SV-R03 and SV-R26 pass on all three systems with their limits as they were (E-109: the
   STAT4 plans and the 100,000-sample benchmark are reviewed if they changed).
6. **Registers.** KI-73 is closed on this evidence; KI-71 is closed on a run with no third-party report; KI-17 and
   the dependency register name 3.55.0.

## 8. Not done or open

- The race itself is not reproduced (section 3).
- The 3.50.7 backport is not verified.
- No macOS or Windows run outside CI.
- The downgrade check (section 6) was run on 22 December on Linux and passed; not on a Mac.
- The 3.55.0 results for the integrated beta are CI's (run 17, section 5); none are local.
