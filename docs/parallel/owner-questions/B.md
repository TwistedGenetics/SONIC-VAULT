# Stream B (library organisation): open owner questions, 15 December 2026

This file is for the lead's consolidated package (D-51). Each question has the same parts: the question, the
options, a recommended answer with the reasons, what is paused until it is answered, and a preview image where
one helps. Decisions already in the decision register (D-01 to D-51) are not asked again. Those that shape the
questions below:
- D-09: copies of virtual samples are independent by default;
- D-34 and D-42: the nine organisation screens are approved and authorised;
- D-37 to D-39: restore adds a group by default, smart folders match All or Any, collapsing is not an undo step;
- D-40: slices are independent, non-destructive virtual samples.

The images are in `docs/parallel/owner-questions/B/`. None of them is a screenshot baseline.
- Most are crops of the implementation half of the side-by-side comparisons in `design/organisation/compare/`
  (Linux, Xvfb, the comparison catalogue's synthetic rows; method in that folder's README).
- `virtual-info.png` is rendered by the integrated app's `--integration-selftest` (step D-51).

Nothing below stops other organisation work. Each question pauses only the feature it names, and most pause
nothing: the recommended answer is in use until you decide.

---

## Slices (D-40)

### B-1. Stream B's three provisional slice defaults

- **Question:** should the three defaults that no approved design fixes be kept?
  1. A slice's name.
  2. What a marker becomes when it is moved together with its slice.
  3. The most markers one sample may have.
- **Options:**
  1. Names: this is Stream C's question **C-10**, with the same options ("<name> S01", "<name>_s01",
     "<name> slice 1"). One answer there covers both streams.
  2. A marker moved with its slice ("save a new version of that slice"):
     - (a) it becomes a `user` marker, and its detector's sensitivity and strength are cleared (in use);
     - (b) it keeps its detector and values.
  3. The limit per sample:
     - (c) 4,096 markers (in use);
     - (d) 16,384;
     - (e) no limit.
