# Break workflow (package C): specification and criteria

31 December 2026, D-73, branch `integration-work/d73-breaks`, base `480edb50`. **Written before the code. The criteria in section 7 are fixed.**
Binding: Review 12 section 3; package D-66 section 4. Hidden: nothing here is reached from the app until the owner approves a design.

## 1. What exists and is used again
| Need | Existing part |
|---|---|
| Markers in the editor, Undo | `EditSession::replaceSlices` (detector `beat_grid`; a person's markers stay) |
| Markers in the library, Undo | `virt::replaceDetectedMarkers`, then `virt::makeSlices` |
| Zero crossing | `dsp::snapBackToZeroCrossing` (`tg.zero-crossing/1`) |
| Project tempo | `contracts::NodeInfo::tempoBpm` of a song project |
| Kit | `exp::planKit`, `kitPrograms` (SFZ) |
| Atomic, cancellable export, manifest | `exp::runExport` (`export-transaction/1`, `export-manifest/1.1`) |
| Whether a time mode renders | `render::checkRenderable` |

There is no MIDI file writer in the repository; that is new. The new module is `sv_breaks`, without JUCE. No schema, recipe or renderer change.

## 2. Tempo
- 4/4 only. The person states the number of whole bars, 1 to 64. The length is the selected source region `[start, end)` in source frames, at the file's own rate.
- `frames per beat = frames / (4 x bars)`; `BPM = 240 x bars x rate / frames`. Both are kept as reduced fractions. A decimal number is only for showing.
- **Origin, always stated:** `source` (bars on the region), `typed` (decimal text, at most 4 places, read exactly), `project` (a song project: its id and name). A library number is no origin. No detector is used; the rejected short-loop detector is not linked.
- A project tempo is stored as a binary number. It is taken to the nearest 1/10,000 BPM.
- Refused with the reason: no bars, more than 64, an empty region or one outside the source, a rate outside 8,000 to 192,000 Hz, a tempo outside 20 to 999 BPM.
- A sample can be in several song projects. The list is returned; the program never chooses between different tempos.

## 3. Grid and slices (source timeline)
- Line k of a division with n parts per beat: `start + round(k x frames per beat / n)`, a half goes up, calculated from k each time. This is the rule of the existing beat grid and equal slices.
- Divisions: bar, beat, 1/8, 1/16. Slices only on 1/8 and 1/16.
- A slice runs from its marker to the next; the last one to the region's end. The region's start is the first slice. A grid line on the region's end makes no slice.
- **Grid position and marker position are two values.** Without snapping they are equal. With snapping the marker goes back, never forward, to a zero crossing within the stated number of frames; the grid position is kept beside it.
- Source places and places at the target tempo are two different types in the code. One cannot be used as the other.

## 4. Target tempo
- Typed, or from a song project. `ratio = source BPM / target BPM`, exact.
- Slice i, at `s` frames from the region's start, goes to `round-half-even (s x ratio)`; the whole length by the same rule. This needs no recipe and makes no sound. It is the rule of `tg.slicefit`.
- Each way to change the time is listed as available or not available, with the reason. The answer comes from the renderer, asked with a real recipe. Slices to tempo has no recipe value in this version, so it is **not available**.

## 5. Break Out
One folder: the slices as WAV, an SFZ, a MIDI file, the manifest. At the break's **own** tempo.
- **Notes:** the first slice has MIDI note 36, every next one a key higher. Note names here and in the app's pictures: C3 = note 60, so note 36 is **C1**, as in Live. Another first note is possible. More slices than notes up to 127: refused, with the highest base that fits. At most 128 slices.
- **Velocity 127 for all:** the loudness is in the slices. A lower number would make them quieter.
- **MIDI:** format 0, 960 ticks per beat. At tick 0: name, tempo, 4/4. Note on at `round (s x 960 / frames per beat)`, a half goes up. Note off at the next slice's note on, at least 1 tick later. End of track at the region's end, or at the last note off if that is later. One channel (1). Nothing else.
- **Tempo event:** whole microseconds per beat, as the format demands. If this rounding alone could move a note by more than half a tick, the export is refused.
- **Two slices closer than one tick** would sound together: refused, with the two slices named.
- **Slices must be as long as in the source.** A stretched, repitched or reversed one is refused, because its place in the source would no longer be its place in the sound.
- **Names** come from the slices' names through the export's name rules; equal names get a number. In order of name the files are always in order of slice: where the names alone would not give that, each gets its slice number in front (`01 `, or `001 ` from 100 slices). Same input, same names and same MIDI bytes.
- **Manifest:** the existing one, unchanged. The MIDI entry's notes hold tempo, origin and one line for each slice: note, tick, source frames, file.
- **All or nothing.** One missing or changed source, a full disk or Cancel leaves no folder. An existing folder is never written into, replaced or emptied, also not on request: only another name or Cancel.
- **In Ableton Live** (public documentation, not tried): a multi-selection dropped on a Drum Rack pad is mapped upwards chromatically from that pad ([manual](https://www.ableton.com/en/manual/instrument-drum-and-effect-racks/)). So: the WAV files on pad C1, the MIDI file on the same track. The manual does not say in which order the files of a selection go; by name is our assumption. Live calls note 60 C3 as installed ([list](https://microsoft.github.io/MIDI/kb/where-is-middle-c/)).
  Ableton's [list of sampler formats](https://help.ableton.com/hc/en-us/articles/115001134410-Supported-sample-formats) does not name SFZ. The SFZ is for samplers that read it.

## 6. Limits known now
Only 4/4 and one tempo. No detection of bars. No REX2, patterns, drum classes or transparent stretch. SFZ is still not loaded in a real player by us. MIDI is not yet loaded in Ableton by us.

## 7. Criteria (fixed now)
Changed once, on the lead's instruction of 31 December, before Break Out had passed any test: X2 made stricter (no replacing at all), X3 added. Nothing was loosened.
Reference: Python `fractions`, written from this text. MIDI and SFZ are read by an own Python program that shares no code with the writer.

| # | Criterion |
|---|---|
| T1 | 2,000 random regions (rates 44.1 to 192 kHz, 1 to 64 bars): both fractions equal to the reference, error 0 |
| T2 | Every refusal of section 2 is given; limits themselves are accepted |
| T3 | Each tempo states its origin. The module neither includes nor links a tempo detector |
| G1 | Every line and slice start equal to the reference, error 0; with bars the last line is the region's end |
| G2 | Snapping: never forward, never beyond the limit, both values reported; off gives equal values |
| G3 | One Undo step in the editor and one in the library; Undo gives back the markers; a person's markers stay; recipe hash and source file bytes unchanged |
| P1 | Slice places and length equal to the reference, error 0, for ratios 0.25 to 4; ratio 1 changes nothing; order never reversed |
| P2 | Slices to tempo is "not available" with a reason; a mode is "available" only if the renderer accepts its recipe |
| M1 | Independent parser: correct header, tempo event, 4/4, one note for each slice, end of track; every note within 1 tick of the slice's exact place, by beats and by the file's own tempo |
| M2 | Round trip: file to slice starts and back gives the same ticks |
| M3 | Same input, same bytes, twice and in another folder |
| K1 | Kit and MIDI played by the independent player from slices made by our renderer: each slice is the source bit for bit (32-bit float, no fades) at a place less than 1 tick off |
| K2 | Where all places fall on whole ticks and frames, the whole playback is the source bit for bit; with fades it differs only inside them |
| X1 | Equal names, missing source, changed source, Cancel at each step, full disk, failed write, failed rename: right result, no folder left, sources unchanged |
| X2 | A name with `../` or `/` never writes outside the chosen folder; an existing folder is never written into, even with a replace confirmation; a folder inside the library is refused |
| X3 | Sorted by name, the WAV files are in slice order, with the notes 36, 37, ... |

Cases for M and K: mono and stereo; 44.1, 48, 88.2, 96, 176.4, 192 kHz; on the grid and off it (swing); from 1 slice to 128; regions of 1 and 64 bars; regions that do not start at 0.
