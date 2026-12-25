# Save & Add in the window (D-61, stream S)

Branch `integration-work/d59-gui-save-add`. Implementation-reported, Linux under a virtual display, generated audio. Not tried on a Mac.

**Results on 23 December 2026**
- App self-tests at `242ea69c`: Save & Add 65 checks, editor 160 and its fixes, integration 122, export 58, similarity 98, gallery: none failed.
- Full suite at `bb30123f` (only app and self-test files changed after it): 891 of 895 pass. The four that fail are the four that fail on purpose.
- With 5,000 folders the list of places opens in 19 ms and answers a letter in 9 ms (Linux build machine).
- No Mac build and no sanitizer run on these commits.

## What a person sees

- **Save & Add** takes the place of "Save as new variation": a name, "Add to", one button, and what became of it, with "Show it there" and Undo. The
  folder used last is offered. Nothing is saved or added by choosing a place.
- **The list of places** is searchable: places used last, Groups, Collections, Pack projects; then a new folder in any divider, or a new divider with a folder.
- **Without a place** the button reads "Save as new sample". The window then edits that new sample, as "Save as new variation" did.
- **The tile** dropped on a folder saves and adds. On a divider, the new folder is named first. A saved edited sample is added as it is; with unsaved changes it
  still asks "Save before adding?".
- **Slice markers** go with the new sample, in the same undo step.
- **An original** opens as a new edit, with its edited versions named above the waveform. An edited sample opens with its own recipe.
- **Refusals** are in plain words ("The fade out (5.65 s) is longer than the sound (2.83 s)").

## Inside the main window, or a window of its own

| | Width x height |
|---|---|
| Smallest layout with every control, measured by the gallery | 1218 x 748 |
| Used by the app | 1220 x 748 |
| Main window content needed, folder lists 248 wide | 1530 x 920 |
| The same, folder lists narrowed to 174 | 1456 x 920 |
| At 150 % | 2184 x 1380 |

"Every control" means: visible, inside, on no other; the waveform at least 120 px high; two history steps in view; 90 px for the sample's name. Narrowed folder
lists get their width back. A window of its own opens beside the folder lists where 1220 fit beside them, else at the right edge of the display. The person's place
and size win from then on. A 14-inch MacBook Pro (1512 x 982) would dock in full screen; a zoomed window is 3 points too low (computed, not tried).

## The mock-up's steps and their checks

All in `--save-add-selftest` (mouse and keys through the windows' peers) unless another place is named.

| Step | Check |
|---|---|
| 8 Edit a break; Libraries and Groups stay | docked by a double-click; repitched and cropped with the mouse |
| 9 Choose the place, press Save & Add | new divider and folder, saved, Undo, Redo |
| 10 Drag the edit to a folder | the tile onto Groups, docked and from a window of its own; on a divider: Cancel leaves nothing, one Undo, one Redo |
| 11 The folder with the edit and an original | "Show it there"; an original dragged beside them |
| 12, 13 Name and export the pack | exported by the pack sheet: one copied, three rendered. The pack's name is stream X's |
| Restart | the app's window and database closed and opened again; the same recipe |
| Quitting, MIDI, velocity, keys | asked, with Cancel; two notes at their velocities; Command-E does nothing behind the editor |

**Only a Mac or the owner can prove:** a real trackpad and full screen, the look on the owner's display, dragging into Finder and Ableton from inside the main window,
quitting and starting the installed app.

## Checks that were changed, and why

- `EditorSelfTest`: "Into collection" fits its box: that field is gone; the check is now about Save & Add with nothing to save. After saving, the sample is opened by its own id.
- `EditorFixesSelfTest`, SV-ENG-006: opens the saved edit by its id; the three assertions are word for word as before. SV-BETA-012: "Save as new variation" is pressed as
  "Save as new sample".
- `test_save_and_add.cpp`: the opening rule in force is the new one.
- Three expectations of the fade refusal: "longer than the sound", in seconds (gallery, editor self-test, `test_editor_params.cpp`).
- `test_editor_document.cpp`, `test_fades_fit.cpp`: saved edits are opened by their id; the fade refusal in plain words.
- Integration self-test: it is about two windows, so its settings ask for the editor in a window of its own. Its 122 assertions are as before. With the
  editor docked 30 of them failed, because the keys no longer went to two windows.
- Gallery: "Copy as" is gone with its section; the Semitones drag expects the two events it has had since D-59.

## Pictures that change

Every picture of the sample editor's window: `design/editor/comparisons/window/*` (left column, and the toolbar when narrow) and
`design/integration/compare/editor-from-main-window.png`. No baseline was replaced. New pictures are in `save-add/`.

## The waveform of an edited sample (branch `integration-work/d59-gui-edited-waves`)

Implementation-reported, on the Linux build machine; no Mac build and no sanitizer run. Self-test at 1920 x 1200, 1512 x 982 and 1024 x 768: 0 of 82
checks failed at each; the last two each name one check as not run (the window beside the folder lists needs 1528 points of width). Logs: `save-add/self-test.txt`, `save-add/sizes.txt`.

- **Drawn against the exported file:** both have 101,560 frames; none of 1,340 pixel columns is off by more than 1.5 pixels, the worst by 0.50.
- **A folder of 3,000 edits:** 8 rows in view, 8 rendered. Scrolled through fast: 27 rendered in all, 89 dropped; the longest scroll and paint took 9.3 ms.
- Pictures: `save-add/save-add-8-edited-waves.png`, `save-add-9-no-waveform.png`, `save-add-10-many-edits.png`.

- **What is drawn** is the edited sample's rendered sound, from the same render as its audition and its exported file. The original's waveform is never shown in its place.
- **How it is made:** by `waveform::Service` on one thread of its own at low priority, one render at a time. It waits while a sound is made for listening or for the
  sample editor; it does not wait while a sound only plays. The levels are kept in memory and in `waveforms.sqlite` under the C4 render key, with the limits that were
  there. No schema change.
- **Only what is in view** is rendered: both lists and the strip name their edited samples at every paint; the rest is forgotten, and a running render is stopped.
- **While it is made** the tile and the strip say "Drawing the waveform". Without a source: "No waveform: its source file is not available". An edit that cannot be
  rendered: "This edit cannot be drawn: " and the reason in plain words.
- **A new version** has a new key, so an older render cannot take its place. A save in the sample editor now makes both lists read their rows again.
- **The strip** says "Edited from Amen_170.wav. The original is never changed. Edit it in the sample editor (Cmd-E)."
- **To know:** a source file that has just gone away is not noticed for an edited sample whose waveform is already kept, or whose source is still in memory: the
  right waveform is drawn. After the next scan the source counts as missing and the words appear.
- **Small displays:** at a larger interface size the editor's window was made smaller than its smallest layout (1220 x 748) on a display narrower than that. It now keeps that
  layout and is larger than such a display, as when it opens. On 1024 x 768 the self-test moves the editor aside before it drags the tile onto the folder it covers.
