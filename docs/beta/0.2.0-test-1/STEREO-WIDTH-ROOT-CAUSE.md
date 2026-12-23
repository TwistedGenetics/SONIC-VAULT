# Stereo width: why no difference between narrow and wide was heard (SV-BETA-002, D-59 section 2)

For the independent reviewer (ChatGPT). Implementation-reported, Linux, 23 December 2026. Base `3e40c8d6`, the build the owner tested. Correction:
`05d7b15f`, then the sweep and the exchange (section 6a) on `integration-work/d59-width`. **Not closed:** it waits for your review and the owner's retest.

## 1. What is wrong, first
| # | Fault | State |
|---:|---|---|
| 1 | **While the Width box was dragged with the mouse, the sound did not change.** The box showed 0 %, the device still got 200 %. The value was set only when the mouse was let go. A person who sweeps from narrow to wide and listens hears nothing during the sweep. The same held for all 13 boxes tried | Corrected for all of them |
| 2 | With the keys playing slices, **B (Original) played the processed slice.** A/B gave no difference there, and the edit was presented as the original | Corrected |
| 2a | **Our first correction was not enough:** a drag from 200 % to 0 % in 2 s **without a stop** was still silent until it stopped: 0 changes heard on the way | Corrected: section 6a |
| 2b | **Each change of the playing sound swelled it by 41 % (3 dB) for 5 ms**, because the engine's cross-fade is meant for two different sounds | Corrected for gain, width, fades, equaliser and vintage: ADR-0038, for your review |
| 2c | **One change repeated 512 frames** (seen once in about 100; one block of the device): the block played between reading the position and handing over the new sound | Corrected for the same stages. **Still possible for pitch, crop and A/B** |
| 3 | **A file whose two channels are the same** takes 200 % and nothing changes. The window does not say so | Not corrected: a proposal (section 7) |
| 4 | **A file with almost no side signal** takes 200 % and hardly changes. The window does not say so | The same proposal |
| 5 | A loud, wide file at 200 % sends samples **above full scale** to the device: 31,118 samples, up to +3.2 dBFS, in our test file. The export dialogue reports clipping for integer formats; playback says nothing | The same proposal |

**No processing fault was found.** The formula, the preview, the device output and the exported files agree.

**Which of these the owner met is not proven.** Fault 1 is certain for anyone who listens while dragging. If the owner compared after letting go, the
likeliest reason is the material (3 or 4). The file name and the way it was changed would settle it.

## 2. How it was measured
- The real model, sample editor and audition engine were run. The device is simulated, and what is kept is what it was given by
  `AuditionEngine::process`: two channels, 44.1 kHz, volume 1. It is not the prepared clip, which is all that had been measured before.
- The width was set as a person does it: typed into the box, or dragged with mouse events on the box.
- Python then compared the device's channels with the signal's own formula, sample by sample, without the app's code: M = (L+R)/2 unchanged,
  S = (L-R)/2 times the width.
- Five generated files: two tones, a wide pad, a narrow break, two identical channels, and a loud side. A long pad and a file of one channel as well.

## 3. The audio
| Width | Side at the device, share of the original's | Left and right | Device against the formula, largest difference | Export (32-bit float) against device |
|---:|---:|---|---:|---|
| 0 % | 0.00000 | identical, sample for sample | 0 | identical |
| 25 % | 0.25000 | | 3.0e-8 | identical |
| 50 % | 0.50000 | | 3.0e-8 | identical |
| 100 % | 1 | the original, bit for bit | 0 | identical |
| 150 % | 1.50000 | | 6.0e-8 | identical |
| 200 % | 2.00000 | doubled before any clipping | 6.0e-8 | identical |

The file dragged out (24 bit, dithered) is within 1.2e-7 of the formula at 200 %.

**DSP-Lab**, unchanged (commit `0195b443`, configuration 1.0.0, no overrides), measured the level of each channel of the two-tone file, at the device
and in the export: 12 of 12 files pass at 0.01 dB. It has no stereo measurement (its limitation LIM-12), so mid, side and correlation are **our own
reference, not DSP-Lab's**.

| Width | Expected, each channel | DSP-Lab, device L / R | DSP-Lab, export L / R |
|---:|---:|---:|---:|
| 0 % | -13.4679 dBFS | -13.4679 / -13.4679 | -13.4679 / -13.4679 |
| 25 % | -13.4005 | -13.4005 / -13.4005 | -13.4005 / -13.4005 |
| 50 % | -13.2046 | -13.2046 / -13.2046 | -13.2046 / -13.2046 |
| 100 % | -12.4988 | -12.4988 / -12.4988 | -12.4988 / -12.4988 |
| 150 % | -11.5297 | -11.5297 / -11.5297 | -11.5297 / -11.5297 |
| 200 % | -10.4576 | -10.4576 / -10.4576 | -10.4576 / -10.4576 |

