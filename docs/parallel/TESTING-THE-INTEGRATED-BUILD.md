# Testing SONIC-VAULT 0.2.0 Integrated Beta Test 1 on your Mac (draft)

**What this build is.** The beta test build you named in D-51: a CI build of the integration branch `integration/2026-12-14` (pull request #15, a draft marked "CI only; do not merge"). It is Phase 1 with the library organisation, the sample editor, suggestions from the audio, duplicates and similar sounds, and export added. This guide covers only what is new since Phase 1. No phase after Phase 1 has been accepted yet: this test is part of that. **Installing it is your decision** (Music Production Protection): nothing here asks you to install it.

It needs macOS 13 Ventura or later on an Apple Silicon Mac, as the Phase 1 build did. **Help › What Works in This Build** lists what works and what is only shown.

**How to tell it apart.** Help › About This Build reads **"SONIC-VAULT 0.2.0 (Integrated Beta Test 1)"**, with its Git commit and **"Database schema: 14"** (the Phase 1 build reads "SONIC-VAULT 0.1.0 (Phase 1 test build)" and schema 7). The disk image is named `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-<commit>-macOS.dmg`. (A build of pull request #15 from before the change, 15 December, still reads 0.1.0: use a newer one.)

About an hour for the checks below, plus the install.

## 1. Before installing: keep a copy of your data

1. Quit SONIC-VAULT.
2. In Finder choose **Go › Go to Folder…**, type `~/Library/Application Support/SONIC-VAULT` and press Return.
3. Copy that whole folder somewhere safe, for example your Desktop. It holds your library database (`library.sqlite`), settings, log and custom icons. (`~/Library/Caches/SONIC-VAULT` holds only caches that are made again; you need not copy it.)
4. Keep your Phase 1 disk image, so you can go back.

**Why.** On first start this build upgrades your library database from schema 7 to 14. It saves a backup first, in the `backups` folder inside that folder, named `library-v7-<date>T<time>Z.sqlite` (UTC; colons in the time are written as hyphens). After the upgrade, the Phase 1 build refuses to open the library: it says the database is "newer than this build" and changes nothing. **Going back** means: quit, put your copied folder back in place of `~/Library/Application Support/SONIC-VAULT` (or restore the backup file as `library.sqlite`), then open the Phase 1 build.

**What the upgrade adds.** Tables and columns for the organisation, the sample editor, suggestions, similar sounds and export, and (schema 14) for each sample how its decoded-audio fingerprint was made: the hash method and the decoder, with a history of fingerprint changes so your duplicate decisions can be kept after a decoder update. Nothing you see changes, and nothing already in your library is removed.

## 2. Install

1. Open pull request #15 on GitHub (`TwistedGenetics/SONIC-VAULT`, "Integration 2026-12-14…") and click the **Checks** tab.
2. Click the most recent **Build and test** run, then **Summary**. Under **Artifacts**, click **SONIC-VAULT-macOS-test-build**. It downloads a `.zip`.
3. Double-click the `.zip` to get `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-<commit>-macOS.dmg`, then double-click the `.dmg`.
4. Drag **SonicVault** onto **Applications** and choose **Replace**. Eject the disk image.
5. Open it. The first time, macOS asks as it did for Phase 1: **System Settings › Privacy & Security › Open Anyway** ([Phase 1 guide](../phase-1/TESTING-ON-YOUR-MAC.md), section 1, steps 5 and 6).
6. Help › About This Build: note the commit, and check "Database schema: 14". The `backups` folder now holds the `library-v7-…` file.

If the status at the top right of the window shows work in progress, let it finish before the checks.

## 3. Organisation (about 15 minutes)

1. Click the **+** at the right of a group's name and choose **Collection**. Name it.
2. Drag three samples from the browser onto the new collection. Click the collection: the three are listed.
3. Right-click the collection: try **Rename**, **Colour** and **Icon…**.
4. Click **+** again and choose **Smart folder…**. Add a rule (for example a category), watch the count change, then **Create smart folder**. Its count in the sidebar matches the list when you click it.
5. Drag a row in the sidebar to another place, then use **Edit › Undo** a few times and **Redo**: each organisation change is one step.
6. **File › Back Up Organisation…**, save the file. Then **File › Restore Organisation…** and choose it: it is added as a new group. Remove it with Edit › Undo, or right-click it › **Delete…**.
   - The backup dialogue lists what a backup does not carry: audio files and analysis, virtual samples themselves (with their recipes, saved versions and slice markers), Recently Deleted, and the undo history. A backup keeps only where each virtual sample is used.
   - If you moved a virtual sample to Recently Deleted after making the backup, restoring puts it back (Undo moves it there again). One that was already there when the backup was made stays there. This is exact within one library database; across machines it relies on their clocks.
   - Choosing **Replace my organisation** shows what replacing does: your current folders are backed up first and removed, and virtual samples only they used stay in the library database, in no folder, not in Recently Deleted.
7. Click the collection and right-click a sample in it: try **Remove from “…”** (or press Delete), then Edit › Undo; then **Move to** and **Copy to** (another folder or collection, if you have one), each undone with Edit › Undo. Click **▶ Play in order** (beside Order: Manual): the rows play one after another; **■ Stop** stops.
8. With the collection selected, **File › Export Collection…** and save the file; then **File › Import Collection…** and choose it. It asks first, and the import is one step of Edit › Undo. The file does not carry the audio.
9. In Finder, your sample files are where they were and unchanged.

## 4. The sample editor (about 10 minutes)

1. Select a break and choose **Edit › Open in Sample Editor** (⌘E).
2. In the editor, click the **Reverse** row, drag the region markers to crop, set the pitch to +3 st, and click **Normalise**. Play with **A · Processed** and **B · Original**.
3. Click the **Fades** row: set the fade-out to 150 ms (drag the box, or click it and type) and pick a curve. Click the **Gain** row and type −4.5 dB. Use **+ Add** in the Effects header to add an equaliser or a stereo width, then click it to set a band or the width. Then type a fade longer than the sample: it is refused, and the reason appears over the waveform. With **+ Add**, add a **Vintage sampler** too: choose the SP-1200, MPC60 or S1000 style and set Drive and Mix, and listen with **A · Processed**. The styles are inspired by those samplers, not emulations; S950 and Amiga are dimmed until you decide their rate (owner question C-16). How these settings look (PB-1 to PB-11) is not approved yet: say what you think of them.
4. Press ⌘Z in the editor: it undoes the editor's last edit only. Edit › Undo in the main window still offers its own last step.
5. **Save**. The version appears in the editor's version list. Close the editor and open it again on the same sample: your edits, including the fade and the gain, are there.
6. Click the **Spectrogram** tab: the processed result (A) or the original (B) as a spectrogram. Its design is not approved yet: say what you think of it (colours, frequency labels, detail).
7. In Finder, the original file's modification date has not changed.

## 5. Slicing (about 5 minutes)

1. In the editor on a break, choose **Transients**, then **Beat grid**, then **Equal**. Beat grid places a marker every eighth note and needs a tempo for the sample: without one, nothing changes (no message yet). Equal divides the region into as many equal slices as there are now.
2. Add a marker by hand, then choose a method again: your marker stays.
3. **Save**, close the editor and open it again: the markers are back.
4. Click **Slices → N virtual samples…**. Under **Put them in**, choose a collection (the one from section 3), then **Make Slices**. The button then becomes unavailable, because every slice exists.
5. In the main window, **Edit › Undo** twice: the slices leave the collection, then they are removed, and the editor offers them again. Make them again (step 4) for section 6.

## 6. Edited samples and slices in a collection (about 5 minutes)

1. Click the collection: the slices are listed after its samples, each with its own length and marked **Virtual**.
2. Click a slice: it plays after a short render. Click it again: it plays at once (the render is kept). Space stops and plays it, as for any sample. Use the arrow keys through the slices.
3. Select a slice: the inspector shows its **Info**. Change its name and rating there, then Edit › Undo: each change is one step.
4. Double-click a slice (or press ⌘E): the sample editor opens on it.
5. In an editor, change something, then drag the tile under **Save as new variation** (it reads "Drop on a sidebar collection") onto the collection in the main window's sidebar. It asks **Save before adding?**: choose **Save and Add**. The edited sample appears in the collection.
6. **Edit › Undo** in the main window: it leaves the collection again.

## 7. The keyboard (about 5 minutes)

Use headphones or your audio interface.

1. With **Keys play: Sample**, hold **A**, **D** and **G** on the computer keyboard together: a chord. Release one: the others play on. **Z** and **X** move the octave. The first press of a new note can take a moment while its sound is made; later presses play at once.
2. Click an on-screen key low down (louder), then near its top (softer).
3. With a MIDI keyboard: play chords softly and hard. MIDI goes to the editor window you used last.
4. Choose **Keys play: Slices**: each key from the root up plays one slice; pressing a key again restarts its slice.

Note anything that clicks, cuts off, plays the wrong sound or the wrong level.

## 7a. Suggestions from the audio (about 5 minutes, plus the measurement; Stream D)

Opening the new build does not measure your existing library (provisional, your question D-11, option b: no hour of
background work while you make music). New and changed files are measured as part of their scan. For the rest, choose
**Library › Measure Suggestions** when it suits you: the status area says "Measuring suggestions (tempo, key, root note)" with a
count, and Library › Pause Analysis or Cancel Scan stop it as for any scan (what is measured is kept). A full rescan also measures them.

1. Before measuring: select any sample, open **Analysis** and scroll to **Suggested from the audio (not applied)**: the
   rows say "not measured yet" and "Library > Measure Suggestions measures it". Choose **Library › Measure Suggestions**
   and let it finish (or pause it and continue later).
2. Select a loop whose name has no tempo. In the inspector, open **Analysis** and scroll to **Suggested from the audio
   (not applied)**: the tempo, key, root note and octave check, each with the method that made it (for example
   `tempo/0.4.0`) and its raw score. "none" says why a method gave no answer (for example "mostly percussive").
3. Under **Measured with**, the rows Tempo suggestion, Key suggestion, Root note suggestion and Octave check say
   "complete" with the same versions.
4. Set the loop's tempo yourself in the **Info** tab, then rescan its library: your tempo stays, and the suggestion
   says "your value is kept".
5. Tell us which suggestions were wrong, with the sample's type (loop, one-shot) and what you expected. These are the
   first real-world observations; every accuracy figure so far is from generated sounds.

## 7b. Duplicates and similar sounds (about 5 minutes; Stream E, experimental)

After a scan, every sound is analysed for similarity in the background. The files are only read. It pauses while a
scan runs or analysis is paused.

1. Select a sample and open the inspector's **Similar** tab. Its last line reads "Similarity index: N sounds" and
   says whether indexing is still running; wait until nothing is waiting.
2. **Duplicates**: copies of the selected sample, as **Identical file** (the same bytes), **Same audio** (other
   bytes, the same decoded audio) or **Near duplicate** (the same sound after a gain change, trim, sample-rate
   conversion or re-encoding, with its score). If you know a sample that has a copy in your library, select it.
3. On a near duplicate, click **Not a duplicate** or **Is a duplicate**, then **Undo**. Your decision is kept
   through rescans. Nothing is deleted, moved or merged.
4. **Closest matches**: the nearest sounds, with **Compare by** **Spectral** or **Pitch-independent**. Click a match
   to hear it. The other Compare by choices are dimmed with their reason (Overall needs an audio embedding model,
   none is chosen yet, D-13).
5. Tell us which matches made sense and which did not. These are measurements of the sound, not an AI model, and
   how well they find musically similar sounds has not been measured on real libraries.

## 7c. Export and sample packs (about 10 minutes; Stream F)

The export screens follow the proposed designs, not yet approved. **Every device profile is "UNTESTED ON THE
DEVICE"**: the screens, the manifest and the report say so, and nothing here claims that a device loads the export.
**MPC programs are written from public format knowledge only: hardware compatibility unverified.** Export to a
folder on your Mac's internal disk, not onto a device or into a library folder.

1. Choose the collection from section 3 in the sidebar, then **File › Export…**. In the sheet, pick a target (for
   example **Folder of WAV files (DAW, computer)**), Folder or ZIP, and a destination with **Choose…**. The checks run before anything is
   written; if one fails, the sheet says why and Export stays off. A destination inside a library is refused.
2. Choose **Keep every file exactly as it is** (copied byte for byte) or **Convert what the target does not take**,
   then **Export**. The export runs with progress and Stop. At the end, the report says every file was read back
   and checked against the plan.
3. In Finder, open the export: the samples and the manifest. Your source files are unchanged.
4. Select one sample and choose **File › Export Selection…**. In the sample editor, a saved edited sample has its
   own **Export**.
5. Click the **Pack builder** tab at the top of the window: your pack projects and collections, each with Export and
   Kit builder.
6. **File › Kit Builder…** with the collection chosen in the sidebar: 16 pads, velocity layers and round robins,
   with its issues listed, as an SFZ, Decent Sampler or MPC program. Load an SFZ or Decent Sampler kit in software
   you use if you like; do not copy anything to a hardware device for this test.
7. Not built yet: previews (A/B), mono conversion, the pack metadata editor, naming templates and batch variations,
   and the kept-renders cleanup.

## 8. What to send back

1. The commit from Help › About This Build.
2. One line per step of sections 3 to 7c ("as expected" is enough), and anything that clicked, stuttered or looked wrong.
3. Whether you keep this build or went back to Phase 1 (and, if you went back, that you restored your copy).
4. If something failed: **Help › Show App Data Folder** and `sonic-vault.log`. It contains file paths from your library, so look through it first.

## 9. What this does not cover

- This beta test accepts nothing: each phase's exit criteria are still reviewed by you before that phase is accepted.
- The placeholders in Help › What Works in This Build: AI classification (key, tempo and root note from the audio are suggestions only, section 7a); Find Similar Sounds' Overall mode and the other dimmed Compare by choices, and Repitched copy and Same sound, other note (section 7b); export previews, mono conversion, the pack metadata editor, naming templates and the kept-renders cleanup (section 7c); time stretching and pitch shift that keeps the length; the editor's other effects (compressor, saturation, filter, transient shaper, DC removal); edited samples and slices outside folders and collections (where they should appear is your decision); deleting an edited sample; a shared collection file with its audio; dragging the tile out to a DAW.
- The look of the Spectrogram tab and of the Virtual marks: neither is in an approved design yet.
- No measurements on your Mac are asked for here, and none are claimed: CI ran this build only on generated test sounds.
- DAW drag-and-drop, hardware devices (no export has been loaded on a device; every device profile is untested on the device, MPC programs unverified), Intel Macs and Windows.
