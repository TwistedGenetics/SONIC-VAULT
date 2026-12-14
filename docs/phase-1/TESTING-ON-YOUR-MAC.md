# Testing Phase 1 on your Mac

This guide gets the Phase 1 test build onto the reference Mac and collects the evidence that Phase 1's acceptance still needs. The app collects almost everything itself; the only Terminal step is optional.

**About the test build.** Version 0.1.0, Phase 1 test build. **Help › About This Build** shows the exact Git commit it was built from (the disk image's `Read me first.txt` names it too). It needs **macOS 13 Ventura or later on an Apple Silicon Mac**; this build does not run on Intel Macs. **Help › What Works in This Build** lists the finished functions and the placeholders; the [review package](README.md) §11 lists the known limitations.

You need about 15 minutes of your time plus however long your library takes to scan. Use headphones or your audio interface for the audition tests.

**Updating from an earlier test build.** If you have tested before, you only need [section 18](#18-final-corrective-release-short-checks) (and any step of sections [16](#16-final-corrective-build-targeted-checks) or [17](#17-round-10-build-the-external-ssd-library-and-searching-every-library) you have not done yet, except the external-SSD steps, which are closed). Install the new build over the old one (step 1, Option A). On first start the app does the rest automatically:
- It backs up and upgrades your library database.
- It corrects outdated classifications without decoding any audio. The status in the **top bar**, at the top right of the window, shows "Updating classifications N of M". (Earlier versions of this guide said "the status bar"; there is no status bar at the bottom of the window.)
- It re-measures only files whose measurements came from an older method, and retries every file that failed before.

## 1. Install

### Option A: the ready-made disk image (recommended)

If the disk image was sent to you directly, double-click it and continue at step 4. Otherwise:

1. Open pull request #2 on GitHub (`TwistedGenetics/SONIC-VAULT`, "Phase 1: core library manager…") and click the **Checks** tab.
2. Click the most recent **Build and test** run, then **Summary**. At the bottom, under **Artifacts**, click **SONIC-VAULT-macOS-test-build**. You must be signed in to GitHub. It downloads a `.zip` file.
3. Double-click the `.zip` to get `SONIC-VAULT-<version>-macOS.dmg`, then double-click the `.dmg`.
4. Drag **SonicVault** onto the **Applications** folder in the window that opens, then eject the disk image.
5. Open **Applications** and double-click **SonicVault**. macOS says it cannot check the app for malicious software, because the test build is not signed with an Apple Developer ID. Click **Done**.
6. Open **System Settings › Privacy & Security**, scroll down to the message about SonicVault, and click **Open Anyway**. Confirm with your password or Touch ID. (On macOS 13 or 14 you can instead Control-click the app in Applications, choose **Open**, then **Open**.)

You only do step 6 once per build. The `Read me first.txt` file in the disk image repeats these steps.

### Option B: build it yourself

Needs Xcode (or the Command Line Tools), CMake 3.25 or newer and Ninja (`brew install cmake ninja`).

```sh
git clone https://github.com/TwistedGenetics/SONIC-VAULT.git
cd SONIC-VAULT
git checkout phase-1/core-library
cmake --preset macos-arm64
cmake --build --preset macos-arm64
open build/macos-arm64/app/SonicVaultApp_artefacts/RelWithDebInfo/SonicVault.app
```

The first build downloads the pinned dependencies and takes several minutes.

### What the app changes on your Mac

- **Your sample folders are only read.** The app never changes, moves, renames or tags your audio files, and never writes into a library folder.
- It keeps its own data in `~/Library/Application Support/SONIC-VAULT` (library database, settings, log) and `~/Library/Caches/SONIC-VAULT` (waveform cache). **Help › Show App Data Folder** opens the first.
- It makes no network connections.
- To uninstall, drag the app to the Bin and delete those two folders.

## 2. See what is real and what is a placeholder

Choose **Help › What Works in This Build**. It lists what Phase 1 does and which parts of the window are placeholders for later phases (the Collections and Pack Builder tabs, the module rack, keyboard playback, similar sounds, AI classification). Placeholders also say which phase brings them.

## 3. Check the audio device

**File › Audio, MIDI and Preferences** shows the output device, sample rate and buffer size. Pick the device you normally use and note the buffer size: the report records it.

## 4. Add your library and let it scan

1. **File › Add Library Folder**, choose the top folder of your sample library, then say what it holds: **Samples**, **Reference Music** (complete tracks and DJ mixes: kept out of sample searches) or **Mixed**. The scan starts at once. You can change this later by right-clicking the library.
2. The status at the top right shows progress and the time left. **Library › Pause Analysis** and **Resume Analysis** work at any time; quitting during a scan is safe.
3. If your library is on an external SSD, add that folder too (a second library). The report then shows a separate scan for it, which covers the external-drive measurement.

## 5. Use the app while it scans (this is the main measurement)

For two or three minutes while the scan is running:

- Click a sample, then hold the **arrow keys** to step through samples. Each one plays as it is selected.
- Type a few searches in the search field: a word (`amen`), a category (`kick`, `reese`), a tempo range (`165-180`), a note (`F#`), combinations (`dark reese bass F#`, `jungle bass & breaks around 170`).
- Change a rating, add a tag, set a tempo in the inspector.
- Switch views (List, Compact, Waveforms, Grid, Cards) and drag the gaps between panels to resize them.

The app records how long the interface thread was blocked, how long each search took and how long each sample took to start sounding. Nothing is sent anywhere.

## 6. Audition checks (listen)

When the scan has finished:

- Select a long sample and, while it plays, press the down arrow: the new sound should replace the old one **without a click**.
- **Space** plays and stops; stopping should fade out without a click.
- Turn on loop (the circular-arrow button) with a loop: the loop point should not click.
- Change the volume slider under MIDI in while a sound plays: the change should be smooth.

Note anything that clicks, stutters or plays the wrong file.

## 7. Library Health

**Library › Library Health…** opens a window you can resize. The sections on the left (Overview, Analysis status, Decode failures, Unsupported, Missing, Offline drives, Duplicates, Audio quality warnings, Performance) show their counts; click one to see the files behind it, search them, read the reason, **Reveal in Finder** or **Retry Analysis**. **Export Report…** saves counts and reasons only, unless you tick "Include file names and paths".

## 8. Run the two benchmarks

1. **Help › Run Performance Check**: seven searches, 30 times each, on your own library. Takes under a minute.
2. **Help › Run 100,000-Sample Search Benchmark**: builds a temporary database of 100,000 generated samples in the cache folder, runs the same searches 50 times each, then deletes it. This is the Phase 1 exit criterion (95th percentile under 100 ms). Takes one to three minutes. Your library is not touched.

A message appears when each one finishes. You can keep using the app meanwhile, but for the cleanest figures leave it alone.

## 9. Export the health and engineering report

**Help › Export Health and Engineering Report**. Two files appear on your Desktop:

- `SONIC-VAULT health and engineering report <date time>.md` (readable)
- `SONIC-VAULT health and engineering report <date time>.json` (the same figures for tools)

They contain your Mac's model, chip, memory and macOS version, the audio device and buffer, counts for your library, scan throughput, CPU time and memory, interface gaps during scanning, search latency, audition latency and both benchmarks. **They contain no file names, folder names or paths**, so you can send them as they are. (If your Desktop is itself inside a registered library, the files go to the app data folder instead, and the message says so.)

## 10. Optional: drag and drop into your DAW (SV-R09)

Phase 1 drags the original file. For each DAW you use, drag a sample from the browser into a track and fill in a row:

| DAW and version | Drop works? | Copied into the project, or referenced in place? | After quitting the DAW, renaming the original and reopening, is the clip missing? | Notes |
|---|---|---|---|---|
| Ableton Live | | | | |
| Logic Pro | | | | |
| MPC (desktop) | | | | |
| other | | | | |

(Renaming a test copy, not your only copy, is enough for the third question.)

## 11. Optional: the Terminal benchmark

Only if you want the numbers in the same form as CI. With Option B's build:

```sh
B=build/macos-arm64/tools/svault/svault
"$B" --db /tmp/svb/lib.sqlite gen-rows --count 100000
"$B" --db /tmp/svb/lib.sqlite bench-search --runs 50 --out ~/Desktop/search-100k.json
```

The in-app benchmark in step 8 runs the same code on the same data.

## 12. Send the results

Send these to the review (attach them to your next message, or to a comment on pull request #2):

1. Both report files from the Desktop, and the Library Health export (without file names).
2. Your notes from step 6 and section 13 (and step 10 if you did it).
3. Your decisions on the visual comparison ([visual-comparison.md](visual-comparison.md): refinements V-1 to V-5, D-23, D-25, D-26) and whether the macOS screenshot baselines are approved.
4. If anything went wrong: **Help › Show App Data Folder** and attach `sonic-vault.log`. It contains file paths from your library, so look through it first or tell me and I will ask only for the lines needed.

## 13. Re-test the findings (SV-R13 to SV-R19, round 3)

No Terminal needed. Note what you see for each; "as expected" is a useful answer.

1. **Tracks (SV-R13).** Search **bass**, then **piano**: Big Vern – Big Bass, Hard and Pure – Jungle Fever and Tango – Future Followers should not appear. Click one of them in its library folder: the Info tab's Format line ends in ", track" and it has no category. Search **tracks** to list music. If a folder holds only music, right-click its library › **Purpose › Reference music**. Any file still wrong: right-click it › **Content Type** and pick the right one.
2. **Unreadable and unsupported (SV-R14).** In Library Health, open **Decode failures** and **Unsupported**. Each file now has a reason (for example "In the cloud, not downloaded", "Compression format not supported: …", "File is cut short"). Note the counts by reason from the summary at the top. Try **Reveal in Finder** on one, and **Retry Analysis** on one.
3. **Clipping (SV-R16).** Open **Audio quality warnings**. Listen to a few files listed as "Suspected hard clipping": do they audibly clip? Also check two or three loud, normalised kicks or subs you know are clean: they should not be listed.
4. **Interface (SV-R17).** Hover over a cut-off name in the sidebar or the list: the full name appears. Try **View › List Columns**, **View › Waveform Row Height**, **View › Large Waveform in Module Rack** and **View › Interface Size** (115% or 130% if the text is small for you). Tell me which you would keep as defaults (D-25).
5. **Audition (SV-R18).** Click through a folder of long tracks or mixes on your external drive, then a folder of short samples. Sound should start quickly even for long files (a file over 10 minutes plays its first 10 minutes). The exported report's "Selection-to-sound latency" now lists each stage and splits the timings by format, length and internal or external drive.
6. **Library management (SV-R19).** Right-click a library: try **Rename…**, **Purpose**, **Reveal in Finder**, **Disable** then **Enable**. Optionally add a small test folder, then **Remove from SONIC-VAULT…** it: the dialogue says what is affected, a backup of the catalogue is saved first, and the folder's files stay where they are. **Library › Cancel Scan** stops a running scan.

## 14. Round 4 re-test (the short version)

No Terminal and no repeated benchmarks, apart from one run in step 5.

**Before you start:**
1. Quit every copy of SONIC-VAULT that is running.
2. Eject any mounted SONIC-VAULT disk images.
3. Drag the app from the **new** disk image onto Applications and choose Replace.
4. Open it from Applications. Help › About This Build must show the new commit and "Database schema: 4" or higher.

Once a newer build has upgraded your library, an older copy of the app refuses to open it ("newer than this build"). The library is not changed when that happens. From this build on, the message also names the copy's own build.

Leave the app running until the status at the top right of the window says the scan has finished.

1. **Tracks (SV-R13).** Select the seven tracks from your screenshot: Nachtbraker – Woke, Randall – II Worlds, Tango – Future Followers, Wild Rythems – The Realm, DJ Nut Nut – Special Dedication, Bass Patrol – Where the Freak At, Boymerang – Soul Beat Runna. For each, check two things:
   - The Info tab's **Type** reads "Automatic: Track" (or the type you set).
   - There is **no category**, unless you set one yourself, in the Info tab or in the list.

   Then search **piano**, **bass**, **drum** and **top**: none of them should appear.
2. **Failed files (SV-R14).** Library › Library Health… › **Decode failures**. Note the counts by reason in the summary at the top. `decode_open` should no longer appear, and each file says which decoders were tried. If some are still listed after the scan, press **Retry All Failed** once and note whether the count changes.
3. **Clipping and analysis state (SV-R16, SV-R22).** In Library Health › **Analysis status**, the count should reach zero once the scan finishes, apart from files on drives that are not connected. In **Audio quality warnings**, listen to three or four files marked "Suspected hard clipping".
4. **Inspector (SV-R17, D-23 to D-26).** Select a file whose category has a long name: the result must not run into the percentage. For a track, the root-note message should say "complete music", not "percussive". Try changing a file's **Type** in the Info tab. The scroll-bar and DC threshold settings are in File › Audio, MIDI and Preferences….
5. **100k benchmark, once (SV-R21).** Help › Run 100,000-Sample Search Benchmark. The latency was already met. This one run is needed because three of the seven queries returned wrong results last time, and the benchmark now checks every count.
6. **Report.** Help › Export Health and Engineering Report. Because this scan completes while the app is open, the report now includes **scan throughput**, the remaining Phase 1 measurement. Audition timings and underrun counts accumulate as you use the app normally, so no special audition test is needed.
7. **Screenshots.** Look at the new renderings sent with this build and say whether they can replace the approved baselines (D-24). The baselines are unchanged until you do.

Send the two report files, the Library Health export, and a line on each step ("as expected" is enough).

## 15. Rounds 5 and 6: one test session

**Completed by the owner on 1 December 2026 with build `c7b7b5f7`; do not repeat it.** The results are in the [acceptance register](../registers/phase-1-acceptance.md). Kept here as the record of what was tested.

One sitting of about 45 minutes. No Terminal, no full-library rescan, no repeated benchmarks.

**Before you start:**
1. Quit every copy of SONIC-VAULT.
2. Eject any mounted SONIC-VAULT disk images.
3. Drag the app from the **new** disk image onto Applications and choose Replace.
4. Open it from Applications.
5. Check Help › About This Build: it must show the commit named in the build notes and "Database schema: 5".

Your library moves from schema 4 to 5 on first start. A backup is saved first, in the `backups` folder next to the database. The status at the top right of the window then shows "Updating classifications" once: names, folders and types only, nothing decoded. Let it finish.

1. **The main measurement (SV-R26, SV-R27, SV-R25).** In the sidebar, right-click one library of a few thousand files › **Re-analyse Every File**. This re-measures that library only, not your whole collection; the measurement needs a scan running while you use the app. While it runs, use the app normally for 10 minutes, keeping SONIC-VAULT in front:
   - click through lists and press the arrow keys, so samples play;
   - search a few words;
   - switch List, Waveforms and Grid;
   - drag the window edge to resize it;
   - give a few samples a rating, then press Cmd-Z.

   Leave it running until the status at the top right of the window says the scan has finished.
2. **Long MP3 and external drive (SV-R18).** Click a long MP3 (over 5 minutes) on your external SSD, then two or three other long files. Sound should start at once.
3. **DJ Nut Nut (SV-R24).** Select DJ Nut Nut – Special Dedication. Under Category it says "set by you" with a **Reset** link.
   - Right-click the word **Category**: the menu offers Clear, Reset to automatic, Undo and Redo.
   - Choose **Clear: set to none**. It reads "none, set by you".
   - Choose **Undo** (Cmd-Z), then **Reset to automatic**. It reads "Automatic", with no category, because it is a track.
4. **Music (SV-R13, SV-R28).** Search **bass**, **piano**, **drum** and **top**: no complete track should appear. Browse a folder of tracks: each shows Track, DJ mix or Long recording, not "Unclassified". Search **tracks** to see them listed.
5. **Clipping (SV-R29, D-27).**
   - Library › Library Health… › **Audio quality warnings**.
   - Select two or three files you clipped on purpose, choose **Acknowledge…** › intentional, and confirm.
   - They disappear from "Not acknowledged" and appear under "Acknowledged by you". Their measurements are unchanged on the Analysis tab.
6. **Pitch warning (SV-R30).** Pick a sample with no root note. Type a key into **Key** (for example F minor). The warning must not say the key is missing.
7. **The six unread files (SV-R14).** You don't need SONIC-VAULT to judge these; use other software:
   - In Library Health › **Decode failures** and › **Unsupported**, select each file. The panel lists the reason and the decoders tried.
   - Choose **Reveal in Finder**, then press Space (Quick Look): does it play?
   - Use File › Get Info for its size (0 bytes means empty).
   - Optionally open it in QuickTime Player or your audio editor.
   - Note, for each file, whether it plays elsewhere. A file that plays elsewhere but not here is a SONIC-VAULT decoder gap, and becomes a defect.
8. **Report.** Help › **Export Health and Engineering Report**. It now records:
   - each scan once, with why it started and how it ended;
   - the interface intervals while scanning, with what ran inside each long one;
   - whether the app was in front;
   - edit timings and the long-MP3 audition.
9. **Screenshots.** Look at the new renderings sent with this build: field provenance with Reset, the field menu, Library Health with acknowledgements, the narrow inspector, and the 2× rendering. Say whether they may replace the approved baselines. Until you approve them, they stay unchanged.

Send the two report files, the Library Health export, and one line per step ("as expected" is enough).

## 16. Final corrective build: targeted checks

About 15 minutes. Only what the final corrective build changed; nothing from section 15 is repeated. No Terminal, no full-library scan, no benchmark.

**Install.** Quit SONIC-VAULT, eject any mounted SONIC-VAULT disk image, drag the app from the new disk image onto Applications and choose Replace, then open it.
- Help › About This Build must show the commit named in the build notes and "Database schema: 6".
- Your library moves from schema 5 to 6 on first start, with a backup saved first in the `backups` folder next to the database.
- The status at the **top right of the window** then shows "Updating classifications N of M" once: names, folders and types only, nothing decoded. Let it finish. Nothing is re-measured, and waveforms are drawn as you view them, not in a scan.

1. **Your data is intact.** Look at a few samples you rated, favourited, collected, set a category, root note or key on, or cleared. Look also at the clipping acknowledgements in Library Health. All should be as you left them.
2. **The F# bass (SV-R34, SV-R33).** Select `AKOV_Bass_F# (6).wav`. Root note shows one of two things:
   - "F#, octave not known" (no measured pitch); or
   - a note with an octave and "measured" beside the field, for example "F#0, measured 46.2 Hz". With the default naming (C3 = MIDI 60, as Ableton), F#0 is about 46 Hz.

   It must never say "from the name" with an octave. Category should be Bass, not Bass loop. Type is One-shot or loop as before; a type decided from length alone now says **uncertain**.
3. **Fm is a key (SV-R34).** Find a sample with "Fm" in its name, for example search **Fm**. Key reads F minor, and the category is not FM bass. A name with "FM" in capitals still counts as FM synthesis.
4. **Waveforms (SV-R32).** Look at the large waveform under the browser for these:
   - a closed hi-hat or snare: detail, not blocks;
   - a kick: its first cycle on the side it really goes;
   - a stereo file: two lanes, L and R;
   - a long track: it says "Drawing the waveform" for a moment the first time.

   Scroll quickly through the grid and the waveform list; it should stay smooth. Compare with the before-and-after images in the review package.
5. **The metadata menu (final cycle).** Beside Category, Type, Root note, Tempo and Key there is a small **•••** control. Click it: Clear, Reset, Undo and Redo, as on right-click, which still works.
6. **Storage (SV-R38).** Audition about ten files from your external SSD and ten from the internal disk.
7. **Report.** Help › **Export Health and Engineering Report**. Check three things:
   - Under *Selection-to-sound latency*, "by storage" lists external and internal, or "unknown" with no guess.
   - The *Waveforms* table shows "0 (must be 0)" for disk reads or decoding on the interface thread.
   - *Foreground intervals over 83 ms while not scanning* lists any long pause, with what the system was doing.
8. **Renderings.** Say whether the new waveform style (see the review package) may replace the approved one. ADR-0009 is proposed until you decide.

Send the report files and one line per step ("as expected" is enough).

## 17. Round 10 build: the external SSD library and searching every library

**Steps 1, 2 and 6 are closed** (1 December 2026): you confirmed the external-SSD folder holds only three audio files. Steps 3 to 5 still apply if not yet done. About 15 minutes, plus the time it takes to analyse the files the earlier builds did not find on the external SSD. Only what round 10 changed. No Terminal, no full rescan, no benchmark; nothing needs deleting or rebuilding.

**Install** as in section 16. Help › About This Build must show the commit named in the build notes and "Database schema: 7". Your library moves from schema 6 to 7 on first start, with a backup first; nothing is re-analysed.

1. **The external SSD library (SV-R42).** Connect the SSD. Right-click that library in the sidebar and choose **Rescan New and Changed Files** (or Library › Rescan New and Changed Files).
   - The status at the top right shows "Finding samples: N in M folders", then the analysis of the files that are new to SONIC-VAULT.
   - When it has finished, the library's count in the sidebar should match what you see in Finder (Finder also counts files that are not audio).
   - If any folder could not be read, the status says so: "N folders in "…" could not be read: see Library Health › Folder walk". That is no longer hidden.
2. **Library Health › Folder walk.** Open Library › Library Health and choose **Folder walk**.
   - The top part shows, for each library: folders read and not read, files seen, audio files (and how many recognised by content: old Mac files with no extension), links and Finder aliases followed, and what was left out and why.
   - The list shows each folder that could not be read with macOS's message, and examples of files left out.
   - If a folder says **"Operation not permitted"**, macOS is not letting SONIC-VAULT read it: open System Settings › Privacy & Security › **Files & Folders**, allow SonicVault **Removable Volumes** (if SonicVault is not listed there, add it under **Full Disk Access**), then rescan the library.
   - The example names appear on your screen only. The exported report has counts and reasons, without names or paths, unless you tick "Include file names and paths".
3. **All Samples (SV-R43).** At the top of the sidebar, **All Samples** shows the number of files in all your libraries together.
   - Click it and search, for example **kick**. Results come from the internal disk and the SSD; the results line starts "in all libraries".
   - The box to the left of the search field always says what you are searching: "All libraries", "Library: …" or "Folder: …". Click it to switch between **All libraries**, **This library** and **This folder** (taken from the sidebar, or from the selected sample when you are in All Samples).
   - Library › **Show All Samples** does the same as clicking All Samples. Filters and the rule that leaves complete music out of sample searches work in every scope.
   - Audition one result from each drive, and change one field (for example the rating) on each.
4. **Storage (SV-R38).** Audition about five files from each drive.
5. **Report.** Help › **Export Health and Engineering Report**. Check:
   - *Selection-to-sound latency*, "by storage": internal and external, or "unknown" with the system's reason; never a guess.
   - *Folder walks*: for each library, the folders read and not read, and audio files found.
   - *Volumes*: each drive's storage kind with what macOS reported.
6. **Optional, if you want to name the old cause.** Help › **Show App Data Folder**, open `sonic-vault.log` in TextEdit and search for **stopped early**. The words after "stopped early:" are the error the earlier build hit (for example "Operation not permitted" or "Too many open files"). The line also contains the library's folder path, so send only those words.

Send the report files and one line per step ("as expected" is enough).

## 18. Final corrective release: short checks

About 10 minutes. Only what this release changed. No Terminal, no full rescan, no benchmark, no external-SSD discovery test.

**Install** as in section 16. Help › About This Build must show the commit named in the build notes and "Database schema: 7" (no database upgrade this time).
- On first start the status at the top right shows "Updating classifications N of M" once: root notes are worked out again from names and the measurements already stored. Nothing is decoded.
- Waveforms are made again as you view sounds (their method changed), so the first view of each sound takes a moment, as when the waveform engine first arrived.

1. **Root notes with an octave in the name (SV-R41).** Look at a few bass or tonal samples whose name has a note with an octave, for example `..._F#1`.
   - Root note shows a note with an octave and where it came from: "from the name", "measured" or "from the file".
   - When the name's octave is written in the other octave convention (C3 or C4 = MIDI 60) and the measured pitch confirms it, the root note follows that reading and no warning appears.
   - When the sources really disagree, the orange box under the evidence says so, naming each source and its value, for example "the name says F#3 (octave written) and the measured pitch is F#0 (46.3 Hz)". Such samples are in **Review**. Setting the root note yourself ends it.
2. **Waveforms (SV-R39).** Look at a few short hits and a break at different window widths. Nothing should look different from the last build except that a hit right at the edge of a column is drawn in one column, not two.
3. **Storage (SV-R38).** Audition a few files from the internal disk and a few from the external SSD.
4. **Report.** Help › **Export Health and Engineering Report**. Check:
   - *Selection-to-sound latency*, "by storage": internal for the internal disk and external for the SSD (or unknown with the system's reason).
   - *Volumes*: the internal disk's evidence names its physical disk or "built-in storage".
   - *Waveforms*: if any waveform could not be made, the reason is listed (no file names). The cache rows (rejected entries, file errors, file set aside) should all be 0.
5. **Renderings.** Decision D-28 (the waveform style) is still open, if not yet given.

Send the report files and one line per step ("as expected" is enough).

## 19. Phase 1 closeout: the audition storage question

**No new test is needed.** The report you already exported at 21:06:48 UTC answers it. Open its .md file:
1. **Volumes.** Find the row whose file system is exFAT. Note its *Libraries* number.
2. **Folder walks.** Note the *Storage* of each library (one row per library). A library whose folder is on the external drive shows "external".
3. In the matching .json file, search for `folder_links_followed` and `finder_aliases_followed`: note any library where either is above 0.

Send those three notes. They show why the 41 auditions were all counted as internal (engineering register, SV-R38 closeout).

**Optional**, only if you want to see the corrected report on your Mac (closeout build):
1. Audition two or three files from the external drive and two or three from the internal disk, in one session.
2. Export the report.
3. Under *Selection-to-sound latency*, the storage rows should show both drives. The library rows and "Auditions requested in this session" should account for every audition. The report's first line says when the session started.

## 20. Files found through a Finder alias (SV-R44)

About 15 minutes. No Terminal and no full rescan. You need the external drive.

**Which build.** The macOS test build of pull request #12 (`phase-1/final-closeout`), not the stable beta. Open pull request #12 on GitHub and click its **Checks** tab, then continue with section 1, Option A, steps 2 to 6 (the most recent green **Build and test** run, **SONIC-VAULT-macOS-test-build**). The build notes name its commit.

**Install** as in section 16. Help › About This Build must show the commit named in the build notes and "Database schema: 8".
- On first start your library is backed up, then upgraded. Nothing is analysed again.
- The backup is the file ending in `-v7-….sqlite` in the `backups` folder beside your library database.

**Going back to the stable beta.** After the upgrade, the stable beta (schema 7) refuses to open your library and leaves it unchanged. To use the stable beta again:
1. In the test build, choose Help › Show App Data Folder, then quit SONIC-VAULT. The folder is `~/Library/Application Support/SONIC-VAULT`.
2. Make a new folder there, for example `schema 8`, and move `library.sqlite` into it, with `library.sqlite-wal` and `library.sqlite-shm` if they are there.
3. Open `backups`. Copy the newest file whose name starts with `library-v7-` into the SONIC-VAULT folder, and rename the copy `library.sqlite`.
4. Open the stable beta.

Anything you changed in the test build, such as ratings or tags, is not in that backup.

1. **Make one alias.**
   1. In Finder, select a folder on the external drive that holds a few samples.
   2. Choose File › Make Alias.
   3. Move the alias into one of your libraries on the internal disk.
2. **Rescan that library.** Use Library › Rescan New and Changed Files, or the library's own Rescan. The files appear under the alias's name.
3. **Use them.** Select one of those files:
   - **Audition**: it plays.
   - **Waveform**: it is drawn.
   - **Drag** it into your DAW or onto the desktop: the DAW gets the file.
   - **Reveal in Finder** (right-click): Finder shows the file on the external drive, not the alias.
4. **Eject the drive** in Finder. Wait a few seconds.
   - The files found through the alias show as not available, like files on a drive that is not connected. They are not "missing", and your ratings and edits stay.
   - Library Health › *Offline drives* lists the alias, with the drive's name and how many files it holds.
5. **Reconnect the drive.** Wait a few seconds, without rescanning.
   - The files are available again: audition one, and look at its waveform.
6. **Move the alias's folder while the drive stays connected (Review 02).** Keep the drive connected and the app open throughout. Do not rescan.
   1. In Finder, make a new folder on the external drive, for example `Moved`. Move the folder the alias points to into it.
   2. Click the SONIC-VAULT window. Select one of the files found through the alias.
      - It plays, and its waveform is drawn.
      - Reveal in Finder shows it inside `Moved`.
7. **Rename it while the drive stays connected.** Do not rescan.
   1. In Finder, rename that folder, for example by adding ` old` to its name.
   2. Click the SONIC-VAULT window. Select another file found through the alias.
      - It plays, and its waveform is drawn.
      - Reveal in Finder shows the renamed folder.
   - If a file shows as not available in step 6 or 7, select it once more and say whether the second try played.
8. **Rescan that library once.** Use the library's own Rescan.
   - The files stay under the alias's name, with your ratings and tags.
   - None is marked missing.

Send one line per step ("as expected" is enough), and the report from Help › Export Health and Engineering Report. Send the report even if every step went as expected: it lists the Finder aliases each library followed and the session's auditions by storage.

## What this does not cover

- Running on macOS 13 (owner decision D-22).
- The reviewer's own verification: these figures are produced by the app, so they are implementation-generated evidence for the reviewer to assess.
