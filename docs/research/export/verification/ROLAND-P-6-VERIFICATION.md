# Verifying the Roland P-6 export profile (owner procedure)

**Why.** Every fact in `schema/export-profiles/roland-p-6.json` was written from memory. All of them are
`to-verify`, and the profile is `untested`. Review 02 (D-35, E-115) puts the Roland P-6 fifth in the
verification order.
- A fact becomes `verified` only from what this procedure returns: the filled results file and photos.
- The profile becomes `tested-loads` only after a pack exported by Sonic Vault with this profile, with no
  overrides, loads on the device.
- Nothing in this document claims the device supports anything.

**Time needed:** about an hour.

**What you need:** the Roland P-6, its card or USB connection, a computer, and the test pack:
- the `Roland P-6 Test Pack` folder;
- `Roland P-6 Test Pack.sonic-vault-manifest.json`, beside the folder;
- the `.zip`;
- `Roland P-6 Test Pack - results.csv`.

## How the test pack is made

`sv_export_testpack <output folder> roland-p-6`.
- **Contents.** The same 46 synthetic files as the other kits, exported with this profile's naming
  rules (FAT32, ASCII names): rates, depths, channels, name lengths, folder depth, metadata, lengths and
  characters.
- **Deliberate differences from a normal export** (stated in the pack's READ ME):
  - audio is kept as generated;
  - folders keep their full depth;
  - the ZIP, which is for transport only, carries its manifest inside.
  The profile itself numbers files (`{global:02}_{name}`) and folds them into one folder. The pack
  keeps plain names and folders, so each test folder can be checked on its own.
- **Checked before handing over.** On 2 December 2026, in the development sandbox, the folder (its
  manifest read from beside it) and the ZIP passed `prototypes/export/validate_export.py`. All 46 files
  were compared byte for byte, and by metadata chunk, with their sources, and read back with a RIFF
  reader, ffprobe 6.1.1 and Python's `wave` and `zipfile`.

## Part A — record the setup

1. **Device and firmware.** The device and its firmware version, as it shows them.
2. **Transfer method.** USB mass storage, a Roland utility, or another way. The profile does not know
   which (fact `transfer`).

## Part B — load the test pack

1. **Transfer.** Copy the `Roland P-6 Test Pack` folder and the manifest beside it to the P-6 the way its import
   expects, and import the files into sample slots. If the P-6 only imports from one folder without
   subfolders, import from each test folder in turn, and note it.
   - Note whether the device lists the manifest file, and whether it shows any message about it.
2. **Load every file.** For each file, fill its row in `Roland P-6 Test Pack - results.csv`:
   - **loads**: yes or no, and any message;
   - **plays correctly**: a steady 440 Hz, or how it differs. Stereo files play 440 Hz on the left and
     660 Hz on the right;
   - **name as shown on the device**: exactly as shown, including where it is cut;
   - **root/tempo/loop as shown**: for `06 Metadata` only.
3. **Folder-specific checks.**
   - `01` and `02`: which rates and depths load, which are converted, and which play at the wrong pitch.
   - `03`: for `Stereo L440 R660`, say what you hear: stereo, summed, or one side only. Channels stay as
     recorded unless this fact is verified (Review 02).
   - `04`: the longest name the P-6 shows in full, if it shows names at all.
   - Note how many samples and how many seconds fit in total, if the P-6 reports it (fact
     `audio.max_length_seconds`).
   - `05`: whether the device opens subfolders, and how deep.
   - `07`: does the 60 s file load, and is there any memory or length message?
   - `08`: how `#`, `&`, brackets and the double space are shown.
4. **Photos:** the name list for `04 Name Lengths`, and any message the device shows.

*No reference files are needed:* the P-6 has no known file-based kit format (fact `programs.formats`).

## Part D — send back

The filled results file, the photos, and the details from Part A.

## What happens with the results

1. **Facts.** Each confirmed fact becomes `verified`, with the date, the firmware and the results
   SHA-256. A contradicted fact is marked and corrected, and an uncovered fact stays `to-verify`.
2. **Profile version.** It goes up (0.3), and its export settings follow the facts.
3. **Compatibility.** It stays `untested` until a pack exported with this profile, with no overrides,
   loads and you confirm it.

The results template's columns are the same as in the other kits. The `id` matches `item_id` in the
manifest beside the pack.
