# KI-71: the UBSan report in the bundled SQLite 3.50.4 (`sqlite3.c:80248`)

Stream A, 2 December 2026, for Review 02 item 4. **Finding:** this is a known GCC defect (PR
c/120837), not undefined behaviour in SQLite's source. SQLite's code reaches it in ordinary writes,
and SQLite has worked around it since a trunk check-in of 26 June 2025. A proposal to pin SQLite
3.54.1 is prepared on a local branch. It is not merged, and it is not built here, because the
sandbox cannot reach sqlite.org. The report stays listed; no sanitizer exception was made.

## 1. The report

Seen in Linux sanitizer run 46817371456 (job 143242282872), five times:

    sqlite3.c:80248:14: runtime error: load of address 0x… with insufficient space for an object of type 'struct MemPage *'

The build is CMake `RelWithDebInfo` (`-O2`) with `-fsanitize=address,undefined`. The compiler is
**GCC 13.3.0** (the job log: "The C compiler identification is GNU 13.3.0", image ubuntu-24.04
20261122.23.1). In that run the report appears in the STAT4 plan test (test 123). KI-71 lists
SV-R02, SV-R21, SV-R03 and SV-R26 from run 46800292841. The run's artefact, with every test's
output, could not be downloaded here: the proxy refuses GitHub's artefact storage host. So the
five occurrences are not attributed test by test.

## 2. What exactly is reported, and why it is not SQLite's undefined behaviour