## 4. Every hypothesis
| Hypothesis | Result | Evidence |
|---|---|---|
| The engine or the output path mixes to mono | Excluded | Section 3; also a unit test of `AuditionEngine` |
| Gain compensation hides the change | Excluded | There is none; the middle keeps its level |
| Dragging the box | **Proven fault** | Fault 1 |
| A typed value, stopped or playing | Excluded | Heard, formula exact |
| Mouse wheel | Not applicable | The boxes do not react to the wheel |
| A/B with Play | Excluded | B is the original, A the edit, both while playing |
| A/B with the slice keys | **Proven fault** | Fault 2 |
| Stage off and on | Excluded | Off is the original's side; on is back at 200 % |
| Two width stages, wrong one changed | Excluded | Each box sets its own; 200 % then 50 % is the original |
| Width after the equaliser or the vintage stage, or before the vintage stage | Excluded | At 0 % both channels are identical in each order |
| An older clip from the cache | Excluded | Each width gave its own output; a key pressed again has the new width |
| A key held down | As designed | It keeps the width it was pressed with, until the next press (lead, 23 December) |
| Save and open again | Excluded | The width is there, and the output is right |
| Export, drag-out | Excluded | Section 3 |
| One channel | Excluded | Refused by name; nothing is exported |
| Little side signal in the material | **Proven to matter** | Section 5. Whether it was the owner's case is not decidable here |
| Two identical channels | **Proven: nothing happens, nothing is said** | Fault 3 |
| A device that opens with one channel | Not decidable here | The engine then gives the left channel only (unit test): 0 % and 200 % still differ, but no width can be heard |
| macOS "Play stereo audio as mono", a headset in call mode, close loudspeakers | Not decidable here | Outside the app |

## 5. The material decides how much can be heard
Side below or above the middle, in dB (RMS), and the correlation of left and right.

