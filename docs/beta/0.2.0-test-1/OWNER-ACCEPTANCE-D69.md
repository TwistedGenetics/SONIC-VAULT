# Owner checklist for the diagnostic Mac build (D-69)

Only what is new or was changed. About 25 minutes. **Not a release.** Nothing you accepted before is in this list. Write "OK" or what happened instead.
The build does not exist yet: it needs your yes first.

**Before you start**
- Use a **copy** of your library, or a small test library with a few breaks. Keep a copy of `~/Library/Application Support/SONIC-VAULT`.
- Do not run this while you are making music.
- In Help > About, check that the build number is the one in the delivery note.

## 1. Undo, then Quit (6 minutes)

| # | Do this | Expect |
|---|---|---|
| 1 | Cut a break into slices and Save. In the main window press Command-Z, then Command-Q | It asks "Undone slices": **Restore slices and quit**, **Quit keeping Undo**, **Cancel** |
| 2 | Cancel | The app stays open, nothing is lost |
| 3 | Command-Q again, Restore slices and quit. Open the app and the break | The slices are there |
| 4 | Command-Z once more, Command-Q, Quit keeping Undo. Open the app again | The slices are not there. That was your choice |
| 5 | Change nothing and press Command-Q | It quits at once, no question |

## 2. Several editors (4 minutes)

| # | Do this | Expect |
|---|---|---|
| 6 | Open three samples in windows of their own, one over the other. Change the pitch in each. Bring the first forward and press Save as new sample with a folder chosen | Only that one is saved, with its own pitch, in that folder |
| 7 | Command-Q | It asks about the two others only. Cancel keeps them open |
| 8 | Make a new folder, and while its name box is open type a name straight away | Every letter arrives in the box, nothing plays |

## 3. Classic Akai, by ear (10 minutes)

Use two real breaks at different tempos. It is a **character effect**: the pitch can change, and that is not an error.

| # | Do this | Expect |
|---|---|---|
| 9 | Time stretch on, Classic Akai, Tempo from and Tempo to filled in. Try faster and slower | The length fits the new tempo. Say whether you like the sound |
| 10 | Classic, Revised and Hard, with Cycle 300 and 1,000 | You hear a difference. Say which are useful, and whether pitch or level bothers you |
| 11 | Make it longer (slower tempo) with Repeat on | Small gaps can be heard at the loop's end. Say whether that is acceptable |
| 12 | Drag the stretched break into Ableton | It is as long there as in the editor, and sounds the same |
| 13 | Look at the new boxes in the Time stretch section | Say whether you approve how they look |

## 4. Changes while a sound plays (4 minutes)

| # | Do this | Expect |
|---|---|---|
| 14 | Repeat on. Change the pitch several times while it plays, also near the end | No stutter, no repeated piece, no click |
| 15 | Move the crop while it plays | The sound goes on from the same place |
| 16 | Switch A and B quickly while it plays | The same. A very short swell at the switch is known |

If something fails: Help > Export Health and Engineering Report, and send it with the step number.

**Not in this build:** break to tempo by slices, filter, transient shaper.
