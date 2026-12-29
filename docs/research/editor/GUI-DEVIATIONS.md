# Editor GUI: deviations from the approved mockups, with reasons (D-34, D-36, D-42)

The reference is variant A "Studio" (`design/editor/variant-a-studio.png` and `@2x.png` at `7bb705f`,
D-36) for the window, and the mockup boxes named in `tests/streams/editor/tools/gui_compare.py` for the
shared components. Every difference found in the side-by-side images is listed here with its reason.
Nothing here changes an approved design silently: the items marked **owner** or **lead** are questions.

## How the comparison was made

- `sv_editor_gui_gallery` (tests/streams/editor/gui/gallery.cpp) renders each shared component and the
  whole window with the mockup's example content at 1x and 2x (`createComponentSnapshot` at scale 1 and
  2: 1680 x 1050 and 3360 x 2100 for the window). The waveform reads the mockup's own audio
  (`gen_editor_data.py --wav`, byte-identical data to the approved `editor-data.js`) through C1.
- `gui_compare.py ... --window` puts each render beside the mockup PNG: the whole window at 1x and 2x,
  crops of ten areas at 2x, and a difference image |mockup − implementation| x 4 at 1x. Output:
  `design/editor/comparisons/components/` and `design/editor/comparisons/window/`. **These are not
  screenshot regression baselines; no baseline is replaced** (D-34, D-42).
- Environment: Linux, JUCE 8 software renderer, FreeType; DM Sans 400/500/600/700 from
  `resources/fonts`. The mockup PNGs are Chrome (Playwright) renders. A macOS (CoreText) comparison is
  still to be made on the owner's machine or CI (open item G-1 below).

## 1. Rendering environment (not design changes)

| # | Seen | Reason |
|---|---|---|
| R-1 | Text looks a little heavier and glyph edges differ by up to 1 px; in the difference image every text shows a faint double outline. | FreeType hinting and antialiasing on Linux versus Chrome/Skia. Same font files, sizes (P-1 px as em) and weights. Re-compare on macOS (G-1). |
| R-2 | ↶ ↷ ⌘ ⇧ ✕ → ✓ ▶ › ‹ have slightly different shapes. | DM Sans has no such glyphs; both Chrome and JUCE take them from a fallback font, which differs per platform. Proposal: draw them as vector icons (appearance question A-3). |
| R-3 | Child components sit up to 0.5 logical px from the CSS position (1 physical px at 2x). | JUCE component bounds are whole logical pixels; CSS positions are fractional (e.g. the keyboard at y 961.5). Painted parts keep fractions; button rows round each edge separately so widths do not accumulate (toolbar within 1 px of the mockup). |

## 2. Honest data instead of the mockup's illustrative numbers

