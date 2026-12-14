# Editor GUI: side-by-side comparisons with the approved mockups (D-34, D-36, D-42)

Comparison images for the owner's final approval. **They are not screenshot regression baselines**:
no baseline is replaced (D-34, D-42).

- `components/`: each shared component of the editor (`modules/sv_editor/gui/`) is rendered by
  `sv_editor_gui_gallery` at the size of its box in the mockup and with the mockup's data. It is placed
  beside the crop of the mockup PNG, at 1x and 2x. The mockup PNGs are `design/editor/*.png` at commit
  `7bb705f`, and the crop boxes are listed in `tests/streams/editor/tools/gui_compare.py`.
- The waveform is drawn from the mockup's own audio: `design/editor/tools/gen_editor_data.py --wav`
  writes it, and the data it writes is byte-identical to the approved `editor-data.js`. The audio is
  read through C1 (`sv::audio::PcmReader`) at sample level.
- **How the images were made:** the renders come from JUCE's software renderer on Linux (FreeType),
  so glyph antialiasing differs from Chrome's and from macOS CoreText. Where a component is transparent
  and the mockup shows its parent panel, the comparison composites it on the parent's colour, sampled
  from the mockup.
- `window/`: the variant A window (D-36, D-42), `modules/sv_editor/gui/EditorWindowA.*`, rendered with
  the mockup's example content beside `variant-a-studio.png` and `@2x.png`: `window@1x.png`
  (1680 x 1050 each side), `window@2x.png` (3360 x 2100 each side), `crop-*@2x.png` (ten areas),
  `window-difference@1x.png` (|mockup − implementation| x 4), and two renders of the implementation
  alone: `window-minimum@1x.png` (1360 x 860, the smallest supported size) and
  `window-collapsed@1x.png` (Pitch, Effects and Recipe versions collapsed).
- `window/window-bound@1x.png` (14 December 2026): the mockup beside the window **bound to the engine**
  (`EditorBinding` + `EditorController`): the mockup's recipe as the engine shows it before any edit
  (history, slices, rows and texts from `EditSession` and the renderer). Its differences from the mockup
  are GUI-DEVIATIONS.md §8 (B-1 to B-6). The other 37 images were regenerated from the binding commit and
  are byte-identical.
- `window/window-in-app@1x.png` (14 December 2026, E-6): the window as the app shows it, under the
  system's title bar: the mockup below its own 36 px title bar beside the window drawn without one
  (1680 x 1014 each side; GUI-DEVIATIONS.md §9, I-1). The gallery checks that this drawing is the
  window's, 36 px higher (at most one level apart in any channel; 10 pixels of 1,703,520 differ by one
  level). The other 38 images were regenerated at the same time and are byte-identical.
- **Real state:** controls whose engine feature is not built or is refused are drawn unavailable
  (dimmed, with their reason as a tooltip), so they differ from the mockup on purpose (D-42).
- **Deviations and their reasons:** listed in `docs/research/editor/GUI-DEVIATIONS.md`.

Regenerate:
```
cmake --build build/gui --target sv_editor_gui_gallery          # SV_BUILD_APP=ON
python3 design/editor/tools/gen_editor_data.py --wav /tmp/wav   # from the 7bb705f mockup tree
sv_editor_gui_gallery /tmp/gal /tmp/wav/Amen_Break_Chopped_170.wav
python3 tests/streams/editor/tools/gui_compare.py MOCKUP_DIR /tmp/gal design/editor/comparisons/components \
        --window design/editor/comparisons/window
cp /tmp/gal/window-minimum@1x.png /tmp/gal/window-collapsed@1x.png design/editor/comparisons/window/
```
