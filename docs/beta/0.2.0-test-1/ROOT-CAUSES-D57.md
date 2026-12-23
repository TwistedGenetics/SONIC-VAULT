# Root causes of the corrective round (D-57, delivery item 2)

One line for each entry. The full record, with files, lines, tests and limits, is `fixes/<ID>.md` in the corrective tree. All results are
implementation-reported, on Linux; the macOS column is the consolidated CI run. "Reproduced" means that a test failed on the old code first.

| ID | Actual cause | Reproduced | Main commits |
|---|---|---|---|
| 001 | The only control for a new group was on an existing group's heading; a real library starts with none. The migration was not at fault | yes | `8e32fa32`, `977c4fde` |
| 002 | The width calculation was right. Edits and A/B were heard only after Play was pressed again, and a refused stage (width on a mono sample) fell back to the original without saying so | in part: that this is what the owner heard is likely, not proven | `31e72c7b`, `2b7041bd` |
| 003 | Only the 4-pixel line could be grabbed; the tabs beside it were drawn but took no mouse | read | `31e72c7b` |
| 004 | Markers were only drawn; nothing connected them to the mouse | read | `31e72c7b` |
| 005 | Two separate lists of MIDI inputs: the app's own, opened once at launch, and the one Preferences edits | read | `468cbf84`, `1b4ebb5c` |
| 006 | Equal made "as many slices as now", so nothing with none. Sensitivity was shown where it does nothing | read | `31e72c7b`, `28b8d2fc` |
| 007 | The method refuses anything under 2.0 s; one bar above 120 BPM is shorter | yes (51 of 51) | `1194a1fc`; **off until the reviewer decides** |
| 008 | The note stored in the file wins by design; the window showed only the winner, with nothing to accept | read | `be55da35`, `c8e6dd1d` |
| 009 | The last word of a category's short name counted as its name, so "fx" also meant `vocals.fx` | yes | `32639819` to `f9badbee` |
| 010 | Copies stood under other controls and no view showed groups. The similarity score has no length in it | yes | `8c60558a`, `a2e6d2c5`; length rule with the reviewer |
| 011 | Every tab change reset the browser to All Samples, first row | yes | `8e32fa32`, `1ecd0478` |
| 012 | Not built: Export worked on saved versions only | - | `d67ceecc`, `ec3fe009` |
| 013 | The text was cut into numbers and notes before it was looked at as a name, and every filter was required | yes | `64fb9a62`, `65ad6114` |
| 014 | Double-click opened only edited samples | yes | `8e32fa32` |
| 015 | No defect found in the code: no exclusive use of the device | not possible here | none |
| 016 | Not built: the tile's drag ended in the sidebar | - | `d67ceecc` |
| 017 | Not built: plain drop-down | - | `7e76829a` |
| 018 | A note without an octave was refused in silence; typed text could go to the next sample. **The owner's exact case was not reproduced** | no | `c8e6dd1d` |
| 019 | Play began as "on" and followed clicks, not the audio engine | read | `c587274e`, `f6145a1d` |
| 020 | With the whole sample in view the End tab lay outside it | read | `31e72c7b` |
| 021 | The button began as "on" while the setting used for playing was a second value, "off" | read | `c587274e` |
| 022 | Never built: one row number was the selection | - | `b45439a1`, `8e32fa32` |

## Found by our own testing in this round

| ID | Actual cause | In the owner's build? |
|---|---|---|
| SV-ENG-001 | The WAV writer had no place for loop points or a root note, and nobody read the recipe's request for them | yes |
| SV-ENG-002 | A conversion passed on the audio only, not the source file's own loop | yes |
| SV-ENG-003 | A callback went on after it had deleted the panel that owned it | no |
| SV-ENG-004 | Two buttons looked for a file in a list that leaves music out | no |
| SV-ENG-005 | Undo knew samples by a row number that the database gives out again after a library is removed | **yes** |
| SV-ENG-006 | "Add to" passed originals only; work for each selected sample on the window's thread; two writes where one was needed | no |
| SV-ENG-008 | After Stop the button stayed lit until the next reading, so a quick Play was taken as Stop | no |
| SV-ENG-009 | Search and names share one word list; the correction of 009 changed the meaning of "vocal fx" in searches | no |
| SV-ENG-010 | A note worked out from the person's root note was stored as if they had set it, and then never worked out again | **yes** |
| SV-ENG-011 | An error on one file left the loop of the one-time name update and ended the folder scan, again at every start | the same code, yes; no such error is known there |
| SV-ENG-012 | A scan that could not store a result destroyed a running thread, which closes the app | **yes** |
| - | Undo of a category on 13,012 samples took over 30 s: the vocabulary was loaded once for each sample. Now about 3.5 s | the batch edit is new |
