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
  pin: 163 to 179 tests per system), not the integrated beta (about 590 tests). The beta carries the pin since
  `98750919`; its integration CI run is the lead's to record here: **INTEGRATION-RUN (lead)**.

## 6. What was run on 3.55.0 in this workspace, and what was not

This workspace cannot reach sqlite.org, and its builds normally link the system SQLite 3.45.1
(`SV_USE_SYSTEM_SQLITE`, KI-17). So every local test run before 15 December ran on **3.45.1**, not 3.55.0.

**On 15 December, on 3.55.0.** The amalgamation regenerated on 14 December from SQLite's Git mirror (tag
`version-3.55.0`) was used: `sqlite3.c` SHA3-256 `0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156`,
identical to the release log; source id `2026-12-07 14:18:39 c63252be…a985`. Builds used it through
`-DSV_USE_SYSTEM_SQLITE=OFF -DFETCHCONTENT_SOURCE_DIR_SQLITE=…`, with our pin's compile definitions
(`third_party/CMakeLists.txt`).
- **The libraries' whole test suite under ASan and UBSan** (the `asan` kind: what CI's Linux sanitizer job runs), at
  `1f7ef1ae`: LOCAL-SUITE.
- **Downgrade and backup:** LOCAL-DOWNGRADE.

**Not run on 3.55.0 here:** the app and its self-tests (they ran on 3.45.1); ThreadSanitizer; macOS and Windows
(CI only).

## 7. What a reviewer checks

1. **The archive.** Compare the pinned SHA3-256 in `cmake/SvDependencies.cmake`
   (`d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214`) and the URL's `2026/` path with sqlite.org's
   download page, character by character. It was read there through a page summary, not by downloading the file.
2. **The source.** `sqlite3.c` in a CI build (`build/*/_deps/sqlite-src/sqlite3.c`) has SHA3-256 `0ec0baba…3156`,
   as in the 3.55.0 release log. The `walCheckpoint` change is present (section 2), as is the KI-71 workaround
   (`balance_nonroot`, `if (nNew>nOld) …`).
3. **CI.** Run 49201733924 (section 5) and the beta's integration run on or after `98750919`: all jobs pass apart
   from the three intended failures. The guard test passes on every system. No third-party UBSan report.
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
- The beta's integration run on 3.55.0 is the lead's (section 5).
