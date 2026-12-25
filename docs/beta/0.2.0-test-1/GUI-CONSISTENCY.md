# GUI and workflow consistency: the integrated app, 22 December 2026

By Stream 3, from the app's own screenshot modes at `8edd60a9` on `integration-work/F-d52` (Linux GUI build,
1600 x 976, Xvfb): the main-window views and layouts (19 pictures), and the export, editor and integration
self-tests (25 pictures). Reference: the approved Modular Dark design (D-03, `design/tokens/modular-dark.json`).
No baseline was re-captured or changed.

**Limits of this pass.** It is a reading of 44 pictures and of the screens' source text, by one stream. It did
not open every dialogue, did not run on macOS, and is not a design review. Sizes marked "counted" come from a
search of font sizes written as numbers in the screen code; text sized from theme tokens (most of the editor) was
not counted.

## 1. Fixed in Stream 3's files (the export sheets)

| What | Before | Now |
|---|---|---|
| Report page after a failed or stopped export | "Read back: 0 problems"; "Pack QA on the written pack: 0 errors, 0 warnings"; footer "Every file was read back and checked" | "Nothing was written"; no pack-QA line; footer "The export did not complete, and no pack was left at the destination" |
| The reason box on that page | The text ran out of the box when it wrapped | The box is measured with its bold lead |
| A file that was not written | "name — cancelled:" with nothing after the colon | "name — not written: the export did not complete" |
| Program labels | Only MPC programs carried a label under Programs | SFZ and Decent Sampler carry "untested in a player" (owner question S3-2) |

## 2. Inconsistencies between screens, for their owners

| # | Where | What | Owner |
|---|---|---|---|
| 1 | Main window, module rack | "Original (never modified). Processing modules take this space in Phase 3." Phase 3's editor is in this build; the sentence is out of date | Stream 1 (app) |
| 2 | Main window, keyboard | "Keyboard and MIDI playback arrive in Phase 3": the same | Stream 1 (app) |
| 3 | Sample editor, left column | "Into collection" showed "Not connected to collections ye": the text was cut. **Fixed in `5adeae08`** (the text is fitted to the field) | former C (editor); fixed by Stream 3 |
| 4 | Words for one action | Smart-folder sheet: "Put it in". Slices dialogue: "Put them in". Editor: "Into collection". Kit builder: "Add layer…" | Lead to choose one wording |
| 5 | Button height in sheets | Organisation sheets and dialogues: about 34 px. Export sheets: 40 px. Editor top bar: about 36 px | Lead to choose; all follow their own (proposed) designs |
| 6 | Sheet titles | Export: mark, title, then a grey subtitle. Organisation: icon, title, then "— subtitle" with a dash. | Lead to choose |
| 7 | Where the main action sits | Export and organisation sheets: bottom right, after Cancel. Editor: Save in the middle of the top bar, Close at the far right | former C (editor); the editor follows its own approved layout, so this may be intended |
| 8 | Unavailable choices | Editor: shown dimmed, some with the word "Unavailable" (DC removal, Time stretch), some only dimmed (Keep length, Keep formants). Export: dimmed with the reason in the status line when clicked (Mono) | Lead to choose one way to say why |
| 9 | Ellipsis in menu and button names | Mostly "…" (one character). Checked only by eye | all |

## 3. Text below 16 px

The approved design sets body text at 15 px, secondary text at 14 px and labels at 13.5 px, so text under 16 px
is the approved design, not a fault. It is listed because the owner asked for larger text on the pack-builder
proposals. Whether to raise it across the app is owner question S3-1; nothing was changed.

| File (owner) | Font sizes counted | Under 16 px | Smallest |
|---|---|---|---|
| `app/gui/Organisation.cpp` (former B) | 129 | 116 | 12.5 px |
| `app/gui/ExportSheets.cpp` (Stream 3) | 117 | 110 | 14 px |
| `app/gui/Panels.cpp` (Stream 1) | 15 | 14 | 13.5 px |
| `app/gui/LookAndFeel.cpp` (Stream 1) | 1 | 1 | 14 px |
| `app/gui/SimilarPanel.cpp` (former E) | 1 | 0 | 16 px |

Seen in the pictures and not counted: the editor's small notes ("one step per action", "saved with ⌘S", the
recipe and render-key lines) and the main window's "Drawing the waveform".