| # | Mockup | Implementation | Reason |
|---|---|---|---|
| D-1 | Waveform and overview drawn from a precomputed envelope (`env` columns in editor-data.js). | Exact min and max of the PCM frames under each **physical** pixel column; at 2x the kick's individual cycles are visible inside the envelope. | D-34: sample-accurate, from PCM, never an overview cache; sharp at Retina. Brute-force check in the gallery. |
| D-2 | Recipe `691e6e74 946b3b2b…`, render key `5ba6eac9 57ece422…` (placeholders). | Recipe `bb5888d1 1565e63a…` (SHA-256 of the example recipe's canonical JSON); render key "none (does not render)". | The example recipe (written in recipe 1.0 from the mockup) is refused by renderer 0.3.0 (stage 5b, vintage sampler), so it has no render key. |
| D-3 | Position 0:01.565 / 0:02.759 · bar 2.1.3. | 0:01.602 / 0:02.824 · bar 2.1.3. | Only B · Original can play (the recipe does not render); the mockup's times assumed the 170 → 174 stretch. |
| D-4 | Overview caption "… 44.1 kHz · 16-bit stereo". | "… 44.1 kHz · 32-bit stereo". | The word length of the file the gallery reads: `gen_editor_data.py --wav` writes 32-bit PCM. |
| D-5 | "Region bars 2–3". | Same text; computed. | The region ends 5 frames after bar 4's line; bars are counted to the nearest sixteenth note (documented in the code). |
| D-6 | "Snapped to zero crossing at frame 108,979". | Same text, but computed: the line says so only when the slice start is a crossing (`tg.zero-crossing/1`), otherwise "(not a zero crossing)". | No invented claims (CLAUDE.md rule 5). |
| D-7 | 16 slices (from the mockup generator). | The content's 16 are shown; re-detecting with Transients at sensitivity 62 (`tg.onset.flux/1`) finds 20 on this audio. | Recorded, not hidden; the slicer evaluation is in SLICING-EVALUATION.md. |
| D-8 | Effects: "Filter · High-pass 40 Hz · 12 dB/oct". | Same text; stored as an eq high-pass band (`tg.eq.biquad/1`, Q 0.7071), which renders. | The `filter` effect type (`tg.svf/1`) is not implemented in renderer 0.3.0; a 12 dB/oct high-pass is exactly the RBJ high-pass biquad. |

## 3. Real state of controls (D-42: "unavailable, with the reason, not pretend to work")

Each is dimmed, does nothing, and gives its reason as a tooltip (`EditorWindowA::unavailable()` lists
them; the gallery checks every one has a reason).

| # | Control | Shown as | Reason (short) |
|---|---|---|---|
| S-1 | 5b Time stretch module | Header "Unavailable", hollow dot, dimmed. Transparent, Tonal, Classic Akai, Repitch dimmed; the mockup's **Percussive** in the warning colours (requested by the recipe, refused); Off selectable. Tempo row and Transients dimmed. The two result lines ("Ratio ×1.1619 …", "2.824 s → 2.759 s …") are replaced by "Not rendered: renderer 0.3.0 refuses stage 5b until S-5 passes (log-spectral distance > 4.0 dB)." | S-5 fails its 4.0 dB guard at all four ratios; percussive and tonal also need recipe 1.1 (P-9); Classic Akai also needs V1–V6 and F-10; an AKAIZER-like mode the owner's licence answer. The result lines would describe audio that is not rendered. |
| S-1a | 5b, since D-67 (29 December) | **Classic Akai** can be chosen, and the header's switch works. While it is on, its boxes stand under the six modes, in the look of Pitch's boxes and the effects' bodies: Classic, Revised, Hard; Tempo from, Tempo to; Length, Cycle; the seconds before and after. The mockup's single tempo row (19 px) becomes boxes of 21 px, and Transients is not shown, because it belongs to the transparent stretch. Off: "Off. Choose Classic Akai to change the tempo." | The mockup draws no control for the cycle or the three modes. No emulation is claimed (D-41). |
| S-2 | 5a "Keep length", "Keep formants" | dimmed | Pitch shift keeping the length is refused until S-5 passes. |
| S-3 | 6 Vintage sampler | In the mockup's example recipe, which pins `tg.eracrush/1`: the row is dimmed and "Unavailable", the detail ellipsised to make room ("SP-1200 style · 12-bit · driv…"), with the reason. Since 15 December renderer 0.3.0 renders the SP-1200, MPC60 and S1000 styles with `tg.vintage/1`, measured (DSP-SPECIFICATIONS §12). A vintage sampler added from the Effects menu uses that method and is available, and its body sets the style, drive and mix (PB-11). The S950 and Amiga styles stay unavailable until their rate is decided (owner question C-16). | "SP-1200 style" stays a hardware-inspired name, and no emulation is claimed (D-41). Each style takes the machine's published word length and rate; the filters are our own. |
| S-4 | 6 Compressor | "Unavailable" instead of "Bypassed" | Not implemented; it stays in the recipe bypassed (which renders) but cannot be switched on. |
| S-5 | 3 DC removal | "Unavailable" instead of "Off", dimmed | `tg.dc-remove/1` is proposed and not yet reviewed. |
| S-6 | Spectrogram tab | available since 14 December (f572a3c); the view itself is not drawn in the approved mockup, see "The Spectrogram tab" below | Until then the tab was dimmed: the view was not built (its analysis, `tg.spectrum/2`, existed). |
| S-7 | "Slices → 16 virtual samples…" | dimmed in the gallery and on this branch; available in the integrated app, where N counts the slices without a virtual sample yet (0: dimmed, with the reason) | Storage was the lead's decision (D-40; ADR-0031, 14 December: migration 13, Stream B writes). The window leaves it dimmed until its host stores slices (`setHostUnavailable ("slices-to-virtual", "")`), which only the integrated app's host does. |
| S-8 | Render to store, Export…, A · Processed, WAV tile | dimmed; **B · Original** selected | The example recipe does not render in renderer 0.3.0; the tooltip quotes `checkRenderable`. They become available for a recipe that renders. |
| S-9 | (no host) Save, Close, Save as new variation | dimmed when the app is not connected | The window reports actions as events; the app integration saves and closes. In the comparison the gallery acts as the host, so they are available. |

**Owner (A-1):** P-4 has the words On, Off and Bypassed only. A stage or effect that cannot run is shown
as **"Unavailable"** with a hollow dot; the owner may prefer another word or a lock icon.
**Owner (A-2):** a recipe that asks for a refused stage (it can arrive by import, or from a later
renderer) is shown as requested-but-refused in the warning colours; the alternative is to open it with
that stage switched off.

## 4. Layout behaviour the mockup does not draw

| # | What | Choice and reason |
|---|---|---|
| L-1 | Collapsed sections and modules | A chevron after the badge (modules) or before the title (left sections) marks a collapsed one; nothing is collapsed in the mockup, so nothing changes in the comparison. |
| L-2 | Panel resizing | The 2 px gaps between the columns and above the dock are drag zones (±4 px, resize cursor); no handle is drawn (none in the mockup). Left 240–420 px, right 360–560 px, dock 156–300 px; the centre keeps 620 px for the slicer. |
| L-3 | Narrow windows (minimum 1360 x 860) | Things go in a fixed order instead of overlapping: the identity ellipsises, then the lock chip keeps only its icon; the region text drops "Region bars …", then itself; a bar's time on the ruler is drawn only if it ends before the next label; "lengths in ms" goes; the sample view hides below 180 px; frames-per-pixel and then the selection text go from the zoom bar; "Keys play" and then the MIDI line go from the dock. The gallery checks that no two components overlap at 1680 x 1050 and at the minimum size (`window-minimum@1x.png`). |
| L-4 | Scrolling | The History list scrolls (the current step stays in view) and the rack scrolls with the wheel when they do not fit; no scroll bar is drawn (none in the mockup). |
| L-5 | Mid / L / R lanes | One lane, labelled "Mid", "L" or "R"; Mid is the amplitude-preserving (L + R) / 2 of DSP-SPECIFICATIONS §2, for display only. |

## 5. Shared components (D-34, `design/editor/comparisons/components/`)

| Component | Difference | Reason |
|---|---|---|
| Segmented control | 208 px against the mockup's 207.5 | Widths are text widths rounded up to whole pixels. |
| Chip | 142 px against 143 | As above (FreeType advance widths). |
| History list | variant A rows 29 px, base CSS 31 px: both supported (`setRowHeight`). | The mockup overrides `.hist li` in variant A. |
| MIDI input line | Gaps of 7 px between "MIDI in", the device, "· ch 1" and the activity bars | `.midi` is inline-flex: spaces at the edges of its text runs collapse (corrected in this increment). |
| Effect grip | Drawn as two columns of three 2 px dots, 14 px apart, measured from the mockup at 2x | "⋮⋮" with letter-spacing −2 is a fallback-font glyph; drawing it keeps the measured shape. |
| Everything else | Within R-1 to R-3 | — |

## 5b. The Spectrogram tab (S-6, 14 December 2026; for the owner's approval)

The approved variant A mockup draws the tab ("Waveform | Spectrogram"), not the view it opens. The view is
built in the mockup's own language, from the design tokens, and every choice the mockup leaves open is listed
here for approval. It replaces the waveform in the same place and keeps everything around it: the ruler, the
overview, the region and loop, the slices, the playhead, the tags and the mouse (zoom, scroll, selection and
playhead act as on the waveform).

| # | Not drawn in the mockup | Built | Why |
|---|---|---|---|
| SG-1 | the view | Lanes of `tg.spectrum/2` in the waveform's place, under its view and marks | The tab is in the approved design; its analysis exists. |
| SG-2 | the colour map | From the floor (the well, at −100 dB and below) through the accent teal (darkened, then itself) and gold to the ink at 0 dB (a full-scale sine); the luminance rises with the level | The design tokens; a silent part is exactly the background. |
| SG-3 | the frequency axis | Logarithmic, 20 Hz to the Nyquist frequency; labels on the right at the decades (100 Hz, 1 kHz, 10 kHz), and at 50, 200, 500, 2 k, 5 k, 20 kHz when every label has 24 px; 15 px semibold ink on the label backplates, with faint lines across | 15 px is the design's largest ruler text (the bar numbers); the owner prefers big, high-contrast text. Right, because the lane names (L, R) are on the left. |
| SG-4 | stereo and mono | The lanes follow the lane control: Stereo shows L and R; Mid shows (L + R) / 2; L and R show one channel; a mono source shows one lane | As the waveform. |
| SG-5 | A · Processed and B · Original | B shows the original as decoded. A shows the processed render, laid out on the source timeline: outside the region it is the floor (there is no processed audio there), reversed regions are mirrored, and repitched audio shows its transposed frequencies where the waveform shows that moment. While A's render is being made, the lane says "Processed render not ready yet" | The window's A/B choice; one timeline for both. |
| SG-6 | fades | The fade wedges and curves are not drawn over the spectrogram | They describe the waveform's amplitude; the spectrogram shows the fades in its levels. |
| SG-7 | resolution | One analysis frame per column, FFT sizes 2,048 to 8,192 (the method allows up to 32,768): low, narrow bands are less resolved than `tg.spectrum/2`'s default. Columns and bands in size classes (powers of two: 64 to 2,048 columns, 32 to 256 bands per lane) | Bounded work per lane (at most columns × 3 FFTs) so a view is ready quickly. |
| SG-8 | while a view is being computed | The lane drawn last stands in, stretched or shifted to the current view, until the new one is ready | The lanes are computed on the app's workers, never on the message thread. |

## 5c. The parameter bodies (PB, 14 December 2026; for the owner's approval)

The approved variant A mockup shows the values of the fades, the gain and the effects in their rows (stage 8
"out 60 ms · 2,646 fr · eq. power", stage 9 "0.0 dB", the Filter's "High-pass 40 Hz · 12 dB/oct"), but it does
not show how to change them. Until now the window could only switch these stages on and off. The bodies
below are the smallest way to set the values that fits the mockup's own language. Nothing new is drawn until
one is opened, so the comparison images and the screenshot baselines are unchanged. The gallery writes two
images of them for review, `window-params-fades` and `window-params-refused` (1x and 2x; these are not
baselines).

| # | Not drawn in the mockup | Built | Why |
|---|---|---|---|
| PB-1 | how a value is reached | A click on the Fades or Gain row's name or value opens a body under the row. The row's status (the right 120 px, as on an effect) still switches the stage on and off. A click on an equaliser's or a stereo width's name (not its grip or status) opens one under the effect. Another click closes it, and the rack scrolls to show it | The rows are where the mockup shows the values. The module bodies (Pitch, Time stretch) already open below a header |
| PB-2 | the body | Under a stage row: a raised card with the stage's 5 px colour bar (as `.st`). Under an effect, inside the Effects module: a 1 px line with the effect's colour bar. The rows after it move down | The rack's own shapes |
| PB-3 | the values | `.big` boxes, as Pitch's Semitones and Cents (label 14 px semibold, value 21 px bold), for the fade lengths, the gain and the width. `.val` boxes (16 px semibold) for the tension and the bands | The owner prefers big, high-contrast text, and these are the mockup's largest value sizes |
| PB-4 | changing a value | Drag up or down; the value is set once, on release (one undo step). Or click and type: Enter sets the value, Escape cancels. Drag steps: fade lengths on a square-root scale of milliseconds (fine near zero), gain and band gain 0.1 dB a pixel, width 1 % a pixel, frequency an octave every 48 px, Q a factor of two every 80 px, tension 0.01 a pixel. These steps belong to the drag only. A typed value is stored as typed (a fade length in whole output frames, the schema's integer). Lengths may be typed in ms (the default), s or fr; frequencies in Hz or kHz ("2.5k") | The Pitch boxes already drag; typing gives exact values |
| PB-5 | the fade curves | Draft 1's chooser (`editor-3a-v1`): five icons (Linear, Equal power, S-curve, Exponential, Logarithmic), one row for the fade-in and one for the fade-out. Each icon is drawn from its `tg.fade/1` curve (falling for the fade-out), not from the draft's freehand paths. Tension (−1 to +1) sits beside each row and is unavailable unless the curve is exponential or logarithmic | Variant A has no curve control, and draft 1's is the only one drawn |
| PB-6 | the equaliser's bands | One row per band: the kind (a menu of Peak, Low shelf, High shelf, High-pass and Low-pass), the frequency, the gain, the Q, and − to remove the band. The gain is unavailable for a high- or low-pass band, which has none in `tg.eq.biquad/1`. "+ Add band" (`.addfx`) adds the recipe's default band (peak, 1 kHz, 0 dB, Q 0.707), up to 8 bands. The effect is named "Filter" while it is a single pass band and "Equaliser" otherwise, as before | |
| PB-7 | stereo width | The width in %, from 0 (mono) through 100 % (unchanged) to 200 % (double the side). Bass mono is not offered | Renderer 0.3.0 refuses bass mono (current scope) |
| PB-8 | the ranges | The recipe schema's, as validation checks them (`ParameterRanges.h`): gain −96 to +48 dB; band frequency 10 Hz to 30 kHz, and below half the sample rate (the renderer's rule); band gain ±36 dB; Q 0.05 to 40; width 0 to 2; tension −1 to +1; a fade from 0 to the rendered length (the renderer's rule). A drag stops at these limits. A typed value outside them is refused, with validation's or the renderer's reason. A test reads the schema file and checks validation at each bound | The editor adds no limits of its own |
| PB-9 | refusals | Shown over the top of the waveform as "Refused: reason", in the warning chip's colours, 15 px semibold. The message stays until the recipe changes or 10 s pass. Text that is not a value for its box is refused the same way, and nothing is sent | Until now a refused edit showed nothing in the app, because `EditorHost` did not connect `EditorBinding::onRefused`. It does now |
| PB-10 | the fade-in on the waveform | Drawn as the fade-out is (the wedge and its curve) | The mockup's example has no fade-in |
| PB-11 | the vintage sampler's settings (15 December) | A body under the effect: the style as a menu (SP-1200, MPC60 and S1000 styles; the S950 and Amiga styles listed but dimmed, "its rate needs a decision first"), then Drive (0.00 to 1.00) and Mix (0 to 100 %) as `.big` boxes | The schema's three parameters, `machine`, `drive` and `mix`. Nothing else is offered: the word length and rate come with the style. |

Switching Fades or Gain on when nothing can be restored is refused with what to do ("set a fade first: click the
Fades row to set its lengths").

## 6. Open items

- **G-1 (engineering):** compare on macOS (CoreText) at 2x; the Linux renders cannot show CoreText's
  text.
- **G-2 (engineering):** the window is bound to the engine since 14 December (`EditorBinding` and
  `EditorController`, section 8); it is not yet opened from the app (the library, saving versions, the
  audio engine for audition; no `app/` change from this stream).
- **A-3 (appearance):** vector icons for ↶ ↷ ⌘ ⇧ ✕ → ✓ ▶ instead of fallback glyphs.

## 7. Engineering note: variant A and the engine

The owner chose A (D-36). For the engine it is also the best fit of the three:
- Its right column is the renderer's fixed stage order (1 Source … 10 Normalise, effects reorderable
  inside 6), with the same numbers as the recipe. Each refusal from `checkRenderable` maps to one row or
  module, so real state (section 3) is shown where the user looks for it.
- Its large main view suits the sample-accurate PCM waveform (D-1) and the zero-crossing snap; the
  sample view shows frames at sample level from the same PCM.
- History and recipe versions map directly onto `EditSession` undo labels and `virtual_recipe_history`.
- Its slicer strip maps onto `EditSession::detectSlices` / `sliceRecipes` (D-40) and the proposed
  `virtual_slices` table.
- What A shows that the engine cannot do yet is exactly the list in section 3 (S-5 for 5a shift modes and
  5b, F-10 for the vintage sampler, a reviewer decision for the compressor, review of
  `tg.dc-remove/1`, the spectrogram view, D-40 storage).

## 8. The window bound to the engine (14 December 2026)

`EditorBinding` (`modules/sv_editor/gui/EditorBinding.*`) connects the window to `EditorController`
(`modules/sv_editor/include/sv/editor/EditorController.h`, no GUI code): every Event the window reports
is applied to the `EditSession` as one labelled undo step, and the window then shows the engine's state.
The window's drawing is unchanged: regenerated from the binding commit, all 37 comparison images in
`design/editor/comparisons/` are byte-identical to the committed ones (gallery on Linux, 64 checks
passing, 12 of them on the bound window). `window/window-bound@1x.png` shows the mockup's recipe as the
engine shows it, before any edit, beside the mockup. What differs from the mockup there, and why:

| # | Mockup | Bound window | Reason |
|---|---|---|---|
| B-1 | History of ten steps | One step, "Opened version 3"; Undo and Redo unavailable ("Nothing to undo.") | The history is the session's own (D-39: only edits are undo steps); a freshly opened recipe has none. The mockup's labels ("Pitch +3 st", "Normalise −0.3 dBFS") are the labels the controller writes. |
| B-2 | 16 slices | 1 slice (the region start) until slices are detected or added | Slices are session state (D-40), not part of the recipe; storage is the `virtual_slices` proposal (E-1). Detecting with Transients makes them the session's slices (gallery check). |
| B-3 | 5b Percussive in the warning colours | Transparent in the warning colours | Recipe 1.0 stores no percussive or tonal preset (P-9, A-6): the example recipe asks for a transparent stretch, which renderer 0.3.0 refuses (S-1). |
| B-4 | Region "62,264 – 186,782 · bars 2–3"; Loop "forward · bar 3 · no crossfade" | Region "62,264 – 186,782"; Loop "forward · 124,544 – 186,782 · no crossfade", ellipsised to fit | Bars need the source tempo, which the recipe holds only inside a time stretch; the engine writes frames, which are exact. The window still adds bars to the region when a marker is dragged (D-5). |
| B-5 | Vintage sampler "SP-1200 style · 12-bit · drive 0.30" | "SP-1200 style · drive 0.30" | Bit depth is not a parameter of the recipe's vintage sampler; the engine writes only what the recipe holds (D-41). |
| B-6 | (a count of one is not drawn) | "1 slice", "Slices → 1 virtual sample…" | The window wrote "1 slices"; singular wording for a count of one (nothing changes at 16). |

## 9. The editor inside the app (E-6, 14 December 2026)

The variant A window opens from the app: **Edit › Open in Sample Editor** (⌘E) on the browser's selected
sample (`app/gui/EditorHost.*`). The approved designs show the editor as its own window and do not draw
how it is opened; a menu command with a shortcut is the app's existing pattern (Library Health, Edit ›
Undo). It opens the original's newest virtual sample, or a new one when there is none; Stream B's
collections will open a specific virtual sample. Saving writes the library database (doc 10 §2:
`recipes`, `virtual_samples`, `virtual_recipe_history`); auditioning plays the processed render or the
original on the app's audio engine.

| # | Mockup | In the app | Reason |
|---|---|---|---|
| I-1 | The window draws a title bar with traffic lights and "Sample Editor — name (detail)" | The system's title bar (macOS) carries the traffic lights and that title; the window draws no title bar of its own and everything below moves up by 36 px | The mockup's title bar is a macOS title bar; drawing a second one would duplicate it. The gallery checks that the window without its title bar is the same drawing, 36 px higher: no pixel more than one level apart in any channel and at most 100 pixels apart at all. This was first written as exact equality; the first run found 10 of 1,703,520 pixels one level apart (antialiased edges drawn 36 px higher round differently), so the check was changed to the tolerance above, before the run recorded in the Review 03 package (at 0d73e22: 10 of 1,703,520 pixels apart, by one level at most; all 69 gallery checks pass). Side by side: `window/window-in-app@1x.png` (the mockup below its title bar beside the window, 1680 x 1014). The minimum size becomes 1360 x 824 inside the system frame. |
| I-2 | Render to store, Export…, the WAV drag tile available | Render to store and Export… are unavailable, with the reason ("… is not connected to … in the editor yet"). The tile drags the virtual sample into a sidebar folder or collection (Stream A, `integration-work/A-virtual`, 15 December); dragging a rendered WAV out of the app waits for the render store | The render store (C6) and the export screens are Stream F's (the export screens await the owner's approval), and are not wired to the editor yet. Not pretended (D-42). Until 15 December the tile was unavailable too: dragging to a collection is Stream B's organisation, now connected by Stream A in the integrated app. |
| I-3 | "Into collection" with a collection | "Not connected to collections yet" | The editor is not wired to Stream B's collections (B's organisation is not on this branch; in the integrated app it is, but not connected to the editor). The variation is saved without a collection. Until review 03 the text said "No collections in this build", which is false in the integrated app. |
| I-4 | Recipe versions: "open", "compare" | "open" for the version equal to the session's recipe, "load" for the others | There is no compare view; a version is loaded into the session as one undo step ("Open version 2"). |
| I-5 | MIDI line "Keystation 49 · ch 1", the keyboard plays notes | The keys play (P-11, below). MIDI line: the app's MIDI input device (the first one open; "none" without one) and "all ch"; the four dots light one for each MIDI note held, up to four | The app takes notes from every channel of its MIDI input and has no channel setting, so "ch 1" would be false. The mockup does not say what its dots measure; here they count held notes. Until 14 December (P-11) the line said "none" and the keys played nothing. |
| I-6 | Title detail "(virtual sample, version 3)" | "(new virtual sample, not saved)" until the first Save, then "(virtual sample, version N)"; " — Edited" in the system title while there are unsaved changes | The window's state is the database's. |

