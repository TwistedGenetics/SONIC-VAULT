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
- **Deviations and their reasons:** listed in `docs/research/editor/GUI-DEVIATIONS.md`.

Regenerate:
```
cmake --build build/gui --target sv_editor_gui_gallery          # SV_BUILD_APP=ON
python3 design/editor/tools/gen_editor_data.py --wav /tmp/wav   # from the 7bb705f mockup tree
sv_editor_gui_gallery /tmp/gal /tmp/wav/Amen_Break_Chopped_170.wav
python3 tests/streams/editor/tools/gui_compare.py MOCKUP_DIR /tmp/gal design/editor/comparisons/components
```
