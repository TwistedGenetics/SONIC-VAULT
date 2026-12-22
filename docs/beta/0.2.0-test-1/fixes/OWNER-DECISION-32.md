# OWNER-DECISION-32: sentences that named Phase 3

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Three places in the main window said that features arrive in, or take their space in, Phase 3, though the sample editor is there.

**Cause.** Text left from Phase 1 (`app/gui/Panels.cpp`).

**Change.** They now say where the feature is: "Edit it in the sample editor (⌘E)", "Play the keyboard in the sample editor (⌘E)", and Edit › Open in Sample Editor. The scope control and the audition bar are kept.

**Commits.** `aa720b53`

**Tests.** All seven main-window images were rendered and compared: all pass the baseline comparison (mean difference 0.10 to 0.18), so no baseline needs a change for the test. Before and after side by side: `images/OWNER-DECISION-32-before-after.png`.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS.

**Baselines.** The approved Phase 1 images are not re-captured. They still show the old sentences.

**Owner retest.**
1. Look at the bottom of the main window: no text mentions Phase 3.
