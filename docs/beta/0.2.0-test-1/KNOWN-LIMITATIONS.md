# Known limitations of 0.2.0 Integrated Beta Test 1

Taken from the lead's delivery record, `docs/parallel/BETA-0.2.0-TEST-1.md` on `develop` (sections 2 and 3), as
it stood on 22 December 2026. Only the wording is shortened; nothing is added except the two export items marked
"Stream 3". The list in the app, **Help › What Works in This Build**, is the authority for the build you have.

## Not in this build

- **Edited samples and slices outside a folder or collection:** they appear only where you put them. Opening the original names them.
- **Transparent time stretch, and pitch shift that keeps the length:** not available. No stretcher has passed its tests. Classic Akai is a character effect (below).
- **Compressor, DC removal, filter and character effects:** not available.
- **Mono export:** not available. Its channel processing is held for the independent review. So the Polyend
  Tracker profile writes a stereo sample in stereo, although its untested device notes list mono only. Pack QA
  warns about it.
- **Pack details, file-name and variations screens:** not built. They wait for your decision on the designs.
- **Genre from audio, personal learning, model evaluation:** not available.
- **Dragging out to a DAW:** the editor's tile now hands over a WAV of the current edits. It has not been tried with any DAW.
- **Tempo of one-bar loops under 2 seconds:** none is given. A method is built but off until the independent review.
- **Saved layouts, density settings, column reordering:** not available.

## Works, with a limit you should know

- **New screens (D-61):** tested on Linux with generated sounds and simulated mouse and drag events. A real drop from Finder and a drag out of the new
  lists have not been tried on a Mac.
- **Small windows with large text:** at 1,280 by 800 and 150 % each half shows two whole rows, at 1,440 by 900 three. The strip with the waveform starts
  hidden there; View brings it back. In narrow lists the rating is only in the information.
- **Collections tab while the editor is open in the main window:** the tab is highlighted and the editor stays in front until you close it.
- **Folders deeper than 16 levels:** the build `3e40c8d6` opens such a library, but cannot make or move folders there, nor write its organisation backup.
- **Sample packs and deep folders (D-63):** a pack can have 64 folders one inside the other, below its own; Groups allows 256. A deeper one is refused
  before anything is written, and the folder is named. "All in one folder" has no such limit.
- **Sample packs are whole or not written (D-63):** when a file goes away, changes or cannot be read while the pack is written, the export stops, names it, and leaves nothing.
- **Stereo width on your output (SV-BETA-002):** accepted by the owner on his Mac, 28 December, build `44b401ff`.
- **"Very little stereo":** -31 dB is a provisional limit. The notice describes the sound as loaded, before the effects.
- **Undo in the main window with an editor open (D-63):** an editor with nothing unsaved follows it, also when the undone step was saving slice markers.
  Redo brings them back. An editor with slice changes of its own keeps them and says so.
- **The original changed or went away while its editor is open:** the editor plays and exports the audio it loaded, and says so. Sample packs refuse.
- **Lists with 5,000 folders:** a step can take 50 to 100 ms at times (SV-ENG-040, open). Measured on Linux.
- **Width moved quickly on a steady tone:** the sound follows in 6 to 11 steps on a slow computer, where 10 are wanted (SV-ENG-041, open).
- **Not tested on macOS:** the changes since `44b401ff` (D-66 to D-69). **On Windows:** nothing since `b576c818`. The whole app has not been run with the thread checker.
- **A link inside a dropped folder that leads into another library:** its files are listed twice and shown as exact duplicates (KI-75).
- **Changing pitch or crop, or A to B, while a sound plays (SV-ENG-018):** corrected in D-67 and proven on Linux with a simulated device; not yet run on a Mac. The sound now goes on at the same
  place of the source. With pitch and A/B a sound can swell by up to 3 dB for 5 ms at the switch, as before; one at full level then goes over it, and nothing limits it. With Reverse it goes on after the same time, not at the same place.
- **Classic Akai (D-67): a character effect, not a clean time stretch.** The pitch is not guaranteed: heard over the whole sound it can be off by up to 86 cents in the first test, and with cycles shorter
  than half a wave it moves with the length, as on tape. The second cycle of Classic is often quieter than the first (up to 2.6 dB in the first test, 6.2 dB in the new one). High tones above 3.3 kHz can
  lose more level. Above ×1 the end has gaps (up to 0.1 s at ×4 with cycle 1,000), so a loop can stutter there; below ×1 the last moments are cut off. The original program does the same. Both original tests
  and two of the new ones stay marked as failed. No emulation of a device. Measured on generated tones, on Linux only.
- **A Classic Akai edit opened in an older build:** `44b401ff` and `3e40c8d6` call it unavailable, play only the original, refuse to export it, and keep the stretch when you save. Three limits there: a save
  stores the length without the stretch, so a wrong number is shown until you change and save it here; a very long fade-out can be shortened by a crop; Off cannot be switched back except by Undo.
- **A slice with a stretch of its own:** when you really move its marker, its new version takes the break's settings, and its own stretch is only in the earlier version. Save names the slice; Make Slices does not.
- **Undo, then Quit (SV-ENG-047):** the app asks before undone slice markers are lost. Redo of anything else is still lost at Quit, without a question. Not yet run on a Mac.

