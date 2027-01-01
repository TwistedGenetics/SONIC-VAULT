# Owner checklist: diagnostic Mac build `3e6890be` (run 288)

**This one list replaces the checklist of `480edb50`.** Steps marked **(480)** were in that list too. If you did one of them already, write "done in 480" and go on. Nothing you accepted before that is in here.

About 50 minutes for everything, in parts A to G. You can stop after any part. If you have little time, do **A, C, D and F**.

| Fill in | |
|---|---|
| Commit in Help > About (should begin with 3e6890be) | |
| Mac and macOS version | |
| Sound device, and its sample rate | |
| Date | |

For each step write **OK**, **Fail** or **Not tried**. The line "Comment" is for anything you like.

**Before you start**
1. Copy `~/Library/Application Support/SONIC-VAULT` somewhere safe.
2. Put the folder with the five **test files** into a small test library. They are made-up sounds, so nothing of yours is at risk.
3. **Turn your volume down** before part A, and keep it moderate.
4. Do not open edits made here in an older build. Not while you are making music.

## Part A. Loud sounds (volume down first)

| Step | Do this | Expect | Result |
|---|---|---|---|
| A1 | In the Browse list click test file **3, VERY LOUD float break** | A question comes **before** any sound: the file goes over full scale | |
| A2 | Press Cancel | Silence. Nothing starts later either | |
| A3 | Click file **3** and at once file **1** | Only file 1 plays | |
| A4 | Open file **4** in the Sample Editor. It plays normally. Set Gain to **+12 dB** and press Play | The question comes before the louder sound. Cancel: silence | |
| A5 | Press **Turn Down to Fit**, then Undo | Peak shows about -0.1 dBFS. One Undo brings the gain back. The app never turns anything down unless you press it | |
| A6 | Open file **5** (steady tone). Play the four white keys C, D, E and F together | The line under the keys says "Output over 0 dBFS" and stays | |
| A7 | With the **mouse**, click Details, then Clear | Both can be reached and work. Clear removes the line | |

Comment:

## Part B. Undo, then Quit (480)

| Step | Do this | Expect | Result |
|---|---|---|---|
| B1 | Cut a break into slices and Save. In the main window Command-Z, then Command-Q. Press Cancel | A question "Undone slices" with three answers. Cancel: the app stays open, nothing is lost | |
| B2 | Command-Q again, **Restore slices and quit**. Open the app and the break | The slices are there | |
| B3 | With a **second** break: slices, Save, Command-Z, Command-Q, **Quit keeping Undo**. Open the app and both breaks | The second has no slices. The first still has its slices | |
| B4 | Change nothing, press Command-Q | It quits at once, no question | |

Comment:

## Part C. Break view, Break Out and Ableton

| Step | Do this | Expect | Result |
|---|---|---|---|
| C1 | Open test file **1** (170 BPM, 2 bars). Press **Break** beside Edit and say it is 2 bars | 170 BPM, to about 0.1. Bars and beats sit where they should | |
| C2 | The same with a break of **yours** whose tempo you know | The right BPM | |
| C3 | Try **Hits**, **1/8** and **1/16**, then Undo. Go back to Edit | Hits: the lines are on the hits. 1/8 and 1/16: on the grid. Undo takes back one choice at a time. Your slices are the same in both views | |
| C4 | Choose Hits, press **Break Out**, choose a place, write the files | One new folder: WAV slices, an SFZ kit, a MIDI file, a list. Your break is unchanged. With Normalise, pitch, stretch or reverse on, it refuses and says why | |
| C5 | The same again with the same name | It says that the folder is there and changes nothing in it | |
| C6 | In Ableton: a Drum Rack on a MIDI track, drop **all WAV files** on pad C1, then the MIDI file on the same track. Set the song to the break's tempo | It plays like the original, with its swing. **Is slice 1 on C1, slice 2 on C#1 and so on, also after slice 9?** | |
| C7 | Only if you have a sampler that reads SFZ (sforzando is free): load the SFZ and play from C1 up | The slices in order | |

Comment:

## Part D. Classic Akai, by ear (480)

