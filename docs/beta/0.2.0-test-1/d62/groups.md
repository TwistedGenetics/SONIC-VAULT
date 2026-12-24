# D-62, stream G: Groups and pack export

Branch `integration-work/d62-groups`, base `1c54aa3e`. Measured in the lead's Linux workspace under a virtual display, not on a Mac.

## 1. A plus on every divider and folder
- **Wanted:** a new folder in exactly the row whose plus is clicked. Before, the only plus was in the heading; it offered the chosen row or a new divider.
- **Change:** `GroupsPanel.cpp` `partsOf`, `plusAt`, `mouseDown`, `mouseUp`, `tipAt`. Plus and dots are always drawn. A row that can hold no folder (collection, smart folder) has none; its place stays empty, so the counts stay in line. A double-click makes one folder, not two. Pressed and let go elsewhere, it does nothing. Tooltip "New folder in “Next Track”"; the keys are still Shift-Command-N on the chosen row, and the tooltip of that row says so.
- **One undo step:** making and naming were two steps. The name typed right after making a node now goes into the step that made it: `Organiser::nameNew` (sv_virtual, new, 25 lines; no schema change). It holds for every way of making something in Groups, not only the plus.
- **Room:** the plus takes 24 points of each row. At the narrowest list the indentation is at most 18 points (was 24) and the count gives way first, as before. The full name is in the tooltip.

## 2. "Export as sample pack…"
- **Wanted:** in the menu of dividers and folders. Before: dividers had no export, folders had "Export…". Collections, smart folders and projects keep "Export…".
- **Change:** `OrgNodes.cpp` `nodeMenuItems`; in the export window, "Keep the folders" (as before) or "All in one folder" above the list of files, for a divider, a folder, a collection, a project and a library folder. A target whose profile asks for its own layout shows that one, and can be changed.
- **Fault corrected:** the check said "No name clashes" also when names were changed to stay apart (`ExportSheets.cpp`, it counted only the code of the setting "Stop"). It now gives the number and the new names. Red before, green after.
- **Fault corrected:** "All sources are available" was read from the last scan. The disk is asked now (`ExportService.cpp` `unavailableItems`), each sample is named with the reason: its file is missing, its library is not connected, or the last scan did not find it.
- **New, from the design's "resolve missing/offline sources explicitly":** one missing file refused the whole pack, with no way on. "Leave it out" / "Leave them out" is the person's choice, off by default, can be taken back, and is said in the window, the manifest and the report. The export stays refused otherwise.
- An empty folder is not written, as before; the window now says so.

## 3. Folders that open during a drag
- **Proved to work as they were:** closed divider, then the closed folder in it, with two samples of the library, an edited sample from Groups, a tile with the editor's own drag data, and a folder of the tree (each opens in under 0.9 s, not before 0.7 s); a file from Finder (existing steps). The way to where it was dropped stays open; what was opened and not used closes; Escape closes it; the edges scroll.
- **Two faults found and corrected** (`GroupsPanel.cpp` `dragTo`, `targetRow`, `tick`), each red before and green after:
  1. *The sample could go into the wrong folder.* When a closed folder near the lower edge opened, the list moved up to show what is in it, and the pointer then lay over another row. Let go without moving, it went into that one. Now the folder that opened stays the target until the pointer moves by more than 3 points, and the edge does not scroll meanwhile.
  2. *Moved slowly, no further folder opened.* The pause after opening ended only when one mouse event was more than 1 point from the last one. It is now counted from where the folder opened.

## 4. The icon popover
"best: square, transparent PNG, 512 × 512 px · up to 8192 px, 20 MB". The limits are unchanged.

## Tests
@@TESTS@@

Assertions of accepted tests: none removed or weakened. `partsApart()` also requires the plus to touch nothing, and the words of its two checks say so.

Pictures that change (none re-captured): every picture with Groups in view (plus and dots on each row); the export window of a node (layout choice, one list row less); the row menu of a folder or divider; the icon popover.

## Not verified
- On a Mac: nothing. A real drag from Finder and the editor's real tile across two windows are the system's; the tests use JUCE's own drag with the same data.
- The folder window behind "Choose…" cannot be worked by a test; the destination was set directly.
- A library on a drive pulled out was imitated by renaming its folder.
- Stopping a ZIP was tested once the archive was begun, not at a later entry.

## Owner retest
1. In Groups, click the plus at the right of any divider or folder, type a name, press Return. The new folder is in that row. Edit > Undo takes it back.
2. Right-click a divider, choose "Export as sample pack…", choose a folder, press Export. Try "All in one folder" as well.
3. Close a divider that has folders. Drag samples onto it and hold still for about a second: it opens. Go on to a folder inside and let go.

## Questions
1. Owner: an empty folder is not written into the pack. Is that right?
2. Owner: with "All in one folder", a sample that is in two folders is written twice (the second as `_2`), and pack QA warns of it. Once would be possible.
3. Reviewer: is `Organiser::nameNew` accepted (it rewrites the newest undo step, only when that step made the node, nothing is to be redone and the row is as the step left it)?
4. Reviewer: folders deeper than 64 levels are refused by the export; Groups allows 256.