**The keyboard (P-11, 14 December 2026).** The on-screen keys, the computer keyboard and MIDI play the
sample through the app's `AuditionEngine`. Keys play Sample: a note in the zone plays the processed
render (A · Processed; B · Original, or a recipe that does not render, plays the original) at rate
2^((note − root)/12). Keys play Slices: key root + i plays slice i, as it is. Each note's clip is made
on a worker (the render once per recipe, then r8brain resampling per note, the engine's own
conversion), kept in a cache of at most 256 MB and played by the engine, which only reads it (rule 3:
`test_editor_keyboard.cpp` with the real-time hooks, also under ThreadSanitizer). A played note never
changes the recipe. What differs from the mockup or from the plan:

| # | Mockup or plan | In the app | Reason |
|---|---|---|---|
| K-1 | A keyboard (several notes at once) | Polyphonic (integration-work/A-voices, `798d3c6a` engine, `1edb60b4` app): each key held sounds on its own voice of the app's `AuditionEngine`, up to 16 notes at once; a 17th fades out the note started longest ago over 5 ms. Releasing a key fades its note out over 5 ms while the others play on. One voice per key: pressing a key again (a slice key in Keys play Slices too) fades its previous voice and restarts it. A key still takes over from Play, and Play or Stop releases the keys, as before. Chords come from the computer keyboard and MIDI (the on-screen keys take one pointer). Still as before: the on-screen keyboard lights, and the information line names, only the last key pressed | The engine's note voices (`AuditionEngine::noteOn`/`noteOff`, `maxNotes` 16, 32 slots so fading voices keep theirs, `noteFadeMs` 5, the single sound's equal-power curve) play each note's ready clip; the note's rate is still the r8brain pre-computation (K-6), so no real-time resampler is needed. Lighting every held key is the window's (`EditorWindowA::playNote` keeps `keysOn = { note }`, Stream C), not changed here. Tested: `tests/unit/test_engine.cpp` `[notes]` (a chord is the analytic sum of its clips within 1e-6; under the real-time hooks 0 allocations, frees, locks, waits and file I/O on the audio thread) and `--editor-selftest` (a two-note MIDI chord as two engine voices, one released while the other plays on). |
| K-2 | "Playing E3 · vel 96" | The velocity shown is applied (integration-work/A-voices, `798d3c6a`, `1edb60b4`): each note plays at gain (v/127)², square law, 40·log10(v/127) dB: 127 plays at the render's level, 100 at −4.2 dB, 64 at −11.9 dB. MIDI notes play at their velocity; the computer keys at the window's fixed 100; the on-screen keys at the velocity the window gives by where the key is pressed (lower on the key is louder, 13 to 127) | `AuditionEngine::velocityGain`. The curve is provisional, for the owner (linear, v/127, is the alternative). Tested: every velocity 1 to 127 against the formula, each velocity's output sample for sample within 1e-7, and in `--editor-selftest` the engine gain of a computer key (100), a MIDI note (90) and a chord at 127 and 40. |
| K-3 | Root "C3 (MIDI 60, set by you)", zone C2–C4 | Root: the recipe's, with where it came from (set by you, detected, from the file, from the file name); without one, MIDI 60 shown as "default". Zone: an octave each way from the root, fixed | The mockup draws no root or zone control and no editor control sets a recipe's root yet. Notes outside the zone play nothing, and the information line says so ("outside the zone C2–C4: nothing plays"). |
| K-4 | Keys play Slices | As the plan; the information line names the slice ("slice 2 of 16 · from root C3", or "no slice on this key") instead of the transpose and zone | A slice key plays the slice as it is, not transposed, so "+n st" and the zone would be false. The mockup draws only Sample mode. |
| K-5 | (not drawn) the computer keyboard | A W S E D F T G Y H U J K O L P ; play the 17 semitones from the root's C; Z and X move it an octave; a key's auto-repeat plays nothing more; keys with ⌘, Ctrl or Option stay shortcuts; the window losing the focus releases held keys | The mockup draws no computer-keyboard mapping; this is the common DAW layout. |
| K-6 | (plan P-11 step 2) real-time voices at the note's rate, no render per key press | The first press of a note waits for its clip (the render once per recipe, then that note's resampling); later presses of it play at once. When the audio device's rate changes, the clips kept are dropped and each is made again at the new rate when its key is next played (follow-up 5, 14 December). The wait is not measured yet | The plan allows "r8brain-backed pre-computation"; the clips are made at the device's rate. No latency figure is claimed (rule 5). |
| K-7 | MIDI in | Polled every 10 ms from the app's note state (Stream A's MIDI input, which keeps each note's velocity and no queue): a note shorter than about 10 ms, or played twice within one poll, can be missed. MIDI goes to the editor window active last | The app's MIDI input has no event queue; adding one is a change to Stream A's `AppModel` beyond the one accessor added (`noteVelocity`). |

