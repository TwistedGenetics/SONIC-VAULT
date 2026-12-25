# Integration: export end to end, and the contracts against their real providers (14 December 2026)

Lead's task to Stream F (D-48; INTEGRATION-TESTS.md rows "Export" and "Contracts"). Integration branch
work only: local branch `integration-work/F`, cut from the integration head `bacfcae` (develop plus all six
streams plus migrations 0009 to 0012), for the lead to merge into `integration/2026-12-14`. Not pushed.

## Where the tests are

| What | Path |
|---|---|
| Build (integration branch only; picked up by `tests/CMakeLists.txt`'s glob of `tests/streams/*.cmake`, so no shared file is edited) | `tests/streams/integration-export-contracts.cmake` |
| A real library: sources written, registered and scanned by Phase 1's scanner, in a fresh database or in the released schema 7 fixture migrated by `sv_db` | `tests/integration/export-contracts/IntegrationLibrary.h` |
| Export end to end | `tests/integration/export-contracts/test_export_end_to_end.cpp` |
| C1, C2, C3, C4, C6, C7 against their real providers | `tests/integration/export-contracts/test_contracts_real_providers.cpp` |

Executable `sv_tests_integration_export_contracts`; ctest names start with `integration: `.

## How it was run

Development workspace: Linux x86-64, GCC, RelWithDebInfo libraries build (`svbuild.sh <int-F> libs`), system
SQLite 3.45, run as root. Python 3 with ffprobe 6.1.1 for F's validator. Tests run with
`svtest.sh <int-F> libs -R '^integration: '`. Base `bacfcae`; the tested tree is commit `5e33bdd` on
`integration-work/F` (the tests; this document is the commit after it). CI was not run (the lead's instruction: no push).

| Run | Result |
|---|---|
| First run (tree before the C6 test correction below) | 8 tests: 6 passed, 2 failed (397 and 402, below) |
| Second run, at `5e33bdd` (C6 step corrected, below) | **8 tests: 7 passed, 1 failed** (397, a real defect, left failing) |
| F's own export suite on the integrated build (`-R '^export: '`; build of the first run, export code identical) | 103 tests: 101 passed, 0 failed, 2 skipped (the read-only case as root; the real-volume case without a volume) |

## 1. Export end to end (INTEGRATION-TESTS.md, "Export")

**Test:** "integration, export end to end: B's collections, C's renderer through F's cache, F's exporter and
validator; nothing written in the library". **Passed: 391 assertions**, run once per library origin and
once per case below (six runs).

**What is real and what is test glue.**
- **Real:**
  - Phase 1's scanner (`registerLibrary`, `Scanner`) over four synthetic WAV sources: 44.1 kHz 16-bit
    mono with `smpl`, 48 kHz 24-bit stereo with `acid`, 96 kHz 24-bit stereo, 44.1 kHz float stereo.
  - B's Organiser: a pack project, with collections as sections.
  - B's `DatabaseStore` as C3.
  - C's `RecipeStore` (virtual samples saved in the database) and C's `FileRenderer` as C4, with the
    library roots protected.
  - F's `RenderCache` as C6, F's planner and exporter, and F's validator (`validate_export.py`: RIFF
    walker, Python `wave`, `zipfile`, the manifest's JSON schema, ffprobe, and byte comparison of copies
    with their sources).
  - The C1 `PcmReader`.
- **Test glue:** the catalogue adapter (`sample_files` and `virtual_samples` to `sv::exp::ItemInfo`).
  `Ports.h` expects "the lead's adapter" at integration; it does not exist yet (open item 3).

**Two library origins.**
- **Fresh:** created at schema 12.
- **Migrated:** the released schema 7 fixture `tests/fixtures/legacy/library-532f7f9-schema7.sqlite`.
  It was read as schema 7, then migrated by `sv_db` through 0008 to 0012, and the new sources were
  registered and scanned into it.
- Both are checked to be at the newest schema, with `cache_pins` present.

**Cases** (each on both origins):

| Case | Checked |
|---|---|
| Keep the sources' formats, as a folder | completed, 6 of 6 items; 2 renders (the two virtual samples), 4 copies; manifest methods; validator OK (4 copies byte-identical to their sources, metadata chunks kept, ffprobe agrees). The same pack exported again makes **0 renders** (C6 serves both) |
| Convert to 44.1 kHz 16-bit, as a ZIP | completed, 5 of 5; 4 renders (48 kHz and 96 kHz resampled by C's r8brain path, float reduced to 16-bit, one virtual sample); every item 44.1 kHz 16-bit in the manifest; the conforming original copied; validator OK |
| Destination inside the library | refused with `destination_inside_library` before anything is rendered or written |
| Across streams, before exporting | for every source, the scanner's stored `audio_hash` and `content_hash` equal what the C1 reader computes (the export refuses a source whose PCM is not the catalogue's); C3 serves the pack's sections in user order |
| INV-01 | every file and folder of the library hashed (SHA-256) after the sources were written and again at the end, after scanning, organising, saving virtual samples, rendering, exporting and releasing pins: **identical**, nothing added; 0 pins left in the cache |

**Failing test: a virtual sample of a 48 kHz source in a pack converted to 44.1 kHz.**
- **Defect, Medium** (a pack-export workflow fails; lead's classification to confirm). The test stays
  failing until it is fixed.
- **What happens.** F plans a virtual sample under a converting target as one `render()` at the target
  rate. C's `FileRenderer` renders at the source's rate (repitch keeps it); rate conversion is only in
  `convert()`. The item fails:
  > `unsupported_settings: sample-rate conversion to 44100.000000 Hz is not in renderer 0.3.0 (the render is 48000 Hz)`

  The job ends `completed_with_errors`. Nothing is written in the library.
- **Who is affected.** Any pack in which a virtual sample's source rate differs from the target's.
- **Options (the lead's decision; contract C4 allows the refusal):**
  1. F renders at the source rate, then converts that render with `convert()`. That is two cache
     entries, and the second is keyed on the first render's PCM.
  2. C's `render()` resamples, as `convert()` already does.
  3. A stopgap: F refuses such items at plan time with a plan issue.

## 2. Contracts against their real providers (INTEGRATION-TESTS.md, "Contracts")

The guarantee tests of `tests/contracts/test_contracts.cpp` (mocks) were rewritten against each real
provider, with the same steps and expectations wherever the contract states them.

| Contract | Real provider | Result | Guarantees run |
|---|---|---|---|
| C1 `pcm-access/1.2` | `sv::audio::PcmReader` (A) on a 32-bit float WAV | **passed** (19 assertions) | PCM hash equals the definition computed independently; content hash of the file's bytes; decoder recorded (1.2); exact frames at an offset; 0 frames at the end; `read_range` for start past the end, negative start, negative count. (Also covered by `sv_tests_contracts`' `test_pcm_reader.cpp`.) |
| C2 `embedding/1.2` | `sv::ml::testing::BandEnergyProvider` (D), on a source read by the real C1 reader | **passed** (29) | dimension; L2 norm 1; `inputHash` = PCM hash + "/" + preprocessing, split helpers; model id; decoder from the source (1.2); no region for `embed`; region for `embedRegion`, not part of `inputHash`; `sameInput` and `comparable` as specified; reproducible values; `silent_input`, `invalid_input` (not a hash text), `too_short` |
| C3 `collections/1.1` | `sv::virt::makeDatabaseStore` (B), nodes made with B's Organiser in a scanned library, 4 originals and 3 virtual samples saved by C | **passed** (42) | root children in the person's order (after a move); a group's children; a group has no items (empty, not an error); items in user order (not id order); node info (name, parent, kind, uuid); `not_found`; `count`; pages at 0, 3, 6, at and past the end, limit 0; `invalid_argument` for negative offset or limit; pages of 2 rebuild the list |
| C4 `render/1.2` | `sv::render::FileRenderer` (C) | **passed** (26) | `conversionKeyFor` and `keyFor` equal the render's key; file named `<digest>.wav`; conversion key names the source PCM and `sv-conversion-only/1`; same key, same bytes, and `outputSha256` is the file's; `unsupported_settings` from the key and the render alike; `cancelled` leaves nothing; `output_directory_missing`; `output_in_library` and `output_next_to_source`, with nothing written. The render-key conformance over C's 17 golden renders passed separately (`fb9f153`). |
| C6 `render-cache/1.0` | `sv::exp::RenderCache` (F), filled by C's `FileRenderer` with C's real keys | **passed** (55 assertions, at `5e33bdd`) | entry id and file name are the key's digest; once per key (second request reuses); pins per owner (one release keeps the other's); `not_found` on a second release; `render_mismatch`; `releaseOwner`; a cache request for a kept key reuses it without rendering; over the budget the least recently used unpinned entry is evicted, pinned and kept entries stay; `enforceBudget`; `clearCacheArea` leaves pinned and kept entries; `planKeptCleanup` and `removeKept`; area folders inside a library refused (`inside_library`) |
| C7 `organisation-backup/1.0` | `sv_virtual` backup (B): `makeBackup`, `readBackup`, `writeBackupFile`, `readBackupFile`, `planRestore`, `restore` | **passed** (33) | format, version, integrity member (sha256, 64 lower-case hex); read order: not JSON, wrong format, newer minor and newer major refused as `newer_version` even with a wrong checksum (version before integrity), an edit refused as `damaged`; `not_allowed` for a backup file inside a library; a file over 1 GiB refused as `too_large` before reading (sparse file); restore into another library that holds 2 of the 4 samples: 2 matched by content, 2 kept as pending items (B's migration 0009 is built in), and no audio changed in either library |

**C6: one step of the mock test does not apply to the real provider.**
- The mock test asks for a key that is already in the kept area as a cache entry, expects a second,
  cache-area copy, and counts on that copy for its eviction step.
- The contract says "an existing entry is reused"; F's cache serves the kept entry and renders nothing.
- So the first run failed at `CHECK_FALSE (cache.find (keyOf (b)))` (test 402). That was a test
  adaptation error, not a provider defect.
- The step now checks the reuse (no render), and checks eviction with a new key (`e`): over the budget,
  the least recently used unpinned entry goes, and the pinned and kept entries stay. Everything else is
  unchanged.

**Guarantees not run against a real provider, and why.**
- **C2.**
  - D has no production model yet (D-13). The provider tested is D's deterministic reference provider,
    which D marks "for tests only".
  - Model-specific guarantees cannot run until a model is chosen: comparability across runtimes and
    precisions, and `model_error`.
  - `non_finite_input` was not exercised.
- **C4.**
  - "A 1.1 provider still compiles and refuses keys" belongs to the contract header's defaults, not to a
    provider.
  - Not provoked: `source_changed` (the PCM changing between key and render), `too_large_for_wav` (over
    4 GiB) and `write_failed`.
- **C6.**
  - "Once per key even when requested concurrently", thread safety, and the per-entry delete checks were
    not exercised here with C's renderer. F's own suite tests them with the C4 mock.
- **C7.**
  - The structure check (after integrity) cannot be reached without a valid checksum over a broken
    structure. That needs a canonical-JSON writer independent of B's, which was not written.
  - "Restore never reads audio" is checked only as "no audio changed", since reads are not observable
    here.
  - Only the default restore mode (add as a group) ran; replace was not run.
- **C5 (provenance).** Not in the request. It has no provider class; its existing test already checks
  the real schema.

## 3. Open items for the lead

1. **Defect (Medium):** a virtual sample whose source rate differs from a converting target's rate
   cannot be exported (section 1). The fix is the lead's decision between F's two-step render and C's
   `render()` resampling. Test 397 stays failing until then.
2. **`cache_pins` is not written by any code (Stream F, open).**
   - Migration 12 creates the table, and ADR-0028 says export renders are held by pins.
   - F's C6 implementation keeps its entries and pins in its own index (`render-cache-index/2`, a
     snapshot plus a journal). Its header says the index "at integration maps onto cache_entries and
     cache_pins (migration 12)".
   - That mapping is not implemented. No code in `modules/` or `app/` writes either table; this was read
     in the code, and these tests do not assert it.
   - It is Stream F's next integration step. How the database and the index stay consistent (for
     example, which one wins at start-up) needs the lead's agreement, as schema owner.
3. **The catalogue adapter (`sv::exp::ItemCatalogue` over `sample_files` and `virtual_samples`)** exists
   only as test glue in `test_export_end_to_end.cpp`.
   - It is needed by the app's export.
   - Phase 1 measurements for pack QA (`ItemInfo.measured`) are not mapped.
4. **Not covered here:**
   - macOS and Windows (these tests have not run in CI);
   - ASan, UBSan and TSan builds of these tests;
   - the GUI;
   - device compatibility (no device is verified);
   - pack QA and previews on the real catalogue.

