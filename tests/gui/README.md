# GUI screenshot baselines

`tools/gui/make_screenshots.sh` builds a small showcase library (generated audio, sample names from the approved mockup), scans it with the real scanner, adds demo collections, and renders the main window at the mockup's reference size of 1600 × 1000 in every browser view (`main-<view>.png`), plus the Analysis tab and a search with filter chips.

`tools/gui/compare_screenshots.py` compares a fresh rendering with the baselines here: PASS, FAIL, or ERROR when a baseline or a rendering is missing (missing is never a pass). Tolerances are in the script.

- `linux/`: rendered by JUCE's software renderer under Xvfb (Ubuntu 24.04). Checked on every push.
- `macos/`: rendered by Core Graphics on the macOS CI runner. Added from the first macOS CI run.

**Baselines change only with the owner's approval** (CLAUDE.md rule 8). The first set was established in Phase 1 and is part of the Phase 1 review.
