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
