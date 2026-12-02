# Editor mockups (Stream C) — for the owner's choice (D-31)

Three visually distinct directions for the **pop-up sample editor window**, all in the approved
Concept 2 “Modular Dark” language (D-03: same palette, DM Sans, coloured module headers with power
dots, knobs, segmented controls, chips, the keyboard and the WAV drag tile). They differ in layout,
density and emphasis. The owner picks one (or names parts to combine) before the editor GUI is built.
Draft 1 (below) stays as history.

| Variant | Page | Images (1680 × 1050 and 3360 × 2100) |
|---|---|---|
| A — Studio | `variant-a-studio.html` | `variant-a-studio.png`, `variant-a-studio@2x.png` |
| B — Modular rack | `variant-b-modular.html` | `variant-b-modular.png`, `variant-b-modular@2x.png` |
| C — Break workstation | `variant-c-break.html` | `variant-c-break.png`, `variant-c-break@2x.png` |
| Draft 1 (history) | `editor-3a-v1.html` | `editor-3a-v1.png` |

Shared code: `src/editor.css` (tokens and components), `src/editor.js` (drawing), `src/editor-data.js`
(generated audio data). Tools: `tools/gen_editor_data.py`, `tools/render.mjs`. The pages also load the
unchanged `../mockups/shared/base.css`, fonts and `sv.js` (knobs only).

## The three variants

