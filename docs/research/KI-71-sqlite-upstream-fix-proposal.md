# KI-71: proposal to take SQLite's upstream fix (pin SQLite 3.55.0)

Stream A, 14 December 2026. **Proposal for the lead**, who owns `cmake/`, `third_party/`, `sv_db` and the
registers. Nothing here is applied on any branch. KI-71 stays listed in every Linux sanitizer run; no
sanitizer setting is changed and no exception is made.

The analysis of 2 December is in [KI-71-sqlite-balance-nonroot-ubsan.md](KI-71-sqlite-balance-nonroot-ubsan.md):
the report is GCC's defect (PR c/120837), not undefined behaviour written in SQLite. SQLite worked around it
upstream on 26 June 2025. That note's proposal branch (`stream-a/ki71-sqlite-3.54.1-proposal`, `0d9ef94`)
existed only in the stopped workspace and was not recovered; this document replaces it with the exact
change, so nothing depends on that branch.

## 1. The decision asked

Replace the pinned SQLite amalgamation **3.50.4** with **3.55.0** (released 7 December 2026), or with
3.54.1 (16 October 2026) if the lead prefers a release that has been out longer. Both carry:

1. **the upstream workaround for KI-71** (SQLite check-in `23056532e5`, 26 June 2025); and
2. **the fix for SQLite's "WAL-reset bug"** (3.51.3, 13 March 2026), a race that can corrupt a WAL
   database. Its trigger matches Sonic Vault's design (section 3). This is new since 2 December and is
   the stronger reason to update.

## 2. Verified against SQLite's source (new)

On 2 December the workaround's presence in 3.51.0 and later was inferred from dates. It is now read from
the source. **Method:** SQLite's official Git mirror (`https://github.com/sqlite/sqlite`), shallow
checkouts of the release tags, 13–14 December 2026; `src/btree.c` and `src/wal.c` read directly.

| Release | Tag commit (Git mirror) | Released | `balance_nonroot`, `src/btree.c` | WAL-reset fix in `walCheckpoint`, `src/wal.c` |
|---|---|---|---|---|
| **3.50.4 (pinned)** | `8ed5e7365e` | 2025-07-30 | **original:** `MemPage *pOld = (nNew>nOld ? apNew : apOld)[nOld-1];` (line 8695) | **absent** |
| 3.51.0 | `c2aa8e3875` | 2025-11-04 | workaround: `if( nNew>nOld ){ pOld = apNew[nOld-1]; }else{ pOld = apOld[nOld-1]; }` (8722–8729) | absent |
| 3.51.2 | | 2026-01-09 | workaround | absent |
| 3.51.3 | | 2026-03-13 | workaround | **present** (line 2266: `int bChg = memcmp(pLive->aSalt, pWal->hdr.aSalt, …)`) |
| 3.54.1 | `57520227c9` | 2026-10-16 | workaround (8793–8800) | present (2354) |
| **3.55.0** | `65ceee7c97` | 2026-12-07 | workaround (8812–8819) | present (2360) |

- In 3.50.4, that line is the only `(… ? apNew : apOld)[…]` expression in `btree.c` (searched).
- The WAL-reset fix is the change to `walCheckpoint` between 3.51.2 and 3.51.3 (`git diff
  version-3.51.2 version-3.51.3 -- src/wal.c`). After taking read-lock 0, the checkpoint now checks that
  the WAL has not been restarted since it read the header. If it has, it stops.
- The 3.50.4 checkout's `src/os_unix.c` and `src/main.c` were also read for D-42 (sleep and fsync
  behaviour); see the D-42 note.

**Reproduced with the CI's compiler.** See section 7 for the local reproduction: both amalgamations
built from these sources with GCC 13.3.0, the version in CI's Linux sanitizer job.

## 3. The WAL-reset bug and why it concerns us

