# Delivery: Mac acceptance build of `44b401ff` (D-64, D-65)

**Built 25 December 2026, run 285, one Mac job, 42 minutes.** An engineering acceptance build, not an approved beta. Nothing merged into `main`, no release, no reference
picture replaced, nothing run on the owner's computers.

## 1. The file

- **File:** `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-44b401ff-macOS.dmg`
- **SHA-256:** `ac32af71fbf140de26a70ecbd07d5065ae63e9051e327db3209907d46c0d986d`
- **Where:** <https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/51796136439>, "Artifacts", `SONIC-VAULT-macOS-test-build` (a ZIP with the DMG in it; kept until 25 March 2027)
- Commit shown by the app: `44b401ff7aa5`. Schema 14. Apple silicon, macOS 13 or later (read from the file, not tried on 13). Unsigned: macOS asks at the first start.
- **Fallback, unchanged:** `3e40c8d6` (48 of 49), [run 280](https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/51250512302), kept until 23 March 2027. The last build, `1c54aa3e`, is still in run 284.

## 2. Results on GitHub's Mac

| Check | Result |
|---|---|
| Full suite, 926 tests | 921 pass, the **4 intended failures**, 1 skipped (a Python package is missing there) |
| Packaged app out of the DMG | this commit; upgrades libraries of schemas 2 to 7 with a backup, opens 14, refuses a newer one unchanged |
| Groups 157, lists 95, packs and drops 87, Save & Add 155 | 0 fail. Save & Add passes completely on a Mac for the first time |
| Editor, integration, selection, MIDI with a virtual port, similarity 98, export 58 | 0 fail |
| Stereo width at the device's two channels | 127 rows and 6 sweeps, 0 fail |
| Way into the editor | 248 pass, **2 fail** (SV-ENG-045); 0, 100 and 200 % each arrive as they should |
| Closing, quitting, newer version elsewhere, Space | 217 pass, **1 fail** (SV-ENG-046) |
| Reference pictures | 5 of 7: `main-grid-analysis`, `main-grid-search`, as before |
| Originals | byte for byte the same in every self-test that checks it |

The job is shown as failed: the four intended failures, the three above and the two pictures.
Raw: [steps](d65/run-285-steps.txt), [the two self-tests with failures](d65/run-285-entry-and-saved-state.txt).

## 3. The three failed checks, stated plainly

- **SV-ENG-045, open, cause not known.** With the editor in its own window and Width just typed, a click on another sample in the list gave **no sound**. The two failed checks are this one event. That step took
  99 seconds instead of about 20, so the app or that Mac was very slow then; no other step was. The next click in the same list, seconds later, did play. It has not been seen on Linux, also not in two runs
  with the processor overloaded. That does not explain it. **It may be a real fault.** The owner's list has a step for it.
- **SV-ENG-046, open, minor.** When a second system question lies over a question with a name field, and the main window is then given the keyboard, the field behind took it. From reading: typed keys do not reach a
  part that lies under a question; not tested on a Mac. Passes on Linux.

By the project's rule an unexplained failure holds a delivery as **beta**. This build is handed over because the owner asked for this one build with its failures reported.

## 4. Not tested on a Mac

- The editor **inside** the main window: GitHub's display is too small (1024 x 768). On the owner's screen that is the usual case: tested on Linux only.
- Real sound output, headphones, Ableton, Finder, a MIDI keyboard, the owner's library. **SV-BETA-002 stays open** until the owner hears width.
- The thread checker on the whole app; Windows.

Also open: SV-ENG-018, 040, 041. Off: short-loop tempo, mono export, length-preserving stretch, formants.
Owner's list: [OWNER-ACCEPTANCE-D65.md](OWNER-ACCEPTANCE-D65.md).
