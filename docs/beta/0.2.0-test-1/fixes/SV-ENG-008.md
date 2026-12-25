# SV-ENG-008: a Play clicked just after Stop did nothing

State: **passed on Linux, macOS still to come**. Branch `integration-work/fix-B2`. Implementation-reported (Linux, generated samples).

**Symptom.** In the sample editor, a click on Play that follows Stop very closely was taken as another Stop, and nothing played. Added in this
round (`c587274e`, SV-BETA-019), so no build the owner has contains it.

**Cause.** The engine stops at its next audio block, and the window reads the engine's state every 10 ms. Until then Play was still lit, and
a click on a lit Play means Stop. When the window is busy redrawing, clicks wait and are then handled together, before the next reading.

**How it was found.** The self-test of SV-BETA-019 failed under ThreadSanitizer. An event trace (`evidence/B-tsan-3-play-trace.txt`) shows Stop, a change
of the region and Play in one step, Play going off, and no sound given to the engine for the 10 seconds after.

**Change.** Stop puts Play off at once and forgets the sound it stopped (`EditorHost::stopPlaying`).

**Commits.** `f6145a1d`

**Tests.** The self-test does Stop, a region change and Play in one step: Play is off at once, and the new sound plays and ends. Run at `d996a7e2` (01:12 to 01:20 UTC, 23 December) with AddressSanitizer and UBSan: editor 148 ok, 0 failed, 0 reports. Log: `evidence/B-asan-3-editor-selftest-d996a7e2.txt`.

**Not verified.** macOS. Under ThreadSanitizer the corrected code was not run again: the change is on the message thread only (lead's decision).

**Owner retest.**
1. In the editor click Play, then Stop, then Play again as fast as you can, several times: every Play plays.
