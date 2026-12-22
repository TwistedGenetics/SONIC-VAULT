# SV-BETA-021: Repeat had to be switched off and on before it worked

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Repeat looked on when the editor opened, but the sample did not repeat until Repeat was switched off and on.

**Cause.** The button started lit (`looping = true`, `EditorGui.h:314`) while the setting used for playing, `EditorHost::loopOn`, was a second value changed only by a click (`app/gui/EditorHost.cpp:264, 311`). The two disagreed from the start.

**Change.** There is one Repeat setting, the application's; the editor shows it and changes it. The main window and all open editors show the same state. The tooltip says that Repeat only repeats playback and does not change the sample.

**Commits.** `c587274e`

**Tests.** `--editor-fixes-selftest`, run 18:52 UTC 22 December on `c587274e`: 11 transport checks ok, 0 failed; the existing editor self-test 74 ok, 0 failed; 28 targeted editor cases pass (2,324 assertions). The old behaviour was established by reading the code at `69787c12`, not by running a failing test: the new checks use functions the old code did not have. 

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS; a real audio device.

**Owner retest.**
1. Switch Repeat on in the editor and click Play: it repeats at once.
2. Close and reopen the editor: Repeat still shows the same state, and Play repeats at once.
