# Stream B checkpoint, 22 December 2026, 08:59 UTC

Written when Stream B's responsibilities moved into Stream 1 (owner direction D-53). For whoever continues the organisation work. The full record is `docs/streams/B-library-organisation.md`; this file is the hand-over.

## Branches and worktrees

| Branch | Head | State |
|---|---|---|
| `integration-work/B-slices` | `c0932aa2` | merged into `integration/2026-12-14` |
| `integration-work/B-d51` | `dae082dc` | merged |
| `integration-work/B-d51b` | `159d695d` | merged |
| `integration-work/B-d51c` | `798acd3c` | merged |
| `integration-work/B-d51d` | `fcc909c9` | merged (it is an ancestor of `e392b525`) |
| `integration-work/B-d52` | this commit, on `e392b525` | holds this file only |
| `phase-2/library-organisation` | `12618f55` | the stream branch before integration; not to be reset or deleted |
| `handover/2026-12-13/B` | `848d1046` | earlier hand-over; untested, not merged as it is |

- Worktree for all `integration-work/B-*` branches: `/home/claude/sv-wt/int-B` (now on `integration-work/B-d52`). Stream branch worktree: `/home/claude/sv-wt/B` (clean).
- Build in the worktree: `build/local-gui` (3.2 GB), built from `fcc909c9`'s code; older than `e392b525`. No other build directory. No queue entry and no running job of Stream B.
- Uncommitted changes: none. Abandoned changes: none in the repository. A draft of the undo property test existed only in the session and was never written to disk, compiled or run (its design is below).
- Scratch outside the repository, safe to delete: `/tmp/intB-*` (logs, self-test output, screenshots).

## Last measured state of Stream B's code (implementation-reported)

`fcc909c9`, cloud workspace, `gui` build through `svbuild.sh`, tests through `svrun.sh`, 22 December 02:29 UTC: `ctest -R "organisation|gui_theme"` 107 of 107; the app's integration self-test exit 0, 94 checks, 0 failed; the organisation screenshot mode exit 0, 25 images. Nothing was built or run on `e392b525` by Stream B.

## Outstanding: the four D-52 items (none started in the repository)

