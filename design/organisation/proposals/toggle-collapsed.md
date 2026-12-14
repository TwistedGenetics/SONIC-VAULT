# Proposal: collapse state through the Organiser, and one Edit > Undo (for the lead, at GUI integration)

**From:** Stream B. **For:** the lead, applied with Stream A's agreement (`app/` is Stream A's code).
**Status:** applied on Stream B's branch with the organisation GUI (owner authorisation D-42, 2 December 2026), without the patch's stray `.orig` hunks, and extended for D-39 (collapse stays out of the undo history; the self-test checks it). Committed on 14 December 2026; the record below is the proposal as it was written.
**Patch:** [toggle-collapsed.patch](toggle-collapsed.patch) (`git apply`, paths from the repository root).

## The inconsistency (Independent Review 01; Stream B finding, 1 December)
Phase 1's `AppModel::toggleCollapsed` writes `collapsed` with its own SQL on three tables, outside any
undo history, while every other organisation change goes through `sv::virt::Organiser` and its
persistent journal (F-06). Edit > Undo knows only Phase 1's session stack of metadata edits, so after
this branch is integrated there would be two undo histories that do not know each other's order.

## What the patch does
1. **`app/CMakeLists.txt`:** links `sv_virtual`.
2. **`AppModel.h/.cpp`:** the model owns a `virt::Organiser` on its interactive connection, plus a `virt::UndoSession`.
3. **`toggleCollapsed`** calls `Organiser::toggleCollapsed` (nodes, library folders, a library's row) inside `UndoSession::organisation`:
   - one writer for collapse state;
   - one journalled undo step;
   - a library that has not been scanned yet still does nothing, as in Phase 1;
   - other failures are shown in the status line.
4. **Undo and redo.** `canUndo`/`canRedo`/`undoLabel`/`redoLabel`/`undo`/`redo` go through `UndoSession`:
   - Edit > Undo takes the newest step, whether it is a metadata edit or an organisation step.
   - Redo replays steps in order, and a new step of either kind ends both redo histories.
   - Phase 1's metadata undo is unchanged, renamed `metadataUndo`/`metadataRedo`, returning whether it applied.
5. **The session rule:**
   - `undo()` and `canUndo()` reach only **this session's** steps. Organisation steps from earlier sessions are offered through `canUndoEarlier`/`undoEarlierLabel`/`undoEarlier`.
   - The Edit menu wiring for "earlier" steps is left to the GUI work.
   - Without this rule, Phase 1's self-test loops (`while (model.canUndo()) model.undo();` in `Main.cpp`, three places) would undo the person's earlier organisation history when they run on a real library.
   - A refused organisation undo (rows changed elsewhere) leaves the session's list, so those loops always end. The step stays in the journal.
6. **`Main.cpp`** (interaction self-test): one new check.
   - It toggles a library row's collapse through the model, checks that the state changed, that the step is journalled and offered by Edit > Undo, then undoes it.
   - It then checks that the state and the journal are as before.
   - It prints `collapse: through the organiser, journalled, undone with Edit > Undo`, or fails the self-test.

## Behaviour that changes for the person
- Collapsing or expanding a sidebar row is **not** an undo step by default (owner decision D-39; Review 02): the writes stay single-writer and outside both histories (tested). (`setCollapseUndoable (true)` would make it an undo step; the owner decided against that.)
- Each collapse costs one small transaction with a journal insert instead of one UPDATE. The sandbox measurement at 100k rows was 0.21 ms p50 and 0.28 ms p95 (stream status, `57b00eb`); this has not been measured on the reference Mac.

## Tests (on Stream B's branch; all run)
JUCE-free, in `tests/streams/organisation/` (`sv_tests_organisation`):
- `test_undo_session.cpp`, tagged `[proposal]`, four cases:
  - toggling a node, a library folder and a library goes through the Organiser, each as one journalled step, and undo restores every row;
  - interleaved metadata and organisation steps undo newest-first and redo in order, and a new step of either kind ends both redo histories;
  - "undo everything" stops at the session boundary while earlier steps stay reachable through `undoEarlier`, which works with redo;
  - refused undos end loops, stale metadata entries (Phase 1 keeps 200) are skipped, a failed metadata undo stays (as in Phase 1), and non-undoable collapse records nothing.
- `test_organiser.cpp` `[collapse]` and `[journal]`: the collapse entry points, the journal across sessions, conflicts.

At the app level: the self-test block in the patch, run by the existing interaction self-test once the patch is applied.

## How the patch was checked (sandbox, x86_64 Linux, GCC 13.3)
The patch was regenerated after `develop` (`75ed5a8`: SV-R44 and the shared contracts) was merged into
this branch, and after Stream B adopted `sv::Result` and the string error codes (`virt::errc::notFound`).
- `git apply --check design/organisation/proposals/toggle-collapsed.patch` passes on this branch. `develop`'s `app/gui/AppModel.{h,cpp}`, `app/Main.cpp` and `app/CMakeLists.txt` at `75ed5a8` are byte-identical to this branch's.
- `g++ -std=c++20 -fsyntax-only` with the app's JUCE definitions and the JUCE 8 module headers:
  - `app/Main.cpp` and `app/gui/AppModel.cpp`, before and after the patch: both compile, with the same warnings (2 and 8, all present before the patch);
  - every other `app/gui/*.cpp` against the patched header: all 12 compile.
- **Not done:** linking or running the app, the GUI build on macOS, or the interaction self-test itself. That needs the app build, which is outside Stream B's paths and was not built on this branch.

## Shared types
The patch uses `sv::Result<void>` and the code `virt::errc::notFound` ("not_found"), as on `develop` since PR #3.
