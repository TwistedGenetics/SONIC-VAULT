# Visual comparison: approved mockup, macOS build, proposed refinements

For the owner's visual inspection (§17) and the screenshot-baseline decision. The owner pointed out that regression tests against the app's own baselines say nothing about fidelity to the approved design; this document compares the app with the mockup itself.

**What is compared.** The approved Concept 2 "Modular" mockup (`design/mockups/screenshots/concept-2-modular.png`, rendered by Chrome at 1600 × 1000) against the macOS build rendered at the same size by the app's screenshot mode on GitHub's macOS runner (Core Graphics; `tests/gui/baselines/macos/main-grid.png`, run 46475381221) and the same build with the proposed refinements switched on (`--proposed-refinements`, run 46493841714). The mockup shows one state of the app (grid view, a break selected, editor modules in the rack); it is the only approved screen that Phase 1 implements. The measurements below were made by `tools/gui/three_way.py` and short pixel-sampling scripts; they are implementation-generated, not independent.

**Data differences are not design differences.** The build shows a generated showcase library with the mockup's sample names, so counts, waveform shapes and ratings differ from the mockup's invented data. Where the mockup shows later-phase features (editor modules, AI evidence, slices on the keyboard), the build shows a labelled placeholder (E-10).

## Full window

![Mockup, macOS build, proposed refinements](visual/three-way-main-grid.png)

## Findings by aspect

### Panel proportions and spacing

| What | Mockup | macOS build | Assessment |
|---|---|---|---|
| Top bar height | 56 px | 56 px | identical |
| Rail, sidebar, browser, inspector edges (scan at y = 590) | 58/60, 310, 1214, 1220 | same | identical |
| Rack band | y 596–876 | y 596–876 | identical |
| Audition strip | from y 886 | from y 886 | identical |
| Grid tile position and size (first tile) | 322,104 → 610,265 | 322,104 → 610,265 | identical |
| Sidebar rows | 28 px pitch, first item at y 116 | 28 px pitch, first item at y 118–119 | 2–3 px lower, from the chevron on group headings (accepted deviation 2) |
| Inspector evidence boxes | three bars each | one bar each | Phase 4 adds the Signal and AI rows (accepted deviation 3); the boxes are shorter, so rows below move up |

Panel sizes are now user-adjustable (SV-R08); these figures are the defaults, which equal the mockup's.

### Colour

Panel, tile, selected-tile, inspector and evidence-box backgrounds sampled at matching points are identical RGB values (for example base 26,29,34; panel 39,43,50; selected tile 36,54,58). Text colours are identical (peak ink 243,245,248 for primary text, 201,206,216 for secondary). Category chip colours follow the theme's category families; chips differ only where the generated samples are classified differently (Kick, Hat and Rimshot use the sky colour, which the mockup does not happen to show).

### Typography

