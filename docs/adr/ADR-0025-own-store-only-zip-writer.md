# ADR-0025 — Own minimal STORE-only ZIP writer instead of a ZIP library

Status: **Proposed** 2026-12-02 (Stream F). Awaiting the owner. Implemented on `phase-6/export` as
`sv::exp::ZipWriter` (`modules/sv_export/src/ZipWriter.cpp`).

## Context
ZIP export is approved (R-19, roadmap Phase 2 and Phase 6). The project's rules are licences first, no
new dependency without a register row, and no GPL or AGPL code. The brief for Stream F said: write a
minimal STORE-only ZIP writer with CRC-32, test it with Python's `zipfile`, and propose a library with
its licence only if compression is needed.

An export ZIP holds PCM audio (WAV, AIFF), which DEFLATE compresses poorly, plus small text files: the
manifest and programs. The writer must also fit the export engine's rules:
- written to a temporary file in a staging folder, then renamed into place;
- an item that fails part-way is rolled back, and the job continues;
- the same job gives the same archive.

## Decision
- **Own writer, about 200 lines.** It writes local file headers, the data, the central directory and the
  end record.
  - **Compression:** method 0 (STORE) only.
  - **CRC-32:** the IEEE 802.3 reflected polynomial, computed while writing.
  - **Headers:** CRC and sizes are patched into the local header after each entry, with no data
    descriptors.
  - **Names:** the UTF-8 name flag (bit 11) is set for non-ASCII names.
  - **Unix attributes:** "made by" Unix, with modes 0644 for files and 0755 for folders.
  - **Timestamps:** one fixed DOS timestamp per job, taken from the job's creation time.
- **Rollback.** An entry that fails is abandoned. The writer seeks back to the entry's start, and the
  file is cut to its final length at the end.
- **No ZIP64 yet.** An export over 4 GiB, an entry over 4 GiB or more than 65,535 entries is refused
  before writing, with the reason.
- **Independent checks.** Archives are verified in the tests by readers that share no code with the
  writer:
  - Python's `zipfile`: entry names and order, CRCs (`testzip`), the STORE method, the UTF-8 flag and
    modes;
  - `hashlib`, against the manifest's SHA-256 values;
  - `prototypes/export/validate_export.py`, which also reads every WAV with Python `wave`, its own RIFF
    reader and ffprobe when installed.

## Consequences
- No new dependency, no licence row, nothing to update for security fixes in a third-party parser:
  the code only writes, it never parses archives.
- Archives are as large as their files, plus about 0.1 MB of headers per 1,000 files (measured in the
  sandbox: 1,010 entries, 175.0 MB archive for 174.8 MB of files). Whether DEFLATE would save anything
  on audio has not been measured, and nothing is claimed about it.
- ZIP64 is a documented extension (APPNOTE 4.5.3). It is the next step if exports over 4 GiB are needed.
  It is not implemented, so such exports are refused with a clear reason, never written wrongly.
- Compatibility with macOS Archive Utility, Windows Explorer and device importers is to verify (owner
  tests). Python's `zipfile` is the only reader used so far.

## Alternatives
- **zlib** (zlib licence), **miniz** (MIT), **libdeflate** (MIT): any of them would add compression and,
  with miniz, ZIP reading. Each would be a new dependency through the registers, for little benefit on
  PCM audio. Kept as the route if compression is wanted; it would then supersede this ADR.
- **minizip / libzip** (zlib licence / BSD-3): full-featured ZIP libraries, larger than the need.
- **The system's `zip` or Archive Utility:** not available on every platform the tests run on, not
  atomic, and harder to roll back per item.