**Held keys (follow-up 4, 14 December, a89eaf8).** The on-screen keyboard lights every held key. Until then
only the last key was lit, although the voices play them all. The information line names the key
pressed last of those still held, with that key's velocity.

**Slices in the integrated app (D-40, ADR-0031; `integration-work/C-slices`, 14 December 2026).** The
markers are stored with the sample and the slices made through Stream B's commands
(`sv/virtual/Slices.h`). Each command is one organisation step: Edit > Undo in the main window undoes it,
and the editor's own Undo covers its marker edits before they are saved. The approved mockup draws "Slices
→ 16 virtual samples…" and nothing after the click. What the app adds or does differently:

| # | Mockup | In the app | Reason |
|---|---|---|---|
| V-1 | "Slices → 16 virtual samples…" (every slice) | "Slices → N virtual samples…" where N counts the slices that have no virtual sample yet. With none left it is dimmed, with the reason. | Making slices twice must not duplicate them (ADR-0031 decision 5). |
| V-2 | (not drawn) what the click does | A question, "Make slices?". It says how many, that each is made from the same source with its own recipe, the provisional name ("<name> S01" and on), and that the sample and its markers are saved first when they have unsaved changes. Buttons: Make Slices, Cancel. | The mockup's "…" implies a dialogue; none is drawn. The names are Stream B's provisional default, open for the owner. |
| V-3 | (not drawn) changing the markers of slices made before | Save first asks "Save new versions of slices?" and names each made slice whose region in the editor no longer matches its stored recipe. That happens when its own marker moved, or when the marker that ends it moved, was added or was removed, with or without a slice of its own (follow-up 3, 14 December). Save New Versions saves a new version of each; the earlier versions stay. Cancel saves nothing. | ADR-0031 decision 4: a slice is never rewritten. |
| V-4 | (not drawn) | Unsaved marker changes count as unsaved changes: the system title shows " — Edited", and quitting asks "Save changes?". | The markers are saved with the sample. |
| V-5 | (not drawn) | The editor reads the stored markers again whenever its window becomes active, and before Save. If they changed in the library (Edit > Undo or Redo of a marker save in the main window) and the editor has no marker changes of its own, it takes the library's markers; otherwise it keeps its own and takes the links (follow-up 1, 14 December). | Edit > Undo in the main window can remove slices or undo a marker save; a later Save must not store the earlier set again. |
| V-6 | (not drawn) stored markers that the region no longer holds | Save first asks "Keep markers outside the region?" when stored markers, or the editor's own, lie outside the region and have no slice. The question counts them. Keep Them stores them as they are; Remove Them removes them; Cancel saves nothing. Markers with a slice are always kept. "Make slices?" says that such markers are removed first, because no slice can be made from them (follow-up 2, 14 December). | Rule 4: markers are not dropped without asking. Until 14 December the editor dropped them at Save without saying so. |

Not done, or limited:
- When the editor has marker changes of its own and the library's markers change under it, the editor
  keeps its own. Its next Save stores them over the library's.
- The editor stores the whole marker set (`saveSliceMarkers`). Rule 4 is applied in the editor's session,
  so Stream B's `replaceDetectedMarkers` is not used.

**Gallery change disclosed (14 December).** The layout-fault walk ("no two components overlap and none
leaves the window") is documented to count a viewport as one component (L-4: what it holds is clipped to
it and may be scrolled); it went inside the History viewport instead. That had never mattered until the
in-app minimum size (1360 x 824), where the History list is scrolled so the current step stays in view
and its top lies above the viewport (14, −18 in window coordinates), which the walk reported as outside
the window. The walk now stops at a `juce::Viewport` as documented; the viewport itself is still checked
against every other component and the window. No other check changed.

**The macOS runner's size (14 December).** On the macOS CI runner the in-app editor's content was
1360 x 792, below the in-app minimum height (824): the window cannot be larger than the runner's screen.
The gallery now also checks the layout at 1360 x 792 without the title bar: no layout fault (no two
components overlap, none leaves the window). This is a layout check, not a visual comparison.
