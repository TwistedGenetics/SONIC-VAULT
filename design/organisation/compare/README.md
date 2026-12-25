# Organisation GUI: implementation against the approved mockups (D-34, D-42)

These are side-by-side comparisons for the owner's final implementation approval. **They are not screenshot baselines.** The approved Phase 1 baselines (`tests/gui/baselines/`) are unchanged. With the organisation GUI built in, the Linux renderings still match them exactly: 7 of 7 PASS, mean difference 0.0, checked locally on 2 December 2026, on 14 December 2026 with screen 05 built in, and again on 14 December 2026 with all nine screens built in (Review 03 package §7).

- `NN-name-1x.png`: the approved mockup (left) beside the implementation (right), both at 1600 × 1000.
- `NN-name-2x.png`: the implementation rendered at 2x (3200 × 2000, Retina). The mockups exist at 1x only, so the mockup is enlarged smoothly and labelled as such.
- `NN-name-difference.png`: the per-pixel colour difference of the two at 1x, three times brighter. It is a finding aid: it lights up every difference, including example content.

**How they are made** (Linux, Xvfb, from the worktree): `xvfb-run -a design/organisation/compare/make_compare.sh BUILD_DIR WORKDIR`.
- The script generates the showcase audio and the mockup's named breaks (copies of the generated Amen break), plus an "Archive HDD" library that is then taken offline.
- It tops the catalogue up to the mockups' 214,388 samples with synthetic rows (no audio).
- It applies the proposed migration 9 (`schema/proposed/B-organisation.sql`) to that scratch database only, the way the tests apply it (`OrgSupport.h` `applyProposed`), so the screens show what they show after integration: collections (02 "New collection inside", 07) and the user's order of saved searches (06). The application's own databases are not touched by this; migration 9 reaches them only when the lead integrates it.
- It runs `SonicVault --screenshot … --organisation --seed-organisation` (the example organisation, `seedShowcaseOrganisation`, on that scratch database), then `compose.py`.

**Sandbox build note.** The Linux build that made these captures compiled JUCE with `JUCE_USE_XRANDR=0`, `JUCE_USE_XINERAMA=0`, `JUCE_USE_XCURSOR=0`, `JUCE_ALSA=0` and `JUCE_JACK=0`, because those development headers are not installed in this sandbox. They affect monitor detection, cursors and audio devices, not drawing. CI builds with the headers.

## Screen 01: sidebar overview (`01-sidebar-overview-*.png`, implemented 2 December 2026)

**Built in this step (component 1 and 2 of the GUI plan): the sidebar.**
- Groups are headings, with the "+" (new folder, collection, song or pack project, group) and a fold chevron.
- A group inside a group is a row.
- Nested folders have disclosure chevrons at every level.
- Built-in icons are drawn in the folder's colour. Custom icons come from Sonic Vault's stored canonical PNG.
- Counts include everything inside. Smart folders are counted by their stored rules (All or Any, D-38).
- The Libraries heading folds the physical libraries away.
- Metrics are those of the approved CSS: headings 30 px with 6 px above, rows 28 px, indent 6 + 18 per level, a 14 px disclosure slot, an 18 px icon slot, 7 px gaps, and counts 12 px from the edge.
- Collapse goes through the Organiser and stays out of the undo history (D-39).

