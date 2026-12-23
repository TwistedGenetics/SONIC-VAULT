# SV-BETA-019: Play looked on when the editor opened

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** The editor's Play button was lit on opening although nothing played, so the first click appeared to do nothing or to stop.

**Cause.** The transport kept its own guess: `playing = true` as initial value (`modules/sv_editor/gui/EditorGui.h:314`), flipped by every click (`EditorGui.cpp:856`) without asking the audio engine.

**Change.** The buttons start off and show what the audio engine reports, read every 10 ms; a click only asks. While a render is being prepared the position line says "Preparing…". Each editor's sound has its own id, so only the editor that is playing is lit.

**Commits.** `c587274e`, `f6145a1d`

**Tests.** `--editor-fixes-selftest`, run 18:52 UTC 22 December on `c587274e`: 11 transport checks ok, 0 failed; the existing editor self-test 74 ok, 0 failed; 28 targeted editor cases pass (2,324 assertions). The old behaviour was established by reading the code at `69787c12`, not by running a failing test: the new checks use functions the old code did not have. 

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Afterwards.** The first version had a fault of its own: a Play clicked just after Stop did nothing. Corrected, see `SV-ENG-008.md`. Run at `d996a7e2` (01:12 to 01:20 UTC, 23 December) with AddressSanitizer and UBSan: editor 148 ok, 0 failed, 0 reports. Log: `evidence/B-asan-3-editor-selftest-d996a7e2.txt`.

**Not verified.** macOS; a real audio device.

**Owner retest.**
1. Open a sample in the editor: Play is not lit. Click Play once: it plays and lights.
2. Let it end (Repeat off), or click Stop: Play goes out.
