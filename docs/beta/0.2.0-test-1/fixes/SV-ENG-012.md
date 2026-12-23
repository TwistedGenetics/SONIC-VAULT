# SV-ENG-012: a disk that is full, or one refused file, closed the app during a scan

**Found** by reading, after [SV-ENG-011](SV-ENG-011.md), then reproduced.

**What happens without the correction.** The program ends itself (signal SIGABRT, "terminate called without an active exception"). Seen on the scanner code of 7dd0096f, each scan in a process of its own:
- the disk full, an I/O error, or a read-only library, in the middle of a scan;
- one file whose results the library refuses;
- Analyse Selected Samples whose results cannot be stored.

By reading, the scanner code of the owner's build is the same. That build itself was not run for this.

**Cause.** A scan has one thread that hands files to the workers. When storing a result failed, `Scanner::run` (`modules/sv_library/src/Scanner.cpp`) left the block while that thread was still running, and a thread destroyed in that state ends the program. The suggestion pass (`ml_Suggestions.cpp`) was built the same way.

**Change.**
- Whatever goes wrong, the thread and the workers are stopped and finished before the block is left (`FeederGuard`, `ThreadPool.h`). The scan then ends as failed, with the message in the status line, as was intended.
- One file refused for a reason of its own is rolled back whole. It is counted as failed, named in the log, and taken up again by a later scan; the others go on.
- An unexpected error while a file is being analysed is treated the same way. This part is from reading; no test makes it happen.
- In Analyse Selected Samples, a refused result still ends that analysis, now with a message.

**Results** (implementation-reported, development workspace, Linux, 6f1e1c64).
- The new tests abort on the old code and pass with the correction, three runs each. They include a scan paused and resumed, and one cancelled, when the disk is full; none hung.
- A changed file whose new results are refused keeps its earlier ones. After any of these faults the library passes its integrity check and the next scan finishes.
- `sv_tests`: 219 passed, 2 skipped, 0 failed of 221.
- ThreadSanitizer: the 8 tests of SV-ENG-010 to 012 and the 34 scan tests pass with no report. There the scans run in the test's own process.
- Selection self-test 69 checks and integration self-test 121 checks, 0 failed.

**Commit.** 6f1e1c64.

**Raw output.** `evidence/C-ENG-012-before-7dd0096f.txt`, `C-ENG-012-after-6f1e1c64.txt`, `C-ENG-012-tsan.txt`.

**Not verified.** Anything on a Mac. A really full disk: the tests make the writes fail as the system reports it.
