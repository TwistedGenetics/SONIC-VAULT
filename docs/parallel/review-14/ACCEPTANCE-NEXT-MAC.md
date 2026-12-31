# Owner checklist for the next Mac build (not built, not approved yet)

Only what is new or changed since `480edb50`. 14 steps, about 25 minutes. Write **OK**, **Fail** or **Not tried**, and a comment if you like.
**If you have not finished the checklist of `480edb50`,** you can do its steps here instead: the Classic Akai steps (9 to 13) matter most. What you did there you do not repeat.

| Fill in | |
|---|---|
| Build number in Help > About | |
| Mac and macOS version | |
| Sound device, and its sample rate | |
| Date | |

**Before you start:** copy `~/Library/Application Support/SONIC-VAULT` somewhere safe. Use a small test library or copies of your samples. **Turn your volume down** before steps 9 to 11. Not while you are making music.

## 1. Break view

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 1 | Open a break whose tempo you know. Press **Break** beside Edit. Say how many bars it is | The right BPM, to about 0.1. Bars and beats sit where they should | |
| 2 | Try **Hits**, **1/8** and **1/16**. Then press Undo | Hits: the lines are on the hits. 1/8 and 1/16: on the grid. Undo takes back one choice at a time | |
| 3 | Go back to Edit | Everything there is as you know it. Your slices are the same in both views | |

## 2. Break Out and Ableton

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 4 | Choose Hits, press **Break Out**, choose a place, write the files | One new folder: WAV slices, an SFZ kit, a MIDI file, a list. Your break is unchanged | |
| 5 | The same again with the same name | It says that the folder is there and changes nothing in it | |
| 6 | In Ableton: a Drum Rack on a MIDI track, drop **all WAV files** on pad C1, then the MIDI file on the same track. Set the song to the break's tempo | It plays like the original, with its swing. **Is slice 1 on C1, slice 2 on C#1 and so on?** | |
| 7 | If you have a sampler that reads SFZ (sforzando is free): load the SFZ and play from C1 up | The slices in order | |

## 3. Filter

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 8 | Effects, + Add, Filter. Switch it on. Try the shapes, 12 and 24 dB, and turn Cut-off while it plays | It starts switched off. No clicks or jumps. One drag is one Undo step. **Do you like the sound and the controls?** | |

## 4. Loud sounds. Volume down first

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 9 | Set Gain to +12 dB on a loud break. Press Play, then try a key | A question comes **before** any sound. Cancel: silence | |
| 10 | Press **Turn Down to Fit**, then Undo | Gain is lowered so that Peak shows about -0.1 dBFS; one Undo brings it back. Nothing is turned down unless you press it | |
| 11 | Play three or four keys together on a loud sample | The line under the keys says "Output over 0 dBFS" and stays until Clear | |

## 5. Changed behind the scenes

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 12 | An edit with a **pitch change and Classic Akai Revised**, made in `480edb50`: open, play and export it | It opens and plays. A few joins may sound slightly different from a file you exported before. That old file is unchanged | |
| 13 | While a library is being scanned, rate and tag a few samples | The app answers at once | |
| 14 | In a window of its own, stop the editor's sound and click **once** on another sample in the Browse list. Three times | The first click always plays that sample | |

**If something fails:** Help > Export Health and Engineering Report, and send it with the step number.
**Not in this build:** slices to tempo, transient shaper (unless ChatGPT clears it).
