# Stream F: export

**Branch:** `phase-6/export`, head `307beef`. Pull request into `develop`: see the dashboard (draft until this review).

The stream's documents (on its branch, under `docs/research/export/`):
- `ARCHITECTURE.md`;
- `MEASUREMENT-2026-12-02-phase2-export.md`;
- `verification/MPC-LIVE-3-VERIFICATION.md`.

## Delivered (stream-reported)

- **`sv_export`:**
  - naming with Unicode 15.1 NFC/NFD and case folding;
  - a naming template, the planner, and folder export;
  - its own STORE-only ZIP writer, with failure injection and rollback.
- **Staging folders.**
  - Each export stages in its own marked folder.
  - Start-up cleanup removes a folder only when its marker names a job that is not running.
  - A failed replace puts the previous export back.
- **C6 render cache** (`render-cache/1.0`), in two areas:
  - a cache area with a byte budget, least recently used eviction, and per-owner pins;
  - a kept area that is never evicted, and from which files are removed only from a list the user confirmed.

  Its index is crash-safe (an atomic snapshot plus a journal with CRC-checked lines). It deletes only regular files inside its own folders.
- **Program writers:** SFZ and Decent Sampler. The XPM writer is blocked until the owner sends reference files.
- **Job and item persistence** onto the existing `export_jobs` and `export_items` tables, with no schema change. Tested against a database migrated with `sv_db`.
- **Format preservation (Review 01).**
  - Copies keep their container, rate, bit depth, channels and metadata byte for byte.
  - Only a target that converts renders anything, and only the items that need it.
  - The manifest records `source_format` and `output_format`.
- **Independent validator** `validate_export.py`. It reads every exported file with Python `wave`, `zipfile` and `hashlib`, its own RIFF reader, and ffprobe 6.1.1, which runs as a separate program and is not linked. It compares copies with their sources byte for byte, and its tests plant each failure it must catch.
- **MPC Live 3 verification kit:**
  - the owner procedure;
  - the `sv_export_testpack` generator (46 synthetic edge-case files, as a folder and as a ZIP);
  - a 46-row results template.

## Tests (stream-reported)

- **RelWithDebInfo:** 68 tests (66 C++ and 2 Python), 0 failed, 1 skipped (a read-only-folder test cannot work as root).
- **As an unprivileged user:** 66/66 with no skips.
- **ASan and UBSan:** 68, 0 failed, no reports.
- **TSan:** 65 passed, 1 skipped, no reports. The concurrency tests were repeated 3 times.
- **Python:** 25 OK on 3.13. On 3.12 without jsonschema: OK, with 2 skipped and the reason given.
- **Test pack:** the validator passed both the folder and the ZIP, 46 items each.
- **Mutation check:** eviction ignoring pins fails 2 cache test cases.

## Measurement: sandbox, two sessions, not the reference Mac

The Phase 2 exit export: 1,000 generated originals (174.8 MB, 50 planted name collisions, 2 missing sources).
- **Folder export:** median 1.41 s and 1.30 s.
- **ZIP export:** median 1.25 s and 1.23 s.
- **Failure injection:** a disk filling up halfway cleaned up in about 0.8 s.
- **Cancel:** after 500 files, nothing was left behind.
- **Checks:** 998 items done and 2 reported `source_missing`; all 1,010 ZIP entries read back with good CRCs.

## Device profiles

- **Verified:** none. There were no manufacturer documents, representative files or hardware. Every fact in all 9 profiles is still marked "to verify", and compatibility is "untested".
- **Limitation:** the shared Phase 1 test WAV writer always writes a `smpl` loop with a root note, so the pack has no root-note file without a loop. F's own `smpl` writer is next.

## Owner decisions

1. Run the MPC Live 3 procedure. Return the results file, the reference files (empty, two-pad, velocity-layered and keygroup programs, a project, an MPC-exported WAV) and photos.
2. The order of the next verification kits. Proposed: Polyend Tracker, Dirtywave M8, Push 3, P-6, MC-707/MC-101.
3. Stereo to mono for hardware profiles; ownership of kept renders (D-10).
