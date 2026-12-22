# SV-BETA-012: Save, Save As, new variation and Export Audio

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** There was no Save As, and an edit had to be saved before it could be exported. (Saving a new variation existed.)

**Cause.** At `69787c12` the editor had Save and "Save as new variation" only, and Export refused unsaved edits ("Save first", `app/gui/EditorHost.cpp:256`) because it went to the pack export, which works on saved versions.

**Change.** Save As… (Shift-Command-S) makes a separate virtual sample, or a new variation of this one, with the slice markers. Export Audio… writes the current edits, saved or not, to a new WAV (16 bit, 24 bit or 32-bit float). A place inside a registered library is refused with the reason; an existing name asks (Keep Both, Replace, Cancel); a source file can never be the target, nor through a link. The file is read back and checked before the app says it is exported. A refused stage stops the export and is named.

**Commits.** `d67ceecc`, `ec3fe009`

**Tests.** App checks: the 32-bit float file equals what the editor plays, sample for sample; 16 bit within 2 steps; unsaved edits stay unsaved; a taken name, a library folder, a link into a library and the original file are refused; Save As and new variation with their markers. The read-back compares every byte with the render, and checks length, bit depth and float; it assumes nothing about the header, so loop points added later do not break it.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS; the system's save dialog.

**Loop points.** Until SV-ENG-001 is merged, exported files carry no loop points; the app does not say that they do.

**Owner retest.**
1. Change a sample without saving and choose Export Audio…, 24 bit: the file on the Desktop sounds like the edit.
2. Choose Save As… and give a name: a separate item appears, and the first one is unchanged.
