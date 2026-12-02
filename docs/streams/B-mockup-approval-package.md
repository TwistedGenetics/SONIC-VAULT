# Library organisation: visual approval package (Stream B)

**For:** the owner (approval of the organisation GUI before it is built). **Prepared by:** Stream B,
2 December 2026.

**Status:** awaiting the owner's decision. Nothing has been built in `app/`, and the approved
screenshot baselines are unchanged.

**How the screens were made.** Nine screens, each 1600 × 1000 pixels, were made from HTML in
`design/organisation/` and rendered with headless Chrome. They use the approved Concept 2 "Modular Dark"
design: colours, fonts and sizes from `design/tokens/modular-dark.json`, matching the Phase 1
screenshots.

**Text.** All text is 14 px or larger. Anything you need to read uses the two brightest text colours
(`ink`, `ink2`); the dimmest (`ink3`) is kept for counts and hints.

**Names.** Example names are generic (no commercial pack names).

How to answer: for each screen, *approve*, *approve with changes* (say which), or *reject*; then answer
the questions in §3. The plan for building it once approved is in
[GUI-IMPLEMENTATION-PLAN.md](../../design/organisation/GUI-IMPLEMENTATION-PLAN.md).

## 1. The nine screens

### 01 — Sidebar overview
![Sidebar overview](../../design/organisation/png/01-sidebar-overview.png)

The sidebar contains:
- top-level groups (My projects, Sample pack projects, Smart folders, Libraries) and a subgroup ("Live sets");
- folders nested three levels deep;
- built-in category icons, user PNG icons ("Atmospheres", "Warm-up set") and custom colours;
- open and collapsed rows, counts, and a "+" on a group heading under the pointer.

The middle shows the selected folder in your own order, with an offline sample flagged. The right-hand
panel shows the folder's colour, icon, contents and description, and the reminder that folders hold
references only.

**Look at:** whether the nesting reads clearly, whether the text is large enough, and whether the colours and icons sit well in the approved look.

### 02 — Right-click menu
![Context menu](../../design/organisation/png/02-context-menu.png)

The menu offers:
- new folder, collection or smart folder inside the clicked folder;
- rename;
- a one-click colour row;
- Icon…, description, move to, duplicate, collapse everything inside;
- delete, with "Audio files are never deleted" written in the menu.

### 03 — Colour and icon
![Colour and icon](../../design/organisation/png/03-colour-and-icon.png)

The popover offers:
- colour swatches and a hex field;
- built-in icons in four tabs (Instruments, Categories, Genres, Interface), with a word under every icon;
- your imported PNGs, and "Import PNG…";
- a real-size preview of the sidebar row.

### 04 — Drag and drop (real size)
![Drag and drop](../../design/organisation/png/04-drag-and-drop.png)

The screen shows four moments of one gesture:
1. **Reorder:** a teal line with a ring; its indent shows the level.
2. **Move into:** the target fills teal. Waiting opens a closed folder; ⌥ copies.
3. **Add samples:** a count badge, and "already there, skipped" in words.
4. **Not allowed:** coral outline, a no-entry pointer, and the reason in words.

Esc cancels, ⌘Z undoes the drop, and the context menu offers keyboard alternatives.

### 05 — Smart folder editor
![Smart folder editor](../../design/organisation/png/05-smart-folder-editor.png)

The editor has:
- name, location, colour and icon;
- rules: category, tempo range, root note, genre, minimum rating, words, and where;
- the equivalent search, shown as the same chips the search bar uses;
- a live count and preview, including how many matches are on an offline drive.

### 06 — Saved searches
![Saved searches](../../design/organisation/png/06-saved-searches.png)

From the search field you can:
- save the current search by name, or as a smart folder;
- see your saved searches in your own order, then drag to reorder, rename or delete them;
- see recent searches.

### 07 — A collection
![Collection](../../design/organisation/png/07-collection.png)

A collection is an ordered list of samples, like a crate, shown in the Collections tab. The screen shows:
- drag handles and an insertion line;
- a linked virtual sample ("in 2 places", D-09);
- an offline sample;
- a sample from a restored backup that was not found and is kept, waiting to be matched.

### 08 — Backup and restore
![Backup and restore](../../design/organisation/png/08-backup-and-restore.png)

- **Back up organisation:** one file with a checksum; your PNG icons can be included.
- **Restore check, before anything changes:** the format version, the integrity check, the contents, how each sample was found again, and the ones not found.
- **Choices:** replace your organisation, or add the backup as a new group.
- **Refusals:** a damaged file, and a file from a newer version.

### 09 — Importing a PNG icon
![Icon import](../../design/organisation/png/09-icon-import.png)

The screen shows:
- previews at the sizes the app uses;
- what was checked, and where Sonic Vault keeps its copy (never in a sample folder);
- how each refusal reads: not a PNG, too large, too small, file too big, damaged, interlaced.

## 2. The five proposals that go beyond the approved design
These need a yes or no even if the screens are approved:
1. **Disclosure chevrons on rows**, not only on group headings. Nested folders need them.
2. **Two new fills:** a drop-target fill `rgba(51,185,169,.20)`, derived from the approved teal, and a not-allowed fill `rgba(242,128,111,.16)`, derived from the approved coral. The not-allowed state also uses an outline, an icon and words, so it does not rely on colour alone.
3. **Genre and note chip colours** in the search bar and the smart folder editor (violet and sky families), built the same way as the approved category and tempo chips.
4. **29 new built-in icons** in `design/icons/`. They are original work on the same 24-unit grid and 2-unit stroke. Each sub-category without its own icon keeps its parent's.
5. **The audition rack is shown collapsed** in these screens, so the sidebar has its full height. Collapsible panels exist since Phase 1.

## 3. Open questions for the owner
Collected from Stream B's three increments. Each has a current default, shown in brackets, which stays in place until you decide.
1. **Collections are flat:** an ordered list of samples with no sub-folders; folders are for nesting. *(yes)*
2. **Nesting limit:** 16 levels. *(16)*
3. **Collapsing or expanding a row is an undo step** (Finder does not treat it as one). *(yes; it can be switched off)*
4. **Restore default:** replace your organisation (undoable, with a safety backup first), or add the backup as a new group. *(replace)*
5. **Restore undo size:** undoing a very large restore keeps a large history entry (23 MB for 50,000 items in the sandbox). Either cap the history by size, or make whole-organisation restores not undoable and rely on the safety backup. *(no cap yet)*
6. **Icon limits:** 16 to 1024 px on each side, up to 2 MB; interlaced PNGs refused. *(as stated)*
7. **Icons in backups:** your PNG icons are included in backups by default. *(yes)*
8. **Store icons as a re-encoding Sonic Vault writes**, so other decoders never read your original file. See the [PNG evaluation](B-png-decoder-evaluation.md) §5.3. *(not done; proposed)*
9. **Portable collections:** ratings, favourites and notes travel with a collection. Should they be applied on import? *(shown, not applied)*
10. **Smart folders with "any of these rules":** this needs OR support in search. *(not available; only "all of these rules")*
11. **Duplicating a folder that holds virtual samples:** D-09 says a copy is independent by default; doc 10 says "referenced, not cloned". Stream B follows D-09 (independent copies, with a linked option) and asks you to confirm. *(independent)*
12. **Folders with the same name side by side** are allowed. *(allowed)*

## 4. What approval starts
Building in `app/` follows the [implementation plan](../../design/organisation/GUI-IMPLEMENTATION-PLAN.md):
- one component at a time;
- screenshots of each built screen next to its mockup, for your review;
- the current screenshot baselines change only when you approve the new set.
