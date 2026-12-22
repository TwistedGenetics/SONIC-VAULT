# OWNER-DECISION-42b: "not reviewed" beside the vintage style

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B`, from `69787c12`. Implementation-reported (Linux; synthetic showcase samples).

**Symptom.** Owner decision 42 b: say visibly that the vintage styles have not been reviewed by ear.

**Cause.** Not a defect; the badge did not exist.

**Change.** A "not reviewed" badge stands beside the vintage style control.

**Commits.** `2b7041bd`

**Tests.** The badge is seen in the rendered window (`images/OWNER-DECISION-42b-badge.png`). There is no automatic check for it.

Run at `042f0bdc` (21:09 UTC, 22 December): all four app self-tests without a failure (editor 145 ok), window gallery 122 ok, 32 targeted editor cases pass (2,684 assertions). Full suite at `71d2fd7b`: 760 of 764 pass; the four failures are the known ones that are left failing on purpose. The later commits add only app checks and one status flag of the window. Logs: `evidence/B-editor-selftests-042f0bdc.txt`, `B-targeted-042f0bdc.txt`, `B-gallery-042f0bdc.txt`, `B-integration-selftest-042f0bdc.txt`, `B-full-suite-71d2fd7b.txt`.

**Not verified.** macOS.

**Owner retest.**
1. Open the Character stage: the badge is beside the style.
