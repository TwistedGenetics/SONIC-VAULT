# Building the approved Groups, Save & Add and Pack Name screens (D-61)

Approved by the owner on 23 December 2026, 17:28 UTC: mock-up version 3 (`docs/beta/0.2.0-test-1/poc/`, open `groups-save-and-add.html`) **with the choices it shows**,
and the directive D-59. The mock-up shows *behaviour and arrangement*; colours, type, rows and controls are the app's own approved ones. `GROUPS-SAVE-ADD-CONTRACT.md`
holds the data rules, section 8 the layout. Where D-59 section 4 says "own workspace with a navigation entry", the owner's later words of 17:17 hold.

## The owner's choices
1. A collection inside a divider is shown in Groups **and** in the Collections tab. The Collections tab stays.
2. A sample dropped on a divider: the app **asks for a new folder** in it; a divider holds no samples.
3. Save & Add **replaces** the "Save as new variation" section, so there is one way to save a new version.
4. Double-clicking an original **starts a new edit of it** and lists its edited versions at the top (SV-ENG-007: switch it on). An edited sample opens with its own recipe.
5. Dragging samples between Groups folders **moves** them; with Option it copies. From a library it always adds a reference.
Also approved in it: both folder lists stay in view while a sample is edited.

## Architecture (lead)
- **Two lists, one model.** The results state of `AppModel` (source, query, rows and pages, manual and smart rows, current row, selection set, counts, scroll) becomes one
  `ListState`; the model holds two: `ListId::library` and `ListId::groups`. Existing accessors act on the list in scope (`AppModel::ListScope`, message thread only, nested
  safely), otherwise on the **active** list: the one clicked last. The inspector, rack, audition bar, keys, menus and Command-E follow the active list. Choosing in
  one list clears the other's selection. Worker results carry the list they belong to. One implementation of `Browser`, made twice.
- **An upper list that behaves exactly as today** whenever Groups is closed: every accepted check of `3e40c8d6` must pass unchanged.
- `GroupsPanel.{h,cpp}`: the lower-left tree, from `areaTree` (contract section 2), only visible rows drawn. The `Sidebar` keeps Libraries, searches and Favourites.
- `MainComponent`: one horizontal bar across both sides; share, list width and open/closed kept with the panel layout (additive; an old settings file still loads).
- `SaveAndAddSection.{h,cpp}` and `DestinationPicker.{h,cpp}` in the editor. The editor's content is **docked** over the sample lists and the inspector when that area holds its
  smallest layout; otherwise, or by a "Separate window" button, it is today's window. Several editors stay possible as today.
- Pack Name in `ExportSheets`; `LibraryDrop.{h,cpp}` for Finder folders on Libraries, over the finished `AddFolders`.
- No schema change is expected. If one is needed: stop and tell the lead.

## Who owns what (one writer per file)
| Stream | Branch (base `4fbac8e6`), worktree | Files |
|---|---|---|
| L: two lists and layout | `integration-work/d59-gui-lists`, int-E | `AppModel.*` (list state), `Browser` in `Panels.*`, `MainComponent.*`, `Selection.h`, `Inspector.*` hooks |
| G: Groups tree | `integration-work/d59-gui-groups`, int-B | new `GroupsPanel.*`, `Sidebar` in `Panels.*`, `Organisation.*` incl. icon limits (8192 px, 20 MB) and texts |
| S: Save & Add | `integration-work/d59-gui-save-add`, int-C | new `SaveAndAddSection.*`, `DestinationPicker.*`, `EditorHost.*`, `modules/sv_editor/gui` |
| X: Pack Name, Finder drop | `integration-work/d59-gui-export`, int-F | `ExportSheets.*`, new `LibraryDrop.*` |

`Main.cpp`: only the lines that connect a stream's own part; self-tests in the stream's own file. Anything else in another stream's file: ask its owner by the lead.
G's first commit is the header of `GroupsPanel` (constructor taking `AppModel&`, `onChoose(node)`, `reveal(node)`, `setOpen/isOpen`, `springOpenForDrag`), so that L can place it.
L's first commit is the interface of `ListId`/`ListScope`, before the move of the state.

## Finished means
Each line of the mock-up's 13-step guide works in the real app, shown by a self-test that acts as a person does (real mouse and drag events) and by pictures at 1280x800, 1440x900 and 1920x1200
and at interface sizes 100 % and 150 %; 5,000 folders and 100,000 samples stay fluid (no message-thread stall over 50 ms, measured); keyboard use and focus order; layouts and sizes
kept over a restart; the accepted 48 checks' self-tests unchanged. Existing pictures that must change are listed for the owner; no baseline is replaced.
