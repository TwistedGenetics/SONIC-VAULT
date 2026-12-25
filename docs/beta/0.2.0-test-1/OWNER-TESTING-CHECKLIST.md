# Owner testing checklist: what is new since Phase 1

For SONIC-VAULT 0.2.0 Integrated Beta Test 1. About an hour. Read
[MIGRATION-AND-RECOVERY.md](MIGRATION-AND-RECOVERY.md) first and make the copy it describes.

**How to use it.** Do each step, compare with "Expect", and write one line per step: "as expected", or what
happened instead. Anything that clicks, stutters, looks wrong or is hard to read is worth a line.

**Do not** copy an export onto a hardware device, export into a library folder, or run anything while you are
making music. Nothing here needs a measurement on your Mac.

**Where the steps come from.** Section 7 (export) was written and run by Stream 3 in the app's self-test. Sections
2 to 6 are shortened from the lead's guide (`docs/parallel/TESTING-THE-INTEGRATED-BUILD.md`); Stream 3 did not
re-run them by hand.

## 1. Install and first open (5 minutes)

| Step | Expect | Report |
|---|---|---|
| Install the build from the disk image and open it (macOS asks once: System Settings › Privacy & Security › Open Anyway) | The window opens with your library as before | Any message on opening |
| **Help › About This Build** | "SONIC-VAULT 0.2.0 (Integrated Beta Test 1)", a commit, "Database schema: 14" | The commit |
| In Finder: `~/Library/Application Support/SONIC-VAULT/backups` | A file `library-v7-….sqlite` | If it is missing |

## 2. Folders and collections (10 minutes)

| Step | Expect | Report |
|---|---|---|
| Click **+** beside a group, choose **Collection**, name it. Drag three samples onto it | The collection lists the three | Anything that did not land |
| Right-click the collection: **Rename**, **Colour**, **Icon…** | Each change shows in the sidebar | Wording or layout you dislike |
| **+** › **Smart folder…**, add one rule, **Create smart folder** | Its count matches its list | A wrong count |
| Drag a sidebar row elsewhere; **Edit › Undo** several times, then **Redo** | Each change is one step back and forward | A step that undid too much or too little |
| **File › Back Up Organisation…**, then **File › Restore Organisation…** with that file | It is added as a new group; the dialogue says what a backup does not carry | Anything unclear in the dialogue |
| In Finder, look at your sample files | Where they were, unchanged | Any change at all |

## 3. The sample editor (10 minutes)

| Step | Expect | Report |
|---|---|---|
| Select a break, **Edit › Open in Sample Editor** (⌘E) | The editor opens on it | Slow opening |
| Click **Reverse**, crop with the region markers, pitch +3 st, **Normalise**. Play **A · Processed** and **B · Original** | A is the edited sound, B the original | Clicks, wrong level, wrong sound |
| **Fades**: fade-out 150 ms. **Gain**: −4.5 dB. Type a fade longer than the sample | The long fade is refused, with the reason over the waveform | A refusal without a reason |
| **Save**, close, open the editor on the same sample again | Your edits are there, in the version list | Anything lost |
| **Spectrogram** tab | The sound as a spectrogram. Its look is not approved yet | What you think of it |
| In Finder, the original file's date | Unchanged | Any change |

## 4. Slicing and slices in a collection (10 minutes)

| Step | Expect | Report |
|---|---|---|
| In the editor on a break: **Transients**, then **Equal** | Markers appear | Markers in odd places |
| **Save**, then **Slices → N virtual samples…**, put them in your collection, **Make Slices** | The collection lists the slices, marked **Virtual** | A slice that is missing |
| Click a slice, then click it again | It plays after a short wait, then at once | Clicks or a long wait |
| **Edit › Undo** twice in the main window | The slices leave the collection, then are removed | Anything left behind |

## 5. The keyboard (5 minutes)

| Step | Expect | Report |
|---|---|---|
| In the editor, **Keys play: Sample**; hold **A**, **D** and **G** | A chord; releasing one key leaves the others | Notes cut off or stuck |
| Click an on-screen key low down, then near its top | Louder, then softer | The wrong level |

## 6. Suggestions and similar sounds (10 minutes, plus measuring time)

| Step | Expect | Report |
|---|---|---|
| **Library › Measure Suggestions**, when it suits you | A count in the status area; you can pause or cancel | Stutter while it runs |
| Select a loop, inspector › **Analysis** › **Suggested from the audio (not applied)** | Tempo, key and root note suggestions, each with its method. Your own values are never replaced | Suggestions that are wrong, with the kind of sample |
| Inspector › **Similar** tab on a sample you know has a copy | **Identical file**, **Same audio** or **Near duplicate** rows | Pairs that are not duplicates. This part is experimental |

## 7. Export and sample packs (15 minutes)

Export to a folder on your Mac's internal disk.

| Step | Expect | Report |
|---|---|---|
| Choose your collection, **File › Export…**. Pick **Folder of WAV files**, **Choose…** a destination | Checks run at once; **Export** stays off until they pass | A check you do not understand |
| Choose a destination inside a library folder | Refused before anything is written, with the reason | If it is not refused |
| Pick a device target, for example **Polyend Tracker family** | A badge "Untested on the device", and a count of facts to verify | If any device shows no such badge |
| Tick **SFZ**, **Decent Sampler** and **MPC (.xpm)** under Programs | Each shows its own label: "untested in a player" or "hardware compatibility unverified" | A program type without a label |
| Click **Previews…**, press a file's play button, then **Source** and **As exported** while it plays | The same place in the sound, level matched; the text says by how much | A jump, a click, or a level difference |
| **Back**, then **Export** | Progress with **Stop**, then a report: "Completed", every file read back | Any other state |
| Open the export in Finder | The samples, the programs and `sonic-vault-manifest.json` | Missing or extra files |
| Right-click a folder or collection in the sidebar › **Export…** | The same sheet, for that folder | If the item is missing |
| **File › Kit Builder…** with the collection chosen. Drag a sample from the browser onto an empty pad | The pad gets the sample as a layer; the status line says so | A drop that did nothing |
| In the kit builder, drag a file from the Finder that is not in any library onto a pad | Refused: "not in a library" | If it is accepted |
| Start an export, then press **Stop** | "Stopped"; no pack at the destination | A partial pack left behind |
| Start an export to a folder, and delete that folder in Finder before pressing **Export** | "Failed", with the reason; no pack | "Completed", or anything left behind |
| In Finder, look at the source files of what you exported | Unchanged | Any change |

Optional: load an exported SFZ or Decent Sampler file in software you already use, and say whether it plays the
right notes.

## 8. What to send back

1. The commit from **Help › About This Build**.
2. One line per step.
3. Whether you keep this build or went back to Phase 1.
4. If something failed: **Help › Show App Data Folder**, `sonic-vault.log`. It holds file paths from your
   library, so look through it first.
