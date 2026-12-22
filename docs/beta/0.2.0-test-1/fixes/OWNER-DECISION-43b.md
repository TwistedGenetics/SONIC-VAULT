# OWNER-DECISION-43b: Larger interface

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Owner decision 43 b: one setting that makes the whole interface larger.

**Cause.** Not a defect. View › Interface Size already had 100, 115, 130 and 150 %.

**Change.** Preferences has "Larger interface (115 %)", off by default, applied at once and remembered; it is the same setting as in the View menu. The editor window uses 115 % too, or less where its smallest complete layout would not fit the display, so that no control is lost. At 100 % nothing is changed.

**Commits.** `aa720b53`, `ec3fe009`

**Tests.** App checks: scale 1 at 100 %; 115 % on a large display; on a 1512 x 944 laptop display the editor takes 110.7 %; at 115 % the window is inside the display and every visible control inside the window (`images/fix-larger-interface.png`). The tick box in Preferences is not tested automatically.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS and a Retina display; dialogs and menus were not looked at one by one.

**Owner retest.**
1. Tick Larger interface in Preferences: everything grows at once.
2. Open the editor: every control is visible. Untick it: the old size returns.