**A — Studio.** The waveform dominates: a 950 × 424 px stereo view with the overview strip and a bar/beat
ruler above it, and a strip under it with the sample-level view (one dot per frame at slice 7's start)
and the slicer (method, sensitivity, 16 slice cells with their lengths, add/remove, “Slices → 16 virtual
samples”). The recipe stages run down a 404 px column on the right in their fixed order: one line each
for neutral or simple stages, open modules for Pitch, Time stretch and the reorderable Effects block.
History (10 steps), the saved recipe versions (v1–v3) and the save-as-new-variation card with the WAV
tile sit in a slim left column; transport and keyboard (with the MIDI input line) dock under the
waveform; Save, Render to store and Export… are in the toolbar. Content: version 3 of the virtual sample
Amen_174_Pitched, the break pitched +3 st by repitch and stretched back to 174 BPM (percussive mode),
the jungle “pitch up, stretch back” move.

**B — Modular rack.** The Concept 2 module rack taken further: every recipe stage is a hardware-style
module left to right (Source & region 1–4, Pitch 5a, Stretch 5b, an Effects frame 6 holding Filter,
Saturation and a bypassed Width module that reorder, Loop · Fades 7–8, Level 9–10), each with a coloured
header, a power dot and its status word, and large knobs or radio lists. The slicer is a dashed “tool”
module at the end, marked as not a render stage. The waveform sits above with a full-width
sample-level strip; history is a drawer on the right, with Undo and Redo in its header and the saved
recipe versions (with their recipe ids) under the steps; transport, keyboard (MIDI input line,
“Capture played F0”) and the save-as-new-variation panel with its WAV tile run along the bottom; Save,
Render to store and Export… are in the toolbar.
Content: a Reese bassline, transposed −1 st with length kept and stretched 174 → 170 BPM (tonal mode),
so it shows the tonal side: detected root note, target note, capture.

**C — Break workstation.** Slicing first, after hardware samplers and the Paula's Revenge sample editor
and BREAK page, with everything tracker-specific removed (no patterns, tracks, blocks, phrases, effect
columns or instrument slots). The waveform carries a prominent numbered slice grid with alternating
shading, and under it the onset-strength curve with the detection threshold, so the sensitivity setting
can be read against the transients. 16 pads (slice number, key, length, the slice's own waveform)
audition the slices; the selected slice's pitch, stretch, gain and reverse sit beside the whole break's
pitch and Classic Akai stretch. The recipe is a compact 12-row stage list under the saved recipe
versions; “Slices → virtual samples” (name pattern, collection, key-mapped kit, independent or linked,
name preview, a WAV tile for the selected slice and a KIT tile) is the main action at the top right.
History is a strip of eight steps under the toolbar; Save, Render to store, Export… and “Create 16
virtual slices” are in the toolbar.

## Comparison

| | A — Studio | B — Modular rack | C — Break workstation |
|---|---|---|---|
| Layout | Left: history, recipe versions, save as new variation (298 px). Centre: overview, ruler, waveform (950 × 424 px), sample view + slicer, zoom bar, transport + keyboard. Right: recipe column (404 px). | Top: waveform (1326 × 208 px) + sample strip, history drawer (330 px). Middle: rack of modules (full width, 344 px). Bottom: transport, keyboard, new-variation panel. | Top strip: history steps. Left: overview, waveform with slice grid (1178 × 262 px), onset curve, slicer bar, 16 pads + slice and whole-break cards, transport + keyboard. Right (476 px): slice export, compact stage list. |
| Emphasis | Precise waveform editing; reading the whole recipe at once. | Sound design: hands-on controls per stage, signal flow left to right. | Chopping breaks into playable, exportable slices. |
| Strengths | Largest waveform; every stage visible and in order; history always visible; least new UI. | Closest to the approved Concept 2 main window; big knobs are easy to see and use; the stage order reads as a signal chain; the drawer gives the waveform room when closed. | Fastest break workflow (detect → audition on pads/keys → export); the threshold is visible against the onsets; per-slice settings in one place; export can't be missed. |
| Trade-offs | Recipe column needs scrolling once more effects are added; slice cells are small; history and variation share a narrow column. | Smallest waveform; a horizontal rack scrolls once more effects are added; module bodies leave unused space; history is hidden when the drawer is closed. | Densest screen; the full recipe is only a summary list (stages open on click); less suited to tonal material; per-slice settings need a recipe decision (P-8). |
| New vs the approved language | Vertical module column (Concept 2's modules were horizontal); one-line stage rows with a colour edge. | Effects group frame; radio lists inside modules; tool module with dashed border; drawer. | Pads, onset lane, history step strip, slice-number strip above the keys, prominent export card with a coloured top edge. |

## Checklist: Parallel Development Independent Review 01

Each item the reviewer listed, and where it appears in each variant.

| Review 01 item | A — Studio | B — Modular rack | C — Break workstation |
|---|---|---|---|
| Large high-resolution stereo waveform | Centre, 950 × 424 px, L and R lanes; PNG also at 2x | Top, 1326 × 208 px, L and R lanes | Main column, 1178 × 262 px, L and R lanes under the slice grid |
| Sample-accurate zoom and selection | Zoom bar: − Fit + Selection, “1 : 1 samples”, frames per pixel; selection in frames (108,979 – 120,714); sample view at slice 7, one dot per frame | Waveform header: − Fit + Selection 1 : 1; selection in frames (45,621 – 53,224); full-width sample view at slice 5 | Overview: − Fit + Slice 1 : 1; selection in frames in the slice 9 card; sample view at slice 9 |
| Start and end markers | Start / End handles at mid-height | Start / End handles | Start / End tags at the region edges |
| Loop points | Loop and Loop end tabs and the loop band (bar 3); stage 7 row | Loop band and tabs, 10 ms crossfade; Loop · Fades module | “Loop bar 3” band and tag; stage 7 row |
| Waveform navigation | Overview with the view frame (“drag the frame to move”), ‹ › scroll buttons, bar/beat ruler | Same; ‹ › in the waveform header | Same; ‹ › on the overview |
| Transport controls | Dock: A · Processed / B · Original, play, stop, loop, Follow, position and bar | Dock, same | Dock, same (position by slice) |
| Audio processing rack | Right column: stages 1–10 in order, effects block reorderable, on/off/bypassed | Rack row of modules 1–4, 5a, 5b, 6 (three effect modules), 7–8, 9–10 | Compact 12-row stage list, opens on click |
| Pitch shifting | Pitch module: +3 st, 0 ct, Repitch / Keep length / Keep formants, root C3 (set by you) | Pitch module: −1 st and cents knobs, Keep length, root F#0 → F0; root “detected” in the keyboard row | Slice 9: +5 st, 0 ct, Repitch / Keep length; whole break 0 st, root C3 |
| Time stretching | Time stretch module: five modes and Off, 170 → 174 BPM, ratio, lengths in seconds | Stretch module: five modes, 174 → 170 BPM, ratio, lengths in seconds and frames | Whole-break card: five modes, Classic Akai 170 → 174, cycle 1000, ratio, lengths; slices follow the break |
| Breakbeat slicing | Slicer strip: Transients / Beat grid / Equal, sensitivity 62, 16 slice cells, play, add, remove, “Slices → 16 virtual samples” | Slicer tool module: same methods, sensitivity, 12 slices, play, “Slices → 12 virtual samples” (shown on a bass loop; the same tool slices breaks) | Numbered slice grid, onset curve with threshold, slicer bar, 16 pads, slice card, export card |
| Gain, normalisation and fades | Fade wedge on the waveform; stage rows 8 (fade out 60 ms), 9 (gain), 10 (peak −0.3 dBFS) | Fade wedge; Loop · Fades module (3 ms in, 120 ms out, curve choice); Level module (−1.0 dB, true peak −1.0 dBTP) | Fade tag on the waveform; stage rows 8, 9, 10; per-slice gain |
| Virtual piano keyboard | Dock: F1–G4, root dot on C3, zone bar C2–C4, keys outside the zone greyed | Dock: C0–G3, root F#0, zone C0–C3, “Capture played F0” | Dock: C2–C5, slice keys C3–D#4 with slice numbers above |
| MIDI auditioning | “MIDI in Keystation 49 · ch 1” with activity bars; “Playing E3 · vel 96”, E3 lit | Same line; “playing F0 · vel 88”, F0 lit | Same line; “playing G#3 · vel 101 = slice 9”, G#3 lit |
| Undo and redo history | Left column, 10 steps, current highlighted, redo struck through; Undo and Redo in the toolbar name the step | Drawer, 9 steps; Undo and Redo in its header | Strip of 8 steps; ↶ ↷ buttons |
| Processing recipe history (saved versions) | “Recipe versions”: v3 (open), v2, v1 with dates | Drawer: “Recipe versions” v2 (open), v1 with dates and recipe ids | “Recipe versions” v2 (open), v1 with dates, contents and recipe ids |
| Virtual WAV icon for dragging into virtual folders | WAV tile “Amen_174_Pitched.wav · Drop on a sidebar collection” | WAV tile “Reese_Roller_F.wav · Drop on a sidebar collection” in the save panel | WAV tile for slice 9 and a KIT tile for all 16, both “drop on a sidebar collection” |
| Save, render and export controls | Toolbar: Save ⌘S, Render to store ⌘R, Export…; “Save as new variation” card | Toolbar: Save ⌘S, Render to store ⌘R, Export…; “Save as new” panel | Toolbar: Save ⌘S, Render to store ⌘R, Export…, “Create 16 virtual slices” |

The brief's other items are in all three as well: virtual-sample creation (name, collection,
independent or linked, read-only source, recipe and render identity in small type), the C3 = 60 /
C4 = 60 name setting (C3 = 60 by default, D-12), and the root note with its octave and source.

## Proposals needing the owner's approval

Nothing below is built; each is a deviation from or an addition to the approved design that the owner
should accept or reject with the chosen variant.

1. **P-1 Larger text** (as draft 1): 16 px body and values (tokens: 15), 14–15 px labels (13.5),
   16 px module headers (14.5), 20–22 px for key values and the position; 13.5 px only for secondary
   items (hashes, step numbers, ruler times, shortcut hints, small captions). The render check reports any text under 13.5 px (none).
2. **P-2 Colours outside the token file** (all for states the tokens do not cover): title bar
   `#202329` / border `#15171B` and the standard macOS window buttons; waveform outside the region
   `#6E7682` with a `rgba(20,22,26,.55)` shade; slice tabs `#4A5361`; bar lines in the ruler `#6A7382`;
   out-of-zone white keys `#9AA1AD`; slice keys `#CDEFEA` (white) and `#1E4A45` (black); shortcut text on
   the primary button `#164B44`; label backplates over waveforms `rgba(26,29,34,.8)`; plus alpha
   variants of token colours for grid lines, slice lines and tints. To be added to
   `design/tokens/modular-dark.json` if accepted.
3. **P-3 Stage colours**: Concept 2 coloured six module types. The mockups extend this: stages 1–4
   teal, Pitch gold, Time amber, Filter/EQ violet, saturation and vintage sampler coral, dynamics and
   width sky, and Loop, Fades and Level with the `waveTile` grey header.
4. **P-4 Status words beside the power dot** (“On”, “Off”, “Bypassed”), so state is not shown by colour
   alone. A neutral stage (for example Gain 0.0 dB) shows “Off”; the recipe still holds every stage
   with explicit values (doc 09 §1.3).
5. **P-5 Window form**: the editor as its own window with macOS chrome (the main window keeps D-25's
   large waveform in its module rack). Opening it as a sheet over the dimmed main window is possible
   but not drawn.
6. **P-6 Stretch mode list**: the modes are those of D-11, but recipe schema 1.0.0's `time.algorithm`
   has only `transparent` and the Akai modes. Percussive and tonal need values (or presets of
   `transparent`) once spike S-5 has chosen them, and “Repitch” as a stretch mode must map to
   `pitch.mode = repitch` with `time.mode = none` and a derived transpose. Classic Akai is CLASSIC only;
   AKAIZER is not offered until its licence is settled (Paula's Revenge review).
7. **P-7 Slicing is a tool, not a render stage.** Doc 09 has no slice field. The mockups keep slice
   markers beside the virtual sample (like view state) and make each exported slice its own virtual
   sample whose recipe is the break's recipe with its own region. Needs the lead's decision on where
   slice markers are stored.
8. **P-8 Per-slice settings** (C, and the slicer in A and B): pitch, gain and reverse per slice become
   overrides in that slice's own recipe when it is created. A “kit” here is a collection with a key map
   (slice 1 on C3, as in Paula's Revenge); device kit export stays in Phase 6 (F-20).
9. **P-9 History naming and recipe versions**: steps named with their values (“Fade out 60 ms”, “Slice 9
   +5 st”); Undo and Redo buttons name the step; every variant lists the saved recipe versions from
   `virtual_recipe_history` (open, compare), with recipe ids in B and C.
10. **P-10 Vintage sampler naming**: shown as “SP-1200 style”, i.e. hardware-inspired (F-10); the owner
    may prefer neutral machine names.
11. **P-11 Save, Render to store, Export…** as three separate toolbar buttons: Save writes a new recipe
    version, Render to store renders into the render store (D-10) without exporting, Export… opens the
    export dialogue. Proposed shortcuts ⌘S, ⌘R.
12. **P-12 MIDI input line** beside the keyboard: device, channel, activity bars and the note being
    played with its velocity (the approved Concept 2 shows device and activity in the bottom bar).

## What is illustrative or not shown

- **Audio**: both files are synthesised by `tools/gen_editor_data.py` and fictional
  (`Amen_Break_Chopped_170.wav` reuses the showcase's fictional name but is drawn as a 4-bar stereo
  file so the stereo lanes can be seen; the main-window showcase lists it as mono).
  `Reese_Roller_Loop_F#_174.wav` is new. Waveforms are exact min/max envelopes of that audio.
- **Slices**: the break's 16 slices come from the generator's own simple detector (not the Phase 3b
  port of the Paula's Revenge detector) at a threshold of a 5.12 dB rise, shown as “sensitivity 62” by
  the generator's own mapping; each slice start is within 30 frames (0.7 ms) of the synthesised hit.
  The Reese's 12 slices are its synthesised note starts snapped to a zero crossing, because that
  detector is not reliable on legato bass.
- **Numbers**: region, slice and length figures come from the data; stretch results use doc 09 §3
  (for example 124,518 → 121,656 frames for 170 → 174 BPM). Recipe and render-key hashes are SHA-256 of
  the generator's own JSON, not `sv_recipe`'s canonical form. No render exists: the waveforms show the
  source, and no processed waveform, peak, clip count or timing is shown.
- **Not drawn**: the spectrogram, spectrum and pitch views (only their tabs), menus, dialogs, hover and
  focus states, scrolling, other window sizes, the high-contrast theme, the render view, drag in
  progress, error and warning states, MIDI learn.
- Playhead positions, played notes and velocities, the dates of saved versions and the recipe ids of
  earlier versions (v1 in B and C) are examples. “Keystation 49” is the device name used by the
  approved Concept 2 mockup.

## How the images were checked

- `tools/render.mjs` waits for the fonts and every canvas, saves both scales, and lists any element whose
  text is cut off (by its own box or by a clipping container), sticks out of the window or is under
  13.5 px; all three variants report none. The container check was added for Review 01: it found
  hidden lines at the foot of B's effect modules and A's version list, both fixed.
- Every PNG was looked at in full and in 2x crops (sample views, slice tabs, pads, rack modules,
  keyboard) and fixed until no overlaps, clipped text or empty areas remained.
- The generator is deterministic: two runs give the same `src/editor-data.js` (SHA-256 `c17a99da…`),
  and two render runs gave pixel-identical PNGs.
- Review 01 changes, checked by pixel difference against the previous PNGs: in A the rack and the
  waveform are unchanged (only the overview caption changed); in C the ruler, waveform, onset curve,
  slicer bar, pads and whole-break card are unchanged (only the “Selection” label in the slice card
  changed); in B the top section is 6 px shorter (waveform 1326 × 208 px) and the rack 18 px taller, so
  the effect modules show their last line. Toolbars, history areas, keyboard rows and save panels
  changed in all three.

## How to rebuild

```
python3 design/editor/tools/gen_editor_data.py                 # writes src/editor-data.js
PLAYWRIGHT_BROWSERS_PATH=/opt/pw-browsers node design/editor/tools/render.mjs   # all three, 1x and 2x
python3 design/editor/tools/gen_editor_data.py --wav /tmp/sved  # optional: the two WAVs, not committed
```

Used here: Python 3.13.18, NumPy 2.5.3, SciPy 1.18.1, Node 22.23.5, Playwright 1.63.0 with Chromium
158.0.8127.36 (headless), on Linux x86-64. The pages also open directly in a browser.

---

## Draft 1 (history)

| File | What it shows |
|---|---|
| `editor-3a-v1.html`, `editor-3a-v1.png` (1680 × 1050) | Draft 1 of the Phase 3a editor, on the approved Concept 2 Modular Dark styles (`design/mockups/screens/screens.css`, open with `?theme=modular`). |

Draft 1 shows what the engine built in this increment can do, and is honest about what it cannot yet:
- the recipe stages in their fixed order on the left (region with zero-crossing snap and silence
  trim, reverse, loop, fades with the five `tg.fade/1` curves and tension, gain and peak
  normalisation), with stages 3–6 marked as coming with the next renderer;
- the stereo waveform with start marker, loop region and fade-out, and a sample-level view that reads
  PCM (never the overview cache) showing where a marker snapped;
- the edit history with labels (one step per drag, a redo entry struck through) and Undo/Redo buttons
  that name the step;
- the render card: renderer version, recipe hash, render key, clip count, source verified;
- audition of the processed render, and the virtual WAV tile for drag-out.

Changes from the Phase 0 editor screen (`design/mockups/screens/editor.html`), for discussion:
- larger text throughout (16 px base, 15–16.5 px labels and values; the tokens say 15 px body);
- fades and normalisation show their exact frame values beside milliseconds;
- a warning that normalising to 0 dBFS clips by one step in integer files.

Rendered with `/usr/bin/google-chrome --headless=new --window-size=1680,1050 --screenshot=… "editor-3a-v1.html?theme=modular&shot=1"`.
The waveform drawing is the mockup library's synthetic Reese, not real audio. Not yet drawn: the
spectrogram and pitch views, the keyboard, breakbeat slicing, pitch and stretch controls.
