# Hardware verification: what to check on each device, and in what order

**For:** the owner. **Prepared by:** Stream F, 2 December 2026; completed 14 December 2026.

Sonic Vault can export a sample pack prepared for a particular device. Each device has a *profile*: what
the device is believed to accept (sample rates, bit depths, mono or stereo, name length, folders). Those
beliefs were written from documents and memory, and **none has been checked on a real device yet**.

These six procedures check them. Until a device's results are back, its profile stays marked
"untested". The app shows that, and **no device is called compatible**.

## The order

Each procedure takes **about an hour**. They are independent, so you can stop after any of them. The
order is Review 02's, as adopted in D-35 and E-115.

| # | Device | Procedure | What you need | Send back |
|---|---|---|---|---|
| 1 | Akai MPC Live 3 | [MPC-LIVE-3-VERIFICATION.md](MPC-LIVE-3-VERIFICATION.md) | the MPC Live 3; an SD card or USB drive; a computer | the results file; a few photos; the MPC OS version and the card's file system; **the "MPC reference files" folder**: programs, a project and an exported WAV that the MPC saved, which the MPC program writer needs |
| 2 | Polyend Tracker (Tracker, Tracker+ or Mini) | [POLYEND-TRACKER-VERIFICATION.md](POLYEND-TRACKER-VERIFICATION.md) | the Tracker; a microSD card; a computer | the results file; photos; the model and firmware; the saved `REF Import` project folder, which shows what the Tracker converts files to |
| 3 | Dirtywave M8 (Model:02 or Headless) | [DIRTYWAVE-M8-VERIFICATION.md](DIRTYWAVE-M8-VERIFICATION.md) | the M8; its microSD card; a computer | the results file; photos; the model and firmware; optionally one saved instrument and song |
| 4 | Ableton Push 3 (standalone) | [ABLETON-PUSH-3-VERIFICATION.md](ABLETON-PUSH-3-VERIFICATION.md) | Push 3 in standalone mode; a computer with Live 12, for the transfer and as a comparison | the results file; photos; the Push and Live versions and how you transferred the pack; optionally one Drum Rack preset |
| 5 | Roland P-6 | [ROLAND-P-6-VERIFICATION.md](ROLAND-P-6-VERIFICATION.md) | the P-6; its USB cable; a computer | the results file; photos; the firmware and the transfer method you used |
| 6 | Roland MC-101 or MC-707 | [ROLAND-MC-101-MC-707-VERIFICATION.md](ROLAND-MC-101-MC-707-VERIFICATION.md) | the MC-101 (microSD) or MC-707 (SD); its card; a computer | the results file; photos; the model, firmware and card details |

## Where things stand (14 December 2026)

No results have come back yet, so every belief is still "to verify" and every device is "untested".

| # | Device | Profile (in `schema/export-profiles/`) | Beliefs to check | Kit ready since | Results | What your results unblock |
|---|---|---|---|---|---|---|
| 1 | MPC Live 3 | `akai-mpc-standalone.json` (0.2) | 15 | `374a5db` (procedure last changed `72471bd`) | not received | **the MPC program writer (`.xpm`)**, which needs the "MPC reference files" folder; nothing about MPC programs is invented before then |
| 2 | Polyend Tracker | `polyend-tracker.json` (0.2) | 10 | `93731ba` | not received | the Tracker's export settings; its instrument format would be a separate decision |
| 3 | Dirtywave M8 | `dirtywave-m8.json` (0.2) | 10 | `0aed8e7` | not received | the M8's export settings; M8 instruments would be a separate decision |
| 4 | Ableton Push 3 | `ableton-push-3.json` (0.2) | 7 | `800d366` | not received | the Push 3 export settings; Live presets would be a separate decision |
| 5 | Roland P-6 | `roland-p-6.json` (0.2) | 8 | `72471bd` | not received | the P-6 export settings |
| 6 | Roland MC-101 / MC-707 | `roland-mc-707-mc-101.json` (0.2) | 9 | `72471bd` | not received | the MC export settings, including the name limit |

"Beliefs to check" counts the profile's facts marked `to-verify`. A procedure may not cover every one of
them; any it does not cover stays "to verify".

## Your samples and your time

- **No samples of yours are needed or used.** Every file in a kit is a generated test tone. The
  reference files you are asked to save (MPC programs, a Tracker project, optional presets) are made
  from those tones. The MPC's exported WAV may be any sound; a resampled test tone is enough. A reference
  file that holds anything other than the test tones is not committed to the repository.
- **Nothing is installed, built or run on your computers.** The only use of a computer is copying the
  kit to a card or device and copying the results back.
- **Your time.** Each procedure stands alone. Do them when it suits your music work, in the order above,
  and stop after any of them.

## How every kit works

1. **The test pack.** Each kit is a test pack of **46 short, synthetic test tones**. None of your samples
   or anyone else's is in it. The same files are in every kit, so the devices can be compared row by
   row. They are arranged in eight folders:
   - sample rates (22.05 to 192 kHz);
   - bit depths (16, 24 and 32-bit, and 32-bit float);
   - mono and stereo (440 Hz left, 660 Hz right);
   - name lengths (8 to 100 characters);
   - folder depth;
   - root notes, a loop and a tempo stored in the files;
   - lengths from 10 ms to 60 s;
   - unusual characters in names.
2. **What you receive:**
   - the pack folder;
   - a small manifest file beside it, which records exactly what was exported (copy it to the card too;
     whether the device ignores it is one of the checks);
   - a ZIP of the same pack, for transport only;
   - a results spreadsheet (`… - results.csv`) with one row per file.
3. **What you do.** Copy the folder to the device, load every file, and fill in its row:
   - does it load;
   - does it play correctly (a steady tone, or how it differs);
   - its name exactly as the device shows it;
   - for the metadata files only, the root, tempo or loop the device shows.

   Each procedure lists a few device-specific checks and the photos to take.
4. **Where the pack comes from.** The lead builds it, in the development sandbox or in CI, with
   `sv_export_testpack <folder> <profile>`, and checks it with an independent reader before sending it.
   **Nothing needs to be installed or built on your computer.**

## What happens with your results

- Each belief your results **confirm** becomes "verified", with the date, the device's firmware and a
  fingerprint of your results file.
- A belief your results **contradict** is corrected, and the profile's export settings follow. For
  example: the name limit, whether to convert sample rates, and whether stereo may ever become mono
  (channels are always kept unless a verified fact requires otherwise).
- A device becomes **"loads in a test"** only after a pack exported with its profile, unchanged, loads on
  it and you confirm that.
- Until then the app keeps saying **"Untested on the device"**, and Sonic Vault claims nothing.
