# Testing the integrated build on your Mac (draft)

**What this build is.** A CI test build of the integration branch `integration/2026-12-14` (pull request #15, a draft marked "CI only; do not merge"). It is Phase 1 with the library organisation and the sample editor added. **It is not an approved beta**, and no phase after Phase 1 has been accepted. **Installing it is your decision** (Music Production Protection): nothing here asks you to install it.

It needs macOS 13 Ventura or later on an Apple Silicon Mac, as the Phase 1 build did. **Help › What Works in This Build** lists what works and what is only shown.

**How to tell it apart.** Help › About This Build reads "SONIC-VAULT 0.1.0 (Phase 1 test build)", the same words as the Phase 1 build; the version has not been renamed (a beta name is your decision). What differs is the **Git commit** and **"Database schema: 13"** (the Phase 1 build says 7).

About 30 minutes for the checks below, plus the install.

## 1. Before installing: keep a copy of your data

1. Quit SONIC-VAULT.
2. In Finder choose **Go › Go to Folder…**, type `~/Library/Application Support/SONIC-VAULT` and press Return.
3. Copy that whole folder somewhere safe, for example your Desktop. It holds your library database (`library.sqlite`), settings, log and custom icons. (`~/Library/Caches/SONIC-VAULT` holds only caches that are made again; you need not copy it.)
4. Keep your Phase 1 disk image, so you can go back.

**Why.** On first start this build upgrades your library database from schema 7 to 13. It saves a backup first, in the `backups` folder inside that folder, named `library-v7-<date>T<time>Z.sqlite` (UTC; colons in the time are written as hyphens). After the upgrade, the Phase 1 build refuses to open the library: it says the database is "newer than this build" and changes nothing. **Going back** means: quit, put your copied folder back in place of `~/Library/Application Support/SONIC-VAULT` (or restore the backup file as `library.sqlite`), then open the Phase 1 build.

## 2. Install

1. Open pull request #15 on GitHub (`TwistedGenetics/SONIC-VAULT`, "Integration 2026-12-14…") and click the **Checks** tab.
2. Click the most recent **Build and test** run, then **Summary**. Under **Artifacts**, click **SONIC-VAULT-macOS-test-build**. It downloads a `.zip`.
3. Double-click the `.zip` to get `SONIC-VAULT-0.1.0-<commit>-macOS.dmg`, then double-click the `.dmg`.
4. Drag **SonicVault** onto **Applications** and choose **Replace**. Eject the disk image.
5. Open it. The first time, macOS asks as it did for Phase 1: **System Settings › Privacy & Security › Open Anyway** ([Phase 1 guide](../phase-1/TESTING-ON-YOUR-MAC.md), section 1, steps 5 and 6).
6. Help › About This Build: note the commit, and check "Database schema: 13". The `backups` folder now holds the `library-v7-…` file.

If the status at the top right of the window shows work in progress, let it finish before the checks.

## 3. Organisation (about 10 minutes)

1. Click the **+** at the right of a group's name and choose **Collection**. Name it.
2. Drag three samples from the browser onto the new collection. Click the collection: the three are listed.
3. Right-click the collection: try **Rename**, **Colour** and **Icon…**.
4. Click **+** again and choose **Smart folder…**. Add a rule (for example a category), watch the count change, then **Create smart folder**. Its count in the sidebar matches the list when you click it.
5. Drag a row in the sidebar to another place, then use **Edit › Undo** a few times and **Redo**: each organisation change is one step.
6. **File › Back Up Organisation…**, save the file. Then **File › Restore Organisation…** and choose it: it is added as a new group. Remove it with Edit › Undo, or right-click it › **Delete…**.
7. In Finder, your sample files are where they were and unchanged.

## 4. The sample editor (about 10 minutes)

1. Select a break and choose **Edit › Open in Sample Editor** (⌘E).
2. In the editor, click the **Reverse** row, drag the region markers to crop, set the pitch to +3 st, and click **Normalise**. Play with **A · Processed** and **B · Original**.
3. Press ⌘Z in the editor: it undoes the editor's last edit only. Edit › Undo in the main window still offers its own last step.
4. **Save**. The version appears in the editor's version list. Close the editor and open it again on the same sample: your edits are there.
5. In Finder, the original file's modification date has not changed.

## 5. Slicing (about 5 minutes)

1. In the editor on a break, choose **Transients**, then **Beat grid**, then **Equal**. Beat grid places a marker every eighth note and needs a tempo for the sample: without one, nothing changes (no message yet). Equal divides the region into as many equal slices as there are now.
2. Add a marker by hand, then choose a method again: your marker stays.
3. **Save**, close the editor and open it again: the markers are back.
4. Click **Slices → N virtual samples…** and answer **Make Slices**. The button then becomes unavailable, because every slice exists.
5. In the main window, **Edit › Undo**: the slices are removed, and the editor offers them again.

## 6. The keyboard (about 5 minutes)

Use headphones or your audio interface.

1. With **Keys play: Sample**, hold **A**, **D** and **G** on the computer keyboard together: a chord. Release one: the others play on. **Z** and **X** move the octave. The first press of a new note can take a moment while its sound is made; later presses play at once.
2. Click an on-screen key low down (louder), then near its top (softer).
3. With a MIDI keyboard: play chords softly and hard. MIDI goes to the editor window you used last.
4. Choose **Keys play: Slices**: each key from the root up plays one slice; pressing a key again restarts its slice.

Note anything that clicks, cuts off, plays the wrong sound or the wrong level.

## 6a. Suggestions from the audio (about 5 minutes; Stream D)

The first scan after installing measures every analysed file once more for tempo, key and root note (the status area
says "Measuring suggestions"). You can pause it like any scan.

1. Select a loop whose name has no tempo. In the inspector, open **Analysis** and scroll to **Suggested from the audio
   (not applied)**: the tempo, key, root note and octave check, each with the method that made it (for example
   `tempo/0.4.0`) and its raw score. "none" says why a method gave no answer (for example "mostly percussive").
2. Under **Measured with**, the rows Tempo suggestion, Key suggestion, Root note suggestion and Octave check say
   "complete" with the same versions.
3. Set the loop's tempo yourself in the **Info** tab, then rescan its library: your tempo stays, and the suggestion
   says "your value is kept".
4. Tell us which suggestions were wrong, with the sample's type (loop, one-shot) and what you expected. These are the
   first real-world observations; every accuracy figure so far is from generated sounds.

## 7. What to send back

1. The commit from Help › About This Build.
2. One line per step of sections 3 to 6 ("as expected" is enough), and anything that clicked, stuttered or looked wrong.
3. Whether you keep this build or went back to Phase 1 (and, if you went back, that you restored your copy).
4. If something failed: **Help › Show App Data Folder** and `sonic-vault.log`. It contains file paths from your library, so look through it first.

## 8. What this does not cover

- It is not a beta and accepts nothing: each phase's exit criteria are still reviewed by you before that phase is accepted.
- The placeholders in Help › What Works in This Build: export and pack building, Find Similar Sounds, AI classification (key, tempo and root note from the audio are suggestions only, section 6a), time stretching and pitch shift that keeps the length, adjusting effects, fades and gain in the editor, edited versions in the browser.
- No measurements on your Mac are asked for here, and none are claimed: CI ran this build only on generated test sounds.
- DAW drag-and-drop, hardware devices, Intel Macs and Windows.
