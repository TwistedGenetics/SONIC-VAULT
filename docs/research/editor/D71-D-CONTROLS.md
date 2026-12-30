# Controls for the filter and the shaper, and the peak before playing: proposal

30 December 2026, for Review 11, section 5 and R11-D4. **A proposal. Nothing of it can be seen in the app, and none of it is built before the owner has approved it.**
Built and tested, without an interface: the measurement in section 3 (`sv/render/PeakReport.h`).

## 1. Why the peak comes first
The filter can raise a sound by up to 28.86 dB, the shaper by 12 dB, both together by up to 40.9 dB (calculated). Nothing in the app limits that, and today only Export Audio says it, after the file is written. So the controls and the peak line are **one package: no control without the line.**

## 2. The controls
As the approved bodies of Gain, Width and Equaliser (GUI-DEVIATIONS 5c): a click on the row's name opens its body in the rack. Values in the large boxes (21 px bold), labels 14 px or more, drag or type, one Undo step for a drag.

```
 Filter                                   [ On ]      Transient shaper                         [ On ]
 [ Low-pass v ]   [ 12 dB ]  [ 24 dB ]                 ATTACK        SUSTAIN       SPEED
  CUT-OFF              RESONANCE                        0.0 dB        0.0 dB        50 %
  1,000 Hz             0 %
```

| | Range | Starts at |
|---|---|---|
| Filter: shape | low-pass, high-pass, band-pass, notch; for the last two "2-pole, 4-pole" instead of 12, 24 dB | low-pass, 12 |
| Cut-off | 20 Hz to 0.45 of the rate, at most 30 kHz | 1,000 Hz |
| Resonance | 0 to 100 % | **0 %** |
| Shaper: attack, sustain | -12 to +12 dB | **0 and 0**: the sound is unchanged, bit for bit |
| Speed | 0 to 100 % | 50 % |

**A filter has no setting that changes nothing.** Even the highest cut-off takes some treble away. So a new filter is added **switched off**, with the values above; the person switches it on. The shaper can be added switched on.
A value outside the range is refused with the reason, never moved to the limit in silence. With controls, the warning before switching off and "cannot be switched on" go away.

## 3. The peak line
One line, always visible, also in the smallest editor (1,220 x 748), directly below the play buttons: the smallest layout has 264 x 45 px free there. 18 px bold, light on dark; contrast at least 7 to 1 (the existing colours give 13 on the panel and 11 on the warning field).
**Words and a sign carry it; the colour only helps.**

| State | The line says |
|---|---|
| fits | `Peak -3.2 dBFS` |
| over | `▲ OVER BY 7.4 dB` and, 16 px, where there is room (in the smallest editor as a tooltip of the line): `16- and 24-bit files will be clipped (1,204 samples). 32-bit float keeps it. You hear it clipped.` |
| being made | `Peak ...` : the old number is taken away at once, never shown as the new one |
| cannot be rendered | `Peak not known: this edit cannot be rendered` |
| B, the original | the original's own peak, with the word `Original` |

- **The order is: render, measure, show, then play.** The app already renders the whole edit before it plays it, so this costs one more pass over the sound and nobody waits for a number.
- It is the peak of the **finished** edit, after gain and normalising: what a file would hold.
- **Two things are never mixed.** *Over full scale* is a value above 0 dBFS; the edit and a 32-bit float file hold it unharmed. *Clipped* is what a 16- or 24-bit file, or the device, cuts off. The number of clipped samples is the number the export would report.
- The true peak (between the samples) is in the tooltip and in the export text, not in the line: two numbers side by side are confusing.

**What goes to the device is another number.** Notes on the keys add up, the volume follows, and a change while it plays adds up to 3.01 dB for 5 ms (equal power). So beside the volume there is a second sign, `▲ OUTPUT CLIPPED`, measured on what really leaves the app.
It stays until it is clicked. It needs two counters in the audio engine (written there, only read by the window; no lock and no memory on the audio thread). The peak line does **not** add the 3 dB: it would call a sound too loud that fits.

## 4. What it does not do
- **No limiter, no automatic gain, no normalising**, and no text that suggests one.
- `Turn down to fit` appears beside the line when it is over. It sets the ordinary **Gain** so that the peak is -0.1 dBFS. It is the person's own act: one Undo step, seen in the Gain row. It is unavailable while Normalise is on, because Normalise comes after Gain.
- **A and B at different levels:** the louder one always seems better. The A/B switch says `A is 6.1 dB louder` (loudness by the existing measurement). It changes nothing by itself.

## 5. Safe listening
- Before the **first** Play of a render more than 6 dB over full scale, in each editor: "This is 14.2 dB over full scale. It will be loud and distorted. Turn your volume down first." `Play` / `Turn Down to Fit` / `Cancel`.
- While a control is dragged the peak changes before the new sound takes over. If a drag goes from "fits" to more than 6 dB over, the old sound goes on and the line says `▲ ... release to hear it`.
- In the notes for the first test: volume low, resonance from 0 upwards, no headphones at first, no full-scale bass at 100 % resonance.

## 6. For the owner to decide
| | Proposed |
|---|---|
| 1. The two bodies and their ranges (section 2) | as drawn |
| 2. A new filter is added switched off | yes |
| 3. The peak line: its place, size and words (section 3) | below the play buttons, 18 px |
| 4. The second sign for the device's output | yes, with the first controls, not later |
| 5. The question above +6 dB, and the drag that waits | yes; without it the line alone warns |
| 6. "Turn down to fit" and its -0.1 dBFS | yes |
| 7. "A is ... louder" | can come later |

After that: a mock-up picture at 1,220 x 748 and at full size for approval, and only then code. For the reviewer: is one sentence for "you hear it clipped" right for a device that takes more than full scale (some do)? The proposal says it anyway, because the app cannot know.

## 7. The measurement that exists
`peakReport (render)`: highest value, its channel and place, true peak, samples over full scale, samples a 16- and a 24-bit file would clip, anything not finite. `exchangePeakBound (a, b)`: the most an equal-power change can reach, `sqrt (a^2 + b^2)`.
Tests (`test_peak_report.cpp`): the exact borders (+1.0 is clipped and not over; just under -1.0 is over and not clipped), equal to what the encoder really counts for 12 renders with both stages, and the render is unchanged by being measured.
The counts are for a file without dither. Dither can move a sample that lies at the very end of the range by one step.
