# Delivery: DIAGNOSTIC Mac build of `3e6890be` (D-78)

1 January 2027. Not a beta, not a release. Nothing merged into `main`; nothing run on the owner's computers.

- **File:** `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-3e6890be-macOS.dmg`
- **SHA-256:** `b7b5be414aa859490f9d812c8f9c2a5267c5acdb53ef5bd7fb68ef54cb24b8d2`
- **Where:** <https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/53116314559>, "Artifacts", `SONIC-VAULT-macOS-test-build` (ZIP, 12.4 MB, until 1 April 2027)
- The app shows commit `3e6890bedecf`. Schema 14. Apple silicon, macOS 13 or later. Not signed by Apple.
- **Results:** [RUN-288.md](RUN-288.md). **Owner's list:** [the one checklist](../../parallel/review-14/ACCEPTANCE-NEXT-MAC.md). Test sounds: `tests/fixtures/owner-checklist/make_files.py` in the candidate.
- **The owner fills in:** [the same list as a document](https://claude.ai/artifact/1AXY43G1D9TQ8NSLQPvswj) (private to him).
- **Not checked:** the downloaded file itself; it cannot be downloaded from the development workspace.

**New since `480edb50`:** Break view, Break Out, filter, transient shaper, the question before very loud sounds (edits and originals), Peak and Output lines, the scan's shorter waits, the repair of SV-ENG-053.
**Known:** SV-ENG-045 and SV-ENG-053 are open. Break Out likeness 0.83 of 0.9 in fluidsynth stays FAIL. Not in the build: slices to tempo, recipe 1.1.
**Way back:** `480edb50` (run 287) or `44b401ff` (run 285), the same database version. Do not save edits with the filter, the shaper or Classic Akai in an older build.