**Deviations, each with its reason:**

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | Sidebar, smart folders | Breaks 165–180 BPM **655**, Bass in F# **1,384** | 22,606 and 5,136 | The counts come from the generated catalogue's real matches (synthetic rows), not from the mockup's illustrative numbers. The wider count also shortens "Breaks 165–180 BPM" to "Breaks 165–180 B…" | Example content; no code change |
| 2 | Content area: breadcrumb, "Order: Manual", # column and drag handles, the note under the list | Drawn | As drawn; the Phase 1 view switcher stays to the right of "Order" | Built with screen 07 (14 December) | **Resolved**; the view switcher is a Phase 1 element |
| 3 | Content area: row order | Folder order (Amen, Rolling, Ghost, Dusty, Think, Tight) | The folder's saved order | Built with screen 07 | **Resolved** |
| 4 | Content area: Archive HDD offline badge | Amber "Archive HDD offline" after the length | The same amber tag after the length; where the list is too narrow for it, it takes the rating's place in that row (never drawn over it), and a long library name shortens to "Offline" | Built with screen 07; the Phase 1 list keeps its rating column | **Resolved** (placement minor) |
| 5 | Content area: categories, lengths and ratings of the breaks | All "Breakbeat", varied lengths, star ratings | Two named "Snare" and "Ride" from their names; all 5.65 s; no ratings | Example content: the extra breaks are copies of one generated break, analysed from their names | Example content |
| 6 | Inspector | Folder tab: Appearance, Contents, Description and the references note | The Folder tab as drawn (component 9, built 14 December), chosen when the folder is opened; the tabs read "Folder · Info · Analysis · Similar · Recipe" | The mockup's "Sample" tab is Phase 1's four sample tabs, kept as they are | **Resolved**; the tab row is a minor deviation |
| 7 | Rail | Folder icon highlighted | As drawn since 22 December: the rail's highlight follows what is browsed (`MainComponent::syncChromeToSource`, Stream A; integration self-test) | — | **Resolved** (22 December) |
| 8 | Top bar | No scope control | "Collection: Breaks" scope control | Phase 1 shows the browsing scope there (approved Phase 1 element, SV-R43). Not changed; a candidate render exists (`--candidate-no-scope`) | Open: owner question A-Q9 |
| 9 | Audition bar | C2–C7, no note | C1–C6, "Keyboard and MIDI playback arrive in Phase 3", volume | The same keys (MIDI 36 to 96): the labels follow the note-naming setting (C3 default, C4 gives C2–C7). The text is owner question A-Q3; the volume and tempo button are the approved Phase 1 bar's | Open: owner questions A-Q3 and A-Q10 |

The pixel offsets of the sidebar rows themselves are within 1 to 2 px of the mockup at 1x; see the difference image.

## Screen 05: smart folder editor (`05-smart-folder-editor-*.png`, implemented 14 December 2026)

**Built (component 6 of the GUI plan):** the dialogue over the main window with the scrim, 1180 × 800, 56 px header, 64 px footer and the 400 px preview column on the base colour; Name and "Put it in" (every group, folder and song project, duplicate names qualified as `Organiser::label` gives them); rule rows of 170 | 150 | value | 34 px with 8 px gaps, for category, tempo range, root note (any octave), genre, minimum rating (gold stars), words (with the "names, folders, tags, notes" hint) and where; Add rule (single-use rules cannot be added twice) and Add rule from current search; the equivalent search drawn with the search bar's chips (category, tempo, note and genre colours, proposal 3); the live count, the offline matches with the library's name in bold, and the first eight results with note and tempo, then "… and N more"; Open as search, Cancel, Create smart folder. Saving goes through the Organiser (one undo step; a colour is a second one). The count runs on a worker with its own read-only connection and follows typing after a quarter of a second (SV-R26); the screenshots compute it at once. It opens from a group's "+" menu (Smart folder…) and from a row's right-click (Edit smart folder…, New smart folder inside…).

`05-smart-folder-editor-any-1x.png` is the same editor with **Any** chosen (D-38). The approved screen does not draw that state, so it is composed beside the screen 05 mockup and labelled as a variant.

