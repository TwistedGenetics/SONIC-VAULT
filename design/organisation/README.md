# Library organisation — mockups for owner approval (Stream B)

Status: **proposed, not approved.** Nothing here is built in `app/` yet. The screens follow the approved
Concept 2 "Modular Dark" design (D-03): colours, fonts and sizes come from `design/tokens/modular-dark.json`
and match the Phase 1 screenshots in `tests/gui/baselines/macos/`. Text is at least 14 px and uses the
high-contrast ink colours (`ink` and `ink2` for anything you need to read, `ink3` only for counts and hints).

Rendered images (1600 × 1000) are in [`png/`](png/). The plan for building them in `app/` once they are
approved is in [GUI-IMPLEMENTATION-PLAN.md](GUI-IMPLEMENTATION-PLAN.md). Example names are generic; none is a commercial pack.

| # | Screen | What it shows |
|---|---|---|
| 01 | [Sidebar overview](png/01-sidebar-overview.png) | The sidebar with top-level groups (My projects, Sample pack projects, Smart folders, Libraries), a subgroup ("Live sets"), folders nested three levels deep, built-in category icons, a user PNG icon ("Atmospheres", "Warm-up set"), custom colours, collapsed and open rows, counts, and the "+" that appears on a group heading under the pointer. The browser shows the selected folder in its manual order; the inspector shows the folder's colour, icon, contents (including an offline sample) and the reminder that folders hold references only. |
| 02 | [Context menu](png/02-context-menu.png) | Right-click on a folder: new folder, collection or smart folder inside it; rename; a one-click colour row (no colour, eight colours, custom); Icon…; description; move to; duplicate; collapse everything inside; delete (with "audio files are never deleted" in the menu itself). The right-clicked row gets a focus ring. |
| 03 | [Colour and icon](png/03-colour-and-icon.png) | The colour and icon popover: colour swatches plus a hex field; built-in icons in four tabs (Instruments, Categories, Genres, Interface) with a word under every icon; "Your icons" with imported PNGs and Import PNG…; a real-size preview of the sidebar row. |
| 04 | [Drag and drop](png/04-drag-and-drop.png) | Real-size sidebar fragments showing four moments: (1) reorder — a teal insert line with a ring whose indent shows the level; (2) move into — the target fills teal with an outline, waiting opens a closed folder, ⌥ copies; (3) samples from the browser — a count badge and "already there, skipped" in words; (4) not allowed — coral outline, no-entry pointer and the reason in words. |
| 05 | [Smart folder editor](png/05-smart-folder-editor.png) | Name, location, colour and icon; rules (category, tempo range, root note, genre, minimum rating, words, where); the equivalent search shown as the same chips the search bar uses; a live count and preview, including how many matches are offline. |
| 06 | [Saved searches](png/06-saved-searches.png) | The search field's menu: save the current search by name (or as a smart folder), the saved searches in your order (drag to reorder, rename, delete), recent searches. |
| 07 | [Collection](png/07-collection.png) | A collection (an ordered list of samples, like a crate) open in the Collections tab: manual order with drag handles and an insert line, a linked virtual sample ("in 2 places", D-09), an offline sample, and a sample from a restored backup that was not found and is kept as pending. |
| 08 | [Backup and restore](png/08-backup-and-restore.png) | Back up organisation (one JSON file with a checksum; PNG icons optionally included); the restore check before anything changes (format version, integrity, contents, how each sample reference was matched, the ones not found); replace or add as a new group; and the two refusals: a damaged file and a file from a newer version. |
| 09 | [Icon import](png/09-icon-import.png) | Importing a PNG: previews at the sizes the app uses (sidebar row, selected row, drop target), what was checked, where the copy is stored; and how each refusal reads (not a PNG, too large, too small, file too big, damaged, interlaced). |

## Interactions shown (for review)

- **Groups and subgroups.** Top-level groups are sidebar headings, as today. A group can contain subgroups (shown as a bold row with the group icon), folders, collections, smart folders, song projects and pack projects. Every group, subgroup and folder with children has a disclosure chevron; collapsed state is remembered.
- **Folders** nest up to 16 levels (proposed limit). **Collections** hold samples only, in your order; use folders to nest. **Smart folders** have no items of their own: they always show the results of their saved search.
- **Colour and icon** apply to groups, folders, collections, smart folders and projects. An icon is drawn in the item's colour; with no icon the colour shows as a swatch, as today.
- **Drag and drop**: reorder, nest, move (⌥ copies), add samples; refusals explain themselves. Every change is one undo step. Keyboard alternatives: Move to…, ⌥⌘↑/↓.
- **Non-destructive**: no screen offers to move, rename or delete an audio file. Deleting a folder removes the folder and its references only.

## Proposals that go beyond the approved design (owner decision needed)

1. **Disclosure chevrons on rows** (not only on group headings), needed for nested folders.
2. **Two new derived fills**: drop target `rgba(51,185,169,.20)` (from `sel`) and not-allowed `rgba(242,128,111,.16)` (from `coral`); the not-allowed state also uses an outline, an icon and words, so it is not colour alone.
3. **Chip colours for genre and note** in the smart folder editor and the search bar (violet and sky families, built like the approved category and tempo chips).
4. **29 new built-in icons** in `design/icons/` (original work, same 24-unit grid and 2-unit stroke): sub-category icons (`category.instrument.*`, `category.drums.*`, `category.bass.sub`, `category.fx.riser`, `category.fx.impact`) and interface icons (`ui.collection`, `ui.song-project`, `ui.pack-project`, `ui.saved-search`, `ui.colour`, `ui.image`, `ui.drag-handle`, `ui.link`, `ui.not-allowed`, `ui.restore`, `ui.pending`). Sub-categories without their own icon still use their parent's.
5. **The audition rack is shown collapsed** in these screens so the sidebar has its full height (collapsible panels exist since Phase 1).

## Rebuilding the images

```sh
python3 design/organisation/tools/make-user-icons.py    # the example "user" PNG icons (generated shapes)
node design/organisation/tools/build-icons.mjs          # design/icons/*.svg -> src/icons.js
PLAYWRIGHT_BROWSERS_PATH=/opt/pw-browsers node design/organisation/tools/render.mjs   # -> png/*.png
```

The pages reuse `design/mockups/shared/` (base CSS, the bundled OFL fonts, waveform and keyboard helpers)
without changing it. Rendering is deterministic.
