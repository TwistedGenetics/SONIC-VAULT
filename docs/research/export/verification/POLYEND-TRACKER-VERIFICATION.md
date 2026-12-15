# Verifying the Polyend Tracker export profile (owner procedure)

**Why.** Every fact in `schema/export-profiles/polyend-tracker.json` was written from memory. All of them
are `to-verify`, and the profile is `untested`. Review 02 (D-35, E-115) makes the Polyend Tracker the
second device to verify, after the MPC Live 3.
- A fact becomes `verified` only from what this procedure returns: the filled results file, the project
  folder the Tracker saved, and photos.
- The profile becomes `tested-loads` only after a pack exported by Sonic Vault with this profile, with no
  overrides, loads on the Tracker.
- Nothing in this document claims the Tracker supports anything.

**Time needed:** about an hour.

**What you need:**
- the Tracker (any model: Tracker, Tracker+ or Tracker Mini);
- a microSD card the Tracker can use;
- a computer;
- the test pack:
  - the `Polyend Tracker Test Pack` folder;
  - `Polyend Tracker Test Pack.sonic-vault-manifest.json`, beside the folder;
  - the `.zip`;
  - `Polyend Tracker Test Pack - results.csv`.

## How the test pack is made

`sv_export_testpack <output folder> polyend-tracker`. The lead can build it with
`tools/dev/locked-build.sh cmake --build build/local --target sv_export_testpack`, or provide it as a
build artifact.
- **Contents.** 46 synthetic files in 8 folders, with no samples of yours or anyone else's. They are
  exported through Sonic Vault with the Polyend profile's naming rules (FAT32, ASCII names).
- **Three deliberate differences from a normal export.**
  - Audio is kept exactly as generated. A normal export with this profile would convert to 44.1 kHz
    16-bit, but the test must show what the Tracker does with every format.
  - Folders keep their full depth.
  - The ZIP, which is for transport only, carries its manifest inside. The folder keeps the profile's
    manifest beside it.
- **Checked before handing over.** On 2 December 2026, in the development sandbox, the folder (its
  manifest read from beside it) and the ZIP passed `prototypes/export/validate_export.py`:
  - all 46 files compared byte for byte, and by metadata chunk, with their generated sources;
  - read back with a RIFF reader and ffprobe 6.1.1, and with Python's `wave` except the float file;
  - the ZIP's CRCs checked with Python's `zipfile`.

The files are the same as in the MPC Live 3 kit, so the two devices can be compared row by row:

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

## Part A — record the setup

Write these in the first lines of "notes" in the results file, or in a separate note.
1. **Model and firmware.** Tracker, Tracker+ or Tracker Mini, and the firmware version as the Tracker
   shows it. Say whether it is Polyend's release or a community build.
2. **The card.** Its size and file system, as the computer reports it (FAT32, exFAT or other).

## Part B — load the test pack

1. **Copy the folder and its manifest.** Copy the `Polyend Tracker Test Pack` folder (not the ZIP) and
   `Polyend Tracker Test Pack.sonic-vault-manifest.json` to the top level of the card. Eject it safely
   and insert it into the Tracker.
   - Note whether the Tracker's file browser lists the manifest file, and whether it shows any message.
2. **Browse and load.** Start a new project. Open the sample browser for an empty instrument and go
   through each folder. For every file, fill its row in `Polyend Tracker Test Pack - results.csv`:
   - **loads**: yes or no, and any message the Tracker shows (for example about conversion, memory or an
     unsupported file);
   - **plays correctly**: the tone should be steady at 440 Hz. Write how it differs if it does: wrong
     pitch, wrong speed, noise, silence, or one side only;
   - **name as shown on the device**: type exactly what the browser shows and what the instrument name
     shows after loading, including where it is cut;
   - **root/tempo/loop as shown**: for the `06 Metadata` files only, see step 3.
3. **Folder-specific checks.**
   - `01` and `02`: note any file that loads but plays at the wrong pitch or with noise. That tells us
     which formats the Tracker converts on import and which it refuses.
   - `03`: for `Stereo L440 R660`, write what you hear:
     - both tones together (summed to mono);
     - 440 Hz only (left channel);
     - 660 Hz only (right channel);
     - left and right kept apart (stereo).
     This decides the profile's channel fact. Channels are kept unless this fact is verified (Review 02).
   - `04`: the longest name the browser shows in full, and the longest the instrument name shows in full.
   - `05`: can you open every level down to `D6`?
   - `06`: in the instrument's sample editor:
     - whether the loop of `Loop 100 to 999` is used (a loop or play mode set from the file);
     - whether a root note or tempo is shown for any file;
     - whether `Acid one-shot` behaves differently.
   - `07`: does the 60 s file load, how long does it take, and is there any memory message?
   - `08`: how are `#`, `&`, brackets and the double space shown?
4. **Photos** (phone photos are fine):
   - the browser in `04 Name Lengths`;
   - the sample editor for `Loop 100 to 999`;
   - the instrument screen after loading `Stereo L440 R660`.

## Part C — save the project (it shows what the Tracker does on import)

The Tracker keeps imported samples with its project. Those copies show the format the Tracker converts
to, so they verify the rate, depth and channel facts directly.
1. Load these four files into instruments 1 to 4 of one project: `Rate 48000`, `Bits 24`,
   `Stereo L440 R660` and `Loop 100 to 999`.
2. Save the project as `REF Import`.
3. Copy the whole `REF Import` project folder from the card to the computer, exactly as the Tracker wrote
   it.

## Part D — send back

- the filled `Polyend Tracker Test Pack - results.csv`;
- the `REF Import` project folder, zipped as it is;
- the photos;
- the model, firmware and card details from Part A.

## What happens with the results (engineering, after the owner's return)

1. **Facts.** Each fact the results confirm becomes `verified`, with `verified_against` (owner test
   <date>, model and firmware, results SHA-256) and `verified_on`. A fact the results contradict becomes
   `contradicted`, with a note, and is corrected. A fact the results do not cover stays `to-verify`.
   - The project copies from Part C are read with the independent validator, which gives their rate,
     depth and channels.
2. **Profile version.** It goes up (0.3; 0.2 moved the manifest beside the pack). Its export settings
   follow the facts. Stereo becomes mono only if the channel fact is verified to require it.
3. **Instruments.** `.pti` instrument files are not written by Sonic Vault. Writing them would need
   reference files and a decision of their own.
4. **Compatibility.** It stays `untested` until a pack exported with this profile, with no overrides,
   loads on the Tracker and you confirm it. Then it becomes `tested-loads`, with the date, model and
   firmware.

## Results template

| Column | Filled by |
|---|---|
| `id`, `path in pack`, `tests`, `value`, `file rate`, `file bits`, `file channels` | the generator |
| `loads (yes/no)` | you |
| `plays correctly (yes/no/how)` | you |
| `name as shown on the device` | you |
| `root/tempo/loop as shown` | you |
| `notes` | you |

The `id` matches `item_id` in the manifest beside the pack (`Polyend Tracker Test Pack.sonic-vault-manifest.json`).
