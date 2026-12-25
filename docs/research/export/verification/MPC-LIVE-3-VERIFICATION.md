# Verifying the MPC export profile on an MPC Live 3 (owner procedure)

**Why.** Every fact in `schema/export-profiles/akai-mpc-standalone.json` was written from memory. All are
`to-verify` and the profile is `untested`. The independent review (Parallel Development Independent
Review 01) makes the MPC Live 3 the first device to verify. A fact becomes `verified` only from what this
procedure returns: the filled results file, the reference files saved on the MPC, and photos. The
profile becomes `tested-loads` only after a pack exported by Sonic Vault with this profile loads on the
MPC. Nothing in this document claims the MPC supports anything.

**Time needed:** about an hour.

**What you need:**
- the MPC Live 3;
- an SD card or USB drive;
- a computer;
- the test pack:
  - the `MPC Live 3 Test Pack` folder;
  - `MPC Live 3 Test Pack.sonic-vault-manifest.json`, beside the folder (profile 0.2 writes the manifest
    there, outside the MPC's sample folder);
  - the `.zip`;
  - `MPC Live 3 Test Pack - results.csv`.

## How the test pack is made

`sv_export_testpack <output folder> akai-mpc-standalone` (the profile argument is optional for the MPC).
The lead can build it with
`tools/dev/locked-build.sh cmake --build build/local --target sv_export_testpack`, or provide it as a
build artifact.
- **Contents.** 46 synthetic files (no samples of yours or anyone else's) in 8 folders, exported through
  Sonic Vault with the MPC profile's naming rules (exFAT, ASCII names).
- **Three deliberate differences from a normal export.**
  - Audio is kept exactly as generated, so the MPC sees every format unconverted.
  - Folders keep their full depth.
  - The ZIP, which is for transport only, carries its manifest inside. The folder keeps the profile's
    manifest beside it.
- **Checked before handing over.** On 2 December 2026, in the development sandbox, the folder and the
  ZIP passed `prototypes/export/validate_export.py`. This was rechecked with profile 0.2, the folder's
  manifest read from beside it:
  - every file read back with Python's `wave` (45 files; the float file is read by the other readers),
    a RIFF reader and ffprobe 6.1.1;
  - every file compared byte for byte, and by metadata chunk, with its generated source;
  - the ZIP's CRCs checked with Python's `zipfile`.

| Folder | What it tests |
|---|---|
| 01 Sample Rates | 22.05, 32, 44.1, 48, 88.2, 96 and 192 kHz (16-bit mono, 440 Hz tone) |
| 02 Bit Depths | 16, 24 and 32-bit integer, 32-bit float (44.1 kHz mono) |
| 03 Channels | mono; stereo with 440 Hz on the left and 660 Hz on the right |
| 04 Name Lengths | names of 8 to 100 characters; `L016_...` means 16 characters before `.wav` |
| 05 Folder Depth | one file at each depth, down to 7 folders below the pack |
| 06 Metadata | `smpl` root notes MIDI 36 and 60 with **no loop**; `Loop 100 to 999`: root MIDI 48 with one forward loop (frames 100–999); `acid` tempo 174 BPM with root 41; an `acid` one-shot. The `smpl` chunks are written by Stream F's own test writer (an earlier pack, from the shared test writer, gave every root-note file that loop) |
| 07 Lengths | 10 ms, 100 ms, 1 s, 10 s, 60 s (48 kHz, 24-bit stereo) |
| 08 Characters | `#`, `&`, brackets, a double space, dots, mixed case; `Café Crème` (written as `Cafe Creme`, the profile is ASCII) |

## Part A — record the setup (results file, first lines of "notes", or a separate note)

1. **MPC OS version.** As shown on the MPC (the About or Preferences page).
2. **The card or drive.** Its size and file system, as the computer reports it (exFAT, FAT32 or other).
   If you format it on the MPC, say so and which format the MPC chose.
3. **The MPC's sample-rate preference**, if it has one.

## Part B — load the test pack

1. **Copy the folder and its manifest.** Copy the `MPC Live 3 Test Pack` folder (not the ZIP) and
   `MPC Live 3 Test Pack.sonic-vault-manifest.json` to the top level of the card or drive. Eject it safely
   and insert it into the MPC.
   - Note whether the MPC's browser lists the manifest file, and whether it shows any message about it.
2. **Browse.** In the MPC's browser, open each folder in turn. For every file, fill its row in
   `MPC Live 3 Test Pack - results.csv`:
   - **loads**: yes or no, and any message the MPC shows (for example a conversion or an error);
   - **plays correctly**: the tone should be steady at 440 Hz. Stereo files play 440 Hz on the left and
     660 Hz on the right. Write how it differs if it does (wrong pitch, wrong speed, noise, silence, one
     side only);
   - **name as shown on the MPC**: type exactly what the browser shows, and what the sample list shows
     after loading, including where it is cut;
   - **root/tempo/loop as shown**: for the `06 Metadata` files only, see step 3.
3. **Folder-specific checks.**
   - `01` and `02`: note any file that loads but plays at the wrong pitch or with noise. That tells us
     which formats the MPC converts and which it refuses.
   - `04`: the longest name the browser shows in full, and the longest the sample list shows in full.
     Also rename one loaded sample on the MPC to a very long name and note how many characters it
     accepts.
   - `05`: can you open every level down to `D6`?
   - `06`: in sample edit, and in a keygroup or drum program:
     - what root note is shown for `Root MIDI 36` and `Root MIDI 60`, written as the MPC writes notes;
     - whether the loop of `Loop 100 to 999` (frames 100–999) is used, and that the two root-note files
       play without looping;
     - whether `Acid 174 BPM root 41` shows a tempo;
     - whether `Acid one-shot` behaves differently.
   - `07`: does the 60 s file load, and roughly how long does it take?
   - `08`: how are `#`, `&`, brackets and the double space shown?
4. **Photos** (phone photos are fine): the browser in `04 Name Lengths`; sample edit for `Loop 100 to
   999` and `Root MIDI 60`; a program screen showing a root note.

## Part C — save reference files on the MPC (these unblock the program writer)

Sonic Vault will write MPC programs (`.xpm`) only from files your MPC saved itself. Save these to the
card or drive, in a folder called `MPC reference files`, using samples from the test pack:

1. **REF Empty Drum**: a new drum program with nothing assigned.
2. **REF Two Pads**: a drum program with `Bits 16` on pad A01 and `Stereo L440 R660` on pad A02. Give
   pad A02 a tuning of +1 semitone, so we can see where tuning is stored.
3. **REF Layers**: a drum program with two velocity layers on pad A01: `Bits 16` for the soft layer and
   `Bits 24` for the hard layer.
4. **REF Keygroup**: a keygroup program with two keygroups. `Root MIDI 36` covers the low keys and
   `Root MIDI 60` the high keys, each with its root note set.
5. **REF Project**: save the project with the programs above (Save All), so we see the project layout
   and where samples are stored.
6. **REF Exported Sample**: export or resample any 2-second sound from the MPC as a WAV. This shows the
   MPC's own WAV format (rate, depth, metadata chunks).
7. *Optional, if you know how:* an expansion (`.xpn`) containing `REF Two Pads`.

## Part D — send back

- the filled `MPC Live 3 Test Pack - results.csv`;
- the `MPC reference files` folder, zipped, with the programs, project and samples exactly as the MPC
  wrote them;
- the photos;
- the MPC OS version and the card's file system (Part A).

## What happens with the results (engineering, after the owner's return)

1. **Facts.** Each fact of `akai-mpc-standalone.json` that the results confirm becomes `verified`, with
   `verified_against` ("owner test <date>, MPC OS <version>, results SHA-256 <hash>") and
   `verified_on`. A fact the results contradict becomes `contradicted`, with a note, and is corrected.
   A fact the results do not cover stays `to-verify`.
2. **Profile version.** The profile's version goes up (0.3; 0.2 moved the manifest beside the pack). Its
   proposed export settings follow the facts, for example the name limit and whether to convert rates
   the MPC does not play. If the MPC is disturbed by the manifest beside the pack, the profile writes none.
3. **Reference files.** The `.xpm` and `.xpj` files become checked-in text fixtures. Their sample
   references point only at the synthetic test files. They are not committed if they contain anything
   else.
4. **XPM writer.** It is written as a template filled from those fixtures, with a round-trip test
   against them. No field is invented.
5. **Compatibility.** It stays `untested` until a pack exported by Sonic Vault with the profile itself
   (no overrides) loads on the MPC and you confirm it. Then it becomes `tested-loads`, with your name
   for the test, the date and the MPC OS version.

## Results template

The template's columns:

| Column | Filled by |
|---|---|
| `id`, `path in pack`, `tests`, `value`, `file rate`, `file bits`, `file channels` | the generator |
| `loads (yes/no)` | you |
| `plays correctly (yes/no/how)` | you |
| `name as shown on the MPC` | you |
| `root/tempo/loop as shown` | you |
| `notes` | you |

The `id` matches `item_id` in the manifest beside the pack (`MPC Live 3 Test Pack.sonic-vault-manifest.json`).
That manifest also records each file's SHA-256, format and the profile used.

## The other hardware targets (next)

The same kit (generator, procedure, results template) follows for the other targets, in the order
Review 02 recommends and D-35 / E-115 adopted: Polyend Tracker (kit ready:
[POLYEND-TRACKER-VERIFICATION.md](POLYEND-TRACKER-VERIFICATION.md)), Dirtywave M8 (kit ready:
[DIRTYWAVE-M8-VERIFICATION.md](DIRTYWAVE-M8-VERIFICATION.md)), Ableton Push 3 (with Live; kit ready:
[ABLETON-PUSH-3-VERIFICATION.md](ABLETON-PUSH-3-VERIFICATION.md)), Roland P-6 (kit ready:
[ROLAND-P-6-VERIFICATION.md](ROLAND-P-6-VERIFICATION.md)), Roland MC-707 / MC-101 (kit ready:
[ROLAND-MC-101-MC-707-VERIFICATION.md](ROLAND-MC-101-MC-707-VERIFICATION.md)). SFZ and Decent Sampler need a player, not a device: their writers
exist and are verified by loading a generated program in the player.
