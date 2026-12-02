# Stream A: SV-R44 and migration 0008

**Branch:** `phase-1/final-closeout`, head `0daa8c4`. It is merged into `develop`, and `phase-1/core-library` (PR #2) is fast-forwarded to it.

**Authorisation:** D-30 (owner, 1 December 2026, 23:52). **Design:** [ADR-0010](../../adr/ADR-0010-sample-path-resolution.md), Proposed.

## What changed (stream-reported; code merged by the lead)

- **One resolver.**
  - `library::SamplePaths` turns a sample id into the path to open, plus an access state and a reason.
  - The access states are: available, library offline, target unavailable, target broken.
  - It reads the database only, so it is safe on the interface thread.
  - It replaces the innermost Finder-alias part of a path with the alias's recorded target. A path is rewritten once, so resolution cannot loop.
- **Callers moved to it:**
  - audition, prefetch and waveform requests;
  - details and Reveal in Finder;
  - drag-and-drop;
  - every Library Health path;
  - `locateSampleFiles` (SV-R38) and `relocateLibrary`.
  - Not moved: `verifyChanges`, whose event paths are always real paths inside the library.
- **Upkeep.**
  - `updateLibraryLinks` runs after each scan's walk.
  - `refreshLibraryLinks` re-resolves each bookmark without user interface or mounting. This follows moves, renames, ejects, reconnects and remounts.
  - The app runs volume refresh, then link refresh, on a worker: at launch, when the mounted-volumes signature changes (polled every 2 s, never during a scan), and before each report.
- **`discovery/3`.**
  - Each alias and link that is followed is recorded with its bookmark.
  - Finder aliases to files are taken only after every folder has been read, and only when the target is outside the library and not already reached.
  - This fixes a second defect: an alias to a file inside the library, or a second alias to one file, used to create a duplicate row.
- **Interface.**
  - A file behind an unavailable or broken target shows as not available, never missing. It gets no waveform request, no load attempt and no drag. Reveal shows the alias.
  - Library Health lists these files under "Offline drives".
  - The report gains `behind_unavailable_links`.

## Migration 0008

`schema/migrations/0008_library_links.sql`:
- one table, `library_links`, and one index;
- no existing row or column changed; no triggers or views.

Tests in `tests/unit/test_upgrade.cpp` (stream-reported; they pass in the CI runs below):
- schemas 2 to 7 all upgrade to 8 with all user data kept;
- 0008 alone changes nothing but its own two objects;
- a failure inside 0008 leaves the library file byte-for-byte unchanged, and the backup restores. Two injection points are tested, and the upgrade from 2 through 8 in one step;
- after a successful upgrade, the backup restores schema 7 exactly;
- a schema 9 library is refused, unchanged, and no backup is written.

New fixture: `library-532f7f9-schema7.sqlite`. It was written by the baseline build, whose schema and `sv_db` are byte-identical to the owner's `862e9c3d77d9`, and includes an alias-reached file carrying user data.

**Stream B's 0009** was applied on top of schema 8: integrity and foreign keys OK (stream-reported).

## Tests

- **Sandbox, at `efaaf74` and `67f5412`** (stream-reported):
  - ctest 142/142;
  - ASan and UBSan 140/140;
  - Linux GUI screenshots 7/7.
- **CI run 46788238474 at `67f5412`, every job green** (lead-checked from the logs):
  - macOS 150/150, Windows 136/136, Linux ASan/UBSan 142/142;
  - screenshot comparisons 7/7 on both platforms, mean difference 0.0;
  - evidence and interaction self-tests pass (55 of 56 auditions played; the one not played was for an existing reason);
  - packaged-app check: "packaged app is commit 67f54120c811, schema 8; upgrades schemas 2, 3, 4, 5, 6 and 7 with a backup, opens schema 8, refuses a newer library without changing it".
- **Merged with the contracts on `develop`:** 164/164 locally (lead-checked).
- **Earlier CI runs:**
  - 46782496413 and 46786009958 failed only on test expectations, corrected in `efaaf74` and `1361221`. No product code changed between them.
  - The exFAT eject and re-attach test passed on the hosted Mac (4.7 s); the APFS remount test passed (8.1 s).
- **Mutation checks** (stream-reported):
  - disabling the path rewrite fails 5 test cases;
  - disabling the file-alias guards fails the loop test.

## Limitations and findings

- **Not verified:**
  - on the owner's Mac (testing guide §20);
  - the real DAW drag gesture and the Reveal click;
  - the 2 s volume polling, which has no automated test;
  - Windows `mountedVolumesSignature`;
  - network volumes;
  - nested aliases beyond the cycle case;
  - TSan on the new code (the macOS TSan job runs the library tests on `develop` from now on);
  - macOS 13 at runtime.
- **KI-69:** the file watcher does not watch alias or link targets.
- **Behaviour the owner may notice:**
  - The owner's schema 7 library gets its alias records only at its next ordinary rescan.
  - Renaming an alias behaves like renaming a folder.
- **Pre-existing UBSan report** at `Readers.cpp:594`: a zero-length `memcpy` from an empty in-memory file. It is recorded, not suppressed, and outside SV-R44.

## Owner check

Testing guide §20: alias to a folder on an external drive; rescan; audition, waveform, drag and Reveal; eject; reconnect without rescanning.
