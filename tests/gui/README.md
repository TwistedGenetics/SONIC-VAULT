# GUI screenshot baselines

`tools/gui/make_screenshots.sh` builds a small showcase library (generated audio, sample names from the approved mockup), scans it with the real scanner, adds demo collections, and renders the main window at the mockup's reference size of 1600 × 1000 in every browser view (`main-<view>.png`), plus the Analysis tab and a search with filter chips.

`tools/gui/compare_screenshots.py` compares a fresh rendering with the baselines here: PASS, FAIL, or ERROR when a baseline or a rendering is missing (missing is never a pass). Tolerances are in the script.

- `linux/`: rendered by JUCE's software renderer under Xvfb (Ubuntu 24.04). Checked on every push.
- `macos/`: rendered by Core Graphics on the GitHub macOS runner (macOS 26.7, Xcode 26.6).
- **Current set: approved by the owner on 1 December 2026** at the Phase 1 engineering closeout, after a side-by-side review of every view against the previous set. Both sets were taken from CI run 46753462771 (commit `af03754`; the closeout build `5676219` has the same code). They carry the approved waveform style (D-28, ADR-0009) and the approved refinements D-24 (V-1 to V-4), D-25 and D-26, the metadata menu control and All Samples (SV-R43). They replace the Phase 1 set from run 46471666939 (`4ee1122`).

**Baselines change only with the owner's approval** (CLAUDE.md rule 8). The first set was established in Phase 1 and is part of the Phase 1 review.
