# Owner retest: only what was corrected

For the corrective Mac build of SONIC-VAULT 0.2.0 (D-57, D-58). About 30 minutes. What you already confirmed is not
repeated here. Write "OK" or what happened instead; skip any step you like.

**Before you start.** Keep a copy of `~/Library/Application Support/SONIC-VAULT`, as last time. Your library is opened as it
is: no rebuild and no new database version. The first start checks file names again once, in the background; everything you
set yourself is kept. Do not run this while you are making music.

## 1. Finding and choosing samples (8 minutes)

| # | Do this | Expect | Report |
|---|---|---|---|
| 1 | Type `Test123`, then `808_Bass_01_F` | The file with that name is first each time | 013 |
| 2 | Type `amen 170` and remove the tempo filter with its x | The results widen; the word is searched as text | 013 |
| 3 | Click one sample, Command-click two more | "3 selected" above the list | 022 |
| 4 | Right-click one of them, choose Rating, five stars. Then Edit > Undo once | Exactly those three change, then go back | 022 |
| 5 | Drag one of the three to a Finder folder | All three files are copied | 022 |
| 6 | Double-click a sample | The editor opens on it | 014 |
| 7 | Click "New group or collection..." in the sidebar, make a collection, drag two samples in, quit and reopen | It is there once, with both samples | 001 |
| 8 | Select `26.E.wav`, open Pack builder, then add another with "Add or change in Browse" and export | It names your samples, and the folder holds those files | 011 |

## 2. Names, notes and duplicates (7 minutes)

| # | Do this | Expect | Report |
|---|---|---|---|
| 9 | Look at `Amun Re FX_01` and others in "09 FX", then at a vocal FX you know | Sound effects; the vocal one is still a Vocal effect | 009 |
| 10 | Click Category and type `sound` | It jumps to Sound effects; Return chooses it, Escape changes nothing | 017 |
| 11 | Select an FX sample with no root note, type `F1`, press Return | F1 stays. **If not, note the file name and what the field showed:** we could not reproduce your exact case | 018 |
| 12 | Open Info on a sample whose name and root note disagree | The file's note, the name's and the measured one each have a row; Accept makes one yours | 008 |
| 13 | Select a few samples, right-click, Analyse Selected Samples | Progress with Cancel; nothing you set changes | D-57 §5 |
| 14 | Open Similar on a sample that has a copy, then Library > Review Duplicates | The copies are listed first; nothing there deletes or moves a file | 010 |

## 3. The sample editor (10 minutes)

| # | Do this | Expect | Report |
|---|---|---|---|
| 15 | Open a sample | Play is not lit; one click plays | 019 |
| 16 | Switch Repeat on and press Play | It repeats at once | 021 |
| 17 | On a **stereo** sample add Width and move it to 0 % and 200 % while it plays | You hear it narrow and widen at once | 002 |
| 18 | Add Width to a **mono** sample | The window says it cannot be applied and that you hear the original | 002 |
| 19 | Zoom in, press Fit, then drag the Start and End tabs | Both tabs are in view and follow the mouse | 003, 020 |
| 20 | In Slice double-click the waveform, drag the new marker, then right-click and Remove | It is added, moves and goes; Command-Z brings it back | 004 |
| 21 | In Slice choose Equal and type 12 | Twelve slices | 006 |
| 22 | Change something, do not save, choose Export Audio | The new file sounds like the edit; the original is unchanged | 012 |
| 23 | Drag the tile to the Desktop, then into Ableton | A WAV that sounds like the edit. **Say what Ableton does** | 016 |
| 24 | Set a loop in a sample, export it and load the file in your sampler | The loop is there. C3 or C4 as root is only a placeholder when none was known | SV-ENG-001 |

## 4. With your own equipment (5 minutes)

These could not be tested without your Mac.

| # | Do this | Expect | Report |
|---|---|---|---|
| 25 | Unplug your MIDI keyboard while the app is open, then plug it in again | The name at the top follows and the keys play | 005 |
| 26 | With the app open and silent, play a clip in Ableton | You hear it. If not, note the output device and sample rate in both programs, quit SONIC-VAULT and play it again | 015 |

## 5. How it looks

| # | Do this | Report |
|---|---|---|
| 27 | Preferences, tick "Larger interface" | Anything cut off or hard to read |
| 28 | The top of the main window after the first start has finished | "Library up to date". If it says that files were not updated, send the names from the log |
| 29 | The bottom of the main window | Any text that still mentions Phase 3 |

You do not have to try these; they were found and corrected by our own tests, and your present build has them: Undo after removing a library could
write old values onto other files; a note worked out from your root note could stay after Reset; a scan with a full disk closed the app.

Not in this list on purpose: tempo of very short loops (007). The new method is built but off until ChatGPT has reviewed it.