- **Recommended: C-10 (a), and (a) and (c) here.**
  - (a) A person placed the marker at its new frame. The detector's strength described the old frame, so
    keeping it would misreport where the marker came from (rule 4: user data is marked as the user's).
    Detection never moves or removes it.
  - (c) One slice command is one undo step. 4,096 markers keep that step far below the 16 MiB step bound.
    4,096 is more than a 10-minute recording sliced every 150 ms. This is a design bound, not a measurement.
- **Paused until answered:** nothing. The defaults are in use and can be changed without touching stored data.

---

## Virtual samples in the organisation (D-09, doc 10)

### B-2. The virtual sample's Info tab (AV-7)

- **Question:** should the Info tab of a selected virtual sample be approved as built? No approved screen draws
  it. It replaces Phase 1's sample Info, which shows nothing for a virtual row.
- **What it shows:**
  - its name and a sky "Virtual" tag, as the browser's rows have;
  - where it comes from (the original file, and the virtual sample it was made from, for example the sliced
    break);
  - a box with Name (editable), Rating (Phase 1's stars), Favourite (Phase 1's heart), Colour (screen 02's
    one-click colours), its saved versions, and how many places use it ("Linked · in 2 places" in sky);
  - Notes;
  - Open in editor (⌘E);
  - the reassurance that the original audio file is never touched.

  Each change is one undo step. Each is refused while an organisation job runs (SV-R26). For a linked
  sample, it says the change shows in every place.
- **Options:**
  - (a) approve as built;
  - (b) approve, and also show its colour in the browser row (Stream A's browser draws no colour for any row
    today);
  - (c) change named parts.
- **Recommended: (a).**
  - It reuses approved parts only: the Folder tab's boxes (screens 01 and 07), Phase 1's stars and heart, and
    screen 02's colours.
  - It fills the gap the integration found (AV-7).
  - (b) would change Stream A's approved browser rows for all samples; that is a separate decision.
- **Paused until answered:** nothing (in use).
- **Preview:** `B/virtual-info.png`.

### B-3. The commands of a row in a folder or collection

- **Question:** should the right-click commands of a row in a folder's, collection's or project's own order be
  approved as worded? No approved screen draws them. Screen 04 says "the context menu offers keyboard
  alternatives" to dragging; doc 10 §2 and D-09 define what they do.
- **The commands:**
  - **Move to ▸** and **Copy to ▸**: every folder, collection and project, with its path. A copied virtual
    sample is a new, independent one (D-09), and the item reads "Copy to (independent copy)".
  - For a virtual sample: **Add linked reference to ▸** (D-09's third operation), and, when it is linked,
    **Make independent here** (D-09's "convert to independent").
  - For a sample not found after a restore: **Look for It Again**.
  - **Remove from "<folder>"** (also the Delete key), followed by "Removes the reference only. Audio files are
    never deleted."
  - For a virtual row: **Open in Editor ⌘E**.

  Each is one undo step, named after what it did, for example "Remove “Amen S01” from “Chops”".
- **Options:**
  - (a) approve as worded;
  - (b) change the wording of named commands;
  - (c) also drag rows from the list onto a sidebar folder to move them (⌥ to copy). Doc 10 §2 describes this.
    The browser's drag today offers the original files to DAWs and the Finder (Phase 1), so dragging onto a
    folder adds a sample there instead of moving it.
- **Recommended: (a) now, and (c) as follow-up work.**
  - The menu reaches every operation from the keyboard and mouse today.
  - (c) changes what a Phase 1 drag does when it ends on the sidebar, so it should be confirmed first.
- **Paused until answered:** dragging rows between folders (c). The menu works now.

### B-4. Deleting virtual samples, and "Recently deleted" (doc 10 §2)

- **Question:** how should virtual samples be deleted and restored? Doc 10 §2 describes this, but no screen
  draws a "Recently deleted" place, and the app has none. Doc 10 says:
  - "Delete virtual folder: … virtual samples that are no longer referenced anywhere move to **Recently
    deleted** for 30 days";
  - "Delete virtual sample: `trashed_at` set; restorable".
- **Options:**
  - (a) as doc 10: a "Recently deleted" row in the sidebar listing deleted virtual samples, with Put Back and
    Delete Now; deleting a folder moves the virtual samples only it used there; after 30 days they are deleted
    for good (recipes and audio are never affected);
  - (b) as (a), but nothing is deleted for good automatically: only Delete Now does that;
  - (c) as today: deleting a folder removes its references only, and the virtual samples stay reachable from
    their original in the editor. No way to delete a virtual sample.
- **Recommended: (b).**
  - It keeps every virtual sample recoverable until you say otherwise.
  - Slices and editor variations are often in no folder, so an automatic 30-day deletion could remove work
    you still reach from the editor.
- **Built provisionally as (b)** (the lead, 15 December 03:26: reversible, so built with the recommended answer):
  - a virtual row's menu has Move to Recently Deleted;
  - the sidebar shows "Recently deleted" while it holds anything, and opens its list;
  - Put Back is one undo step and restores everything exactly; Delete Now asks first and is permanent;
  - deleting a folder moves the virtual samples only it used there, except a slice whose marker still points at
    it;
  - nothing is deleted automatically.

  If you choose (a), a 30-day removal is added; if (c), the commands are removed. Stored data needs no change
  either way.
- **Paused until answered:** nothing.

### B-5. What an independent copy keeps (D-09)

- **Question:** when a virtual sample is copied, what does the copy keep? This covers Copy to, ⌥-drag, and
  Duplicate of a folder or collection.
- **Options:**
  - (a) the same name, rating, favourite, colour and notes, and the same lineage (it is the original's
    sibling: it is "made from" what the original was made from). This is in use;
  - (b) as (a), with " copy" added to the name;
  - (c) as (a), but it is recorded as made from the original.
- **Recommended: (a).**
  - A copy usually goes to another folder, where the same name reads naturally, as Finder does across folders.
  - Lineage (c) would make a copy look like an edited variation in the editor's list of the original's
    virtual samples.
- **Paused until answered:** nothing (in use).

---

## The approved screens: details for the final implementation approval

### B-6. Smart folders: the All / Any choice (screen 05, deviations 1 and 2; D-38)

- **Question:** is the "match [all ▾] / [any ▾] of these rules" choice, placed inside the heading's sentence,
  approved? With Any chosen, the equivalent searches are joined by "or".
- **Options:**
  - (a) approve as built;
  - (b) a separate All / Any switch above the rules.
- **Recommended: (a).** The sentence reads as the approved mockup when "all" is chosen, and the control sits
  where the choice is made.
- **Paused until answered:** nothing.
- **Preview:** `B/smart-folder-any.png`.

### B-7. Saved searches open from the magnifier (screen 06, deviation 1)

- **Question:** the approved screen shows the saved-searches panel open but not how it opens. Is the magnifier
  at the left of the search field the right place?
- **Options:**
  - (a) the magnifier (built);
  - (b) a separate "Saved" button beside the field;
  - (c) a menu item only (Search > Saved Searches…).
- **Recommended: (a).** It needs no new control and sits where the eye already is when searching.
- **Paused until answered:** nothing.
- **Preview:** `B/saved-searches.png`.

### B-8. Phase 1 elements in the organisation screens (screen 01, deviations 7 to 9)

- **Question:** the organisation mockups drew three things differently from the approved Phase 1 window, which
  the built screens keep:
  - the rail highlights Libraries, not the selected folder;
  - the top bar keeps Phase 1's scope control ("Collection: Breaks");
  - the audition bar keeps Phase 1's keyboard range and note.

  Should these stay as Phase 1 has them?
- **Options:**
  - (a) keep Phase 1's elements;
  - (b) follow the organisation mockups.

  These elements are Stream A's components.
- **Recommended: (a).**
  - They are approved Phase 1 elements, and the Phase 1 baselines (7 of 7) stay identical.
  - The organisation mockups did not intend to change them.
- **Paused until answered:** nothing.
- **Preview:** `B/sidebar-phase1-elements.png`.

### B-9. The organisation defaults still open from the approval package (questions 1, 2, 6, 9, 12)

- **Question:** should the defaults in use be confirmed? Each is listed with its current setting.
  1. A collection is flat (an ordered list with no sub-folders; folders nest). Yes.
  2. Nesting is limited to 16 levels. 16.
  3. Imported PNG icons: 16 to 1024 px a side, at most 2 MB, interlaced PNGs refused, and every icon stored as a
     re-encoding Sonic Vault writes. As stated.
  4. Ratings, favourites and notes in an imported portable collection are listed in the import report with both
     values, never applied. Listed, not applied.
  5. Folders with the same name side by side are allowed; pickers and menus add "(2)" and the path. Allowed.
- **Options:**
  - (a) confirm all five;
  - (b) change named ones.
- **Recommended: (a).** Each is implemented and tested as stated (stream doc, Review 03 package §7).
- **Paused until answered:** nothing.

### B-10. Portable collections (`.svcollection`, doc 10 §5): where they are exported and imported

- **Question:** no approved screen draws where exporting and importing a portable collection live. They are
  built as File > Export Collection… and File > Import Collection…. Is that approved?
  - Export Collection… writes the browsed folder, collection or project with everything in it. It is metadata
    only, never audio, and never written inside a sample library.
  - Import Collection… checks the file and asks before anything changes, in the approved dialogue style. The
    question says how many folders and samples it holds, how many were found (by audio, by library and path,
    by name and size), and that those not found are kept as "Not found after restore". The file's ratings,
    favourites and notes are listed, never applied. Then the collection is added at the top level as one undo
    step.
- **Options:**
  - (a) approve as built;
  - (b) also offer both in the sidebar's right-click menu (screen 02), and let the import choose where it goes;
  - (c) give the import the full screen 08 restore check (boxes and bars) instead of the shorter question.
- **Recommended: (a), with (b) as a small follow-up.**
  - It reuses approved parts (the File menu beside Back Up Organisation…, and the dialogue style).
  - Doc 10 §5 asks for "metadata only" and "includes audio" to be labelled. Only "metadata only" exists, and the
    export's title says so. A self-contained archive with audio is not built: it copies audio files and needs
    its own size warning.
- **Paused until answered:** nothing in the metadata-only export and import. Not built: the archive that
  includes audio.

### B-11. Remembering recent searches between sessions (screen 06, deviation 2)

- **Question:** screen 06 lists "Recent" searches. Should they be remembered when Sonic Vault is closed and
  opened again? Today they last for the session only: at most eight are kept, five shown.
- **Options:**
  - (a) remember the last eight in the app's own settings file (on this Mac, never inside a library or a
    backup), with "Clear recent searches" at the end of the list;
  - (b) session only (as built).
- **Recommended: (a).** It is what the screen implies, and the clear command keeps it in your hands.
  A search history is personal data, so it is asked rather than assumed.
- **Paused until answered:** remembering them; the list itself works.