From SQLite's documentation ([wal.html](https://www2.sqlite.org/wal.html) and
[howtocorrupt.html](https://sqlite.org/howtocorrupt.html), §8.1, read 13 December):

- **Versions.** "Likely present in all versions of SQLite from 3.7.0 (2010-07-21) through 3.51.2
  (2026-01-09)". Fixed in 3.51.3 and later. The documentation also names backports for 3.44.6 and 3.50.7.
  The Git mirror has no `version-3.50.7` tag, so that backport was not checked.
- **Trigger.** Two or more connections to the same WAL database, in separate threads or processes, both
  writing or checkpointing at the same instant. The documented sequence: one checkpoint completes, a
  second starts, another connection commits and restarts the WAL, and the second checkpoint misses the
  restart. A later checkpoint then skips part of that transaction, and the database can be corrupted.
- **SQLite's own assessment.** It needs a data race and an unusual usage pattern; "not an emergency";
  upgrading is recommended.

**Sonic Vault runs that pattern routinely.** Several connections in separate threads write to one
library database in WAL mode, and more than one of them checkpoints:

- the interface's connection (`AppModel`), which never checkpoints itself (`wal_autocheckpoint = 0`);
- the scanner's connection, which writes and checkpoints automatically after its commits;
- the app's idle checkpoint, every 30 s on its own connection (`PRAGMA wal_checkpoint(PASSIVE)`,
  `AppModel.cpp`);
- other background writers such as the metadata pass;
- in the tests, every connection of the SV-R03 and SV-R26 tests (D-42 note).

So 3.50.4 can in principle corrupt a library through this race.

- **What has not been seen.** No corruption attributed to it has been recorded: the integrity checks in
  our tests pass in CI (SV-R03 checks the library after concurrent scans, cancels and a backup), and
  the owner has reported none. For a narrow race, that is absence of evidence, not evidence of absence.
- **Severity.** Proposed: high impact, low likelihood (the library is the owner's data). The lead
  classifies it.
- **Registration.** No known-issues row exists for it yet. Proposed text is in section 6.

## 4. Options

| Option | KI-71 | WAL-reset bug | Assessment |
|---|---|---|---|
| **A. Pin 3.55.0** (recommended) | fixed upstream | fixed | Current release. Its zip's SHA3-256 can still be checked on sqlite.org's download page today |
| A′. Pin 3.54.1 | fixed upstream | fixed | Out for two months. Its zip hash was read on 2 December; the download page now lists only 3.55.0 |
| B. Keep 3.50.4, patch `sqlite3.c` with the upstream workaround | fixed | **not fixed** | We would ship a modified third-party source. Rejected |
| C. Keep 3.50.4, `-fno-sanitize=object-size` for `sqlite3.c` only | hidden | **not fixed** | Needs the independent reviewer first (E-115). Not proposed |
| D. A newer GCC in the Linux sanitizer job | fixed for CI | **not fixed** | Which GCC branches received the PR c/120837 fix is not established; it changes the CI toolchain |
| E. No change (KI-71 stays listed) | listed | **not fixed** | The current state |

Only A and A′ remove both problems.

## 5. The exact change (for the lead to apply)

**`cmake/SvDependencies.cmake`:**

```cmake
# SQLite amalgamation 3.55.0 — public domain. Needs >= 3.43 (FTS5 contentless_delete), >= 3.51.0
# (the upstream workaround for GCC PR c/120837, KI-71) and >= 3.51.3 (the WAL-reset fix).
# SHA3-256 as published on sqlite.org's download page.
if(NOT SV_USE_SYSTEM_SQLITE)
  FetchContent_Declare(sqlite
    URL https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip
    URL_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR _sv_no_cmake_)
  FetchContent_MakeAvailable(sqlite)
endif()
```

**Before committing, check the hash against sqlite.org's download page, character by character.** It
was read on 13 December through a web-page summary, not by downloading the file (the sandbox cannot
reach sqlite.org). The `2026/` path segment follows sqlite.org's year-folder scheme and is to be checked
too. If either is wrong, CMake stops at the download; it cannot pass silently. CMake has accepted
`SHA3_256` in `URL_HASH` since 3.8; the project requires 3.25.

- **3.54.1 instead:** URL `https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip`,
  `SHA3_256=92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30`. That hash was read on
  2 December by the earlier Stream A session; it can no longer be re-read on the download page.
- **The release's `sqlite3.c`** has SHA3-256
  `0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156` and source id
  `2026-12-07 14:18:39 c63252be05c68d554991a6c822b67595ea358916c16f2c27d1c611000e56a985` (release log,
  read 13 December). After the CI download it can be checked in `build/*/_deps/sqlite-src/sqlite3.c`.

**`docs/registers/dependency-register.md`**, the SQLite row:

> SQLite 3.55.0 amalgamation | Database, FTS5, JSON1 | sqlite.org zip, SHA3-256 `d1ae05ff…4214` (download
> page); `sqlite3.c` SHA3-256 `0ec0baba…3156` (release log) | Public domain | `sv_db` | Bundled, so
> independent of the OS copy (macOS 13 ships 3.39, too old for `contentless_delete`). At least 3.51.3:
> the WAL-reset fix; at least 3.51.0: the KI-71 workaround

**`docs/registers/known-issues.md`:**

- **KI-17:** "… CI and releases use the pinned 3.55.0 amalgamation". The sandbox's system SQLite 3.45.1
  is also inside the WAL-reset range. That is acceptable for local development only, and is stated.
- **KI-71:** "Closed by the SQLite 3.55.0 pin (`<commit>`): the upstream workaround (check-in
  `23056532e5`) is in the pinned source; the Linux sanitizer job of run `<id>` lists no third-party
  report." This closes only on that evidence.
