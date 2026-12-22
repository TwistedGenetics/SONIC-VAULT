# OWNER-DECISION-32: sentences that named Phase 3

State: **implemented, not yet built or tested**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Three places in the main window said that features "arrive in Phase 3", though the sample editor is there.

**Cause.** Text left from Phase 1 (`app/gui/Panels.cpp`).

**Change.** They now say where the feature is: "Edit it in the sample editor (⌘E)", "Play the keyboard in the sample editor (⌘E)", and Edit › Open in Sample Editor. The scope control and the audition bar are kept.

**Commits.** `aa720b53`

**Tests.** PENDING-COUNTS

**Not verified.** macOS.

**Baselines.** The approved Phase 1 images are not re-captured. The comparison will report the changed ones until the owner approves new ones.

**Owner retest.**
1. Look at the bottom of the main window: no text mentions Phase 3.
