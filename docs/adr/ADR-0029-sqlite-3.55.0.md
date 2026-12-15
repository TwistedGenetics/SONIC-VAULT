# ADR-0029 — Pin SQLite 3.55.0 (WAL-reset fix and KI-71)

Status: **Proposed** 2026-12-14 by the lead (dependency pins D-01; `sv_db` is lead-owned). Branch
`lead/sqlite-3.55.0`, draft PR into `develop`. KI-71 names this choice as the owner's or reviewer's, so the pin
reaches `develop` only when one of them accepts it. The integration branch may carry it for testing.

## Context

- **KI-73 (new, stream A, 14 December):** the pinned 3.50.4 has SQLite's WAL-reset bug. According to sqlite.org
  `wal.html` §11, it is present from 3.7.0 to 3.51.2 and fixed in 3.51.3 (2026-03-13). It needs two connections
  in separate threads or processes writing or checkpointing at the same instant, which is our pattern: the
  interface, scanner and idle-checkpoint connections. SQLite rates it rare ("not an emergency") and recommends upgrading. User data
  wins (rule 4), and D-49 asks that existing library databases are protected.
- **KI-71:** UBSan reports inside the 3.50.4 amalgamation on GCC 13 (GCC PR c/120837). SQLite added the workaround
  in 3.51.0. Stream A reproduced the report on byte-identical 3.50.4 source and saw none on 3.55.0
  (`docs/research/KI-71-sqlite-upstream-fix-proposal.md` on `phase-1/final-closeout`, §7).

## Decision

Pin the 3.55.0 amalgamation: `https://www.sqlite.org/2026/sqlite-amalgamation-3550000.zip`,
`URL_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214`. The hash comes from sqlite.org's download page
and was read three times, independently, on 13 and 14 December (stream A and the lead), identical each time. The workspace cannot reach sqlite.org, so the
first CI download checks it: a wrong hash or path stops CMake and cannot pass silently.

## Rejected

Patching 3.50.4 (modified third-party source); excluding `sqlite3.c` from UBSan (hides KI-71 and leaves
KI-73); a newer GCC only in CI (leaves KI-73); the 3.50.7 backport (it fixes KI-73, but no tag exists in the mirror to verify it, and
the KI-71 workaround's presence there is not established).

## Consequences and checks (stream A's proposal §6)

The query planner changes between 3.51 and 3.55: rerun the STAT4 plan test, the E-109 statements and the 100k benchmark's plans.
SQLite 3.53 converts REAL to text with 17 significant digits instead of 15: check tests that compare such text. ALTER TABLE
changes: migrations 0001 to 0008 and proposals 9 to 12 are rerun. FTS5 `secure-delete` is unused. Compare the
SV-R03 and SV-R26 timings and KI-66 before and after. The full matrix on the PR is the evidence. KI-71 and KI-73 close only
on that evidence and on acceptance.
