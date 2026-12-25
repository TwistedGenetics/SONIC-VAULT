# Notes on worker B's evidence

- `B-first-run-failures-1935.txt`, `B-first-green-run-1952.txt`: the first run of the new checks and the first one without a failure.
- The window gallery crashed in the first run because it was given a mono file: `gallery.cpp:687` tells `isZeroCrossing` that the file
  has two channels. This is in the test tool only; the app passes the file's own channel count, and its self-tests edit mono
  samples. The tool now stops with a message on any other file than its own.
- Files for DSP-Lab's width measurement are made by the test itself: run the `[width]` cases with `SV_WIDTH_DUMP=<folder>`.