This is an **effect with a character**, not a clean time stretch. Pitch and level can change. A longer sound can have gaps or a silent end. **You decide whether you want that sound.**

| Step | Do this | Expect | Result |
|---|---|---|---|
| D1 | A real break, Time stretch on, Classic Akai, fill in Tempo from and Tempo to. Faster and slower | The length fits the new tempo. **Do you accept the sound? Yes or no** | |
| D2 | Classic, Revised and Hard, each with Cycle 300 and 1,000 | You hear differences. **Which do you keep? Does pitch or level disturb you?** | |
| D3 | Make it longer, with Repeat on. Listen to the end and the join | **Do you accept it? Yes or no** | |
| D4 | Drag the stretched break into Ableton. **Turn Warp off** for that clip | Same length and sound as in the editor. The original file is unchanged | |
| D5 | Look at the controls in the Time stretch section | **Do you approve them? Yes or no, and what you would change** | |
| D6 | An edit with a **pitch change and Revised**, made in `480edb50`: open, play and export it. None there: "Not tried" | It opens and plays. A few joins may sound slightly different from a file you exported before. That old file is unchanged | |

Comment:

## Part E. Several editors and questions (480)

| Step | Do this | Expect | Result |
|---|---|---|---|
| E1 | Open three samples in windows of their own. Pitch **+2**, **+5**, **-3**. Bring the first to the front, choose one folder, Save as new sample | One new sample, and it plays at +2. The other two are not saved | |
| E2 | Command-Q, then Cancel | It asks about the two others only. Both stay open | |
| E3 | Make a new folder. While the name question is open: type at once, then Tab and Shift-Tab a few times | Every letter arrives. The keyboard stays inside the question, no sample starts to play | |
| E4 | Stop the editor's sound. Click **once** on another sample in the Browse list, go back to the editor. Three times | The **first** click always chooses and plays exactly that sample. If one is missed: was it the choice, the sound or both? | |
| E5 | Open test file **2** (mono saved as stereo). Add Stereo width, **150 %**. Click on the note below the box, then close and open the row | Width stays at 150 %. Nothing else changes, no extra Undo step | |

Comment:

## Part F. Changes while a sound plays

| Step | Do this | Expect | Result |
|---|---|---|---|
| F1 | Effects, + Add, **Filter**. Switch it on, try the shapes, 12 and 24 dB, and turn Cut-off while it plays | It starts switched off. No clicks or jumps. One drag is one Undo step. **Do you like the sound and the controls?** | |
| F2 | Effects, + Add, **Transient shaper**. Play a break and drag Attack up and down, then Sustain. Then A and B | At 0.0 dB nothing changes. Attack up: the hits snap more. Sustain down: drier. One drag is one Undo step. If it gets very loud, the question comes. **Do you like the sound and the controls?** |  |
| F3 | (480) Repeat on. Change the pitch several times while it plays, also close to the end | It goes on from the same place. No stutter, repeated piece or gap | |
| F4 | (480) Move the crop while it plays: first so that the place you hear stays inside, then outside | Inside: it goes on. Outside: it starts at the beginning of the new crop | |
| F5 | (480) Switch between A and B quickly while it plays | It goes on from the same place. Write down any click or missing sound | |

Comment:

## Part G. The library

| Step | Do this | Expect | Result |
|---|---|---|---|
| G1 | While a library is being scanned, rate and tag a few samples | The app answers at once | |

Comment:

## Part H. Only if you have time (about 15 minutes)

These two are still open from the library phase. They need not be done now.

| Step | Do this | Expect | Result |
|---|---|---|---|
| H1 | In Finder, make an alias of a small folder on an external drive, move the alias into a library folder, and rescan. Play one of its files and drag it into Ableton. Eject the drive, connect it again | The files appear, play and drag. After you connect the drive again they still play, without a rescan | |
| H2 | Run the two speed checks in the Help menu | Each ends with a result. Send the report | |

Comment:

**If something fails:** Help > Export Health and Engineering Report, and send it with the step, for example "C4".

**Not in this build:** slices to tempo and the REPEAT control of break slices.