- **New row:** "SQLite 3.50.4 (pinned until `<commit>`) has the WAL-reset race (SQLite 3.7.0 to 3.51.2):
  two connections in separate threads writing or checkpointing at the same instant can corrupt the
  database. Sonic Vault's interface, scanner and idle-checkpoint connections match the trigger. No
  corruption observed. Fixed by the 3.55.0 pin."

## 6. What changes for us between 3.50.4 and 3.55.0

From SQLite's change log (`changes.html`, read 13 December through a web-page summary; each item to be
confirmed against the page by whoever applies the pin):

| Area | Change | What to check here |
|---|---|---|
| Query planner | 3.51.0 EXISTS-to-JOIN and empty-join detection (fixes in 3.51.1, 3.51.2); 3.53.0 sort-merge for compound SELECTs and several join and GROUP BY changes; 3.54.0 several; 3.55.0 a join optimisation and covering partial indexes | The STAT4 plan test (executed plans, bound against literal), the E-109 statements, the 100k benchmark's plans and counts |
| Number formatting | 3.53.0: floating-point to text uses 17 significant digits by default, not 15 (not labelled an incompatibility) | Any test or report comparing REAL values converted to text by SQLite |
| WAL and locking | 3.51.0: better resistance to corruption from a program breaking POSIX advisory locks with `close()`; 3.51.2: a deadlock in that detection fixed; 3.51.3 and 3.53.0: the WAL-reset fix | SV-R03 and SV-R26 timing on all three systems; D-42's diagnostics before and after |
| `ALTER TABLE` | 3.53.0 adds and removes NOT NULL and CHECK; 3.54.0 refuses columns named ROWID, _ROWID_ or OID; 3.55.0 refuses a RENAME COLUMN it cannot do correctly | Migrations 0001–0008 use no such column (searched: only `WITHOUT ROWID` in 0004) and no RENAME COLUMN; the migration tests rerun |
| FTS5 | 3.55.0: `secure-delete` on a `contentless_delete` table is an error | `sample_fts` is `contentless_delete = 1` without `secure-delete` (searched) |
| mmap | 3.55.0: the default `SQLITE_MAX_MMAP_SIZE` ceiling is 64 GiB | We set `mmap_size = 256 MiB` explicitly; unchanged |
| Windows | 3.54.0: Windows Vista or later; mutexes are Slim Reader/Writer locks | D-08 targets current Windows. The SV-R03 Windows timings (KI-66) are to be compared before and after |

## 7. Local reproduction (sandbox, 14 December 2026)

The report is reproduced with the released 3.50.4 source and is gone with 3.55.0. Same compiler as CI,
same compile options as our pin.

**Method.** The commands are below, and the workload is at the end of this section, so the run can be
repeated from this document alone.

1. Generate each amalgamation from the release tag's source in SQLite's Git mirror:
   `configure --disable-tcl && make sqlite3.c shell.c`. This uses SQLite's bundled JimTcl; no tclsh is
   needed.
