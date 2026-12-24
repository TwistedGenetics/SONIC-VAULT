# D-62, stream E: editor, playback, storage, stereo width

Branch `integration-work/d62-editor`, base `1c54aa3e`. Implementation-reported, Linux, simulated output device.

## State, 24 December 2026, 14:12 UTC
- **Written, not built or run yet:** the app's self-test `--editor-entry-selftest` (the main window, the lists and the editor used with mouse and keys, docked and in
  a window of its own; what the device is given is kept) and two measurements outside the app, `measure_entry.py` and `measure_exports.py` (Review 05 section 3, step 2).
- **Width (SV-BETA-002): no reproduction result yet.** No correction is in this branch. The result comes first, then the correction.
- By reading only, not proven: the browser's sound goes on when the editor opens; Play in the strip below a docked editor plays the sample chosen behind it.
