# SV-ENG-001: rendered WAVs lose their loop

Implementation-reported, Linux cloud workspace. Branch `integration-work/fix-F` from `69787c12`. Independent
verification by D with DSP-Lab's fixtures: **not done yet**.

## Symptom
A sound looped in the editor and exported has no loop in the file: a sampler plays it once.

## Cause (checked in the code)
- `modules/sv_render/src/Renderer.cpp:151` copied the loop into the *result*; `encodeWav` (`Encode.cpp:39`) then
  wrote only `fmt `, `fact` and `data`. Nothing read `metadata_out` (`write_loop_points`, `write_root_note`),
  which every new recipe has on (`Recipe.cpp:45`) and the approved recipe specification (doc 09, stage 7) asks for.
- A second loss behind it: an export to another sample rate renders twice (`modules/sv_export/src/Rendering.cpp`,
  ADR-0030), and the second step reads only the first one's audio.

Reach: pack export (`ExportService::run`), its previews (the same files), and the editor's Export Audio on
`fix-B` (it takes its settings from `exp::renderSettingsFor`, so it is corrected by the merge, without a change
there; **not built together yet**). Drag-out is not affected: the browser drags the original file, and the
editor's tile has no file to drag outside the app (`fileToDrag` is set by nobody).

## Change
- **File.** A `smpl` chunk after `data`: one loop, first and last frame included, forward (type 0), or alternating
  (type 1) if the recipe's loop is ping-pong. Frames are those of the file written, after region, reversal,
  transpose and rate conversion. Boundaries are rounded as the length is, so a loop to the end stays one. A loop
  that a shorter output would round to nothing keeps one frame.
- **Root note.** Only when the recipe holds one and asks for it: root + transpose, the same note the library shows
  for the sound (`out_root_midi`). Fine cents are not written: the recipe does not know whether they correct the
  source's tuning or detune it. Outside 0 to 127: not written.
