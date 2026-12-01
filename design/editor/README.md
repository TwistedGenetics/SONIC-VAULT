# Editor mockups (Stream C) — for owner approval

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
