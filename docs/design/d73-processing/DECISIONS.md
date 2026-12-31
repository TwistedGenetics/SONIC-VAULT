# Filter, transient shaper and peak: seven decisions for Jamie

31 December 2026. **These are drawings. None of it is in the app, and saying yes is not a yes to a paid Mac build.** The sound, the names and all numbers in the pictures are made up.
Pictures are in [png/](png), each at the smallest editor (1220 x 748), at full size (1680 x 1014) and at 115 %.

| | Decide | Picture | My recommendation |
|---|---|---|---|
| 1 | **The controls.** Filter: shape, 12 or 24 dB, Cut-off, Resonance. Shaper: Attack, Sustain, Speed. Drag or type; one drag is one Undo step | [normal](png/normal--full-1680x1014.png) | Yes, as drawn |
| 2 | **How a new effect starts.** Filter: switched off, resonance 0 %, because a filter always changes the sound a little. Shaper: on, at 0 and 0 dB, speed 50 %, which changes nothing | [filter](png/filter-new--smallest-1220x748.png), [shaper](png/shaper-new--smallest-1220x748.png) | Yes |
| 3 | **The Peak line** under the play buttons: how loud your finished edit is, before you play it. If it is over full scale it says so, and `Details` gives the numbers. The bottom panel grows by 36 px, so the waveform is 36 px lower | [over](png/over--smallest-1220x748.png), [measuring](png/pending--smallest-1220x748.png), [every state](png/lines.png) | Yes |
| 4 | **The Output line** under the keys: "Output over 0 dBFS" if what the app really sent out went over, for example three keys at once. It stays until `Clear` | [output](png/output-over--smallest-1220x748.png) | Yes, together with the controls |
| 5 | **A question before a very loud sound**: more than 6 dB over, by Play, the keys, MIDI, a loop or A/B. Until you answer, the new sound does not play. If you drag a control that far, the old sound goes on and the question comes when you let go | [question](png/question--smallest-1220x748.png) | Yes, at 6 dB |
| 6 | **"Turn Down to Fit"**: sets the ordinary Gain so that the peak is -0.1 dBFS. Only when you press it, one Undo step. If it cannot work, it says why and changes nothing | [after](png/turned-down--smallest-1220x748.png), [Normalise is on](png/refused--smallest-1220x748.png), [Gain too low](png/refused-range--smallest-1220x748.png) | Yes |
| 7 | **"A is 6 dB louder"** beside A/B, because the louder one always seems better. Not drawn | none | Later, not now |

**How to answer:** "all as recommended", or the numbers you want different.

**Good to know**
- There is no automatic limiter. Nothing turns your sound down by itself.
- "Over" means that it *may* clip or distort. That depends on your device and your volume, and the app cannot measure it.
- Peak is the highest sample. The curve between two samples can be a little higher (true peak); the line does not show that.
- After your yes: we build it, test it, and send it to ChatGPT for review. Listening comes later, at low volume.