| What | Mockup | macOS build | Assessment |
|---|---|---|---|
| Typeface | DM Sans (browser, variable) | DM Sans (static cuts, optical size 14, E-11) | same family |
| Text width, tile title "Amen_Break_Chopped_170.wav" | 235 px | 236 px | metrics match |
| Text width, inspector title | 288 px | 288 px | metrics match |
| Text width, "Breakbeat" chip | 83 px | 83 px | metrics match |
| Stroke weight (pixels of ink per word) | — | 15–20 % more ink than the mockup on every sample (sidebar items, tile titles, metadata, inspector title) | **Observed difference.** The text looks slightly heavier on macOS. Likely causes: Core Text's rendering versus Chrome's, and one optical-size cut used for every size where the browser picks the optical size per font size. Proposed investigation V-5. |
| Brand | "Sonic Vault" | "SONIC-VAULT" | accepted deviation 1 (D-07) |
| Inspector warning | wraps onto two lines | squeezed horizontally onto one line | **Defect** (JUCE's fitted text compresses before wrapping). Refinement V-1. |

![Inspector](visual/three-way-inspector.png)

### Iconography

The rail icons, search icon, chevrons, transport icons and the logo mark are the design's SVGs, tinted from the theme, at the mockup's positions and sizes. The loop button uses the circular-arrow icon from the icon set where the mockup used a text glyph. No other differences found.

![Sidebar](visual/three-way-sidebar.png)

### Waveform appearance

Same drawing model: one bar per column with gaps, a centre line, the selected tile in the accent colour and the others in light grey. The shapes differ because the audio is generated (the showcase Reese has a flat envelope; the mockup's was drawn with beating). Overview waveforms in the rack use the same style. Spectrum-coloured waveforms (F-14) come in Phase 3a.

![Grid tiles](visual/three-way-grid-tiles.png)

### Information density

| What | Mockup | macOS build | Assessment |
|---|---|---|---|
| Rating on a tile with long metadata | stars drawn (they run to the tile edge) | stars omitted when there is less than 88 px left | **Difference.** Refinement V-2 draws compact stars from 64 px. |
| Breadcrumb | starts at the pack folder | starts with the library name | Refinement V-4: omit the library name when only one library exists |
| Tile metadata when pitch or tempo is unknown | always a value (invented data) | a dash | accepted deviation 8 |
| Inspector Info tab | read-only rows | editable rows added | accepted deviation 7 |
| Review badge | 312 in a coral pill | hidden when the count is 0 (the showcase has none) | same behaviour, different data |
| Status block | MIDI device with a dot, CPU %, analysis state | "No MIDI device", analysis state | same code: the dot and CPU appear when a MIDI device and an audio device are open (the screenshot mode has neither) |

### Control styling

| What | Mockup | macOS build | Assessment |
|---|---|---|---|
| Scroll bars | none visible | thin thumb always visible in the browser and inspector | **Difference.** Refinement V-3: show the thumb only on hover or drag, like macOS overlay scroll bars |
| Transport buttons | play and loop filled in accent (playing, looping) | outlined (stopped) | state, not style: the same buttons fill when active |
| Keyboard octave labels | C2–C7 | C1–C6 | D-12 (C3 = MIDI 60) approved; correct as built |
| Volume slider under MIDI in | absent | present | accepted deviation 6 |
| Module rack | eight editor modules | placeholder | accepted deviation 4 (Phase 3a) |

![Rack and audition strip](visual/three-way-rack-and-audition.png)

![Top bar](visual/three-way-top-bar.png)

![MIDI area](visual/three-way-midi-and-keyboard-end.png)

## Proposed refinements (owner decision D-24)

| ID | Change | Why | Implemented | Effect on baselines |
|---|---|---|---|---|
| V-1 | Wrap the inspector warning onto two lines at full width | Matches the mockup; squeezed text is harder to read | Yes, behind the switch | Changes `main-grid` and the other views that show the warning |
| V-2 | Compact rating stars when the tile's metadata is long | The mockup always shows the rating | Yes, behind the switch | Changes grid and card views |
| V-3 | Overlay-style scroll bars (thumb on hover or drag) | The mockup shows none | Yes, behind the switch | Changes every view with a scroll bar |
| V-4 | Breadcrumb without the library name when only one library exists | The mockup's breadcrumb starts at the pack | Yes, behind the switch | Changes the inspector header |
| V-5 | Investigate per-size optical cuts of DM Sans to bring stroke weight within 5 % of the mockup | Text is 15–20 % heavier | No: an investigation, results reported before any change | Would change every view |

**Round 4 (owner decisions of 30 November 2026).**
- V-1 to V-4 are approved (D-24) and are now the defaults.
- The scroll-bar style (V-3) is configurable: "Follow the macOS setting" by default, or "Always show", in File › Audio, MIDI and Preferences…. Screenshots use the macOS default (overlay).
- D-23 adds the loudness rows. D-25 makes the large rack waveform the default. D-26 adds the editable Type field to the Info tab.
- V-5 is approved as an investigation only; it has not started and changes nothing.
- The owner approved the refinements **but not the new baselines**: they are approved only after a visual review. The approved baselines in `tests/gui/baselines/` are therefore **unchanged**, CI's screenshot comparison fails on the views these decisions change, and the renderings that differ are sent to the owner for review. The baselines are replaced only after his approval.

## What still needs the owner

1. Review the round 4 renderings (sent with the test build; also in the CI artifact) and approve or reject them as the new baselines.
2. Nothing else from this document: D-23 to D-26 are decided, and V-5 is an investigation whose results will come back to you before any change.
