Mock-ups for D-73, stream D. For the owner: [DECISIONS.md](DECISIONS.md).
Make the pictures again: `node render.mjs` (Playwright and Chrome; it stops with an error if a text is cut or lies outside the window).
The measures are the app's (`EditorWindowA::geometry`), with one change: the dock is 192 px high, not 156. [D71-D-CONTROLS](../../research/editor/D71-D-CONTROLS.md) called the place under the play buttons free. That was wrong: the position is there once something plays.
`over--smallest-with-every-line.png` is the tightest case: both extra lines above the waveform, which then is 60 px high, the least the app allows.
