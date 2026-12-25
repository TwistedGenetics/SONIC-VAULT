# Owner acceptance test: width, saving, Groups and packs (Review 07)

For the Mac build `44b401ff` of 25 December 2026 (run 285). About 45 minutes. Write "OK" or what happened instead. The steps for the new
layout are in OWNER-RETEST-D61.md and are not repeated here.

**Before you start**
- Keep a copy of `~/Library/Application Support/SONIC-VAULT`. Your library opens as it is: no rebuild, no new database version.
- Do not run this while you are making music.
- Use copies for steps 21 and 29 to 31: they change, move or replace a file on purpose, in Finder.
- Have ready: **SONIC-VAULT Width Test.wav** (48 kHz; sent with this list, or made by `tests/dsp/width/make_retest_sound.py`).

## 1. Stereo width, first (8 minutes)

Headphones on. System Settings > Accessibility > Audio > "Play stereo audio as mono" off. Write down your **output** and its sample rate.

| # | Do this | Expect |
|---|---|---|
| 1 | Open the Width Test sound in the editor, Repeat on, add Stereo width, press Play **in the editor**. Width 100 % | Low part only left, high part only right |
| 2 | Width 0 % | Both in the middle, the same in both ears |
| 3 | Width 200 % | Each part stronger on its own side, a quieter copy in the other ear |
| 4 | Move Width slowly from 200 to 0 and back while it plays | It changes while you move it, without ticking |
| 5 | Switch between A (original) and B (your edit) at 0 % | You hear the difference each time |
| 6 | Drag the **original** from the list into Ableton, then the editor's tile (Width at 0 %) | The first has two different sides, the second the same sound on both |
| 7 | Open a mono kick, then a nearly mono one, and add Stereo width | A line says the source is mono, or has very little stereo. Width still works and is not switched off |
| 7a | Press Separate window in the editor. Type 0 in Width, then click another sample in the main window's list. Repeat five times with different samples | The clicked sample plays each time. **This failed once on the test Mac**, so please look closely; if it stays silent, say whether the app also felt slow |

If 1 and 2 sound the same, stop here and send Help > Export Health and Engineering Report.

## 2. Saving and quitting (15 minutes)

| # | Do this | Expect |
|---|---|---|
| 8 | Change the pitch, then Quit | It asks. Cancel: nothing is lost. Again with Save: it is there after opening the app |
| 9 | Cut a break into slices and Save. In the main window press Command-Z, then **at once** Command-Q | It asks, and Cancel leaves the slices in the editor |
| 10 | Save again, Command-Z in the main window, then **click in the editor and wait two seconds**, then Command-Q | The slices go from the editor too, and it quits without a question. That is intended: you had nothing unsaved, and the editor follows Undo. Command-Shift-Z brings them back |
| 11 | Save slices, then change them again without saving, then Command-Z in the main window and click in the editor | Your own slices stay, a line says that they were also changed in the main window, and Quit asks |
| 12 | Make slices from a break. Open slice 2 in its own editor and change its pitch, without saving. In the break's editor move the marker of slice 2 and press Save, then Save New Versions | It saves. The slice's editor keeps your pitch |
| 13 | Press Save in the slice's editor | "A newer version was saved elsewhere": Save as Newest, Save as New Sample, or Cancel |
| 14 | Cancel, then Save as Newest, then open the list of versions | Both versions are in the list |
| 15 | Delete an edited sample that is open in an editor, then close the editor | It asks. Save makes a new edited sample, Don't Save leaves it deleted, Cancel keeps the editor open |

## 3. Keyboard, Window menu, changed files (6 minutes)

| # | Do this | Expect |
|---|---|---|
| 16 | In the editor press Space twice quickly, several times. Then hold it down | Each press counts; holding it counts once |
| 17 | Type a name with spaces under Save & Add | Spaces are typed, nothing plays |
| 18 | Tab through the editor | You can see where you are |
| 19 | Open two editors and use the Window menu | Both are listed and come to the front |
| 20 | Play notes on your MIDI keyboard with an editor in front | They play the edit |
| 21 | With a **copy** open in the editor, replace that file in Finder, then export the edit | The message says that it was made from the earlier audio, not from the file as it is now |

## 4. Groups and packs (12 minutes)

| # | Do this | Expect |
|---|---|---|
| 22 | Use the + on a divider and on a folder | The new folder is made in that one |
| 23 | Close a divider with folders inside folders. Drag a sample over it and wait, then onto an inner folder | They open one after the other; the sample lands in the inner folder |
| 24 | Drag a sample in from **Finder** onto the library lists | As before |
| 25 | Right-click a Groups folder and export it as a pack, with folders | The folders in the pack are the same as in Groups |
| 26 | Put one sample in two of its folders and export with "All in one folder" | It is written once, and the report names the place it left out |
| 27 | Put an original and its unchanged edited sample in, and export again | Both are written |
| 28 | Load a pack in Ableton | It plays |
| 29 | Move the file of one sample (a **copy**) away in Finder, and export the pack | No pack is written. The message names the sample and the reason |
| 30 | Look in the destination | Nothing half-made is there |
| 31 | Put the file back and export again | It works |

## 5. Your library (2 minutes)

| # | Do this | Expect |
|---|---|---|
| 32 | Look at your groups, collections and edited samples from before | All there |
| 33 | Quit, open again | The same |
| 34 | Help > Export Health and Engineering Report, and send it | |

Your original files are checked by the automatic tests before and after every run. If you like a check of your own: note the date of a few originals
before you start; they are the same afterwards.
