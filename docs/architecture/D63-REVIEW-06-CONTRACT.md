# D-63 contract: Review 06, the blocker, seven owner decisions, seven technical findings

Base for every stream: `integration-work/d62-lead` at `05ec99c9`. Sources: [Review 06](../parallel/review-06/INDEPENDENT-REVIEW.md), [owner's decisions R06-01 to 07](../parallel/owner-instructions/2026-12-24-review-06-decisions.md). In force as before: schema 14, no reference picture changed, originals read-only, no test weakened, nothing on GitHub Actions or a Mac. A new look goes to ChatGPT as a picture before it counts as settled.

## Stream I: saved state, undo, keyboard, windows (`integration-work/d63-integrity`)
Owns `EditorHost.*`, `EditorSaveAndAdd.cpp`, `Organisation.*` (questions), `sv_virtual/Organiser.*`, `sv_editor/EditorDocument.*`, `MainComponent.*`, menus and quit in `Main.cpp`, `SaveAndAddSelfTest.*`.
1. **Blocker.** `confirmQuit` leaves out editors by `unsaved()` before it refreshes them. The decision "nothing to save" is read from the library at that moment: the exact edited sample exists and is not deleted, and its recipe and slice markers are what the editor shows. Never from a step number, a label, a cached list or the half-second look. Every way out: close, quit, another sample opened in the same editor, a variation opened, the library closed or restored. Also a plain Save or Save As undone, or the edited sample deleted, in the main window. If the library cannot be read, the answer is "not saved". Red on the old code first, then green: Undo then Quit at once; the same label and a number used again; another edit of the same source; quick undo and redo; several editors; Cancel keeps every edit in every editor. "Not saved" shown when everything is saved is a fault too.
2. Finding 3: `nameNew`: the order of undo with other changes between, metadata steps, a rollback in the middle; a later renaming stays its own step.
3. Finding 5: `keepKeyboard` only while its question is active, visible and in front, and not after the person moved the keyboard on purpose: Tab, Shift-Tab, Cancel, Escape, the selected text and caret, a second question, an inactive window.
4. R06-01: Space plays and stops in the editor, docked and separate; text fields, questions and controls that use Space keep it. Repeat of a held key does nothing.
5. R06-02: the Window menu lists the open editors by name, with a mark for unsaved ones; choosing brings that one forward, its edits untouched; the list follows opening, closing and renaming. By the rule of D-62, bringing an editor forward ends other sounds.

## Stream P: packs and destinations (`integration-work/d63-packs`)
Owns `modules/sv_export`, `ExportSheets.*`, `GroupsPanel.*`, `OrgNodes.*`, `sv_editor/gui/SaveAndAddSection.*`, `sv_virtual/Destinations.*`, `PackDropSelfTest.*`, `GroupsSelfTest.*`.
1. R06-03: empty folders left out, their number (and names) in the check before the export and in the report.
2. R06-04: with "All in one folder" a choice to write each identical sample once; off by default. Identical: the same original, or the same edited sample at the same recipe. Never by sound or by name, never two variations. The copies left out are listed in the check, the manifest and the report. With folders kept there is no such choice.
3. Finding 4: the sources are checked again when Export is pressed and while it writes. What became unavailable since is never left out silently: the export stops and says so. Reasons per file. No empty pack; no kit without a required sample; a changed source or a bad target refuses. Failure or cancel leaves nothing half-written.
4. Finding 6: a way deeper than 64 folders is refused before anything is written, the folder is named, and "All in one folder" is offered. 64, 65 and a deep flat export tested; the limits documented.
5. R06-05 and R06-06: no dots in the chooser; Collections and Pack projects start closed; opened by the person, they stay so until the app is quit, if that is simple.
6. SV-ENG-031: the divider's menu in a low window. And the drawing time of the tree (0.5 ms before D-62, 1.1 to 2.6 after) measured on both versions on the same day; lowered if there is a plain cause.

## Stream W: width and sound (`integration-work/d63-width`)
Owns `EditorWindowA.*`, `modules/sv_engine`, `sv_dsp`, `sv_render`, `AppModel.*`, `EditorEntrySelfTest.*`, `tests/dsp/width`.
1. Finding 1: a truly wide fixture (independent left and right, no clipping possible at 200 %): 0, 100, 200 % and one continuous sweep; docked and separate transport; a load that finishes late; A/B; two channels and one; export; the dragged file. 0 %: left equals right. Middle unchanged. 200 %: side +6.02 dB. With DSP-Lab's existing measurements as well as the separate script, DSP-Lab unchanged. A sound file for the owner's retest comes from it.
2. Finding 2: an output with one channel gets (L + R) / 2, on the audio thread without a lock or an allocation, and the app says that the output is mono, so width is not heard. Left only, right only, equal, opposite, a mono source; two channels bit for bit as before. An ADR.
3. R06-07: a quiet notice at the Stereo width stage. "Mono" and "very little stereo" are two different texts. From the measured side level against the middle, over the part that is edited; the measure and its limit are defined, justified by a listening-free argument and tested on both sides of the limit. It does not call the sample faulty. Not red, not a dialog. Pictures for ChatGPT.
4. Finding 7: "verified at opening", not "unchanged"; checked again before a render, an export and when the source is opened again; offline and changed are different messages.

## Shared files
`Main.cpp`, `EditorWindowA.*`, `EditorHost.*`, `CMakeLists.txt`: small marked hooks by those who do not own them, listed in the record. The lead merges, repeats everything on the joint tree and writes Review 07.
