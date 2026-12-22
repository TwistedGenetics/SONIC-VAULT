# SV-BETA-012: Save, Save As, new variation and Export Audio

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** There was no Save As, and an edit had to be saved before it could be exported. (Saving a new variation existed.)

**Cause.** At `69787c12` the editor had Save and "Save as new variation" only, and Export refused unsaved edits ("Save first", `app/gui/EditorHost.cpp:256`) because it went to the pack export, which works on saved versions.

**Change.** Save As… (Shift-Command-S) makes a separate virtual sample, or a new variation of this one, with the slice markers. Export Audio… writes the current edits, saved or not, to a new WAV (16 bit, 24 bit or 32-bit float). A place inside a registered library is refused with the reason; an existing name asks (Keep Both, Replace, Cancel); a source file can never be the target, nor through a link. The file is read back and checked before the app says it is exported. A refused stage stops the export and is named.

**Commits.** `d67ceecc`

**Tests.** PENDING-COUNTS

**Not verified.** macOS; the system's save dialog.

**Owner retest.**
1. Change a sample without saving and choose Export Audio…, 24 bit: the file on the Desktop sounds like the edit.
2. Choose Save As… and give a name: a separate item appears, and the first one is unchanged.
