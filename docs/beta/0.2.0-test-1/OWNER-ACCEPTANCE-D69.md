# Owner checklist: diagnostic Mac build `480edb50` (DIAGNOSTIC, run 287)

Only what is new or was changed. 16 steps and two short extras (8a, 8b), about 27 minutes. **Not a release.** Corrected after Reviews 10 and 11.
For each step write **OK**, **Fail** or **Not tried**, and a comment if you like.

| Fill in | |
|---|---|
| Build number in Help > About | |
| Mac and macOS version | |
| Sound device, and its sample rate | |
| Date | |

**Before you start**
- Use a **copy** of your library, or a small test library with a few breaks. Keep a backup of `~/Library/Application Support/SONIC-VAULT`.
- Do not open edits made here in an older build. It keeps the sound safe, but a save there stores the wrong length.
- Not while you are making music. **Keep the volume moderate:** switching sounds can be up to 3 dB louder for 5 ms.

## 1. Undo, then Quit

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 1 | Cut a break into slices and Save. In the main window press Command-Z, then Command-Q | A question "Undone slices": Restore slices and quit, Quit keeping Undo, Cancel | |
| 2 | Press Cancel | The app stays open, nothing is lost | |
| 3 | Command-Q again, Restore slices and quit. Open the app and the break | The slices are there | |
| 4 | Take a **second** break, cut it into slices and Save. Command-Z in the main window, Command-Q, **Quit keeping Undo**. Open the app and that break | The slices of the second break are not there. The first break still has its slices | |
| 5 | Change nothing and press Command-Q | It quits at once, no question | |

## 2. Several editors and questions

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 6 | Open three different samples in windows of their own. Set pitch **+2**, **+5** and **-3**. Bring the first to the front, choose one folder, press Save as new sample | One new sample in that folder, and it plays at +2. The other two are not saved | |
| 7 | Command-Q, then Cancel | It asks about the two others only. Both stay open | |
| 8 | Make a new folder. While the name question is open: type a name at once, then press Tab a few times and Shift-Tab a few times | Every letter arrives in the box. The keyboard stays inside the question. No sample starts to play. Say if anything behind it reacts, even for a moment | |
| 8a | The click that got lost twice in the Mac's own test. Open the Sample Editor in a window of its own and stop its sound. Click **once** on another sample in the Browse list. Go back to the editor. Do this three times | Each time the **first** click chooses that sample and plays exactly that one. Back in the editor, the list's sound stops. If a click is missed: was it the choice, the sound or both? Does a second click work? Stop if anything is saved or played that you did not expect | |
| 8b | The note under the Width box. In an editor window that is large enough, take a **mono** sound saved as a stereo file (or one with almost no stereo). Add Stereo width, set it to **150 %**. Click on the text of the note below the box. Then close and open the Stereo width row. No note or no such sample: write **Not tried** | Width stays at 150 %. No text box opens, nothing else changes, and Command-Z has no extra step for the click. The row closes and opens as usual. You do not need to test the sound of the width again | |

## 3. Classic Akai, by ear

This is an **effect with a character**, not a clean time stretch. Pitch and level can change a lot. When you make a sound longer, its end can be cut off or silent, and a loop can have a gap. **You decide whether you want that sound.**

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 9 | Take a real break. Time stretch on, Classic Akai, fill in Tempo from and Tempo to. Try faster and slower | The length fits the new tempo. **Do you accept the sound? Yes or no** | |
| 10 | Try Classic, Revised and Hard, each with Cycle 300 and 1,000 | You hear differences. **Which do you want to keep? Does pitch or level disturb you?** | |
| 11 | Make it longer, with Repeat on | Listen to the end and the join. **Do you accept it? Yes or no** | |
| 12 | Drag the stretched break into Ableton. **Turn Warp off** for that clip | Same length and sound as in the editor. The original file in your folder is unchanged | |
| 13 | Look at the new controls in the Time stretch section | **Do you approve them? Yes or no, and what you would change** | |

## 4. Changes while a sound plays

| # | Do this | Expect | Result and comments |
|---|---|---|---|
| 14 | Repeat on. Change the pitch several times while it plays, also close to the end | It goes on from the same place in the sample. No stutter, repeated piece or gap | |
| 15 | Move the crop while it plays: first so that the place you hear stays inside, then so that it falls outside | Inside: it goes on from the same place. Outside: it starts again at the beginning of the new crop | |
| 16 | Switch between A and B quickly while it plays | It goes on from the same place. If A has cropped that place away, A starts at its beginning. Write down any click, distortion or missing sound | |

**If something fails:** Help > Export Health and Engineering Report, and send it with the step number.

**Not in this build:** break to tempo by slices, filter, transient shaper. You do not need to repeat anything you accepted before.

**Other comments:**
