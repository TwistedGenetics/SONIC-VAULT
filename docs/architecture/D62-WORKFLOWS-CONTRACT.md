# D-62 contract: approved workflows and the width defect

Base for every stream: `1c54aa3e`. Design: [owner-approved designs](../parallel/review-05/owner-approved-designs/README.md) (pictures are illustrative; the app's theme, fonts, icons and layout stay). Rulings: [Review 05](../parallel/review-05/INDEPENDENT-REVIEW-D61-OWNER-RETEST.md). Instruction: [D-62](../parallel/owner-instructions/2026-12-24-review-05-and-approved-workflows.md).

No schema change (14). No reference picture is re-captured: list the ones that would change. The owner's 20 passes keep their tests, with unchanged assertions; where the approved design changes what a test looks for, the changed line is named in the stream's record.

## Stream G: Groups and pack export (`integration-work/d62-groups`)
Owns `app/gui/GroupsPanel.*`, `OrgNodes.*`, `ExportSheets.*`, `modules/sv_export`, `GroupsSelfTest.*`, `PackDropSelfTest.*`; in `Organisation.*` the icon popover only.
1. A + on the right of every divider and every folder that may hold folders, beside the dots, both always visible. It makes a folder in exactly that node, opens the way to it and asks for its name; one undo step. Never the root, whatever is chosen. Rows that cannot hold folders have no +. Name, count, + and dots never overlap at the narrowest list; keyboard and tooltip too.
2. "Export as sample pack…" in the menu of dividers and folders: everything below, edited samples rendered from their saved recipes. Pack name filled in from the node and editable. The existing window and preflight are used. Folders kept (default) or flat, chosen in that window. The number of files, name clashes and missing or offline sources are shown before anything is written. "Export folder structure…" is not built (design README §2).
3. Folders opening during a drag exist (90 + 740 ms). Prove them: collapsed divider, nested collapsed folders, several samples, edited samples, files from Finder, the editor's tile, moving a folder; the drop target survives the rows moving; what was opened and not used closes again; scrolling at the edges. Correct what fails.
4. The icon popover says that a square, transparent PNG of 512 x 512 is a good size. The limits do not change.

## Stream S: Save & Add destination (`integration-work/d62-destination`)
Owns `modules/sv_editor/gui/SaveAndAddSection.*`, `modules/sv_editor/*/SaveAndAdd.*`, `app/gui/EditorSaveAndAdd.cpp`, `SaveAndAddSelfTest.*`, `modules/sv_virtual/*/Destinations.*`.
1. The chooser shows the tree as Groups does: dividers as headings, folders indented, chevrons, own icons and colours, search, scrolling. Recent destinations stay on top. Collections and Pack projects are their own closed or open sections.
2. A + on every row that may hold folders. The new folder is only planned: it is made with the save, in the same undo step. Cancel leaves nothing behind.
3. The chosen destination is highlighted and its full path shown. Choosing saves nothing; the existing Save & Add button confirms.
4. The dots of the picture would repeat the Groups menu inside a chooser: not built; recorded as a question for the owner.
5. The two known faults of the Mac self-test (time limit of the keyboard step, window comparison on a small display) corrected without weakening an assertion.

## Stream E: editor, playback, storage, width (`integration-work/d62-editor`)
Owns `app/gui/EditorHost.*`, `EditorWindowA.*`, `app/gui/AppModel.*`, `modules/sv_engine`, `modules/sv_dsp`, `modules/sv_render`, the width self-test and tools, and in `app/Main.cpp` the opening of the editor.
1. **Width first (SV-BETA-002).** Lead's finding, by reading only: opening the editor does not stop the browser's sound, and `EditorHost::transportPlaying()` is false while that sound plays, so edits change nothing that is heard. With Repeat on, the original goes on for as long as one listens. Reproduce it at the simulated device's output, before any correction. Then look for the other ways in which the original is heard while a person edits (Space or a list key in the docked editor, preview on selection, a held key, one Repeat setting for both). Follow Review 05 §3; do not change the formula. If the reproduction fails, say so.
2. Entering the editor stops the browser's sound and its notes; the editor opens stopped. Docked, separate window, already open and brought forward, and from every place that opens it.
3. Open Original (a new edit; unsaved changes are kept and the first editor stays), Locate Original (in the library list), Reveal Original in Finder. A missing or offline file says why. "Source read-only · unchanged" only if it is checked, not merely written.
4. Storage: the editor and Preferences say where edits live (the library's database, no audio copy), where dragged audio is kept, how much it takes, and that Ableton may depend on it; Show in Finder. Nothing is deleted or moved. Exports are the person's own files.
5. For the diagnostic report: device name, its channel count and rate, and what played last (browser or editor, processed or original).
Side meter, low-side notice and peak warning are not approved: not built, asked.

## Shared
`app/Main.cpp`, `EditorWindowA.*` and `CMakeLists.txt`: small marked hooks by the others, named in the report. The lead merges, runs everything on the joint tree, and writes the package for ChatGPT.