| File | 0 % | 25 % | 50 % | 100 % | 150 % | 200 % | Correlation, 100 % to 200 % |
|---|---:|---:|---:|---:|---:|---:|---|
| Wide pad (ours) | none | -14.2 | -8.1 | -2.1 | +1.4 | +3.9 | 0.24 to -0.42 |
| Real stereo drums (r8brain's test file) | none | -24.2 | -18.1 | -12.1 | -8.6 | -6.1 | 0.89 to 0.61 |
| Narrow break (ours) | none | -36.0 | -30.0 | -24.0 | -20.5 | -18.0 | 0.99 to 0.97 |
| Identical channels | none | none | none | none | none | none | 1 to 1 |

200 % always adds 6 dB to the side. In the narrow break that is still 18 dB below the middle, and the level of the whole changes by 0.05 dB. **That such a
change is hard to hear is our expectation, not a listening test.** We have one real stereo drum recording; the breaks here are generated.

## 6. The correction, and its proof
- Each value is set as the box moves, and the sound follows on the way (section 6a), with the mouse still down.
- One undo step for a drag, and none for a drag that ends where it began.
- One render runs at a time, however fast the box moves. The spectrogram is rendered once, when the box is let go.
- Typed values, the recipe, the export and what is saved are as before. Escape did nothing during a drag, and still does nothing.
- A drag that ends where it began leaves Redo as it was. A tension box that had no value yet used to keep a step there; it does not any more.

**It fails on the old behaviour.** The final self-test was run with the old behaviour put back: 18 checks in the app and
15 of the 127 measured rows failed (the held width, the 13 boxes, the slice key under B, and the long file's renders in the app). With the correction,
none fail. What was put back is in [width-raw/old-behaviour.patch.txt](width-raw/old-behaviour.patch.txt).

| Dragged with the mouse while playing | Heard while held: old | Now |
|---|---|---|
| Width; gain; fade in and out; tension in and out | no | yes |
| Equaliser frequency, gain and Q | no | yes |
| Vintage drive and mix | no | yes |
| Pitch, semitones and cents | no | yes |
| Start and End markers | yes | yes |

A slice marker and the sensitivity slider were also dragged with the mouse: each moves, in one undo step at most.

**Other checks that send a finished command where a person drags:** the region in `EditorFixesSelfTest.cpp` (lines 142, 170) and `Main.cpp` (3550), and the
gain in `EditorFixesSelfTest.cpp` (253, 638, 699, 712). They stay, as they test other things; the real drags are now in the width self-test.

## 6a. A sweep without a stop
While a box is dragged, the newest value is rendered every 0.1 s at most. One render runs and nothing queues: when it ends, the newest value is next, and the
last value is always heard. That is about nine renders a second on short sounds. A longer render sets its own pace. Other edits (typed values, the Start and End markers) wait for a pause of 0.12 s, as before.

Width dragged from 200 % to 0 % in 2 s with the mouse, measured at the device (two runs of the final build, the worse one where they differ):

| Sound | Steps before (`pause`) | Steps now | Longest gap | Last value heard after the mouse stopped |
|---|---:|---:|---:|---:|
| Loop of 1.5 s | 1, after the stop | 19 | 180 ms | 79 ms |
| Break, 1.4 s | 1, after the stop | 14 to 18 | 270 ms | 81 ms |
| Sustained tone, 10 s | 1, after the stop | 16 to 18 | 150 ms | 86 ms |
| File of 5 minutes | 1, after the stop | 3: 1 on the way, 2 after | 1.4 s | 2.4 s |

In the break, the side is silent between two hits, and no step can be seen there: its gap is partly the sound's own.

**What an exchange does to the sound.** Width never changes the middle, so any change of the middle is the exchange's doing.

| | Before: equal power | Now: equal gain, place taken by the audio thread |
|---|---|---|
| Swell of the middle, sustained tone | 41 % (3 dB) for 5 ms, each time | 0 % (largest difference 8e-8) |
| Swell of the middle, break | up to 14 % of the peak | 0 % (6e-8) |
| Highest value of a channel beyond what 0 to 200 % can give at that moment, tone / break | 41 % / 12 % of the peak | 0 / 0 |
| Largest step between two samples, tone (its own: 0.0188) | 0.0266 | 0.0188 |
| Level above 5 kHz, tone (its own: -133 dB) | -84 dB | -133 dB |
| Place in the sound | kept, except once (seen with the `seam-fault` build; the cause was there before): 512 frames repeated | kept, also when blocks play in between (unit test) |

A change from 200 % to 0 % in one movement: no swell and nothing outside the sound's own values, on the tone and on the break. It is
heard 15 to 57 ms after the movement.

**Which changes may use equal gain** (level above or below both sounds during the 5 ms, at worst; a break-like and pad-like signal; unit test `[adr38]`):

| Change | Equal power | Equal gain | Used |
|---|---:|---:|---|
| Gain, 1 dB | 2.40 dB | 0.00 dB | equal gain |
| Gain, 0 to -24 dB | 0.00 dB | 0.00 dB | equal gain |
| Width, 200 to 185 % | 2.76 dB | 0.00 dB | equal gain |
| Width, 200 to 0 % | 2.53 dB | 0.00 dB | equal gain |
| Fade out, 0.5 to 0.6 s | 2.85 dB | 0.00 dB | equal gain |
| Equaliser, 800 to 900 Hz | 2.73 dB | 0.00 dB | equal gain |
| Equaliser, 200 to 4000 Hz | 2.15 dB | 1.53 dB | equal gain |
| Vintage SP-1200, drive +0.1 | 2.31 dB | 0.00 dB | equal gain |
| Vintage SP-1200, mix 0 to 1 | 1.55 dB | 0.00 dB | equal gain |
| Vintage SP-1200 to S1000 | 2.83 dB | 0.33 dB | equal gain |
| Pitch, 0 to 1 semitone | 2.25 dB | 2.89 dB | equal power, as before |
| Pitch, 0 to 5 cents | 5.25 dB | 5.51 dB | equal power, as before |
| Crop, start 0 to 1000 | 2.93 dB | 4.96 dB | equal power, as before |

Two remarks. A large jump of an equaliser's frequency dips by about 1.5 dB with equal gain; that is still nearer than the 2.2 dB swell. And our test's first
yardstick was wrong for a large change of gain: it asked for the powers to mix in proportion. It now asks whether the level leaves the range of the two sounds.

**Every other path of the engine is unchanged.** A fixed script (plays, starts from a place, stops, repeat, volume, notes, sounds still loading; blocks of 512,
128 and 37 frames, one and two channels) gives the same 49,896,000 bytes with the engine of `3e40c8d6` and with this one: `compare_engines.sh 3e40c8d6 DIR`.
ThreadSanitizer over the engine's and the exchange's tests (25, the new ones included) reports nothing, and the hooks for allocation, locks and waiting report
nothing on the audio thread.

**Processor.** Playing alone takes 13 to 16 % of one core on this machine (2 cores, no graphics card). The sweep takes 102 % on the loop, 132 % on the tone of
10 s and 192 % on the 5 minute file. Most of it is the window drawing its values: without a render on the way it was 97 % already. The interface never waited
longer than 64 ms. This says little about a Mac.

## 7. Proposal, not built: let a person see it
It waits for the owner's approval. Text and sketch only.

    | Width                                      |
    |  200 %     Side  -18 dB below the middle   |     a reading of the result, made with the render
    |            [####------------------]        |     more bar: more side
    | (i) This file has almost no stereo signal. |     when the side is more than about 20 dB below
    |     Width will hardly be heard.            |     the middle; the limit is to be decided

- Identical channels: "Both channels are the same. Width changes nothing."
- Clipping: "Peaks 3.2 dB above full scale: they are clipped when played or exported to 16 or 24 bit. Lower the gain."

## 8. For the owner: three steps
Files made by us, with `make_width_audio.py listen DIR`; audio is not kept in the repository, so they are handed over separately. Use headphones.
1. **Width 1 - strong side.** Add Stereo width, press Repeat and Play. **Drag** the box slowly from 100 % to 0 % and hold it: the high pulsing tone must
   disappear while you still hold the mouse. Drag to 200 %: it comes back louder (6 dB more than at 100 %).
2. **Width 2 - break with a weak side.** The same. At 0 % and 200 % only the hats change a little. That is right for this file.
3. **Width 3 - identical channels.** The same. Nothing may change at any width.

While you do step 1, listen to the low steady tone as well: **it must not tick** while you sweep slowly. We cannot hear this ourselves.

| File | Side against the middle at 0 / 100 / 200 % | Level of the whole at 0 / 200 %, against 100 % |
|---|---|---|
| Width 1 | none / -3.1 / +3.0 dB | -1.7 / +3.0 dB: clearly different |
| Width 2 | none / -24.0 / -18.0 dB | -0.02 / +0.05 dB: almost the same |
| Width 3 | none / none / none | no change |

If step 1 works, the app is right, and your own file decides how much there is to hear. If nothing changes in step 1, tell us which output you use.

## 9. Checks and raw results
Failures first. Of the 832 tests of the Linux app build, **4 fail, all four known and kept failing on purpose**: the key method (key/0.3.0), the two S-5
stretcher rows, and the AI/DSP port report. None is about width.

| Run | Code | In the app | Measured rows | DSP-Lab |
|---|---|---|---|---|
| `before` | `9abc1912` and the measuring hook | 1 failure | 3 of 111 fail | not run |
| `old` | `da6db61c`: no correction, more boxes tested | 1 failure | 16 of 126 fail | not run |
| `old-behaviour` | the final test, old behaviour put back | 18 failures | 15 of 127 fail | 12 of 12 pass |
| `final` | the code of `05d7b15f` | 0 failures, 233 ok | 0 of 127 fail | 12 of 12 pass |
| `pause` | the final test, pause instead of the sweep put back | 4 failures | 0 of 127 fail; 4 of 4 sweeps fail | 12 of 12 pass |
| `rhythm` | the sweep, engine not yet changed | 6 failures, all faults of the new test or the tension boxes | 4 of 131, the same faults; 4 of 4 sweeps fail | 12 of 12 pass |
| `seam-fault` | equal gain, place still from the editor | 0 failures | 0 of 127; 1 of 6 sweeps fails: the 512 frames | 12 of 12 pass |
| `final2`, `final3` | the code of `1738c15f`, twice | 0 failures, 309 ok | 0 of 127; 0 of 6 sweeps fail | 12 of 12 pass |

The 16th failure in `old` was the Start marker. It was a fault of our measurement (a capture that was too short), not of the app: the marker code has not
changed, and it passes on the old behaviour with a longer capture.

The app's other self-tests (editor, integration, selection, export, MIDI) also pass on the final build: 0 failures. A real CoreMIDI port was not run.
One check in the window gallery had required "sets once, on release". It now requires "while the mouse is still down, one undo step".

Raw results: [width-raw](width-raw). The steps for the width self-test are in `build.yml` (macOS and Linux) and
have **not run in CI yet**: their limits of time (at least 10 steps in 2 s, no wait of 250 ms) were only tried on our machine.

Commands (from `tests/dsp/width/`): `make_width_audio.py test DIR`; `SonicVault --width-selftest OUT --db FILE --peaks FILE`;
`measure_width_output.py OUT DIR`; `dsplab_width.py OUT --dsp-lab-bin DIR`; `material.py FILE...`.

## 10. Limits
- Linux and a simulated device. No macOS, no sound card, no listening.
- Generated signals, and one real stereo recording. That recording is not in our repository (r8brain-free-src, MIT licence).
- A drag of the pitch boxes is heard on its way too, but each change keeps the time, not the place in the music, and uses equal power. It can be heard as jumps.
- The boxes were compared by loudness over time and spectrum. That shows that the held sound is the final one, not that the change is free of clicks.
