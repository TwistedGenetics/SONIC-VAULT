# Delivery: DIAGNOSTIC Mac build of `480edb50` (D-72)

30 December 2026. Not a beta, not a release. Nothing merged into `main`; nothing run on the owner's computers.

- **File:** `SONIC-VAULT-0.2.0-Integrated-Beta-Test-1-480edb50-macOS.dmg`
- **SHA-256:** `d44c883ad97defcdccacec531ca52d1760d987f3bee0b74f0fbb2d9d3400783d`
- **Where:** <https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/52802616870>, "Artifacts", `SONIC-VAULT-macOS-test-build` (ZIP, 11.7 MB, until 30 March 2027)
- The app shows commit `480edb500bae`. Schema 14. Apple silicon, macOS 13 or later. Not signed by Apple.
- **Checked:** GitHub's digest of the ZIP (`bbb83b8f...c25dac`) is the one the build printed when it uploaded it, and the DMG's checksum was printed in the same job. **Not checked:** the downloaded file itself; it cannot be downloaded from the development workspace.
- **Results:** [RUN-287.md](RUN-287.md). **Owner's list:** [OWNER-ACCEPTANCE-D69.md](OWNER-ACCEPTANCE-D69.md).

**Known:** SV-ENG-045 (a click in the list that gets lost) is open though it did not happen in this run. The click on the note under Width was not run on a Mac. Found after the delivery: with a pitch change in front, Akai Revised may join at other places on a Mac than on Linux (SV-ENG-053); not a risk for the library. Not covered: Windows, sanitizers on this commit, a real sound device. Not in the build: slices to tempo, filter, transient shaper.

**Way back:** `44b401ff`, [run 285](https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/51796136439), the same database version. Do not save edits made with the Classic Akai stretch there: it would store the wrong length.
