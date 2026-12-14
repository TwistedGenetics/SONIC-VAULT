# Organisation GUI: implementation against the approved mockups (D-34, D-42)

These are side-by-side comparisons for the owner's final implementation approval. **They are not screenshot baselines.** The approved Phase 1 baselines (`tests/gui/baselines/`) are unchanged. With the organisation GUI built in, the Linux renderings still match them exactly: 7 of 7 PASS, mean difference 0.0, checked locally on 2 December 2026 and again on 14 December 2026 with screen 05 built in (Review 03 package §7).

- `NN-name-1x.png`: the approved mockup (left) beside the implementation (right), both at 1600 × 1000.
- `NN-name-2x.png`: the implementation rendered at 2x (3200 × 2000, Retina). The mockups exist at 1x only, so the mockup is enlarged smoothly and labelled as such.
- `NN-name-difference.png`: the per-pixel colour difference of the two at 1x, three times brighter. It is a finding aid: it lights up every difference, including example content.

**How they are made** (Linux, Xvfb, from the worktree): `xvfb-run -a design/organisation/compare/make_compare.sh BUILD_DIR WORKDIR`.
- The script generates the showcase audio and the mockup's named breaks (copies of the generated Amen break), plus an "Archive HDD" library that is then taken offline.
- It tops the catalogue up to the mockups' 214,388 samples with synthetic rows (no audio).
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
| 2 | Content area: breadcrumb, "Order: Manual", # column and drag handles, the note under the list | Drawn | Phase 1 list ("6 results in Breaks"), no handles | The collection view (component 8 of the plan) is not built yet | To be built |
| 3 | Content area: row order | Folder order (Amen, Rolling, Ghost, Dusty, Think, Tight) | Alphabetical | Same: the Phase 1 browser sorts collections by name; component 8 shows the folder's manual order | To be built |
| 4 | Content area: Archive HDD offline badge | Amber "Archive HDD offline" | Row dimmed, no badge | Same (component 8) | To be built |
| 5 | Content area: categories, lengths and ratings of the breaks | All "Breakbeat", varied lengths, star ratings | Two named "Snare" and "Ride" from their names; all 5.65 s; no ratings | Example content: the extra breaks are copies of one generated break, analysed from their names | Example content |
| 6 | Inspector | Folder tab: Appearance, Contents, Description and the references note | Phase 1 sample inspector (Info tab) | The Folder and Collection inspector tabs (component 9) are not built yet | To be built |
| 7 | Rail | Folder icon highlighted | Libraries icon highlighted | The Phase 1 rail does not follow a selected folder; this is Stream A's component, to be agreed with the lead | Open |
| 8 | Top bar | No scope control | "Collection: Breaks" scope control | Phase 1 shows the browsing scope there (approved Phase 1 element); to be agreed with the owner | Open |
| 9 | Audition bar | C2–C7, no note | C1–C6, "Keyboard and MIDI playback arrive in Phase 3", volume | The approved Phase 1 audition bar differs from the organisation mockups' drawing; not Stream B's component | Open |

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
| 4 | "Put it in" | Group icon before "Smart folders" | Text only; nested places indented | JUCE's combo box draws text only; the icon would need a custom combo | Minor; open |
| 5 | Name field | Text caret drawn | Focus ring drawn, no caret in the screenshot | An offscreen snapshot has no keyboard focus; in the application the caret shows | Screenshot only |
| 6 | "Colour and icon…" | Opens the colour and icon popover (screen 03) | Opens an interim menu of the six token colours (no green, pink, custom colour or icons) | Screen 03 is not built yet | To be built (screen 03) |
| 7 | Operator fields | Drop-downs | Drop-downs with one choice each (is, between, at least, match, in) | `SmartQuery` has one operator per rule; nothing else is offered rather than offering choices that do nothing | As designed by the stored format |
| 8 | Editing an existing smart folder (not drawn) | — | Title "Edit smart folder", button "Save"; rules, name, place and colour are saved as up to four undo steps | The Organiser records each kind of change as its own step | Minor; open (one combined step would need an Organiser batch) |
| 9 | Behind the dialogue | Screen 01's window | The implemented screen 01 window, with its deviations (above) | Shared | See screen 01 |
| 10 | "Add rule from current search" | Drawn enabled (the search field is empty in the mockup) | Greyed out while the search field is empty, with a tooltip | A button that does nothing is not offered | Minor |

## Screens not built yet (GUI plan components)

| Screen | Component | Status |
|---|---|---|
| 02 Context menu (colour row, rename, description, move to, duplicate, collapse everything inside, delete) | 4 | Not built. An interim right-click menu offers only the smart folder items (Edit smart folder…, New smart folder inside…); a group's "+" menu creates folders, collections, projects, groups and smart folders |
| 03 Colour and icon popover | 5 | Not built (interim colour menu in screen 05) |
| 04 Drag and drop feedback | 3 | Not built |
| 06 Saved searches menu | 7 | Not built |
| 07 Collection view (manual order, badges, pending items) | 8 | Not built (screen 01's deviations 2 to 4 and 6 depend on it) |
| 08 Backup and restore dialogues | 10 | Not built (the engine, C7 and D-37 are done and tested) |
| 09 Icon import | 5 | Not built (the engine is done and tested) |

No major deviation was built; none is proposed in this increment.
