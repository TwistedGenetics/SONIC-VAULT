# Measurement: export of 1,000 generated originals (Phase 2 exit criterion), sandbox

**What this is.** A first measurement of the export engine against the Phase 2 exit criterion: "export
of 1,000 originals as ZIP and folder with manifest, collision handling and failure injection (missing
source, full disk, cancelled) all reported correctly" (doc 12). It was taken in the development sandbox,
not on the reference Mac. It says nothing about macOS, APFS, external drives or SD cards. It is evidence
for correctness at this scale; the timings only describe this machine at this time.

## Method

- **Program:** `sv_export_bench` (`tests/streams/export/bench_export.cpp`), built from commit `c57ecda`
  plus the benchmark file itself (committed with this record). The benchmark does the following:
  - Generates 1,000 synthetic WAV originals (sine, saw or noise; 0.1–2.0 s; 44.1 or 48 kHz; mono or
    stereo; 16 or 24-bit; seeded, so the same each run), in 10 folders of 100.
  - Plants 50 name collisions (every 20th item takes the previous item's name) and 2 missing sources
    (catalogue rows that point at files which are not there).
  - Plans the export, then exports to a folder and to a ZIP, 3 times each, each time into a fresh
    destination.
  - Verifies the results:
    - job state and item counts;
    - a manifest with 1,000 entries;
    - in the first folder run, every written file equals its source (xxh3-128);
    - in the first ZIP run, Python's `zipfile` finds 1,010 entries and every CRC good (`testzip`);
    - the sources hash the same after all runs as before.
  - Injects a full disk half-way through a folder export, and a cancellation after 500 files.
- **Command:** `tools/dev/locked-build.sh ./build/local/tests/sv_export_bench /tmp/sv-export-bench-run<N> 3`.
  It ran under the shared build lock, so no build ran beside it. Other agents' processes still ran:
  the 1-minute load average was about 1.5 to 1.6 before and after each session.
- **Caching:** the sources had just been written, so they were read from the page cache, not the disk.
  Every output file and folder is `fsync`ed (folder export: one fsync per file).

## Machine

| | |
|---|---|
| CPU | Intel Xeon @ 2.30 GHz, 2 vCPUs (1 thread per core), shared with other agents |
| Memory | 8 GB (7.1 GB available at the start) |
| Disk | `/dev/vda`, ext4, virtual disk |
| OS | Linux 6.18.44 (sandbox VM) |
| Compiler and build | GCC 13.3.0, RelWithDebInfo (`local` preset), no sanitizers |

## Results (two sessions, 2 December 2026)

| | Session 1 | Session 2 |
|---|---|---|
| Sources | 1,000 files, 174.8 MB, generated in 1.3 s | same, generated in 1.5 s |
| Plan (1,000 items, 50 collisions renamed) | median 0.004 s (3 runs) | median 0.004 s |
| Folder export | min 1.32 / median 1.41 / max 1.53 s, 124 MB/s at the median | min 1.15 / median 1.30 / max 1.42 s, 135 MB/s |
| ZIP export (STORE) | min 1.25 / median 1.25 / max 1.31 s, 140 MB/s | min 1.20 / median 1.23 / max 1.23 s, 143 MB/s |
| Full disk injected half-way (folder) | failed with `disk_full` in 0.79 s; destination left empty | 0.78 s; empty |
| Cancelled after 500 files (folder) | cancelled in 0.78 s; destination left empty | 0.75 s; empty |
| Checks | all passed | all passed |

Every run reported its state correctly:
- the job ended as `completed_with_errors`, with 998 items done and 2 failed;
- the two failures were reported as `source_missing`, with the job continuing;
- 50 collisions were renamed with warnings;
- the manifest listed 1,000 items;
- the folder export held 998 audio files plus the manifest;
- the archive held 1,010 entries (pack folder, 10 folders, 998 files, manifest), all read by Python's `zipfile` with every CRC good;
- the sources were unchanged.

## Limits of this measurement

- The run was in a sandbox: a virtual disk, page-cached sources, and a machine shared with other agents.
  The reference Mac, external drives and SD cards (FAT32, exFAT) are not measured. The owner's numbers
  would replace these for any claim.
- Copies only: no rendering is integrated yet (C4), so virtual samples and conversions are not timed.
- There is one fsync per file. On slow removable media that cost will dominate; it is not measured here.
- ZIP is STORE only, so the archive is the size of the files plus about 0.1 MB of headers.
