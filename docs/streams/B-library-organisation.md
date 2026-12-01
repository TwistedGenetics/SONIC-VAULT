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
