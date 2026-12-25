# Verifying the Dirtywave M8 export profile (owner procedure)

**Why.** Every fact in `schema/export-profiles/dirtywave-m8.json` was written from memory. All of them are
`to-verify`, and the profile is `untested`. Review 02 (D-35, E-115) makes the M8 the third device to
verify, after the MPC Live 3 and the Polyend Tracker.
- A fact becomes `verified` only from what this procedure returns: the filled results file and photos.
- The profile becomes `tested-loads` only after a pack exported by Sonic Vault with this profile, with no
  overrides, loads on the M8.
- Nothing in this document claims the M8 supports anything.

**Time needed:** about an hour.

**What you need:**
- the M8, either the Model:02 or M8 Headless with its display;
- its microSD card;
- a computer;
- the test pack:
  - the `Dirtywave M8 Test Pack` folder;
  - `Dirtywave M8 Test Pack.sonic-vault-manifest.json`, beside the folder;
  - the `.zip`;
  - `Dirtywave M8 Test Pack - results.csv`.

## How the test pack is made

`sv_export_testpack <output folder> dirtywave-m8`. The lead can build it with
`tools/dev/locked-build.sh cmake --build build/local --target sv_export_testpack`, or provide it as a
build artifact.
- **Contents.** 46 synthetic files in 8 folders, with no samples of yours or anyone else's. They are
  exported through Sonic Vault with the M8 profile's naming rules (FAT32, ASCII names).
- **Three deliberate differences from a normal export.**
  - Audio is kept exactly as generated. A normal export with this profile would convert to 44.1 kHz, but
    the test must show what the M8 does with every format.
  - Folders keep their full depth.
  - The ZIP, which is for transport only, carries its manifest inside. The folder keeps the profile's
    manifest beside it.
- **Checked before handing over.** On 2 December 2026, in the development sandbox, the folder (its
  manifest read from beside it) and the ZIP passed `prototypes/export/validate_export.py`:
  - all 46 files compared byte for byte, and by metadata chunk, with their generated sources;
  - read back with a RIFF reader and ffprobe 6.1.1, and with Python's `wave` except the float file.
  The ZIP was also read back with Python's `zipfile`.

The files are the same as in the MPC Live 3 and Polyend Tracker kits, so the devices can be compared row
by row:

| Folder | What it tests |
|---|---|
| 01 Sample Rates | 22.05, 32, 44.1, 48, 88.2, 96 and 192 kHz (16-bit mono, 440 Hz tone) |
| 02 Bit Depths | 16, 24 and 32-bit integer, 32-bit float (44.1 kHz mono) |
| 03 Channels | mono; stereo with 440 Hz on the left and 660 Hz on the right |
| 04 Name Lengths | names of 8 to 100 characters; `L016_...` means 16 characters before `.wav` |
| 05 Folder Depth | one file at each depth, down to 7 folders below the pack |
| 06 Metadata | `smpl` root notes MIDI 36 and 60 with no loop; `Loop 100 to 999`: root MIDI 48 with one forward loop (frames 100–999); `acid` tempo 174 BPM with root 41; an `acid` one-shot |
| 07 Lengths | 10 ms, 100 ms, 1 s, 10 s, 60 s (48 kHz, 24-bit stereo) |
| 08 Characters | `#`, `&`, brackets, a double space, dots, mixed case; `Café Crème` (written as `Cafe Creme`, the profile is ASCII) |

**Not in this pack yet.** The profile asks whether the M8 reads cue or slice markers from WAV files (fact
`metadata.chunks_read`), and these files carry no `cue ` chunk. A slice-marker file follows once the
results show how the M8 slices; until then that fact stays `to-verify`.

## Part A — record the setup

Write these in the first lines of "notes" in the results file, or in a separate note.
1. **Model and firmware.** Model:02 or Headless, and the firmware version as the M8 shows it.
2. **The card.** Its size and file system, as the computer reports it (FAT32, exFAT or other).

## Part B — load the test pack

1. **Copy the folder and its manifest.** Copy the `Dirtywave M8 Test Pack` folder (not the ZIP) and
   `Dirtywave M8 Test Pack.sonic-vault-manifest.json` to the top level of the card (or inside the M8's
   own `Samples` folder, if that is where you keep samples; say which). Eject it safely and insert it into
   the M8.
   - Note whether the M8's file browser lists the manifest file, and whether it shows any message.
2. **Browse and load.** Make a sampler instrument and open its sample browser. Go through each folder.
   For every file, fill its row in `Dirtywave M8 Test Pack - results.csv`:
   - **loads**: yes or no, and any message;
   - **plays correctly**: the tone should be steady at 440 Hz when played at the instrument's default
     note. Write how it differs if it does: wrong pitch, wrong speed, noise, silence, or one side only;
   - **name as shown on the device**: type exactly what the browser shows and what the instrument's
     sample field shows, including where it is cut;
   - **root/tempo/loop as shown**: for the `06 Metadata` files only, see step 3.
3. **Folder-specific checks.**
   - `01` and `02`: note any file that loads but plays at the wrong pitch or with noise. That tells us
     which rates and depths the M8 plays as they are.
   - `03`: for `Stereo L440 R660`, write what you hear: both tones apart (stereo), both together
     (summed), or one side only.
   - `04`: the longest name the browser shows in full.
   - `05`: can you open every level down to `D6`?
   - `06`: whether a loop, root note or tempo from the file appears anywhere (sample play mode, loop
     points, slices).
   - `07`: does the 60 s file load, and is there any memory message?
   - `08`: how are `#`, `&`, brackets and the double space shown?
4. **Photos** (phone photos are fine):
   - the browser in `04 Name Lengths`;
   - the instrument screen after loading `Loop 100 to 999`;
   - the instrument screen after loading `Stereo L440 R660`.

## Part C — optional reference files

If it is easy, save one instrument that uses `Bits 24` (`REF Instrument`) and the song holding it
(`REF Song`), and send them as the M8 wrote them. They show how the M8 refers to samples on the card.
Sonic Vault does not write M8 instruments or songs; that would need a decision of its own.

## Part D — send back

- the filled `Dirtywave M8 Test Pack - results.csv`;
- the photos;
- the model, firmware and card details from Part A;
- the optional reference files from Part C, if made.

## What happens with the results (engineering, after the owner's return)

1. **Facts.** Each fact the results confirm becomes `verified`, with `verified_against` (owner test
   <date>, model and firmware, results SHA-256) and `verified_on`. A fact the results contradict becomes
   `contradicted`, with a note, and is corrected. A fact the results do not cover stays `to-verify`.
2. **Profile version.** It goes up (0.3). Its export settings follow the facts. Channels stay as recorded
   unless the channel fact is verified to require otherwise (Review 02).
3. **Compatibility.** It stays `untested` until a pack exported with this profile, with no overrides,
   loads on the M8 and you confirm it. Then it becomes `tested-loads`, with the date, model and firmware.

## Results template

| Column | Filled by |
|---|---|
| `id`, `path in pack`, `tests`, `value`, `file rate`, `file bits`, `file channels` | the generator |
| `loads (yes/no)` | you |
| `plays correctly (yes/no/how)` | you |
| `name as shown on the device` | you |
| `root/tempo/loop as shown` | you |
| `notes` | you |

The `id` matches `item_id` in the manifest beside the pack (`Dirtywave M8 Test Pack.sonic-vault-manifest.json`).
