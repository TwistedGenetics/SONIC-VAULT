# Verifying the Ableton Push 3 export profile (owner procedure)

**Why.** Every fact in `schema/export-profiles/ableton-push-3.json` was written from memory. All of them
are `to-verify`, and the profile is `untested`. Review 02 (D-35, E-115) makes Push 3 the fourth device to
verify, after the MPC Live 3, the Polyend Tracker and the Dirtywave M8.
- A fact becomes `verified` only from what this procedure returns: the filled results file and photos.
- The profile becomes `tested-loads` only after a pack exported by Sonic Vault with this profile, with no
  overrides, loads on Push 3.
- Nothing in this document claims Push 3 or Live supports anything.

**Time needed:** about an hour.

**What you need:**
- Push 3 in standalone mode, and a computer with Live 12 (for the transfer and as a comparison);
- the test pack:
  - the `Ableton Push 3 Test Pack` folder;
  - `Ableton Push 3 Test Pack.sonic-vault-manifest.json`, beside the folder;
  - the `.zip`;
  - `Ableton Push 3 Test Pack - results.csv`.

## How the test pack is made

`sv_export_testpack <output folder> ableton-push-3`.
- **Contents.** The same 46 synthetic files as the other kits (rates, depths, channels, name lengths,
  folder depth, metadata, lengths, characters). They are exported with the Push 3 profile's naming rules
  (APFS rules, Unicode names). This is the first kit that keeps `Café Crème` with its accents.
- **Two deliberate differences from a normal export.**
  - Folders keep their full depth.
  - The ZIP, which is for transport only, carries its manifest inside.

  The profile keeps audio as it is, so no audio override is needed.
- **Checked before handing over.** On 2 December 2026, in the development sandbox, the folder (its
  manifest read from beside it) and the ZIP passed `prototypes/export/validate_export.py`. All 46 files
  were compared byte for byte, and by metadata chunk, with their sources, and read back with a RIFF
  reader, ffprobe 6.1.1 and Python's `wave` and `zipfile`.

## Part A — record the setup

1. **Versions.** The Push 3 software version and the Live version on the computer.
2. **Transfer.** How the pack reaches Push 3: Live's browser, Push's file transfer, or another way. The
   profile's `transfer` fact says samples reach Push standalone this way and not by mounting its drive.

## Part B — load the test pack

1. **Transfer.** Put the `Ableton Push 3 Test Pack` folder and the manifest beside it into Push 3's User
   Library. Note whether the browser lists the manifest file, and whether anything shows a message.
2. **Browse and load.** On Push 3 (standalone), load each file into a Simpler or a Drum Rack pad. For
   every file, fill its row in `Ableton Push 3 Test Pack - results.csv`:
   - **loads**: yes or no, and any message;
   - **plays correctly**: steady 440 Hz, or how it differs. Stereo files play 440 Hz left and 660 Hz
     right;
   - **name as shown on the device**: exactly as Push shows it, including where it is cut;
   - **root/tempo/loop as shown**: for `06 Metadata` only. Note whether Simpler uses the file's loop and
     root note, and whether the `acid` tempo shows as the clip tempo or warp setting.
3. **Comparison with Live.** For any file that fails or differs on Push, try the same file in Live on the
   computer and note the difference.
4. **Photos:** the browser in `04 Name Lengths` and in `08 Characters`, and Simpler with `Loop 100 to 999`.

## Part C — optional reference files

If it is easy, save a Drum Rack preset with `Bits 16` on one pad and `Stereo L440 R660` on another
(`REF Drum Rack.adg`), and send it as Live wrote it. Sonic Vault does not write Live presets. The
profile lists `.adg` as gzipped XML that is not documented, so writing them would need a decision of its
own.

## Part D — send back

The filled results file, the photos, the versions and transfer method from Part A, and the optional
reference preset.

## What happens with the results

1. **Facts.** Each fact the results confirm becomes `verified`, with the date, versions and results
   SHA-256. A contradicted fact is marked and corrected; an uncovered fact stays `to-verify`.
2. **Profile version.** It goes up (0.3), and its settings follow the facts.
3. **Compatibility.** It stays `untested` until a pack exported with this profile, with no overrides,
   loads on Push 3 and you confirm it.

The results template's columns are the same as in the other kits. The `id` matches `item_id` in the
manifest beside the pack.