**Deviations, each with its reason:**

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | Rules heading | "Samples that match all of these rules" (text) | "Samples that match [all ▾] of these rules": "all" is a 70 × 28 choice of all / any | D-38 (owner, 2 December 2026): smart folders match All or Any. The sentence reads as drawn when "all" is chosen | Minor addition required by D-38; for the owner's final approval |
| 2 | Any state (not drawn) | — | Chips separated by "or"; the title reads "The same as any of these searches"; the note under the chips says a sample matching at least one rule is included | The search bar's query is All only, so the Any rules have no single equivalent search to show | Minor addition (D-38) |
| 3 | Preview column | 128 samples; 3 on Archive HDD; Reese_… files with F# notes | The showcase catalogue's real matches for the same rules | Example content: the count and rows are computed, not drawn | Example content |
| 4 | "Put it in" | Group icon before "Smart folders" | The chosen place's icon before its name (its own icon in its colour, or ink3 as drawn), and each place's icon in the list; nested places indented | An icon drawn over the box with the box's text moved after it, and icons on the list's items (JUCE's combo box draws text only) | **Resolved** (D-51) |
| 5 | Name field | Text caret drawn | Focus ring drawn, no caret in the screenshot | An offscreen snapshot has no keyboard focus; in the application the caret shows | Screenshot only |
| 6 | "Colour and icon…" | Opens the colour and icon popover (screen 03) | Opens screen 03's popover; the colour and icon are chosen now and applied with Create (or Save) in its one undo step | The popover's mode for a node not made yet (`ColourIconPopover::showForNew`, D-51) | **Resolved** (D-51) |
| 7 | Operator fields | Drop-downs | Drop-downs with one choice each (is, between, at least, match, in) | `SmartQuery` has one operator per rule; nothing else is offered rather than offering choices that do nothing | As designed by the stored format |
| 8 | Editing an existing smart folder (not drawn) | — | Title "Edit smart folder", button "Save"; rules, name, place and colour are saved as one undo step (a new smart folder with its colour too) | `Organiser::batch` (D-51) | **Resolved** (D-51) |
| 9 | Behind the dialogue | Screen 01's window | The implemented screen 01 window, with its deviations (above) | Shared | See screen 01 |
| 10 | "Add rule from current search" | Drawn enabled (the search field is empty in the mockup) | Greyed out while the search field is empty, with a tooltip | A button that does nothing is not offered | Minor |

## Screen 02: context menu (`02-context-menu-*.png`, implemented 14 December 2026)

**Built (component 4):** the menu in the window as drawn (`.menu`): New folder / collection / smart folder inside (only what the row's kind may hold), Rename (inline in the row), the one-click colour row (no colour, teal, amber, coral, violet, sky, gold, green, Custom…), Icon…, Description…, Move to ▸ (allowed destinations only), Duplicate, Collapse everything inside (outside the undo history, D-39), Delete… with "Audio files are never deleted" in the menu. The right-clicked row has a focus ring. Smart folders also get Edit smart folder…; collections have no "inside" items. Every action is one undo step. Shortcuts ⇧⌘N, ⌘D and ⌥← work on the selected row.

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | Rename shortcut ↩ | Shown | Shown; Return renames the selected row while the sidebar has the keyboard focus (a pressed row takes it), and keeps Phase 1's meaning elsewhere (it auditions the selected sample) | Phase 1's Return in the browser is kept | **Resolved** (D-51) |
| 2 | Description…, Delete…, Move to ▸ | The menu items only | A small dialogue in the approved dialogue style; a confirmation for Delete; an in-window submenu for Move to | The approved screens do not draw what these items open | Minor additions |
| 3 | Duplicate of a folder with virtual samples | — | Each virtual sample is copied independently by Stream C's recipe store (D-09), one undo step | D-09 | **Resolved** (D-51; it was refused until the app gave the Organiser the recipe store) |
| 4 | Behind the menu | Screen 01 | Screen 01 with its deviations | Shared | See screen 01 |
| 5 | "New collection inside" | Shown | Shown when the database has migration 9 (the comparison database carries the proposal); without it collections cannot be made and the item is left out | Collections need migration 9 | As designed |

## Screen 03: colour and icon (`03-colour-and-icon-*.png`, implemented 14 December 2026)

**Built (component 5):** the popover with its arrow at the row: ten colour squares (with the ring on the current one) and a hex field; built-in icons in four tabs with a word under each; "Your icons" (Sonic Vault's stored canonical copies) and Import PNG… (screen 09); the real-size preview of the sidebar row and the icon large; Remove icon and Done. Every choice applies at once as one undo step.

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | Instruments tab | Not drawn (Categories shown) | The categories that are sound sources (the Categories set without Loops, FX, Riser, Impact) | The mockup draws only the Categories tab | Minor |
| 2 | Your icons | Three examples | Up to five stored icons beside Import PNG… | Room in the row | Minor |
| 3 | Interface tab | Not drawn | 16 interface icons with words | As 1 | Minor |
| 4 | Your icons | Record, cassette, lightning | Record and cassette | Example content: the user icons stored in the scratch database | Example content |

## Screen 04: drag and drop (`04-drag-and-drop-{reorder,into,samples,deny}-1x.png`, implemented 14 December 2026)

**Built (component 3):** reordering and nesting by dragging a row (a teal insert line with a ring at the level it lands; the row fades in place), moving into a row (teal fill and outline; waiting 0.8 s on a closed row opens it; ⌥ copies), samples dropped from the browser or the Finder onto a folder or collection (a count badge; samples already there are skipped and said so), and refusals (coral outline, the no-entry icon and the reason in words). The drop planning uses the Organiser's kind rules and refuses cycles before release; Esc cancels. Every drop is one undo step.

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | The whole screen | A specification board: four sidebar fragments and captions | Each moment in the real window, one capture each | The board is a specification, not a window | Layout of the board only |
| 2 | Pointer | Arrow and no-entry pointer drawn | Not in the captures | The system draws the pointer | Screenshot only |
| 3 | Samples from the browser | The app's chip over the sidebar | The browser drags the original files, as in Phase 1 (for DAWs); over the sidebar the chip, badge and explanation are drawn; elsewhere the system's drag image shows | Keeps Phase 1's drag to DAWs and the Finder | Minor |
| 4 | ⌥ copy of a row | One step | One undo step | `Organiser::batch` (D-51) | **Resolved** (D-51) |
| 5 | Samples badge and explanation | Badge 3, "Add 3 samples to Breaks", "1 is already there and is skipped" | Badge 3, "Add 2 samples to Breaks", the same second line | The heading says how many are added; the mockup's "3" counts the one that is skipped too | Minor wording |

## Screen 06: saved searches (`06-saved-searches-*.png`, implemented 14 December 2026)

**Built (component 7):** the panel under the search field: save the current search by name or as a smart folder (screen 05); the saved searches in your order (drag the handle; Rename and Delete on the row under the pointer; choosing one runs it); recent searches; the note.

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | How it opens | Shown open | The magnifier at the left of the search field opens it | The mockup does not show how it opens | Minor; for the owner |
| 2 | Recent | Three searches | This session's searches (kept in memory, at most eight shown as five) | No stored history of searches exists yet | Minor; open |
| 3 | Summaries | Hand-written ("sub bass dark · under 2 s", "one-shots · not rated") | Written from the stored rules (words, categories, tempo, note, genre, rating, favourites); "under 2 s" and "not rated" have no rule in the stored format | Example content | Example content |
| 4 | Where the panel opens | Under the search field, from its left edge | Under the search field, from its left edge, which starts further right because of the Phase 1 scope control | Screen 01 deviation 8 | See screen 01 |
| 5 | The search field | "rolling" and three chips (Bass › Reese, Tempo 170–176, Note: F#) | The typed text and the chips the Phase 1 search bar makes from it ("Reese bass", "Tempo 170–176", "Note: F#") | The search bar is Stream A's Phase 1 component | Phase 1 element |
| 6 | A row being dragged | "Garage organ stabs" lifted, with the insert line | Not captured (the order is shown at rest) | The capture shows the panel's resting state | Screenshot only |
| 7 | Behind the panel | 128 Reese results | 0 results | Example content: the comparison catalogue has no rolling Reese in F# at 170–176 BPM | Example content |

## Screen 07: collection (`07-collection-*.png`, implemented 14 December 2026)

**Built (component 8 and, since 14 December, component 9):** a collection, or a folder or project without sub-folders, is listed in its saved manual order when no search words narrow it: the title (the collection's own icon and colour) or breadcrumb, "Order: Manual" (or a sorted view that keeps the saved order), the # column and drag handles (drag by the handle, or ⌥⌘↑ / ↓), virtual samples and not-found references as rows with their tags, the amber "<library> offline" tag, and the note under the rows; the inspector's Collection tab. Screen 01's deviations 2 to 4 and 6 are resolved by the same work.

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | Linked virtual samples, "Not found after restore" rows | Listed as rows with badges | Listed as rows in their saved place: a virtual sample with its own name, rating, length and note and the category of its source, the sky "Linked · in N places" tag when other folders use it; a reference from a restored backup dimmed, with where it was and the coral "Not found after restore" tag. Neither is a catalogue sample: selecting one plays nothing and the Sample tabs stay empty. A pending reference keeps its place (its handle does not move it) | Built 14 December. The example rows here are made in the scratch database by the screenshot driver (a virtual sample in Stream C's tables, as the tests make them, and one pending reference) | **Resolved**; playing a virtual sample needs Stream C's renderer |
| 2 | Inspector "Collection" / "Folder" tab | Contents, warning, Duplicate, Colour and icon, the note | As drawn (component 9): Contents (originals and virtual, linked with where, offline with which library, not found), the warning with "Find it…" (selects the first not-found row), Duplicate collection, Colour and icon… (screen 03), the note | Built 14 December | **Resolved** (tab row as screen 01 deviation 6) |
| 3 | "Play in order" | A button | "▶ Play in order" beside "Order: Manual" in the saved order: the rows play one after another through the app's audition (virtual samples rendered first, references not found skipped); it reads "■ Stop" while playing and stops when the person selects another row | Built with the app's single-sound audition; no playlist in the engine was needed | **Resolved** (D-51) |
| 4 | Top bar | "Collections" tab active | As drawn since 22 December: while Browse shows a collection the Collections tab is the highlighted one (a folder keeps Browse); the view switcher stays (Stream A; integration self-test) | — | **Resolved** (22 December) |
| 5 | Dragging a row | Floating chip and line | The chip (screen 04's: the row's icon in its category colour and its name) at the pointer, and the line | Built 21 December (`drawDragChip`, shared with screen 04) | **Resolved** (D-51) |
| 6 | The rows | Samples SSD files, one on the offline Archive HDD | Synthetic catalogue rows (the showcase library has only 15 files), all on the offline "Synthetic" library, so each carries the tag (in the rating's place: the list is narrower than drawn because of the Phase 1 rating column and inspector) | Example content | Example content |
| 7 | Title line | "Collection in My projects › Live sets · 18 samples" | Cut short ("… › Live se…") | The Phase 1 view switcher stays to the right of "Order" (screen 01 deviation 2) | Minor |
| 8 | Sorted view ("Order: Name") | — | Lists every row of the saved order by name: the catalogue samples exactly as the search engine orders them, virtual samples and references not found placed among them by name, with their tags. The saved order is not changed; rows cannot be dragged in this view | Built 22 December (`sv/virtual/SortedView.h`; the search engine is untouched) | **Resolved** (D-51) |

## Screen 08: backup and restore (`08-backup-and-restore-*.png`, implemented 14 December 2026)

**Built (component 10):** File > Back Up Organisation… (what is included, PNG icons optional with their count and size, one JSON file with a checksum) and File > Restore Organisation… (the check before anything changes: file, made by, integrity; groups and folders, collections and projects, smart folders and saved searches; how every reference was matched, with bars; the first references not found; the choice; the reassurance; Save this report…). Refusals of damaged and newer files read as drawn.

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | The choice | "Replace my organisation" first and chosen | "Add as a new group" first and chosen; Replace reads "Replace and restore" and always takes a safety backup first | Owner decision D-37 (2 December 2026), after the mockups | **As decided by the owner** |
| 2 | The whole screen | A board of three dialogues | Each dialogue in the window | The board is a specification | Layout of the board only |
| 3 | Restore of a very large organisation | — | Checked, restored, undone and redone on the organisation worker with its own connection (SV-R26): "Checking the backup: N of M sample references matched" while the check runs; during the restore the footer shows the stage and a bar, and Cancel becomes Stop (a stopped restore changes nothing); Undo and Redo of a large step run there too, with the status line saying so | The screens do not draw these states | **Resolved** 14 December; the progress states are a minor addition |
| 4 | Not found list | Three examples | The example backup matches everything | Example content | Example content |
| 5 | "Made" | "1 Dec 2026, 21:40 by Sonic Vault 0.2" | The backup's own time and version, written the same way (local time) | Example content | Example content |
| 6 | Backup dialogue, "Not included" | One line: audio files and analysis | Up to six lines: also virtual samples themselves with their recipes, saved versions and slice markers, Recently Deleted and the undo history, and what that means when restoring into another database. The dialogue is 78 px taller | Lead's instruction of 22 December 2026 while owner question Q74 is open: a backup must not omit things silently | Deviation, for the owner (Q74) |
| 7 | Restore report, the box under the choice | Always the green "Restoring changes only…" text, two lines | The same text while "Add as a new group" is chosen. With "Replace my organisation" chosen: an amber box stating that the current folders are backed up first and removed, and that virtual samples only they used stay in the library database, in no folder, not in Recently Deleted. The box is 20 px taller (three lines) | Lead's instruction of 22 December 2026: nothing lost silently (behaviour pinned by a test; Q6 open) | Deviation, for the owner (Q6) |

## Screen 09: icon import (`09-icon-import-*.png`, implemented 14 December 2026)

**Built (component 5):** after Import PNG… the file is checked completely before anything is stored and shown at the sizes the app uses (sidebar row, selected row, drop target) with what was checked; Use icon stores Sonic Vault's canonical copy in its data folder and applies it; a refusal shows its title and reason, and the chosen file is never changed.

| # | Where | Mockup | Implementation | Why | Status |
|---|---|---|---|---|---|
| 1 | The whole screen | A board: the dialogue and six refusal cards | The dialogue in the window; a refusal in the same card style, one at a time | The board is a specification | Layout of the board only |
| 2 | Refusal wording | Written per case | As drawn for all six cases (`virt::png::refusal`): the file's name, then the measured size and the limit ("logo.png is 3000 × 3000 px. Icons can be up to 1024 × 1024 px."), or the kind of damage found and "so it may be incomplete" | The sizes and the kind of damage are the checker's own | **Resolved** (D-51) |

No major deviation was built; none is proposed in this increment.

## Additions not drawn by any approved screen (D-51, 15 December 2026)

These complete authorised functionality (D-09, doc 10, AV-7) in the approved style. Each is an owner question for the final implementation approval (`docs/parallel/owner-questions/B.md`). None changes a Phase 1 baseline.

| # | Where | What | Built from | Owner question |
|---|---|---|---|---|
| A-1 | Inspector, Info tab of a selected virtual sample | Its own name, rating, favourite, colour and notes, editable (each one undo step, refused while an organisation job runs); where it comes from; saved versions; how many places use it; Open in editor; the reassurance | The Folder tab's boxes (screens 01, 07), Phase 1's stars and heart, screen 02's colours | B-2 (preview `virtual-info.png`) |
| A-2 | Browser, right-click on a row of a saved order | Move to ▸, Copy to ▸ (independent copy for a virtual sample, D-09), Add linked reference to ▸, Make independent here (D-09), Look for It Again (a reference not found after restore), Remove from "<folder>" (also Delete or Backspace), Open in Editor ⌘E | doc 10 §2, D-09; screen 04's "the context menu offers keyboard alternatives" | B-3 |
| A-3 | File menu | Export Collection… and Import Collection… (portable collections, doc 10 §5); the import asks first in the approved dialogue style | Screen 08's menu items and dialogue style | B-10 |
| A-4 | Sidebar row "Recently deleted" (while it holds anything) and its dialogue; "Move to Recently Deleted" in a virtual row's menu | Deleted virtual samples with Put Back and Delete Now… (asked first); doc 10 §2, built with B-4's recommended answer (b) as provisional | The dialogue style, a sidebar row | B-4 |

