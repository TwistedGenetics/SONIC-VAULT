# OWNER-DECISION-43b: Larger interface

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Owner decision 43 b: one setting that makes the whole interface larger.

**Cause.** Not a defect. View › Interface Size already had 100, 115, 130 and 150 %.

**Change.** Preferences has "Larger interface (115 %)", off by default, applied at once and remembered; it is the same setting as in the View menu. The editor window uses 115 % too, or less where its smallest complete layout would not fit the display, so that no control is lost. At 100 % nothing is changed.

**Commits.** `aa720b53`

**Tests.** PENDING-COUNTS

**Not verified.** macOS and a Retina display; dialogs and menus were not looked at one by one.

**Owner retest.**
1. Tick Larger interface in Preferences: everything grows at once.
2. Open the editor: every control is visible. Untick it: the old size returns.
