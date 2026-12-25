# Stream B — Library organisation

**Branch:** `phase-2/library-organisation` (from `develop`; PR into `develop`). **Owns:** `modules/sv_virtual/`, new `Smart*` files in `sv_search`, `design/organisation/`, `resources/icons/builtin/`, `schema/proposed/B-*`, `tests/streams/organisation*`, this file.

## Scope (the owner's list)
Custom groups and subgroups; nested virtual folders; user-imported PNG icons; original built-in genre icons; instrument and sample-category icons; custom group and folder colours; drag-and-drop organisation; collections; smart folders; saved searches; reordering; collapsible sidebar groups; non-destructive organisation; backup and restoration of organisation metadata.

## Order of work
1. **GUI mockups for owner approval** before substantial visual implementation, in the approved Concept 2 Modular Dark design (sidebar groups and subgroups, nested folders, icons, colours, drag-and-drop feedback, smart folder and saved search editors). Rendered as images under `design/organisation/`.
2. **Headless model** in `sv_virtual` on schema 1's `collection_nodes`, `collection_items`, `saved_queries` and schema 2's groups and icons: create, rename, move, reorder, nest, colour, icon, collapse; collections; smart folders and saved searches as stored query definitions evaluated by `sv_search`; every operation undoable; nothing touches audio files.
3. **Organisation backup and restore** (contract C7): versioned JSON, integrity checked, items matched by content hash and library-relative path, unresolved items reported, never dropped.
4. **PNG icon import checks**: PNG only, size and dimension limits, decoded safely, stored as app data (never inside a library).
5. **Built-in icons**: original artwork only (no third-party icon sets without a licence row).
6. Proposed schema under `schema/proposed/B-*.sql` with its tests; the lead assigns the number (allocated: 9).

## Acceptance criteria (draft, for review)
- Mockups approved by the owner before GUI implementation.
- Unit tests for every operation, including undo, ordering stability, nesting depth limits and cycles refused.
- INV-01: hashes of all fixture audio unchanged through every organisation operation.
- Backup → restore round trip reproduces the tree exactly; damaged or newer-version backups refused with a reason.
- Smart folders return the same results as the equivalent search.
- Contract C3 implemented and documented.