The line is in `balance_nonroot` (`btree.c`). The [SQLite forum thread 1d7c25d4a2d6f5e2](https://sqlite.org/forum/forumpost/1d7c25d4a2d6f5e2?t=c)
reports the same message against 3.50.1 at line 80239, in:

```c
if( (pageFlags & PTF_LEAF)==0 && nOld!=nNew ){
  MemPage *pOld = (nNew>nOld ? apNew : apOld)[nOld-1];
```

This picks element `nOld-1` of one of two local arrays, `apOld[NB]` or `apNew[NB+2]`. Both arrays
have room for it, so the C is well defined. UBSan's object-size check reports a load from an
address with less than `sizeof(MemPage*)` bytes of object left.

- In the thread, D. Richard Hipp reproduced it with `gcc -O1 -g -fsanitize=undefined`, called it
  "a gcc/ubsan bug", reported it to GCC (bug 120837) and could not reproduce it with clang.
- The [GCC fix f9516f109d89](https://gnu.googlesource.com/gcc/+/f9516f109d89b5183c69d258bf147b0e48fdcf61%5E%21)
  (Jakub Jelinek; committed 11 July 2025, a cherry-pick of `e16820d4f7ab`) is titled "c-family:
  Tweak ptr +- (expr +- cst) FE optimization [PR120837]".
- What the fix says: GCC's C front end rewrote such indexing into pointer arithmetic that can form a
  pointer before the start of the array (`ptr - 1`). The test case "is miscompiled with
  -fsanitize=undefined", and the rewrite put undefined behaviour into GCC's intermediate code even
  without that flag.

**So the undefined behaviour is introduced by GCC, not written in SQLite.** Which GCC release
branches received the fix could not be determined from the commit page. GCC 13.3.0 predates it.

## 3. Is it reachable with our usage?

**Yes, in ordinary writes.** `balance_nonroot` rebalances a non-root B-tree page after an insert,
update or delete makes it overflow or underflow. The reported branch is taken when interior pages
are rebalanced and the number of sibling pages changes. That needs a table or index deep enough to
have interior pages below the root: our scan writes, FTS5 index updates and the 20,000- and
100,000-row test libraries all get there.

**Where it matters for the product:** nowhere we ship. The macOS app is built with Apple Clang
(the CI environment step prints the clang version). The Windows build uses MSVC. The GCC front-end
transformation is GCC's, and the upstream author could not reproduce the report with clang. Only
our Linux CI test builds use GCC. The GCC commit says the rewrite also puts undefined behaviour
into non-sanitized GCC builds' intermediate code, so a GCC-built SQLite could in principle be
miscompiled. We build no shipped binary with GCC.

## 4. Does a later SQLite correct it?

**Yes.** [SQLite trunk check-in 23056532e5](https://sqlite.org/src/info/2025-06-26T18:57Z)
(full hash `23056532e51abcff…748c`, D. Richard Hipp, 2025-06-26 18:57) is titled "Work around an
apparent GCC UBSAN bug. See forum thread 1d7c25d4a2d". It replaces the expression with:

```c
MemPage *pOld;
if( nNew>nOld ){
  pOld = apNew[nOld-1];
}else{
  pOld = apOld[nOld-1];
}
```

- **Not in 3.50.x.** The 3.50.2, 3.50.3 and 3.50.4 patch releases came from the 3.50 branch, and our
  3.50.4 still produces the report. So the workaround was not carried to that branch.
- **In 3.51.0 and later, by inference.** Those releases were made from trunk after the check-in.
  The release notes do not mention it (checked: the 3.51.0 entry has nothing on UBSan, GCC or
  `balance_nonroot`; it is a workaround, not a listed change).
- **Not verified against the source.** The sandbox cannot fetch SQLite's sources or amalgamation.
  The proposal's CI run is the verification: its Linux sanitizer step must list no third-party
  report.
- **Current release.** [SQLite news](https://sqlite.org/news.html) shows 3.54.1 (2026-10-16), a
  patch for a possible heap-buffer overflow on 32-bit builds only.

## 5. The proposal (not merged; the lead decides)

Local branch **`stream-a/ki71-sqlite-3.54.1-proposal`** (`0d9ef94`), one commit on `develop`
`138e046`:

- **`cmake/SvDependencies.cmake`.** URL `https://www.sqlite.org/2026/sqlite-amalgamation-3540100.zip`,
  `URL_HASH SHA3_256=92281c86e2957f9b9305890f9ac04204caa7b677cc868dc326d942689df28e30`. That is the
  SHA3-256 published for this zip on sqlite.org's download page, read on 2 December 2026. A wrong
  hash fails the download; it cannot pass silently. The current pin's SHA-256 was instead recorded
  from the first CI download.
- **The dependency register** row (3.54.1, the published hash, and `sqlite3.c`'s SHA3-256
  `e2b869d3…ee81` from the release notes), and KI-17's wording.

Changes between 3.50.4 and 3.54.1 that touch us (from SQLite's change log):

- **Query-planner changes** in 3.53.0 and 3.54.0. The plan and STAT4 tests and the 100k benchmark
  plans will show any difference.
- `ALTER TABLE` now refuses to add, drop or rename columns named `ROWID`, `_ROWID_` or `OID`.
  Migrations 0001–0008 use none.
- New limits, `SQLITE_LIMIT_SCHEMA` and `SQLITE_LIMIT_TRIGGER_STEPS`.
- Windows XP support removed. D-08 targets current Windows.

**Acceptance of the proposal (independent of Stream A):**

1. The full CI matrix (macOS, Windows, Linux sanitizers, Linux GUI) passes on the proposal commit.
   That needs a pull request into `develop` or a lead push, since `build.yml` does not run for
   other branches.
2. The Linux sanitizer step lists **no** third-party UBSan report, so KI-71 closes on evidence.
3. The CI "Pinned SQLite archive hash" step prints the zip's SHA-256 for the register.
4. A library written by the proposal build opens in the stable beta's SQLite 3.50.4 (downgrade).
   Not yet checked.
5. The STAT4 plan comparison and the E-109 statements are reviewed if any plan changed.

Until then KI-71 stays listed in every Linux sanitizer run. No sanitizer setting was changed and no
narrow exception was prepared. If the lead prefers an exception instead, it would be
`-fno-sanitize=object-size` for `sqlite3.c` alone, justified by GCC PR c/120837. It would go to the
independent reviewer first, as Review 02 requires.
