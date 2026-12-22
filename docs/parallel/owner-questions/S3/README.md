# Owner item 43: "Larger text" preview (D-55)

A comparison for the owner's decision. **Nothing here is built into the app**: no menu, no preference, no
baseline changed. The images are real renderings of the integrated app (Linux, offscreen), made with a hidden
command-line flag, `--larger-text-preview OUTDIR` (with `--editor-selftest` for the editor window), at commit
`f6a89909`. Every image has the window's own pixel size, so what no longer fits is visible.

| | Main window (1600 × 1000) | Sample editor (1680 × 1014) |
|---|---|---|
| Current | `main-current.png` | `editor-current.png` |
| Whole interface 115 % | `main-interface-115.png` | `editor-interface-115.png` |
| Whole interface 130 % | `main-interface-130.png` | `editor-interface-130.png` |
| Type sizes only 115 % | `main-text-115.png` | `editor-text-115.png` |
| Type sizes only 130 % | `main-text-130.png` | `editor-text-130.png` |
| Side by side, labelled | `main-side-by-side.png` | `editor-side-by-side.png` |

**Two mechanisms were tried.**

- **Whole interface** (JUCE's global scale factor, which the app already has as "Interface size", SV-R17): text,
  icons, spacing and waveforms all grow together; the design's proportions stay exactly Modular Dark. In a
  window of the same size less fits: at 130 % the main window shows 2 columns of tiles instead of 3 and the
  inspector ends after the tempo evidence; the editor loses the sample view and the lower processing stages
  (Loop is the last visible), and "Snap to zero crossings" runs into the Processing heading.
- **Type sizes only**: the layout stays as approved and only the letters grow. More stays on screen, but text
  is cut wherever a box was sized for the approved type: at 130 % in the main window the file name in the
  inspector wraps, "Volume" and tree names are shortened; in the editor "Not connected to collections yet",
  "Processed", "Recipe versions / saved with", the time-stretch buttons and "Slices" are cut or overlap.

**Smallest text on screen** (the smallest size the code uses for ordinary text in each window, found by
searching the sources, not by measuring pixels): main window 13.5 px (the label size; one "Virtual" tag is
12.5 px), editor 13.5 px. At 115 %: 15.5 px (tag 14.4). At 130 %: 17.6 px (tag 16.3). Body text is 15 px now,
17.25 px at 115 %, 19.5 px at 130 %. Both mechanisms give the same sizes.

**What each option costs** (three lines):

1. *Whole interface 115 % / 130 %:* almost no layout work (the mechanism exists and every screen already
   follows it); the work is deciding the minimum window size, since at 130 % the editor needs a taller window
   than 1014 px to show everything. Baselines: none change at 100 %; a larger setting needs its own baseline
   set only if the owner wants it guarded (about one set per size).
2. *Type sizes only:* layout work on every screen (each fixed-height row, button and column sized for 15 px
   text has to grow or reflow: main window, editor, export sheets, organisation, health), then a new approved
   design for the larger sizes; a full second baseline set per size. Some editor fields keep their own font
   and did not scale in this preview, so the preview understates the work.
3. *Leave as it is:* no cost; the approved sizes (15 / 14 / 13.5 px) stay.

Recommendation (Stream 3): option 1, offered as a "Larger text" choice of 115 % and 130 % that sets the
existing interface scale, because it keeps the approved design intact and costs least. Not built until the
owner decides.

Limits: rendered on Linux with the app's bundled typeface; not checked on a Retina display or on Windows. The
editor images are taken inside the editor's self-test after one edit (Reverse), which is why the history shows
two steps.