2. Check the result against SQLite's published SHA3-256 of `sqlite3.c`:
   - **3.50.4:** `9145255e83da6529e70121ee4d7a4c88fe83ca4511da0c9ed13d10842df36782` (release log
     3_50_4) — **identical**;
   - **3.55.0:** `0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156` (release log
     3_55_0) — **identical**.

   So the files tested are byte for byte the released amalgamations.
3. Compile `sqlite3.c` and `shell.c` with GCC 13.3.0 (Ubuntu 13.3.0-6ubuntu2~24.04.1, the version in
   CI's Linux sanitizer job):
   - flags: `-O2 -g -fsanitize=undefined -fno-sanitize-recover=undefined`;
   - our pin's definitions: `SQLITE_ENABLE_FTS5`, `SQLITE_THREADSAFE=1`, `SQLITE_DQS=0`,
     `SQLITE_DEFAULT_MEMSTATUS=0`, `SQLITE_LIKE_DOESNT_MATCH_BLOBS=1`, `SQLITE_OMIT_DEPRECATED=1`,
     `SQLITE_ENABLE_STAT4=1`.
4. Run one SQL workload of ordinary writes in WAL mode on a 4 KiB-page database:
   - 200,000 rows into an indexed table, with random keys and blobs;
   - two thirds of them deleted;
   - 150,000 more inserted;
   - a range deleted;
   - `integrity_check`.

**Results:**

| Build | Result |
|---|---|
| 3.50.4 | `sqlite3.c:80248:14: runtime error: load of address … with insufficient space for an object of type 'struct MemPage *'`. **Exactly CI's line and column.** Line 80248 is `MemPage *pOld = (nNew>nOld ? apNew : apOld)[nOld-1];` |
| 3.55.0 | No runtime error; exit 0; 108,270 rows; `integrity_check` clean. The same code is at lines 82942–82950 as the `if`/`else` workaround |

**A real negative, not an untriggered branch.** The 3.55.0 binary was run again under gdb, with the
same workload and a breakpoint counted (never stopping) on the workaround's `memcpy`, `sqlite3.c:82949`.
That is the statement executed exactly when the old expression would have been.

- The branch ran **170 times**: no runtime error, exit 0, `integrity_check` clean.
- The random keys differ between runs (108,683 rows this time).
- The 3.50.4 build stops at the first report (`-fno-sanitize-recover`), so its count was not taken.

**The workload,** run as `./sqlite3-ubsan w.db < workload.sql` with
`UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1`:

```sql
PRAGMA page_size = 4096;
PRAGMA journal_mode = WAL;
CREATE TABLE t (id INTEGER PRIMARY KEY, k TEXT, v BLOB);
CREATE INDEX t_k ON t (k);
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 200000)
INSERT INTO t (k, v) SELECT hex(randomblob(8 + abs(random()) % 40)), randomblob(abs(random()) % 300) FROM n;
DELETE FROM t WHERE id % 3 <> 0;
WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 150000)
INSERT INTO t (k, v) SELECT hex(randomblob(8 + abs(random()) % 40)), randomblob(abs(random()) % 300) FROM n;
DELETE FROM t WHERE k < '8';
SELECT count(*), (SELECT count(*) FROM pragma_integrity_check WHERE integrity_check <> 'ok') FROM t;
```

**What this does not show:**
- our own test suite on 3.55.0 (the sandbox cannot run CMake's download from sqlite.org; CI does that);
- macOS and Windows;
- the WAL-reset race. It is a timing race and was not reproduced; its fix is shown only in the source
  (section 2).

## 8. Acceptance of the change

1. The full CI matrix passes on the pin commit (macOS, Windows, Linux sanitizers, Linux GUI). That needs
   a lead push or a PR into `develop`.
2. The Linux sanitizer step lists **no** third-party UBSan report. KI-71 then closes on that run.
3. The CI "Pinned SQLite archive hash" step prints the zip's SHA-256 for the register.
4. **Downgrade.** A library written by the new build opens in the stable beta's SQLite 3.50.4
   (`beta/0.1.0-phase1`) and passes `PRAGMA integrity_check`. Not yet checked. SQLite keeps its file
   format readable by older versions unless a newer feature is used; that is to be shown, not assumed.
5. Any changed plan in the STAT4 test or the 100k benchmark is reviewed (E-109).
6. SV-R03 and SV-R26 pass on all three systems, with their limits unchanged.