1. **Proposal: virtual sample backup and restoration, format 1.1** (`docs/proposals/virtual-sample-backup-1.1.md`, owner question Q74). Not written. Facts it must start from:
   - C7 1.0 names a virtual sample (UUID, name, source file) and carries nothing else. Measured in `test_backup_acceptance.cpp`: restored into another database, 7 of 7 virtual references are kept as "not found".
   - `readBackup` refuses unknown members (`Checker::members` in `modules/sv_virtual/src/Internal.cpp`), so any added member needs a new minor version, and a 1.0 build then refuses a 1.1 file as "newer version" (`canReadBackupVersion` in the lead's `OrganisationBackup.h`). That is the clean refusal asked for; 1.0 files stay readable by a 1.1 build.
   - Needed from the lead: the C7 header (`backupMinor`), and the contract notes. Needed from the recipe store (`sv_editor`, `editor::RecipeStore`): a way to create a virtual sample with a given UUID, recipe, saved versions and timestamps inside an Organiser step. Today only `create`, `save` and the copier exist, and the change set already records `recipes`, `virtual_samples`, `virtual_recipe_history` and `virtual_slices` rows (version 2 records).
   - Missing or changed source audio: a recipe names its source by sample UUID and audio hash; migration 14 (`audio_hash_successions`) is the place to resolve a changed hash. Decide in the proposal whether a virtual sample whose source is not found is restored as pending or not at all.
   - The clock rule for Recently deleted (below) disappears if 1.1 carries `trashed_at`.
2. **Undo/redo property test.** Not written to disk. Design reached:
   - A real library per sequence (audio on disk, real scanner, newest schema), as `Source` in `test_backup_acceptance.cpp`.
   - The test keeps its own list of table dumps, one per recorded step, and a cursor. A step counts as recorded when `max(id)` of `command_journal` rows with `command = 'organisation.change'` grows. A command that records nothing must leave the dump unchanged. Every undo must give the dump before, every redo the dump after, including undo and redo bursts in the middle of a sequence.
   - `undoLimit` is 200 steps: keep a floor (`cursor - 200`) and require `canUndo()` to agree with it; sequences longer than 200 recorded steps test the limit.
   - Dump all ten tables with ids: `collection_nodes`, `collection_items`, `collection_pending_items`, `saved_queries`, `icons`, `pack_projects`, `virtual_samples`, `virtual_slices`, `virtual_recipe_history`, `recipes`.
   - Traps: `collection_nodes.collapsed` is outside the undo history (D-39), so leave that column out. `Organiser::builtinIcon` creates its row outside any step, so create the built-in icon rows before the sequence starts. `deleteVirtualSamplesNow` is permanent and not an undo step, so keep it out. Virtual samples made directly through `editor::RecipeStore::create` are not steps, so make them before the start; inside a sequence make them through `duplicate`, `moveItems` with copy, `makeIndependent` and `makeSlices` (set a `RecipeStoreCopier`).
   - Files: size and modification time after every command, SHA-256 every 25 commands and at both ends (hashing every step costs about a minute per 20,000 steps).
   - Planned size: 40 seeds of 250 commands and 3 seeds of 900 commands, with a seed and a length override from the environment for reproducing one sequence.
3. **Row drag by identity** (`Browser` in `app/gui/Panels.{h,cpp}`). Not started. `reorderFrom` and `reorderTo` are row indices kept from mouse-down to mouse-up (`mouseDown` about line 2131, `mouseDrag` 2193, `mouseUp` 1806, `previewReorder` 1790). Plan: keep the dragged row's key and the key of the row the line stands before (or "the end"), and turn both into indices only at paint time and at mouse-up; if either row is gone, move nothing. The key must be the row id together with its kind (`AppModel::ManualRow::Kind`): a virtual sample's row id is minus its id and a not-found reference's row id is minus its pending id, so the id alone can collide. Put the resolution in a small header in `sv_virtual` (as `SortedView.h`) so it has a unit test; add a self-test step that rebuilds the list between `previewReorder` and the drop.
4. **Remaining interface decisions for the owner.** Not compiled. Candidates not yet in the decision register: Q74 (virtual samples in a backup); screen 08 deviations 6 and 7 (the longer "Not included" text and the amber Replace text, `design/organisation/compare/README.md`); the "Virtual" tag in list rows (no mockup draws it); whether "Order: Name" should offer the row commands (today only the saved order does); the sorted view's rule for equal names (catalogue rows first).

## Owner-paused (do not build)

B-3 (c) dragging list rows onto a sidebar folder; B-11 remembering recent searches between sessions; a portable collection with audio; Q6 virtual samples outside folders (includes what Replace does to the replaced folders' own virtual samples, pinned by a test); Q74. Recently deleted is built on B-4 / Q15 answer (b) and is provisional.

## What must not be got wrong in these modules

- **Undo is row images.** `checkTableRules` (`ChangeSet.cpp`) allows only listed columns of `virtual_samples` to change; a new column needs a rule there or undo refuses the step. New row ids in a step must be above every current id (see `restore`), or one step holds the same row as old and new.
- **Every organisation write goes through `Organiser::record` or `batch`.** A write outside them cannot be undone and breaks the next undo's images.
- **A backup is saved only if it reads back** (`writeBackupFile` runs `readBackup`). Stored references are written whole by `wholeReference`; do not copy `reference_json` into a backup as it is.
- **Recently deleted on restore** compares `virtual_samples.trashed_at` with the backup's `createdAt` to the millisecond; equal counts as deleted before the backup. Exact within one database only (recorded in the C7 notes).
- **Test names are ASCII** (Windows CI). `organisation: GUI text literals with UTF-8 escapes...` fails if a UTF-8 literal reaches `juce::String`'s ASCII constructor: wrap such literals in `juce::String::fromUTF8`.
- **Screenshot comparisons:** compare RGB bytes. Pillow's `getbbox` on an RGBA difference looks at alpha only and reports everything identical (this cost one wrong report on 22 December). `org-08-backup-and-restore.png` holds the time of the run, so it differs between runs.
- **The organisation screens have no approved pixel baseline;** `design/organisation/compare/` is a comparison for the owner. The Phase 1 baselines in `tests/gui/baselines/` change only with the owner's approval.
- **Hooks in other owners' files** are marked "Stream B": `app/gui/Panels.{h,cpp}` (`previewReorder`, the chip, the tags in the sorted view), `app/gui/AppModel.{h,cpp}` (`buildManualOrder`, `manualRow`, `moveManualItem`), and steps in `app/Main.cpp`.
- **Rule 1:** nothing in `sv_virtual` writes inside a library; a backup, safety backup or collection file whose destination is inside one is refused. The acceptance tests hash every library file before and after.
