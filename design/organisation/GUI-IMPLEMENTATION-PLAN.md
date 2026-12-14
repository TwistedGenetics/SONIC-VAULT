# Library organisation — GUI implementation plan (draft, Stream B)

Status: **draft for the lead and the owner.** Nothing in `app/` has been changed. Implementation
starts only after the owner approves the mockups (`design/organisation/png/`) and decides on the
proposals in [README.md](README.md). The plan follows the approved Concept 2 Modular Dark design, the
Phase 1 code (`app/gui/`) and its rules: no colour literals in `app/gui` (`tests/gui/check_theme_literals.cmake`),
the interface thread never waits on the database (SV-R26), screenshot baselines change only with the
owner's approval.

## 1. Ownership to settle before starting
`app/` belongs to Stream A (fixes only) under the ownership register. The organisation GUI needs:
- **New files, owned by B:** `app/gui/Organisation.{h,cpp}` (popovers, dialogues), `app/gui/SidebarModel.h` (JUCE-free row model and drop-target arithmetic, like `LayoutMath.h`), `app/gui/CollectionView.{h,cpp}`.
- **Changes to A's files, as small hooks reviewed by A and the lead:** `Panels.{h,cpp}` (Sidebar paints from `SidebarModel` and forwards mouse and drag events), `AppModel.{h,cpp}` (owns an `sv::virt::Organiser`; tree from `CollectionStore`; collapse and undo routed through it), `MainComponent.cpp` (Collections tab), `Inspector.cpp` (Folder and Collection tabs), `Main.cpp` (menu items; screenshot views), `app/CMakeLists.txt` (link `sv_virtual`; new sources).
- **Tokens (A or the lead):** `design/tokens/modular-dark.json` and `Theme.{h,cpp}` gain `dropFill`, `denyFill`, `chipGenreBg/Ink`, `chipNoteBg/Ink` (values in the mockup README), all derived from approved colours.
- **Showcase data:** a `svault seed-organisation` command (A's `tools/svault`) calling a function B will add to `sv_virtual` (`seedShowcaseOrganisation (Organiser&)`, not written yet) so screenshots show the mockups' tree.
- The 29 new icons are embedded automatically (`app/CMakeLists.txt` globs `design/icons/*.svg`).

## 2. Components
| # | Component | Where | Mockup | Built on |
|---|---|---|---|---|
| 1 | Sidebar rows: groups, subgroups, nested folders, disclosure chevrons, icons (built-in SVG through `Theme::icon`; custom PNG from the app-data icon folder through `juce::ImageCache`), colours, counts, ellipsis with full-name tooltips | `Panels.cpp` + `SidebarModel.h` | 01 | `CollectionStore::children/info`, `Organiser::items` counts |
| 2 | Collapse (click chevron; ⌥-click = everything inside) | `SidebarModel` → `Organiser::setCollapsed[Recursive]`, `setFolderCollapsed`, `setLibraryCollapsed` | 01, 02 | replaces `AppModel::toggleCollapsed` SQL |
| 3 | Drag and drop: insert line with ring, drop-into fill, not-allowed outline with reason, hover-to-open after 0.8 s, ⌥ copy, Esc cancel; samples from the browser onto folders | `SidebarModel` (target computation, JUCE-free) + `Panels.cpp` (`DragAndDropTarget`) | 04 | `Organiser::move`, `moveItems`, `addItems`; refusals use the Organiser's error codes and messages |
| 4 | Context menu with the one-click colour row, New folder / collection / smart folder, Rename (inline `TextEditor`), Description, Move to, Duplicate, Collapse everything inside, Delete | `Organisation.cpp` (custom `PopupMenu` item for the colour row) | 02 | `Organiser` |
| 5 | Colour and icon popover (`CallOutBox`): swatches, hex field, icon tabs with words, Your icons, Import PNG | `Organisation.cpp` | 03, 09 | `setColour`, `setIcon`, `builtinIcon`, `importIcon` |
| 6 | Smart folder editor (dialogue): rule rows ↔ `SmartQuery`, equivalent-search chips (`parseQueryText` chips), live count off the message thread | `Organisation.cpp` | 05 | `createSmartFolder`, `setSmartQuery`, `search::compile` |
| 7 | Saved searches menu under the search field: save by name or as a smart folder, reorder, rename, delete, recent | `Panels.cpp` (TopBar) + `Organisation.cpp` | 06 | `saveSearch`, `moveSavedSearch`, … |
| 8 | Collection view (Collections tab): manual order with handles, ⌥⌘↑/↓, linked / offline / not-found badges, pending items listed | `CollectionView.cpp` | 07 | `items`, `moveItems`, `pendingItems`, `resolvePending` |
| 9 | Inspector Folder / Collection tab: appearance, contents, description | `Inspector.cpp` | 01, 07 | `node`, `items` |
| 10 | File menu: Back up organisation…, Restore organisation… (plan report, replace or add as group, safety backup), Export collection…, Import collection… | `Main.cpp` + `Organisation.cpp` | 08 | `Backup.h`, `Collection.h` |
| 11 | Edit > Undo / Redo across metadata edits and organisation steps | `AppModel` | — | until F-06 also journals metadata edits: undo whichever happened last in this session (a sequence number per step), then the journal's older organisation steps |

## 3. Threading (SV-R26) — from the measurements in the stream status
- Edits of one node or up to 10 items ran at 0.2–0.8 ms median on 100k synthetic rows in the sandbox (p95 up to 4.7 ms, outliers to 21 ms); adding 100 items ran at 2.5 ms median (p95 8.7 ms). They stay on the interface connection like Phase 1's metadata edits, inside the existing stall monitoring.
- Backup, restore and its undo/redo, and smart folders with many results ran for 0.1–4.4 s at 100k rows; they run on a background connection with progress, and the interface refreshes when they finish. Collection export/import of a 500-item project ran in 6–20 ms, but its size has no bound, so it runs in the background too; `resolvePending` was not measured and runs in the background. Smart folders are browsed paged through the search engine (as searches are), never through `CollectionStore::items` (finding 1 in the status).

## 4. Tests
- **JUCE-free unit tests** (in `tests/streams/organisation/`): `SidebarModel` row flattening (collapsed, nested, groups as headings), drop-target computation for every row region (before / into / after, indent levels), refusal reasons for cycles, kind rules and depth, keyboard reordering.
- **Interaction self-test** (Phase 1's headless self-test, extended through the lead): create, nest, reorder, drag samples in, undo and redo, collapse, restore a backup; checks the tree and that library file hashes are unchanged (INV-01).
- **Screenshot views** (rendered by `--screenshot ... --organisation` into `organisation/`, **not baselines** until the owner approves them): `org-sidebar` (01), `org-context-menu` (02), `org-colour-icon` (03), `org-drag-insert`, `org-drag-into`, `org-drag-deny` (04, drag state injected through a test hook), `org-smart-editor` (05), `org-saved-searches` (06), `org-collection` (07), `org-restore` (08), `org-icon-import` (09). Each is compared side by side with its mockup (`tools/gui/side_by_side.py`) for the owner; Linux and macOS renderings as for Phase 1.
- The existing baselines (`tests/gui/baselines/*/main-*.png`) must stay unchanged until the owner approves a change: the sidebar redesign changes them, so the new set is proposed with the screenshots above and replaces them only on approval.

## 5. Order of work (small commits on the stream branch)
1. Tokens and `SidebarModel` with its tests; Sidebar painted from it with no behaviour change against the Phase 1 data (baselines still match).
2. Chevrons, icons, colours and counts (01); collapse through the Organiser (2).
3. Context menu, rename, colour and icon popover, icon import (02, 03, 09).
4. Drag and drop with feedback (04).
5. Collection view and inspector tabs (07).
6. Smart folder editor and saved searches menu (05, 06).
7. Backup, restore and portable collection dialogues (08).
8. Undo across metadata and organisation; interaction self-test; screenshot set for approval.

## 6. Open decisions that change the GUI
Mockup approval and the five visual proposals; whether collapse is an undo step; restore default (replace or add as a group); icon limits; whether ratings and notes from a portable collection may be applied (currently shown, not applied); "any of these rules" smart folders (needs OR in search); the journal byte cap (finding 2).