- **Hardware:** no export has been loaded on any device. Every device profile is marked "Untested on the
  device". MPC programs are marked "hardware compatibility unverified". Do not copy an export onto a device for
  this test.
- **SFZ and Decent Sampler programs (Stream 3):** written from the formats' documentation and marked "Untested in
  a player". You may load one in software you use and tell us what happens.
- **Suggestions (tempo, key, root note):** shown as evidence only and never applied. Every accuracy figure so far
  is from generated sounds, not real libraries.
- **Near duplicates:** experimental. On generated tonal one-shots, only about 7 in 100 suggested pairs were real
  variants at 10,000 sounds (about 24 in 100 at 1,000). Neighbouring notes of one sound are the cause.
- **Similar sounds at very large libraries:** at one million sounds the searches are fast enough, but memory use
  is above the 1 GB limit. Measured in the cloud workspace only, not on a Mac.
- **Organisation backup:** does not carry virtual samples, their recipes, versions and slice markers, Recently
  Deleted, or the undo history. The backup dialogue says so.
- **Vintage sampler effect:** two of its measurement targets were changed after measuring. Both results are
  recorded for the independent reviewer; the effect is not accepted yet.
- **Main window keyboard and module rack:** play the original only. The keyboard's root comes from the sample
  (or C3), and its range is one octave each way.
- **Export onto a card or a Windows disk (Stream 3):** if a pack, folder or sample name has a character the
  destination does not allow, the export is refused before anything is written, and says which names. Tested with
  an emulation only, not on a real card.
- **Export interrupted (Stream 3):** if the app stops or the card is removed while a pack is being put in place,
  the next start puts the destination back as it was (a pack you were replacing is restored) and lists the
  export as failed; a pack is in its place only when everything it needs is there. Tested with simulated faults
  on Linux only: not with a card really pulled out, not with power loss, not on a real exFAT or FAT32 card, and
  not on Windows (where the app cannot ask the system to flush a folder). Wait for the export to finish and
  eject the card before removing it.
- **Loops and root notes in converted samples (Stream 3):** when a pack export converts a sample, the first loop and
  the root note in the original file go with it. More loops are not written, nor one that lies outside the audio; the
  export report says so for that file. A tempo (`acid`) in the original is not carried over; nor is a root note
  that is stated only in an `acid` or `inst` chunk. Files that are copied unchanged keep everything.
- **Export beside other programs (Stream 3):** on exFAT, FAT32, network folders and Windows, the app checks that a
  name is free and then renames; another program creating the same name in that instant could be written over.
- **Dither (Stream 3; proposed rule, not yet accepted by the reviewer):** with "When reducing (TPDF)" a file is
  dithered only when it is written with fewer bits than its audio has, or after resampling or processing. A
  sample you only trimmed or reversed is still dithered when written as 16 or 24 bit.
- **Slicing, Sensitivity:** on many samples the slider finds the same transients at every setting. The slicer then says
  "same at any setting". A wider range is proposed to the reviewer and is not in this build. Equal slicing has its own number.
- **Slicing, markers kept:** slices you placed by hand are kept when slices are found again, so the total can be more than
  the number you asked for.
- **Editor, Save & Add:** always makes a new, independent edited sample. It takes the place of "Save as new variation"; "Copy as" is gone. One
  saved without a folder is found by opening its original, where it is named at the top.
- **Editing thousands of samples at once:** in one test on 13,012 samples, Undo of a category change held the window for about 3
  seconds (cloud workspace, without the window's own refresh). Nothing is lost.
- **Editor inside the main window:** only where all its controls fit. That needs a main window of about 1,530 by 920 points, or 1,456 wide with
  narrower folder lists. On smaller windows, and at 150 % interface size on common displays, it opens in a window of its own. Bringing the main
  window forward can then cover it; open the same sample again to bring it back. Measured on Linux, not on a Mac.
- **Rejected categories:** a file whose only remaining category you rejected yourself has no category, so category searches do not list it. Name
  searches do.
- **A file that cannot be stored:** a scan skips it, says how many at the top and names each in the log. Analyse Selected Samples stops there with a
  message instead of skipping the one file. At 150 % interface size the message at the top is still cut.
- **Going back to an older build:** it opens the library, but refuses saved searches made in this one, and may store worked-out notes as yours
  again; this build puts them right at its next start.
- **Root note in exported loops:** when no root is known, other samplers show C3 or C4, because the file format needs a value.
- **Another program changing the sample rate:** a sound already playing then plays at the wrong speed until you play it again (read from
  the code, not reproduced).
- **MIDI input switched off in Preferences:** it is on again after a restart. Your decision is open.
- **Unsigned build:** macOS asks for confirmation the first time it opens.
- **Programs beside an exported pack (SFZ, Decent Sampler, MPC):** the layout, drum kit or multisample, is chosen by itself and is
  not shown before the export. To choose it, make a drum kit in Kit builder. Several repitches of one sample are laid out as a drum
  kit, not over the keyboard. (Save & Add stream, 23 December 2026)

## Tests that fail on purpose

Four tests fail in every run and are left failing, because the work they check is not done or not accepted:
key detection on one case (key/0.3.0), the time-stretch harness (S-5), a finding about that harness's pitch
measurement (H1), and the AI/DSP port validation report. None is hidden or reclassified.