- **Loop without a known root.** The chunk's note field cannot be left out. It is 60, and the product field holds
  `SVNR`; `sv_audio_io` (`Readers.cpp`, a marked hook in another worker's file) then reads "root not stated". The
  mark is honoured only together with 60, so a program that later sets a real note is believed.
  **Other samplers do not know the mark: they show 60 (C3 or C4, by their convention) as the root,** and play the sound
  at its own pitch on that key. That is what they show for most looped files with no root set.
- **Fields a stored recipe lacks.** `schema/recipe.schema.json` gives `write_loop_points` and `write_root_note` the
  default true; that is what now decides when the field, or all of `metadata_out`, is absent, so an existing edit
  with a loop exports it. Only an explicit `false` stops it. `RecipeRead.cpp` was already right (its `false` argument
  means "not required"; it keeps "absent" as absent); the mistake was in this fix's first version, in the renderer.
  The recipe's stored text and hash do not change.
- **Neither.** No chunk; the file is byte for byte as before.

## Cached renders (the mechanism proposed, for the lead to accept)
`rendererVersion` is **not** changed. "0.3.0" is also what recipes store, and a bump would change every key and
make cached audio that is still right be rendered again. Instead the settings hash, already part of the key,
covers the metadata **only when there is something to write** (`sv-render-settings/2`, with the loop and root):
- a sound with a loop or root gets another key, so an earlier render is never served for it, and is rendered once;
- every other key is unchanged, and those cached renders are still used;
- recipe hashes and stored recipes are untouched; no recipe is refused; no schema change;
- the dither seed is taken over the settings *without* the metadata, so the audio is the same sample for sample.
The old files stay in the cache until its normal eviction.

It is opt-in per render (`RenderSettings.writeRecipeMetadata`, set in `renderSettingsFor`, which every export uses)
because four recorded golden renders have a loop and must not change. **A tool that calls `FileRenderer`
directly with default settings still gets no chunk: it must set the flag.** This adds two fields and one defaulted
function to contract C4 (documented as proposed `render/1.3`).

## Every caller that writes a rendered file
The flag is set in one place, `renderSettingsFor` (`modules/sv_export/src/Rendering.cpp`).

| Caller | How it asks | Shown by |
|---|---|---|
| Pack export, `ExportService.cpp:641` (`run`) | `RenderingItemSource` → `renderToCache` → `renderSettingsFor` | exported file read by Python |
| Preview, `ExportService.cpp:737` | `renderToCache` → `renderSettingsFor` | preview file read by Python; the export then uses that very file |
| Export Audio, `fix-B` `EditorAudioExport.cpp` | line 141, `exp::renderSettingsFor (format)`, already there | the same calls in the same order in a test here; the file itself has not been built with this branch (a trial merge has no conflict) |
| Drag-out | not a render: the browser (also on `fix-C`) offers the original files; the editor tile's `fileToDrag` is set by nobody | read in the code of `fix-B` to `fix-E` |
| The editor's render key text and `AppModel`'s cache key | compute a key only, write no file | read in the code |

**A caller that forgets** no longer fails silently: `RenderResult.metadataNotWritten` is true when the recipe asks for
a loop or root and the caller did not ask. The export path refuses such a file (`render_mismatch`).
**Export Audio needs no line to work.** To make it refuse too, add directly after
`if (! made) return made.error();` in `EditorAudioExport.cpp`:

    if (made->metadataNotWritten) return Error { "verify_failed", "the render does not carry the loop points or root note its recipe asks for" };

## Tests
Five new cases, tag `[smpl]`, in `tests/integration/export-contracts/test_export_service.cpp` (619 assertions, all
passed at `102838ed`). Files are read by Python code that shares nothing with the app (`SmplReader.h`); expected frames
were worked out by hand.
1. 18 exports through `ExportService`: as recorded, whole sound, first frame only, last frame only, region one frame
   in, reversed, octave up, five semitones down, 44.1 to 48 kHz, all of these at once, ping-pong, root with and
   without loop, root out of range, neither, and not asked for. The source has a click on the first and the last loop frame, and
   the audio shows them at the chunk's frames (within one frame where resampled). The app's reader gives no root for
   a marked file. The library is hashed before and after.
2. `FileRenderer` at 16-bit TPDF, 24-bit TPDF, 24-bit and 32-bit float: with a loop, the file is the one without plus the
   chunk (only the RIFF size differs); with neither, same key and same bytes.
3. The cache filled with the settings of the earlier build: the looped sound is rendered again and has its loop (the
   old file, checked, has none: the defect reproduced); the sound without a loop is still served.
4. Stored recipes without `metadata_out`, with an empty one, with a field missing, true, and false.
5. Every caller, as in the table above.

| Commit | Run | Result |
|---|---|---|
| `102838ed` | export, integration, contract and renderer tests | 211: 209 passed, 2 skipped (they need a real read-only folder and a small real volume) |
| `102838ed` | whole gui suite, 367 s | 765 tests: 757 passed, 4 failed, 4 skipped. The 4 failures are the intended ones (key/0.3.0, S-5 harness, S-5 finding H1, ai_dsp_port_validation_report) |

Every golden render test passed with no recorded value changed.

## Reported, not built: converting an unedited sample
**Yes, it loses the source's own loop and root.** When a target asks for another rate or bit depth, an original goes
through `renderer.convert (*source, first, dir, cancel)` (`Rendering.cpp`, `renderToCache`, the branch that is not
virtual), which decodes only the audio. A sample that already conforms is copied and keeps them. Size of a
correction: small, about 30 lines plus tests, no schema change, since `convert()` now takes `settings.metadata`. The
source's loop and root are already read (`AudioReader` info; `sample_files.embedded_loop`, `embedded_root_midi`); they
need to reach `ItemInfo` and then the settings. To decide first: several loops (only one is written now), the loop
type (our reader does not keep it), and whether an `acid` tempo is carried too. The same key mechanism covers it.

Two related facts:
- **An edited sound does not inherit its source's loop or root.** A new recipe starts with no loop and no root.
- **No control in the app sets a recipe's root note** (`EditSession::setRootNote` has no caller in `app/` or the
  editor's window), so for now every looped export has the unknown-root mark, unless the recipe came from elsewhere.

## Not verified
- D's independent measurement; any hardware or software sampler; macOS and Windows; the merge with `fix-B`.
- The app's screens: nothing on screen says that a loop is written.
- `metadata_out.write_tempo` and the `acid` chunk are still not written.

## Owner retest
1. Open a sample in the editor, turn Loop on, set its start and end, and save.
2. Export it to a folder and load the file in your sampler.
3. The loop should be there with the same start and end. The root shows C3 (or C4) if none was known: that is a
   placeholder, not a detection.