## Integration dependencies
Phase 1 catalogue and search (available). Provides C3 (to F and the GUI) and C7 (to the lead's snapshots).

## Status

**1 December 2026, first increment (checkpoint).** Branch `phase-2/library-organisation`, based on `develop` at `b4693c3`. Nothing here is integrated, approved or in a beta.

### Done in this increment
- **Mockups for owner approval** (item 1): nine 1600 × 1000 screens in `design/organisation/png/`, sources and renderer in `design/organisation/`, described in its [README](../../design/organisation/README.md) with the proposals that go beyond the approved design. 29 new built-in icons in `design/icons/` (new files only; no existing icon changed). No GUI code in `app/` was written or changed.
- **Headless model** (item 2): `modules/sv_virtual` — `Organiser` (groups and subgroups, nested folders, collections, smart folders, saved searches, song and pack project shells; create, rename, describe, colour, icon, collapse, move/nest/reorder, duplicate, delete; items added, reordered, moved, copied, renamed, removed), kind rules, cycle refusal, depth limit (16), fractional sort keys with rebalancing; every operation one transaction and one undo step (`ChangeSet`, before/after row images, JSON for the F-06 journal); undo/redo refuse with a conflict, changing nothing, when rows changed since. Smart folders and saved searches are stored as versioned `SmartQuery` definitions (new files `modules/sv_search/*/SmartQuery.*`) compiled into the search bar's own `search::Query`.
- **Contract C3** (`collections/1.0`): `modules/sv_virtual/include/sv/virtual/CollectionStore.h`, database implementation `makeDatabaseStore`.
- **Contract C7** (`organisation-backup/1.0`, item 3): `Backup.h` — versioned JSON with SHA-256 integrity over canonical JSON; reading refuses non-backups, newer versions (checked first), damaged or edited files and malformed structure, each with a reason; restore planning matches items by content hash, then library and path, then one other library, without changing anything; restore (replace, or add as a new group) is one undo step, optionally after a safety backup of the current organisation; unmatched items are kept as pending items and matched later (`resolvePending`), or — without the proposed migration — the restore is refused unless the person accepts the list. Backups are never written inside a library.
- **PNG icon checks** (item 4): `Png.h` — a bounded decoder written from the PNG, zlib and deflate specifications (no third-party code); `Icons.h` — import into app data as `<icons>/<sha256>.png`, never inside a library.
- **Proposed schema** (item 6): `schema/proposed/B-organisation.sql` (allocated number 9): the `collection` node kind (table rebuild as in 0002), trigger guards for the kind rules, `saved_queries.sort_key`, `collection_pending_items`. The module detects it at run time and works on schema 7 without it (collections, saved-search order and pending items are then refused with a reason).

### Tests (Linux, this sandbox)
`sv_tests_organisation` (29 test cases): sort keys; every Organiser operation with undo/redo reproducing the tables exactly, on schema 7 and on schema 7 + the proposal; kind rules; cycles and the depth limit (refusals change nothing); 200 random moves against a model list with every undo step checked; equal Phase 1 keys rebalanced; conflict refusal; change-set JSON round trip; C3 including smart folders equal to the equivalent search on 3,000 synthetic rows; PNG fixtures from an independent encoder (Python zlib) with pixel hashes, refusals, truncation and 3,000 mutations; icon import; backup round trip in place and into another database (embedded icons, pending items matched later); refusals of damaged, edited, newer-version and malformed backups; add-as-group; never writing into a library; the proposed schema on fresh and populated schema-7 databases; INV-01 on a scanned library of generated WAV files. All 29 passed in a RelWithDebInfo build (GCC 13.3, x86_64 Linux) and again with AddressSanitizer and UBSan (`-DSV_SANITIZE=ON`); Phase 1's `[search]` tests (8 cases) still pass with the new `SmartQuery.cpp` in `sv_search`. Not run: macOS, Windows, ThreadSanitizer, the full Phase 1 suite. Commands are in the stream report.

### Known limitations (not done, or done differently from the brief)
- No GUI implementation (by design: mockups first). The Phase 1 sidebar still toggles collapse with its own SQL, outside the undo history.
- The undo history is per `Organiser` instance and session; it is not yet written to `command_journal` (F-06). The change sets are ready to serialise.
- Deleting a folder does not move now-unreferenced virtual samples to Recently deleted (doc 10); that needs Stream C's virtual-sample code.
- Smart folders support "all of these rules" only (the Phase 1 search query is AND-only).
- Interlaced PNGs are refused; colour profiles and gamma in PNGs are ignored (the app draws icons with JUCE).
- Performance of restore and undo on very large organisations is not measured; no performance claim is made.
- Item duplicates within one node are refused in code only (no unique index, so existing data cannot make the migration fail).
- `SmartQuery.cpp` is compiled into `sv_search` from `modules/sv_virtual/module.cmake` (`target_sources`), so the lead-owned `modules/CMakeLists.txt` did not change; the lead may move that line at integration.

### Proposed decisions (ADR drafts for the lead to file and number)
1. **Undo by row images.** Each organisation operation records the before and after image of every row it touches; undo/redo write them back after checking that the rows are exactly as recorded and that nothing outside the change set depends on rows it deletes. Chosen over per-command inverse functions: one mechanism covers every operation (including restore), it is serialisable for F-06, and it refuses rather than corrupts when rows changed elsewhere.
2. **Backup format and matching policy (C7).** Strict JSON (unknown members refused), integrity = SHA-256 of canonical JSON, version checked before integrity; items matched by content hash first, then same library and path, then the same path in exactly one other library; ambiguous matches are not guessed; unmatched items are kept as pending, never dropped.
3. **PNG decoder written in-house.** The headless libraries have no registered PNG or zlib decoder (stb is registered for stb_vorbis only; JUCE, which bundles PNG decoding, is limited to `app/`), and a new dependency needs the registers first. The decoder is small, bounded and fully checked. Revisit if the headless code needs more than icon validation.
4. **`collection` is its own node kind**: an ordered list of samples with no child nodes (a crate), as in C3. Folders nest; collections do not.
5. **Sort keys**: base-62 fractional keys, rebalanced when a key passes 24 digits or when neighbours leave no gap (Phase 1 data with equal keys).

### Second increment (2 December 2026, headless only)
- **Undo across sessions (F-06).** Every organisation step is written to schema 1's `command_journal` in the same transaction as the change: `command = 'organisation.change'`, `payload_json` = the change set (before and after images, label), `inverse_json` = a note that the inverse is the payload with its images exchanged, `session_uuid` = the Organiser's session. Undo marks `undone = 1`, redo clears it, a new step deletes the redo rows, and only the newest 200 organisation steps are kept. Other commands in the journal are never read or changed. Conflict rules are unchanged; a step that can no longer be undone can be dropped (`discardLastUndo`). No schema change was needed.
- **Collapse state** has one entry point: `Organiser::setCollapsed`, `setCollapsedRecursive`, `setFolderCollapsed` (library folders) and `setLibraryCollapsed` (a library's row). Undoable by default; `setCollapseUndoable (false)` makes them plain writes while the owner decides. Change sets may change a library folder's `collapsed` column and nothing else.
- **Portable collections (`.svcollection`, doc 10 §5).** `Collection.h`: export one node and everything in it; a strict stored-only ZIP (`Zip.h`, written from PKWARE's APPNOTE) holding `manifest.json` (version, SHA-256 and size of each entry, its own checksum), `collection.json` and icon PNGs. Reading refuses non-archives, compressed/encrypted/ZIP64 entries, unsafe or duplicate names, newer versions (before the checksum), edited or missing entries and malformed content, each with a reason. Import adds a copy with new identities under a chosen parent as one undo step; sources match by content hash, audio hash, library and path, then a unique name and size (never guessed when ambiguous); the rest is pending or refused unless accepted, as for C7. Virtual samples travel with their recipes but match by UUID only (creating them is Stream C's); ratings, favourites and notes travel but are reported, not applied. Metadata only: no audio, and never written inside a library.
- **Proposal tests** run on every built-in base schema from 7, so they cover 8 automatically once 0008 is on `develop`. The proposal does not reference anything 0008 adds.

#### Measurements (sandbox, not the reference Mac)
`sv_bench_organisation --rows 10000,100000 --runs 30 --commit 57b00eb`, RelWithDebInfo, GCC 13.3.0, SQLite 3.45.1, database file in `/tmp` with WAL; Intel Xeon @ 2.30 GHz, 2 hardware threads, 8 GB, shared with seven other agents (load average 1.7–2.2 during the run). One run per line for the large operations. Milliseconds.

| Operation | 10k rows p50 / p95 | 100k rows p50 / p95 / max |
|---|---|---|
| create, rename, colour, collapse, reorder, move a folder of 50 items, add 1 item | 0.20–0.33 / 0.24–0.46 | 0.21–0.34 / 0.28–2.47 / up to 21.3 |
| add 100 items | 2.35 / 2.43 | 2.46 / 8.70 / 16.4 |
| move 10 items; delete a folder of 50 items | 0.61, 0.71 / 0.67, 0.76 | 0.67, 0.80 / 4.70, 4.48 |
| undo of deleting a folder of 50 items | 2.13 / 2.63 | 6.11 / 12.0 / 12.4 |
| children() of a 10-child node; C3 items() of a 50-item folder | 0.04; 0.08 | 0.05; 0.09 |
| smart folder via C3, 3 to 7,172 results (six standard queries) | 1.6–5.4 | 12–87 (p95 up to 169) |
| smart folder via C3, all rows ("browse all") | 44 (10,000 results) | 556 / 785 / 917 (100,000 results) |
| organisation with rows/2 items: makeBackup; text; readBackup | 35; 10 (2.5 MB); 42 | 361; 113 (25.4 MB); 527 |
| planRestore; restore (replace); undo; redo | 83; 153; 307; 316 | 931; 1,647; 3,737; 4,362 |
| journal entry written for that restore | 2.3 MB | 23.3 MB |
| portable collection of one project (10 folders, 500 items): export; read; plan; import | 17; 6; 9; 10 | 20; 6; 10; 11 |

What these say, and do not say: single organisation edits stay under a millisecond at the median at both sizes; the p95 and max at 100k (2–21 ms) are outliers on a shared machine and are not explained further here. Whole-organisation operations at 100k take seconds and must run off the message thread (SV-R26). Nothing was measured on macOS or on the reference Mac, and no threshold is proposed from these numbers.

#### Findings
1. **C3 returns all of a smart folder's results.** Evaluating "browse all" through `CollectionStore::items` at 100k rows took 556 ms (p50) and returns 100,000 ids. Proposed for C3 1.1 (the lead owns the contract now): `count (NodeId)` and a paged `items (NodeId, offset, limit)`; the GUI should page smart folders through the search engine as it already does for searches.
2. **Large journal entries.** One restore of 50,000 items writes a 23 MB journal row; the 200-step limit counts steps, not bytes. Proposed: also cap the journal's organisation bytes (for example 64 MB, oldest steps first), or record whole-organisation restores without an undo step and rely on the safety backup. Owner/lead decision.
3. **Phase 1 `Search.cpp` builds SQL text from strings** (`q.statuses`, line 154; `q.contentTypes`, line 196): each value is put between quotes without escaping. Every value comes from internal code today (the search parser's fixed list, the interface's fixed list, and `SmartQuery`, which whitelists content types), so the severity is low, but a future caller passing user or file data would inject SQL. **Proposal for Stream A** (not changed here):
   - Bind every string value. Build the lists as placeholders numbered from `?10` upwards (`?1` is the FTS text, `?2` the folder, `?9` the sample in `indexOf`) and return them with the SQL:
     ```cpp
     struct Sql { std::string text; std::vector<std::string> params; };   // params bound to ?10, ?11, ...
     Sql Engine::sqlWithParams (const Query& q, bool countOnly) const;   // sql() returns sqlWithParams().text for tests and EXPLAIN
     // in sqlWithParams: auto bindText = [&] (const std::string& v) { s.params.push_back (v); return "?" + std::to_string (9 + s.params.size()); };
     //   w = "s.status IN (" + join (q.statuses, bindText) + ")";   and the same for content types
     // bindCommon (st, q, params): for (std::size_t i = 0; i < params.size(); ++i) st.bind ((int) (10 + i), params[i]);
     ```
     `estimate()` keys its cache by SQL text and only estimates integer filters, so it is unaffected.
   - Defence in depth: `Query::validate()` refusing statuses and content types outside the schema's CHECK lists, called by `run`, `count` and `indexOf`.
   - Regression test: a content type `x') OR 1=1 --` returns zero rows, raises no SQL error and leaves `sample_files` unchanged; the existing `[search]` tests pass unchanged.
4. Collapse writes are now available through the Organiser; `AppModel::toggleCollapsed` should call `setCollapsed` / `setFolderCollapsed` / `setLibraryCollapsed` when the GUI work starts (plan below), so collapse has one writer.

#### ADR drafts added in this increment (for the lead to file and number)
6. **The undo journal for organisation steps** is schema 1's `command_journal` as is: one row per step holding the complete change set, written in the step's own transaction; undo/redo flip `undone`; 200 steps kept. Chosen over a new table so F-06 has one app-wide journal; other command kinds are untouched.
7. **A stored-only ZIP written in-house for `.svcollection`.** No ZIP library is registered (minizip-ng is only proposed, for Stream F's ZIP64 export). Stored entries keep the reader small and bounded (no decompression, sizes bounded by the file), and any ZIP tool can open the archive. If Stream F adopts a registered ZIP library, the reader can move to it; the format does not change.

#### GUI implementation plan
Drafted in [design/organisation/GUI-IMPLEMENTATION-PLAN.md](../../design/organisation/GUI-IMPLEMENTATION-PLAN.md), ready for when the owner approves the mockups.

### Third increment (2 December 2026, headless; answers Independent Review 01)
- **C3 1.1 (accepted by the lead).** `CollectionStore::count (NodeId)` and `items (NodeId, offset, limit)`, with default implementations so 1.0 mocks still compile; `collectionsContractVersion = "collections/1.1"`.
  - The database store counts folders with SQL and smart folders with the search engine's `count`. It pages both in the order of `items (NodeId)`, so smart folders page through the search engine.
  - Tested: counts and pages of size 1, 7 and 200 equal the full lists; negative paging is refused.
  - **For the lead's `sv_contracts` header:** add the two virtual functions with the same defaults and signatures (`Result<std::int64_t> count (NodeId) const`, `Result<std::vector<ItemRef>> items (NodeId, std::int64_t offset, std::int64_t limit) const`, refusing negative values), and bump the version to `collections/1.1`.
- **D-09 in the organisation.**
  - Move keeps a virtual sample's identity.
  - Copy (`moveItems` with copy, `duplicate`) makes an **independent** virtual sample by default, through `VirtualSampleCopier`, a narrow interface for Stream C's recipe store. Stream B contains no recipe logic. Without the copier the copy is refused with a reason, and `VirtualCopy::linked` still makes a linked reference.
  - `ItemInfo::links` counts references (more than 1 means linked; this drives the badge). Inside one duplicated folder, shared references stay shared.
  - The Organiser checks that the copier created a new row and left the original unchanged, and records the new row in the undo step. Undo refuses if Stream C has since attached history, labels, tags, exports or plays to it. Change sets may contain a `virtual_samples` row only as one the step created.
  - Restore and import plans count the virtual samples they would turn into linked references.
  - Tests: originals, recipes and Stream C's side tables stay byte-identical throughout.
  - **Finding:** doc 10 says "Duplicate collection: virtual samples referenced, not cloned", while D-09 (approved later) makes copies independent by default. Stream B follows D-09 and asks the owner to confirm (approval package, question 11).
- **toggleCollapsed inconsistency:** fixed on the headless side.
  - `Organiser::toggleCollapsed` and `UndoSession` (one Edit > Undo over Phase 1's metadata stack and the organisation journal, limited to the session, so the self-test loops never undo earlier sessions' organisation history).
  - The exact `app/` patch for Stream A and the lead is in [design/organisation/proposals/toggle-collapsed.md](../../design/organisation/proposals/toggle-collapsed.md), with its tests (`[proposal]`) and how it was checked (`git apply --check`, `g++ -fsyntax-only` of every affected `app/` source). It was not linked or run.
- **PNG decoder evaluation:** [B-png-decoder-evaluation.md](B-png-decoder-evaluation.md) covers the candidates, the evidence and the recommendation. No dependency was added.
  - Evidence added: `sv_fuzz_organisation` (differential and mutation campaign) and `make_png_corpus.py`.
  - **Finding:** JUCE 8.0.15 bundles libpng 1.6.37 (2019) for Linux and Windows builds, predating the 2025–2026 libpng fixes. On macOS, JUCE decodes PNGs with ImageIO, whose fixes come with macOS updates.
- **Mockup approval package:** [B-mockup-approval-package.md](B-mockup-approval-package.md).
- **Tests (sandbox, x86_64 Linux, GCC 13.3):**
  - `ctest -R organisation`: **47/47** passed in RelWithDebInfo. `sv_tests_organisation` also passed under ASan and UBSan (35,296 assertions, no sanitizer report).
  - Robustness evidence (ASan and UBSan, numbers in the evaluation §4):
    - differential: 1,500 of 1,500 random valid PNGs decoded identically to the oracle, and Pillow agreed on 813 of 813 comparable files;
    - mutation campaign: 2,000,000 iterations, no sanitizer report, 0 invariant failures.
  - Not run: macOS, Windows, ThreadSanitizer, the app (the `app/` patch was syntax-checked only), and coverage-guided fuzzing (no libFuzzer runtime in the sandbox).

### Fourth increment (2 December 2026, headless; adopts the shared contracts)
- **Develop merged.** `develop` at `75ed5a8` was merged into this branch as `1447d39`, with no conflicts. It brings `sv::Result`, `sv_contracts` (C3 1.1, which includes this stream's `count` and paged `items`) and migration 0008 (`library_links`, SV-R44; schema 8). After the merge, before any change, 47/47 organisation tests passed at schema 8.
- **Shared result type** (`922be34`).
  - `sv::virt::Result` and `sv::virt::Error` are now aliases of `sv::Result` and `sv::Error`. Misuse (reading the value of an error, or the error of a value) now aborts instead of throwing `std::logic_error`. No test relied on the exception.
  - Error codes are lower_snake_case strings, as `sv::virt::errc` constants: `not_found`, `invalid_argument`, `not_allowed`, `cycle`, `depth_limit`, `conflict`, `nothing_to_undo`, `schema_unsupported`, `io`, `damaged`, `newer_version`, `unsupported`, `too_large`, `too_small`, `not_png`, `unresolved`, `database`.
  - The earlier kebab-case names (for example `not-found`) and `errorCodeName` are gone. Nothing outside `sv_virtual` and its tests used them.
- **Contracts from `sv_contracts`** (`98251c4`).
  - C3 types (`NodeKind`, `NodeId`, `ItemRef`, `IconRef`, `NodeInfo`, `CollectionStore`, `collectionsContractVersion`) are using-declarations of `sv::contracts`, so this stream keeps no copy of the C3 1.1 defaults. `toString (NodeKind)`, `nodeKindFromString` and `makeDatabaseStore` stay in `sv_virtual`.
  - The database store overrides both `items` overloads and declares `using CollectionStore::items;`.
  - The C7 constants come from `OrganisationBackup.h`: `organisationBackupContractVersion`, the format and version text, the integrity member and algorithm, `maxBackupBytes` and `canReadBackupVersion`. The unused local name `backupContractVersion` was dropped.
  - `sv_virtual` links `sv_contracts`. The backup and collection file formats did not change.
- **Windows CI fix** (`c2724c0`). CI run 46793416768 failed to build `bench_organisation.cpp` with MSVC (`__VERSION__` undeclared). The benchmark now names its compiler portably:
  - MSVC: `_MSC_FULL_VER` under `_MSC_VER`;
  - clang: `__clang_version__`;
  - GCC: `__VERSION__`.
  - Checked here with GCC only (prints `GCC 13.3.0`). The MSVC branch is first compiled by the next Windows CI run.
- **toggleCollapsed proposal** (`5213125`). Regenerated against the merged `app/` files, using `sv::Result<void>` and `virt::errc::notFound`. `git apply --check` passes, and the affected `app/gui` sources pass `g++ -fsyntax-only` with the same warnings as before. It is still a proposal: not applied to `app/`, linked or run.
- **Migration 9** (`764bd38`). `schema/proposed/B-organisation.sql` is now described as migration 9 on top of schema 8. The SQL body is unchanged, because it touches nothing 0008 created and 0008 adds no trigger or view.
  - New tests apply it exactly as the runner applies a numbered migration: foreign keys off, one transaction, `foreign_key_check`, and a `schema_migrations` row 9 named `0009_organisation` with the script's SHA-256. Three paths are covered:
    - **7→9:** a populated schema-7 database, taken to 8 by the real runner, then to 9;
    - **8→9:** a populated schema-8 database;
    - **released library:** a copy of `tests/fixtures/legacy/library-532f7f9-schema7.sqlite`, taken from 7 to 8 by `openLibraryDatabase`, then to 9.
  - Each path checks:
    - schema version 9 and migrations 1–9 recorded;
    - `PRAGMA integrity_check` and `foreign_key_check` clean;
    - `collection_nodes`, `collection_items`, `icons`, `pack_projects`, `virtual_samples` and `library_links` identical row for row;
    - saved searches ordered by name;
    - the Organiser working on the result (a `collection` node is created);
    - a build without migration 9 refusing the database ("newer than this build (8)").
  - On the released library, the song project keeps its `F minor` key, both originals and the virtual sample are kept, and the virtual sample still has exactly one reference. The fixture's hash is unchanged.
  - The older cases (the script on fresh and populated databases at every built-in base schema from 7) still run.
  - **For the lead's migration register:** row 9 can now read "rebased onto 8; tested 7→9, 8→9 and on library-532f7f9-schema7". It currently says "applies on schema 7 today, to be rebased onto 8". That file is the lead's and was not changed here.
- **Ownership.** `resources/icons/builtin/` is now Stream B's in the module ownership register (lead, 2 December 2026), for the built-in collection icons only. The existing `resources/icon/` app icon stays Stream A's. The folder does not exist yet and nothing was put in it in this increment. The 29 new icons are in `design/icons/`, which `app/CMakeLists.txt` already embeds (GUI plan). Whether they also go under `resources/icons/builtin/` is decided at GUI integration, after the owner approves the mockups.
- **Tests (sandbox, x86_64 Linux, GCC 13.3; builds and tests through `tools/dev/locked-build.sh`, except one quick `clang++ -fsyntax-only` of the benchmark and fuzz harness sources, which ran outside the lock):**
  - `ctest --test-dir build/local -R "organisation|contracts"`: **50/50** passed in RelWithDebInfo (49 organisation test cases, two of them new for migration 9, and the contracts test).
  - ASan and UBSan (`build/asan`, `-DSV_SANITIZE=ON`): the same 50/50 passed. Run directly, `sv_tests_organisation` passed 35,410 assertions in 49 test cases and `sv_tests_contracts` 90,014 assertions in 23 test cases, with no sanitizer report in the output.
  - The whole local suite (`ctest --test-dir build/local -j2`, 214 tests, Phase 1 included): 213 passed; `dsp_validation_report` was *Not Run* because its executable had not been built here. After building `sv_dsp_report` it passed alone, so all 214 have passed, in two runs.
  - Harnesses rebuilt at `764bd38`: `sv_fuzz_organisation mutate … 20000 11` (non-sanitized build) reported 0 invariant failures, with refusal codes in the new spelling. `sv_bench_organisation --rows 1000 --runs 3` printed `compiler GCC 13.3.0`. No new measurements are recorded from that smoke run.
  - Not run: macOS, Windows (the MSVC fix is compiled first by CI), ThreadSanitizer, the app (the `app/` patch was syntax-checked only), and the 2,000,000-iteration fuzz campaign (the decoder changed only in how it spells error codes; not repeated).

#### Windows CI follow-up (run 46804164705 at `e107de0`)
Every job passed except Windows. There, seven organisation tests failed: the PNG fixture test (`grey8-huffman-avg.png`), the refusals test (`rgba8-dynamic-allfilters.png`), the icon import test (`damaged` where `not_allowed` was expected) and four C7 backup tests that import an icon.
- **What was ruled out.**
  - **Text-mode reads.** Every file read and write in the decoder, icon import, backup, collection and test support uses `std::ios::binary`. The only text-mode read is the benchmark's `/proc` line reader, which is Linux-only.
  - **Line-ending conversion on checkout.** `git ls-files --eol` shows every PNG fixture as `-text`: each holds NUL bytes, so git treats it as binary and `core.autocrlf` leaves it alone. No tracked file of a binary type (png, sqlite, ttf, otf, m4a, ogg, mp3, flac, caf, aiff) is detected as text. On Windows the fixture sizes matched (the size REQUIRE passed). Any line-ending conversion changes the 8-byte PNG signature, so such a file is refused as `not_png` at the signature. Windows reported `damaged`.
- **What the log shows.** The tests that passed on Windows use fixtures whose image data is a fixed-Huffman deflate block (`grey1-dynamic`, `palette4-dynamic`, `rgba8-fixed-paeth`; the first is fixed despite its name). Both fixtures that failed use dynamic-Huffman blocks. Read from the job log.
- **What was not reproduced here.** These decode correctly here with ASan and UBSan, with libstdc++ debug containers (`_GLIBCXX_DEBUG`) and UBSan without recovery, and under valgrind memcheck at `-O2` (no errors). No MSVC is available here.
  - The cause of the dynamic-block refusals on MSVC is therefore **not yet known**. The decoder was not changed on speculation.
- **Done.**
  - Failing REQUIREs on a Result now print its code and message (`ORG_REQUIRE_OK`, `orgtest::why`), and each PNG fixture failure names its first deflate block type. The next Windows run will give the exact refusal message, which identifies the check that fails.
  - A real ordering fault was fixed. Icon import decoded the file before checking the destination, so a library destination was reported as `not_allowed` only for files that decode. The destination is now checked first. The regression test fails 6 checks with the old code on Linux and passes with the fix.
  - Two checks were added for the next run: a SHA-256 check of every PNG fixture against a table in the test source, and a test that LF→CRLF and CRLF→LF conversions are refused at the signature as `not_png`.
- **Proposed for the lead (shared `.gitattributes`, not edited).** These lines make explicit what git already infers for today's files. They protect a future binary fixture that happens to contain no NUL byte:
  ```
  # Binary files: never convert line endings on checkout (git infers this today from NUL bytes).
  *.png    binary
  *.sqlite binary
  *.wav    binary
  *.aif    binary
  *.aiff   binary
  *.caf    binary
  *.flac   binary
  *.m4a    binary
  *.mp3    binary
  *.ogg    binary
  *.ttf    binary
  *.otf    binary
  *.svcollection binary
  ```
- **Tests after these changes (sandbox, GCC 13.3, through `tools/dev/locked-build.sh`):**
  - `ctest --test-dir build/local -R "organisation|contracts"`: **53/53** (52 organisation cases, 3 of them new, and the contracts test).
  - ASan and UBSan, `build/asan/tests/sv_tests_organisation`: 35,472 assertions in 52 test cases, no sanitizer report.
  - The two intermediate versions of `test_png.cpp` (commits `975318a`, `7b3b45e`) were syntax-checked with the real compile command, not built or run.
  - Not run: Windows (the next CI run is the test), macOS.

#### Windows PNG follow-up 2 (run 46814131472 at `daa6065`)
- **What Windows reported.** With the new diagnostics, both dynamic-Huffman fixtures were refused as "a stored block's length is damaged", with first deflate block type 2.
  - The fixture SHA-256 test and the destination-first icon test passed there.
  - Both line-ending conversions were refused at the signature there, as on Linux.
- **What that means.** Each fixture is one final block, traced with an independent Python inflater. A second block header is read only if BFINAL was misread as 0, and that would break the fixed-Huffman fixtures too; they pass on Windows. So the MSVC build took the stored branch for the first header (BFINAL 1, BTYPE 2).
- **Audit of the inflater** (header, HLIT/HDIST/HCLEN, code-length repeats 16/17/18, length and distance extra bits, refill).
  - No statement makes two unsequenced input reads. The only statement with several, `get (5, hlit) || get (5, hdist) || get (4, hclen)`, is sequenced left to right by the built-in `||`.
  - No shift is out of range: at most 12 in the refill, 13 in the mask, 7 in the alignment.
  - **No order-of-evaluation expression was found.**
- **Fault models** (`tests/streams/organisation/png_fault_models.py`, applied to the decoder at `daa6065` on Linux).
  - Only "block type taken from header bit 1 only" reproduces Windows exactly: dynamic blocks are refused as "a stored block's length is damaged", while fixed and stored blocks decode.
  - Reversing the HLIT/HDIST/HCLEN reads (the coordinator's order model) gives "a compressed block's code table is damaged".
  - BFINAL read as 0 breaks the fixed fixtures too.
  - One extra bit after a dynamic block gives "checksum is missing".
- **Rewrite** (`fc4895f`).
  - BFINAL and BTYPE are read separately and dispatched by a `switch`, so no 3-bit value is masked or shifted.
  - HLIT, HDIST and HCLEN are read in three statements, and the repeat loop writes one length per statement.
  - Stored and dynamic blocks are their own functions. Messages are unchanged.
  - Old and new decoders give identical results on 54,115 inputs (code, message, size, pixel hash), and the seed-11 mutation tallies are unchanged.
  - **Whether this cures MSVC is not known until the Windows run.** The cause was not identified, and this is the change the matching fault model points at.
- **New test** (`4211fde`). A zlib stream from Python's zlib (`fixtures/make_zlib_multiblock.py`), kept as hex in the test, holds headers (BFINAL, BTYPE) = (0,2) (0,0) (0,1) (0,0) (1,0) and must inflate to the recorded 1,696 bytes. It detects fault models F1, F2 and F3.
- **Next candidates if Windows still fails** (the multi-block test's message will localise it):
  1. `Bits::get` itself under MSVC optimisation: the mask `(1u << k) - 1u`, or the refill, at a particular inlined call site.
  2. An optimiser fault in general. A diagnostic Windows job building `sv_virtual` with `/Od` would separate a compiler fault from a source fault (the lead's CI).
  3. The function-local statics holding the fixed codes (already moved into functions).
- **Tests (sandbox, GCC 13.3, through `tools/dev/locked-build.sh`):**
  - `ctest --test-dir build/local -R "organisation|contracts"`: **54/54**.
  - ASan and UBSan, `build/asan/tests/sv_tests_organisation`: 35,478 assertions in 53 test cases, no sanitizer report.
  - `build/asan/tests/sv_fuzz_organisation mutate tests/streams/organisation/fixtures/png 200000 7`: 0 invariant failures, no sanitizer report.
  - `png_fault_models.py daa6065`: the table above.
  - The new multi-block test was compiled and run only against the rewritten decoder. Its stream was checked against the `daa6065` decoder by the fault-model script's driver (decodes, "ok").
  - Not run: Windows (the next CI run decides), macOS.

### Fifth increment (2 December 2026, small)
- **Windows passes.** Run 46817207078 at `d6e2168`, per the coordinator. The dynamic-Huffman fixtures, the icon tests and all C7 backup tests now pass, so the block-header rewrite (`fc4895f`) cured the MSVC failure. The root cause in MSVC's code generation is not identified. Recorded in the [PNG decoder evaluation](B-png-decoder-evaluation.md) §4.
- **Develop merged** (`c0c96bb`, PR #9 and PR #10), with no conflicts. It brings Catch2 tags as ctest labels, the CI sanitizer step, and the `.gitattributes` binary lines this stream proposed.
- **`ADD_TAGS_AS_LABELS`** is added to `catch_discover_tests` in `tests/streams/organisation.cmake`. For example, `ctest -L "^png$"` selects the 9 PNG cases.
- **Tests after the merge** (sandbox, GCC 13.3, through `tools/dev/locked-build.sh`):
  - `ctest --test-dir build/local -R "organisation|contracts"`: **54/54**.
  - ASan and UBSan with `ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=1` and `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`: `ctest --test-dir build/asan -R "organisation|contracts"` gave **54/54**. ctest's `LastTest.log`, which includes passing tests, holds 0 sanitizer reports.
  - Not run: Windows and macOS (CI), the full Phase 1 suite.

### Sixth increment (2 December 2026): Review 02 items, owner decisions D-37 to D-39, first GUI component
- **Owner decisions in code:**
  - **D-37:** restore adds a new group by default; replace needs `confirmReplace` and always a safety backup.
  - **D-38:** smart folders match All or Any. `SmartQuery` version 2 is written only for Any; Any is the union of one engine query per rule, inside the scope.
  - **D-39:** collapse and expand stay out of the undo history; the redo steps are kept.
- **Review 02 engineering items (E-115):**
  - **Undo storage bounded by bytes:** 64 MiB of change sets and 200 steps, the oldest dropped first. A step over 16 MiB is applied without an undo step, the older steps go with it, and `RestoreReport::undoable` says so. Such a restore stays recoverable from its safety backup.
  - **Canonical PNG re-encoding of every stored icon** (import, restore, collection import). It is 8-bit RGBA with IHDR/IDAT/IEND only and is deterministic. tRNS is now honoured and checked.
  - **Independent oracle for the conversion:** a pure-Python reader over 17 fixtures, 7 of them new with tRNS or 16-bit samples; Pillow agrees on 11 (the exceptions are stated in the script).
  - **Custom icons in backups** were already embedded (C7) and are now restored canonically.
  - **Imported ratings and notes** are never applied; the import report lists each difference with both values.
  - **Duplicate sibling names:** `Organiser::label` gives the UUID identity, a "(n)" qualifier in sidebar order, and a qualified breadcrumb, for pickers, menus and search.
  - **Flat collections, the 16-level limit and D-09 independent copies:** unchanged and tested.
  - **libpng review:** [B-libpng-review.md](B-libpng-review.md).
  - **Coverage-guided fuzzing** (`tests/streams/organisation/fuzz/`), and **migration 9 fail-safe tests** (rollback part-way, second application).
- **GUI, D-34 and D-42** (components 1 and 2 of the plan):
  - The organisation sidebar of screen 01 is drawn with the approved CSS metrics.
  - Collapse goes through the Organiser: the `toggleCollapsed` proposal is applied without its stray `.orig` hunks, and its self-test now checks D-39.
  - There is a screenshot mode, `--organisation`, and side-by-side comparisons in [design/organisation/compare/](../../design/organisation/compare/README.md), with a deviation list.
  - The Phase 1 baselines are unchanged: the baseline renderings keep the Phase 1 sidebar, and 7 of 7 match exactly.
- **Tests:** in the Review 03 evidence file `docs/parallel/review-03/stream-B.md`.

### Seventh increment (14 December 2026): recovery, screen 05 with All/Any, libFuzzer, migration 9 completed
Recovered from the handover branch `handover/2026-12-13/B` (`848d104`): the organisation GUI of the sixth increment was uncommitted and untested there. Pushed `5d678ba` and `a2330d8` (CI at `5d678ba`: all green). Full record, commands and counts: [Review 03 package](../parallel/review-03/stream-B.md) §7 and §13.
- **GUI (D-34, D-42):**
  - Screen 01 (sidebar) reviewed, built and tested; its comparison regenerated.
  - **Screen 05, the smart folder editor, built** (`app/gui/Organisation.{h,cpp}`), with the **All/Any choice (D-38)** inside the heading's sentence ("Samples that match [all] of these rules"). Rules map to `SmartQuery`; the chips are the search bar's; the live count and preview run on a worker with a read-only connection (SV-R26). Opened from a group's "+" menu ("Smart folder…") and from a row's right-click ("Edit smart folder…", "New smart folder inside…").
  - **Defect fixed:** the browser listed a smart folder by its words only, ignoring its structured rules and Any, so it could disagree with the folder's own count. It now lists exactly what the stored rules give (`search::resultRows`, tested against `resultIds`).
  - Smart-folder counts in the sidebar are cached until the data changes, so folding a row no longer re-evaluates every smart folder (SV-R26).
  - Five colour tokens added for the approved screens (genre and note chips, proposal 3; the dialogue scrim).
  - Deviations from the approved screens, and the screens not built yet (02, 03, 04, 06, 07, 08, 09): [compare/README.md](../../design/organisation/compare/README.md).
- **Fuzzing:** the portable-collection import harness (`harness_collection.cpp`, doc 15's "portable-collection import"); every harness now also builds and runs with **libFuzzer** (LLVM 18 compiler-rt, registered as a test tool), and the CMake option instruments the code under test (before, only the harness file was instrumented).
- **Defect found by libFuzzer (first real libFuzzer run):** a JSON number too large for an integer was cast to one (undefined behaviour): a smart query's version in the refusal message (`SmartQuery.cpp`), icon width and height and a source's size and rating read from backups and portable collections, and a journal row id. Clang's UBSan reports it (float-cast-overflow); GCC's `-fsanitize=undefined`, used by the in-house driver and CI, does not include that check, which is why the input sat in the kept corpus unnoticed. Fixed with one exact-integer conversion (`exactInteger`, within ±2^53) and tested; what files are accepted did not change.
- **Second libFuzzer finding:** a portable collection whose root node carried `trashedAt` imported successfully into the trash, so nothing appeared. The imported root is now always visible (`9bf8358`, regression test and named input).
- **Corpus:** the 666-file generated corpus committed in `18abd0f` is out of git (local, gitignored); committed are 40 small seeds per harness (the smallest of the edge-minimal set) and named regression inputs, which every Linux build replays through the harnesses as ctest.
- **Migration 9:** two more cases (undo across the migration; smart folders' definitions and results; kind rules on the migrated tree). **Defect found by them:** undoing a step recorded before migration 9 that created a saved search or smart folder was refused after it, because the row image had no `sort_key`; columns added by a later migration are no longer compared (`ChangeSet.cpp`).

### Eighth increment (14 December 2026, continuous mode): SV-R26 for smart folders and sidebar counts; screens 02, 03, 04, 06, 07, 08, 09; migration-9 tests both ways
- **SV-R26 (the lead's item 1; Stream A's ownership review, High, Medium and Low):** nothing about smart folders or sidebar counts is evaluated on the interface thread any more.
  - `search::SmartEvaluator` (new, `Smart*` in `sv_search`, `bae40d4`): evaluates a smart folder on a worker with its own read-only connection; `start()` returns at once; a newer start, a cancel or the destructor stops the old one (`search::QueryInterrupt`, SQLite's progress handler), so nobody waits for superseded work, on exit either.
  - The browser lists an Any folder from the worker ("Counting…" until the rows arrive). Data changes (every 1.5 s during a scan, edits) never restart a running evaluation; one more follows when it ends.
  - Every count of the organisation sidebar (collections, folders, projects, All and Any smart folders, All Samples, libraries, library folders) comes from one worker job; the sidebar keeps the last counts until new ones arrive; changes meanwhile ask for one more job. The library and folder counts use the Phase 1 queries unchanged.
  - `AppModel::startBackgroundJob` hands each job its own read-only connection; `database()` asserts the message thread. Editor previews stop when superseded or closed.
  - Regression test: Any over 60,000 rows; `start()` on the calling thread stays within the interface's long-interval criterion (83 ms, unchanged); the rows equal the synchronous evaluation. Measurement over the comparison catalogue (214,388 rows) with the stall monitor's scopes: Review 03 package §7.
- **Screens built:** 02 context menu, 03 colour and icon, 04 drag and drop, 06 saved searches, 07 collection order (in part), 08 backup and restore, 09 icon import. Comparisons and deviations: [compare/README.md](../../design/organisation/compare/README.md); the comparison database now carries the migration-9 proposal (scratch only). Open: screen 07's virtual and pending rows and the Collection/Folder inspector tab (component 9); restore on a worker; the editor's colour button (screen 05 deviation 6).
- **Migration-9 tests both ways (the lead's integration item, `ab75328`):** with 0009 built in (rehearsal 2), the helpers never apply the proposal again, check the built-in script is the proposal byte for byte, and use the real runner to reach exactly 9; "without the proposal" is schema 8. Verified on this branch and on the rehearsal tree (Review 03 package §6, §7).
- Ten more colour tokens from the approved screens (danger and safe boxes, two swatches, drop and refusal fills; `8d5991e`).

### Ninth increment (14 December 2026, integration item): slice markers and slices (D-40, ADR-0031)
Branch `integration-work/B-slices` (worktree `int-B`), created by the lead at `e8620efb` (the integration branch `integration/2026-12-14` with migration 13 wired). Authorised by the lead for the integrated beta. Owner decision D-40: "breakbeat slices become independent, non-destructive virtual samples". ADR-0031: `sv_virtual` owns every write to `virtual_slices`; Stream C's editor calls this interface and never writes the database itself.
- **Interface:** `modules/sv_virtual/include/sv/virtual/Slices.h` (`16cc456e`), sent to Stream C as soon as the signatures were fixed.
  - `struct SliceMarker` (startFrame, detector, sensitivity, strength; read only: seq, sliceVirtualId).
  - `sliceMarkers (db, virtualId)`: the markers in seq order.
  - `saveSliceMarkers (organiser, guard, virtualId, markers)`: the editor's whole set; seq renumbered in source order.
  - `replaceDetectedMarkers (organiser, guard, virtualId, detected)`: returns removed, added, kept and skipped.
  - `makeSlices (organiser, guard, store, virtualId, sliceRecipes)`: returns the new ids and the count.
  - `saveSliceVersions (organiser, guard, store, virtualId, versions, note)`: moves a marker that has a slice.
  - `WriteGuard` and `refuseWhileRunning (OrganisationWorker&)`.
  - `SliceRecipeStore`, the adapter around C's `editor::RecipeStore` (`create`, `save`).
- **Rules, as implemented:**
  - Each write is one transaction and one organisation undo step in the Organiser journal, so Edit > Undo reaches it through `UndoSession::organisation` (`AppModel::organise` in the app). An unchanged set records nothing.
  - A marker that has a slice cannot be moved or removed by `saveSliceMarkers` (not_allowed). Its detector may change; its link is kept by frame.
  - Moving it is `saveSliceVersions`. The marker moves to the recipe's start and becomes a `user` marker (no sensitivity or strength). The recipe is saved as a new version of the slice: a new recipe row when its hash is new, and a `virtual_recipe_history` row. Several slices can be saved in one step, for example the moved slice and the previous one, whose end moved. This item was optional in the brief; it fitted cleanly, so it is done.
  - Rule 4: replacing the automatic markers (`tg.onset.flux/<n>`, `beat_grid`, `equal`) keeps every `user` marker and every marker that has a slice. A detected marker at a kept marker's frame is skipped.
  - `makeSlices` matches each recipe to its marker by `recipe.region.startFrame`, so the editor passes `EditSession::sliceRecipes()` as it is. For each marker without a slice it calls C's `RecipeStore::create` (content-addressed recipe, the derived `out_*` columns computed by C's code, history seq 1), with the same source sample and `variation_of_id` = the sliced sample, then links the marker. Markers that have a slice are skipped, so making slices twice makes no duplicates (count 0, no step).
  - What the store wrote is checked: one new virtual sample, with the right source, lineage, name and recipe hash, its first version, at most one new recipe, and the sliced sample unchanged. Anything else is refused (conflict) and rolled back.
  - Also refused: a sliced sample in Recently deleted (not_allowed), a database before migration 13 (schema_unsupported), and invalid markers (invalid_argument: negative or repeated frames, unknown detectors, values outside 0..1, more than 4,096 markers).
  - SV-R26: every write takes a `WriteGuard`; the app passes `AppModel::writesBlocked`. While it gives a reason, the write is refused (not_allowed) and nothing changes. Reading is never refused.
- **Undo of these steps** (`9ef35ca9`). The change set now also records:
  - groups: every row of `virtual_slices` or `virtual_recipe_history` (both WITHOUT ROWID) that belongs to one virtual sample, before and after, replaced as a whole when applied;
  - `recipes` rows the step created;
  - a virtual sample's new recipe version (only `recipe_id`, the `out_*` columns and `updated_at`).

  The rules are checked when a record is read and when it is applied (`checkTableRules`): history rows are only appended, group rows belong to their virtual sample, recipes only appear as created. Deleting a row is still refused while anything outside the step refers to it. Records holding any of this are written as version 2, so an older build refuses them (newer_version) instead of applying part of them. Every other organisation step keeps its version-1 text byte for byte.
- **Dependencies.**
  - `sv_virtual` now links `sv_recipe`, C's headless module that depends on `sv_core` only, for the recipe type.
  - It does not link `sv_editor`: the editor calls `sv_virtual`, so a link back would be a cycle. The store is passed in, as `VirtualSampleCopier` is for D-09.
  - `sv_tests_organisation` links `sv_editor`, so the tests use C's real `RecipeStore`.
  - No third-party dependency; no register row.
  - Nothing in `schema/`, `modules/sv_db/`, `app/`, other streams' modules or baselines changed.
- **Open for the owner (provisional, no approved design):**
  1. Default slice names: `"<sliced name> S01"`, `"S02"`, … (1-based, two digits, more past 99), numbered by the marker's position when the slice is made. A slice made later, after markers were inserted before existing ones, can repeat an earlier slice's name; names are not unique in `virtual_samples`.
  2. A marker moved with its slice becomes a `user` marker.
  3. A limit of 4,096 markers per sample. This is a design bound to keep one undo step far below the 16 MiB step limit, not a measurement.
- **Not done here (for the app; `app/` is Stream A's):**
  - The editor's "Slices → N virtual samples…" command and marker saving call these functions through `AppModel::organise` with `model.organisation()`, the `RecipeStore` adapter and `writesBlocked` as the guard.
  - The editor stores a marker at the region start, because there is one slice per marker.
  - Sent to Stream C with the adapter code.
- **ADR draft for the lead (number and file):** "Organisation undo records WITHOUT ROWID rows per virtual sample (groups), created recipes and new recipe versions; records holding them are version 2." This extends draft 1 (undo by row images) for D-40.
- **Tests** (sandbox, x86_64 Linux, GCC 13.3.0, system SQLite 3.45; builds and runs through the lead's `svbuild.sh`/`svtest.sh` on the shared slot; code at `8b298b51`):
  - `sv_tests_organisation` has 11 new cases tagged `[slices]` (`8b298b51`), 438 assertions in all, all through the real `sv_db` migration chain to schema 13 and C's real `RecipeStore`. They cover:
    - detector ids, each accepted one also passing migration 13's CHECK, and default names;
    - saving: source order, every refusal changing nothing, an unchanged set recording nothing, linked markers staying put;
    - replacing detected markers (rule 4);
    - making slices: the fields, the recipe hash, derived columns as C derives them, the first version; twice makes no duplicates; a later marker gets only its own slice;
    - undo and redo of all four commands restoring the exact rows (ids included), twice over, and through `UndoSession`;
    - undo refused, changing nothing, when a slice got a new version, was put in a folder, auditioned, renamed, or a marker was added since;
    - deleting a slice keeps its marker and clears the link (and making slices then remakes only it); deleting the sliced sample deletes its markers and keeps the slices;
    - refusals: Recently deleted, schema 12, and five kinds of misbehaving store;
    - change records keeping to the table rules (version 2);
    - the SV-R26 guard refusing every write while a real `OrganisationWorker` job runs, and allowing them after;
    - INV-01: the SHA-256 of every file of a scanned library of generated WAVs is unchanged after every command, undo, redo and deleting the sliced sample.
  - libs: `svtest.sh … libs -R organisation` **84/84** passed (the 11 `[slices]` cases included); the existing organisation tests are unchanged and pass.
  - ASan and UBSan (`asan` build; `ASAN_OPTIONS=halt_on_error=1:abort_on_error=1:detect_leaks=1`, `UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1`): `-R "organisation|contracts"` gave **85/85**, with 0 sanitizer reports in ctest's `LastTest.log`.
  - TSan was not run: no threading was added; the guard test uses the existing worker.
  - The whole libs suite (`svtest.sh … libs`), once at the end: **572 of 577** passed. The 5 failures:
    - the three intended ones: `key/0.3.0`, the editor S-5 harness, `ai_dsp_port_validation_report`;
    - two `integration similarity` cases (`tests/integration/similarity_c2_storage_and_keep.cpp:172` and `:326`), which `REQUIRE (schemaVersion (*db) == 12)` on a freshly opened library. With migration 13 wired at the base commit `e8620efb`, the newest schema is 13. This is a defect of the base, reported to the lead; the test is the lead's, was not changed, and this diff touches neither it nor `schema/` nor `sv_db`. It was not rerun at `e8620efb` itself.
  - Not run: macOS and Windows (CI, through the lead's integration branch), the GUI build (no `app/` change).

### Tenth increment (15 December 2026, D-51): authorised organisation functionality completed in the integrated app
Branch `integration-work/B-d51` (worktree `int-B`), from the lead's `04dfa964`, fast-forwarded to `origin/integration/2026-12-14` at `f9a61070` (A's virtual items in folders and collections). Owner direction D-51: "Complete all authorised organisation, collection, smart-folder, virtual-folder, backup, restore and metadata functionality."

**What was authorised but not working in the integrated app** (from this doc, the approval package, the comparison record and A's AV-7), in the order the owner meets it, and what was done:

| # | Gap | Done |
|---|---|---|
| 1 | No way to remove a sample from a folder or collection; no way to move or copy one into another (doc 10 §2; screen 04's "keyboard alternatives") | The browser's right-click on a row of a saved order: Remove from "<folder>" (also Delete or Backspace), Move to ▸, Copy to ▸. Each one undo step, named after what it did |
| 2 | A selected virtual sample showed nothing in the inspector (A's AV-7); its name, rating, favourite, colour and notes could not be edited | `editVirtualSample` (`VirtualSamples.h`), one undo step per change, refused under the SV-R26 guard; the virtual sample's Info tab (`VirtualInspector`) |
| 3 | Duplicating a folder or collection with virtual samples, or ⌥-copying one, was refused: the app gave the Organiser no recipe store (D-09; screen 02 deviation 3) | `RecipeStoreCopier` (`RecipeStoreAdapters.h`, header-only, shared by the app and the tests) on Stream C's real `RecipeStore`; the copy's first version and any new recipe are recorded in the step |
| 4 | D-09's linked reference and "convert to independent" had no command | Add linked reference to ▸ and Make independent here (`Organiser::makeIndependent`) in the row menu |
| 5 | Compound edits were several undo steps (screen 05 deviation 8, screen 04 deviation 4) | `Organiser::batch`; a new smart folder with its colour, a saved smart folder edit and an ⌥-dragged copy are one step each |
| 6 | A reference from a backup that stays unmatched could not be removed, nor looked for again from the window | `Organiser::removePendingItems`; Look for It Again and Remove in the row menu |
| 7 | Screen 02's ↩ for Rename was not bound (deviation 1) | A pressed sidebar row takes the keyboard focus; Return renames it there; elsewhere Return keeps Phase 1's audition |
| 8 | Screen 07's "Play in order" was not built (deviation 3) | "▶ Play in order" beside "Order: Manual" (`OrderPlayer`): the rows play one after another through the app's audition |
| 9 | Portable collections (`.svcollection`, doc 10 §5) had no window commands | File > Export Collection… and Import Collection… (asks first, then one undo step) |
| 10 | The smart folder editor's "Colour and icon…" opened an interim colour menu without icons (screen 05 deviation 6) | Screen 03's popover in a mode for a folder not made yet (`ColourIconPopover::showForNew`); colour and icon applied with Create or Save in the one step |
| 11 | Deleting virtual samples and "Recently deleted" (doc 10 §2; this doc's first-increment limitation) | Built with owner question B-4's recommended answer (b), provisional (lead, 03:26): Move to Recently Deleted, the sidebar row and dialogue, Put Back (one step), Delete Now (asked first, permanent, refused for an exported one); deleting a folder moves the virtual samples only it used there |
| 12 | Screen 05 deviation 4: no icon in the "Put it in" box (branch `integration-work/B-d51b`, from `966fb2c5`) | The chosen place's icon before its name, and each place's icon in the list |
| 13 | Found in row 12's screen 05 preview: the smart folder editor drew "counting…" as mojibake; the virtual sample Info tab's "Linked · in N places" and the opening quote of "made from “…”" had the same defect (a UTF-8 literal given to `juce::String`'s ASCII constructor; B's own code, from `79fa53c2` and `8a47aa0f`) | The three literals wrapped in `juce::String::fromUTF8`; a source check, `organisation: GUI text literals with UTF-8 escapes are never read as ASCII by juce String` (`tests/streams/organisation/check_gui_utf8_literals.cmake`), fails on the old code with exactly these three lines and passes now. No other file in `app/gui` has the pattern |
| 14 | Screen 07 deviation 5: a row dragged in the saved order showed the insert line only | The row's chip follows the pointer (`drawDragChip`, the same drawing as screen 04's, moved into one function); hook in Stream A's `Panels.{h,cpp}`: `Browser::previewReorder`, `endReorderPreview`, `reorderChipBounds` and the chip in `Browser::paint` |
| 15 | Screen 09 deviation 2: the size and damage refusals gave the checker's sentence after the file name | `virt::png::refusal` and `refusalForFileSize` (`Png.h`) write all six cards as drawn; tested in `test_png.cpp` |
| 16 | Screen 07 deviation 8: "Order: Name" listed the saved order's rows unsorted under that name (and, as recorded, without telling virtual and not-found rows apart) | The view lists every row by name. `sortedViewOrder` (`sv/virtual/SortedView.h`, header-only) keeps the catalogue samples in exactly the order the search engine returned and places the other rows among them under SQLite's NOCASE; `sv_search` is not changed. **Hooks in Stream A's files** (marked "Stream B"): `AppModel::buildManualOrder` (the reordering, about 15 lines), `AppModel::manualRow` (also answers in the sorted view), `AppModel::moveManualItem` (refuses in the sorted view), `Browser::paintItem` (the tags in the sorted view) |
| 17 | Backup and restore acceptance (D-51 section 2), found by it: every reference to a virtual sample in Recently deleted came back from a restore as "Not found after restore" ("the virtual sample is not in this library database"), although the sample was there; after deleting folders and restoring a backup, the folders' own virtual samples were therefore missing from them | `planRestore` matches a virtual sample whether or not it is in Recently deleted. One moved there after the backup was made (its `trashed_at` later than the backup's `createdAt`) is put back by the restore, in the restore's one undo step; one already there when the backup was made stays there with its reference hidden, as it was. `RestorePlan::virtualInRecentlyDeleted`, `virtualPutBack`, a line in the plan's notes, `RestoreReport::virtualPutBack`. "Look for It Again" (`resolvePending`) still does not take anything out of Recently deleted. No change to the backup format (C7 1.0) |
| 18 | A backup could be written that the same build refused to restore: a reference kept as not found whose stored JSON lacked a member (no content hash, no size) was copied into the backup as it was (found in the screenshot mode's own seed, above) | `makeBackup` writes every stored reference whole (absent optional members as null, unknown ones dropped); one that names no file fails the backup with the reason. `writeBackupFile` saves a file only if it passes `readBackup`. The screenshot mode now fails if its backup is not accepted. Regression test in `test_backup_acceptance.cpp` |
| 19 | Screen 08: the backup dialogue did not say that virtual samples, recipes, slice markers, Recently deleted and the undo history are not in a backup (Q74 open); choosing "Replace my organisation" did not say what happens to the replaced folders' own virtual samples (Q6 open); the button "Replace and restore" was cut ("ace and res") after choosing Replace; "Includes" was drawn small | The texts (`OrganisationBackupDialog::notIncludedText`, `replaceConsequenceText`), the button laid out again when the choice changes, "Includes" at the size of the rest; screen 08 deviations 6 and 7. Replace's behaviour itself is unchanged and pinned by a test |
| 20 | The Info tab of a virtual sample with a long name: the third line of "A recipe applied to …, made from …" ran over the box under it | The box starts under the text's last line (`VirtualInspector::detailsBoxTop`); two lines are reserved as before |

Rows 12 to 15 as tested on 22 December 2026
Rows 12 to 15 as tested on 22 December 2026 (`integration-work/B-d51b` with `integration/2026-12-14` at `0d4aeed0` merged in; cloud workspace, `gui` build through `svbuild.sh`, tests through `svrun.sh`): `ctest -R "organisation|gui_theme"` 94 of 94 passed; the app's integration self-test exit 0, 90 checks, 0 failed (it includes the menu-ID check, 50 items in 5 menus). No sanitizer build was made for these rows (no threading or ownership change).

**Backup and restore acceptance (D-51 section 2), 22 December 2026** (`tests/streams/organisation/test_backup_acceptance.cpp`, 7 tests; `integration-work/B-d51c`). The library is real: 8 audio files on disk, registered and scanned by the real scanner, the database opened as the application opens it at the newest schema (14). Its organisation: 14 nodes (groups, a song project, nested folders, a collection, a pack project, 2 smart folders, All and Any), 2 saved searches, a built-in and a custom icon, 11 references to originals and 7 to virtual samples, 7 virtual samples (one linked from two places, one sliced into 3 with 3 markers, 2 in Recently deleted), at least 30 undo records of which at least 4 are version 2 (asserted). All comparisons read the tables with plain SQL.
- **Over the same library, after every group and saved search was deleted:** the restore (replace, confirmed, safety backup) gives back all ten organisation tables (`collection_nodes`, `collection_items`, `collection_pending_items`, `saved_queries`, `icons`, `pack_projects`, `virtual_samples`, `virtual_slices`, `virtual_recipe_history`, `recipes`) row for row and column for column, comparing each row by what it identifies (rows get new ids). 18 of 18 references matched, 0 not found, 2 virtual samples put back. Undo returns exactly the emptied state, ids included; redo restores again. This failed before row 17's fix (4 of 7 virtual references came back as not found).
- **Into an empty location** (a new data folder and database, the same audio registered and scanned there): `collection_nodes` (14 rows), `saved_queries` and `pack_projects` are equal row for row, every column; `icons` in every column but `created_at`, which is when that database first stored the icon (a backup does not carry it); the custom icon's file is there byte for byte; the 11 references to originals are equal row for row; the 7 references to virtual samples are kept in their places as "Not found after restore", each naming its virtual sample. **Not carried by an organisation backup (contract C7 1.0), counted:** the virtual samples themselves (7), their recipes and saved versions, slice markers (3), Recently deleted state (2), and the undo history (the restored database has 1 step, the restore; undoing it returns exactly the empty state). Owner question below.
- **Over an existing organisation:** replace without confirmation is refused (`not_allowed`), without a safety backup refused (`invalid_argument`), with one that cannot be written refused (`io`), with one inside the library refused; after all four every row is as it was, no undo step was recorded and no file was written. The default adds the backup as a new group: every existing row stays as it was (0 rows lost or changed), 29 nodes and 36 references afterwards.
- **Truncated or corrupted file** (18,998 bytes): cut at 66 lengths, 66 refused; one byte changed (lowest bit) at 3,800 positions (every 5th byte), 3,800 refused (3,799 as damaged, 1 as a newer version); 44 further files (changed bytes, a block of zeros, the file twice, a PNG), 44 refused. Nothing changed in the database and no undo step was recorded. The file without its final line end is a whole document and is accepted.
- **Rule 1 (INV-01):** in every test, every file of the library has the same SHA-256, size and modification time before and after, and no file was added (8 files).
- Results: `ctest -R "organisation|gui_theme"` 104 of 104 passed; the app's integration self-test exit 0, 91 checks, 0 failed (cloud workspace, `gui` build through `svbuild.sh`, tests through `svrun.sh`).

**Screen 04's drag overlay after `drawDragChip` (row 14), 22 December 2026 (corrected the same day):** the organisation screenshot mode (`tools/integration/gui_sanitizer_runs.sh plain … organisation-screenshots`) was run on a build of `4c63066a` (before the change) and of `c0afbeb6` (after), same machine, Xvfb, software renderer. **23 of 25 images are identical pixel for pixel, including all six of screen 04** (reorder, into, samples, deny, deny@2x). The other two are `org-08-backup-and-restore.png` and its `@2x`: they differ in one line of text, and they differ in the same way between two runs of the same build, because that line holds a random identifier (below). Correction: the first comparison script compared RGBA images with a call that looks at the alpha channel only, so it reported every pair as identical (25 of 25, as first reported to the lead); the comparison was redone on the RGB bytes, with the result above. The organisation screens have no approved pixel baseline (`design/organisation/compare/README.md`: "They are not screenshot baselines"), so the comparison is before against after; nothing was re-captured or promoted.

**Found by that run:** since 14 December (`c3dfafa0`, when the seed gained a reference "not found after restore") `org-08-backup-and-restore.png` has shown a refusal, not the restore report: the backup the screenshot mode had just written was refused by the restore check ("item 20 is missing contentHash"; the line with the node's identifier is the one that differs between runs). The seeded reference's stored JSON had no `contentHash` and no `sizeBytes`, and a backup copied stored references as they were. Gap row 18.

**Owner question (new): should an organisation backup carry virtual samples?** Today a backup names each virtual sample (UUID, name, source file) and restores its reference when the sample is in the library database; in another database the reference is kept as "Not found after restore". Options: (a) keep as is, and say so in the backup dialogue; (b) the backup also carries each referenced virtual sample's recipe, name, rating, notes, saved versions and slice markers, and a restore recreates the missing ones (a new backup format version, 1.1, in the lead's contract header; the recipe store is Stream C's); (c) as (b) plus Recently deleted state. Recommended: (b). Paused until answered: only that; everything else above works. Undo history is not portable by design (it records row images of one database).

Rows 18 to 20, the equal-time rule and the pinned replace behaviour as tested on 22 December 2026 (`integration-work/B-d51d`; cloud workspace, `gui` build through `svbuild.sh`, tests through `svrun.sh`, the run made after the workspace restart of 02:22 UTC): `ctest -R "organisation|gui_theme"` 107 of 107 passed (10 backup acceptance tests); the app's integration self-test exit 0, 94 checks, 0 failed; the organisation screenshot mode exit 0, 25 images, its restore capture now the report (226 references as seeded: 223 found by content, 1 kept as not found). Against the build before these rows, 22 of 25 images are identical on their RGB bytes; the three of screen 08 differ as intended (deviations 6 and 7, and the report in place of the refusal).

**Not done (recorded):**
- Dragging rows from the list onto a sidebar folder to move them (doc 10 §2): the Phase 1 drag offers the original files to DAWs; owner question B-3 (c).
- Remembering recent searches between sessions: owner question B-11.
- A portable collection that includes audio (doc 10 §5, "self-contained project archive").

- **Tests** (cloud workspace, x86_64 Linux, GCC 13.3.0, system SQLite 3.45; built and run through the lead's `svbuild.sh`, `svtest.sh` and `svrun.sh`; `gui` builds only, per the lead's disk rule):
  - New and updated test cases in `sv_tests_organisation`:
    - `test_virtual_edits.cpp`, 7 cases: AV-7 edits; the change-record rules; `Organiser::batch`; pending references; D-09 copies through C's real `RecipeStore`, linked references and Make independent; Recently deleted (move, Put Back, folder deletion, Delete Now); INV-01 on a scanned library of generated WAVs.
    - `test_slices.cpp`: one refused case now changes the source instead of the name. The name is a virtual sample's own metadata since AV-7, and test_virtual_edits covers it.
  - Every database goes through the real migration chain (schema 13); undo and redo are compared row for row.
  - **gui build of the merged tree (`7018bfcd`) with this branch, code at `dc937f1b`:**
    - `ctest -R organisation`: **91/91** passed.
    - App `--integration-selftest`: **81 checks, 0 failed**, 14 of them D-51's:
      - the Info tab and its name edit with undo;
      - Delete;
      - the row menu's Copy to (D-09);
      - Duplicate of a collection with 2 virtual samples;
      - Recently deleted through the menu, the sidebar row and the dialogue, with Put Back and undo;
      - a smart folder with a colour and an icon in one step;
      - export and import of a portable collection;
      - Play in order advancing to the next row;
      - the source's xxh3-128 unchanged throughout.
  - Earlier gui build (code before the merge, 01:51): `--editor-selftest` **54 checks, 0 failed**; `--evidence-selftest` exit 0.
  - **gui-asan** (ASan + UBSan, `halt_on_error=1`, code at `8e1ecc51`, before Recently deleted): `-R "organisation|contracts"` **91/91**, 0 sanitizer reports in `LastTest.log`. The build directory was deleted afterwards (disk rule). Recently deleted itself has had no local sanitizer run; integration CI runs ASan/UBSan on every merge (throughput rule).
  - Not run here: the whole gui suite and the self-tests on the merged tree (the lead runs them, with integration CI run 18 at `7018bfcd`); macOS and Windows (CI).

**Hooks in Stream A's files** (minimal, for the lead's and A's review):
- `Inspector.{h,cpp}`: the virtual view beside the node view (member, accessor, constructor, bounds, visibility).
- `MainComponent.cpp`: Open in editor for the virtual view; Return to rename when the sidebar has the focus.
- `Panels.{h,cpp}`:
  - `Browser::showItemMenu` adds B's commands, and gives virtual and pending rows a menu;
  - `Browser::keyPressed` adds Delete;
  - the header draws "Play in order" (with the `orderPlayer` and `playBox` members);
  - the sidebar wants the keyboard focus, and a pressed row takes it;
  - the ⌥-drop is one batch.
- `AppModel.{h,cpp}`: the copier member and its two lines; B's screen 05 functions `createSmartFolder` and `updateSmartFolder` use one batch.
- `app/Main.cpp`: File menu items 14 and 15; integration self-test phases 6 and 7.
