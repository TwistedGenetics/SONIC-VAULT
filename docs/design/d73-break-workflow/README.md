# Break workflow and Break Out: mock-ups for the owner

31 December 2026, D-73 stream C. **Pictures only. Nothing here is in the app, and nothing is built before the owner says yes.**
Colours, type and radii: `design/tokens/modular-dark.json`; layout after the approved editor window. Smallest text 16 px (the approved editor has 13.5). The waveform is drawn from made-up numbers.

| Picture (1220 x 748 and 1680 x 1014) | Shows |
|---|---|
| `1-break-workflow` | 2 bars give 170.00 BPM; grid; 16 slices on 1/8; target typed |
| `2-break-workflow-project-tempo` | the same with 1/16 and the tempo of a song project |
| `3-break-out` | what is written, and where |
| `4-break-out-folder-exists` | the folder is already there |

**Not available yet:** Slices to tempo. It waits for its own review and says so in the picture.
**Hits, 1/8, 1/16:** on 1/8 and 1/16 the notes are straight, because the slices are. The break's own swing is in the MIDI file only when the slices start on the hits.

## For the owner to decide
1. A **Break** view beside **Edit** in the editor, over the whole width? Or a panel inside the present view?
2. The three steps and their words: right?
3. Break Out writes the break at **its own tempo**, not at the target tempo. The MIDI file then follows the tempo of your project in Ableton; the slices keep their sound and pitch. Agreed?

For information: Break Out never replaces or changes a folder that is there. It offers another name, or Cancel.

"In Ableton" is from Ableton's public manual: several samples dropped on a Drum Rack pad go upwards from that pad. That they go in order of name is our assumption. **Nobody has tried it yet.** C1 is MIDI note 36. Ableton's list of sampler formats does not name SFZ.

Make them again: `python3 make.py` (it stops when text is under 16 px, cut off or outside the window).
