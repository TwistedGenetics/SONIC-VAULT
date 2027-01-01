# D-77: the joint candidate on Linux

1 January 2027. Branch `integration-work/d77-mac` = `0986cfb9` + guard, shaper, breakout. Linux x86-64, 2 cores, 8 GB. **Nothing here was run on macOS or Windows, and nobody has listened to it.**

| Check | Commit | Result |
|---|---|---|
| Library suite | `23cf1443` (address sanitizer build) | 1,159 tests: **4 failed, the four intended ones**; 3 skipped (known) |
| The same, ordinary build | `82035488` | 5 failed: the four, and a test sound that was missing in Git (below); that test passes three times out of three at `23cf1443` |
| App self-tests at 1920 x 1200, 1512 x 982 and 1024 x 768 with the Dock | `82035488` | 0 failed. Loudness 283 at each size, Break 318, 318, 102, editor 216, save-add 197, entry 442 |
| Saved state, display late by 0, 60, 300 ms | `82035488` | 0 failed of 652 and 381 |
| Width | `82035488` | 127 rows, 0 failed |
| Main window against the references | `82035488` | 5 of 7. Analysis and search FAIL as before; the pictures are the same bytes as at `0986cfb9` |
| Address, leak and undefined behaviour: library | `23cf1443` | **0 reports** |
| The same in the app: loudness, editor, export, save-add, break | code of `7610511c` | **0 reports** |
| Threads: all 12 library test programs | `7610511c` | **0 data races**; only the intended tests fail; the scan latency test passes at 250 ms |
| Threads in the app: loudness, editor, export, save-add, break | `7610511c` | **0 data races** |

| **The final commit again, ordinary build** | **`3e6890be`** | Suite 1,159: 4 failed (intended), 4 skipped. App at 1920 x 1200 and 1024 x 768: 0 failed. Break 318 of 318 under the thread sanitizer |

## Found in the joint run
1. **A test sound was not in Git.** `quiet_then_loud.ogg` is caught by the ignore list, so the test passed only where it was made. Added; no other file of the streams is missing. On the Mac it would have failed.
2. **Break self-test, "the Edit view is the same afterwards":** failed at 3 to 4 of 6 sizes in the slow sanitizer build. The Save & Add panel follows an edit after 150 ms, and the first picture was taken before that. The test now waits for that panel before its first picture (`3e6890be`; a first correction, `7610511c`, still failed once of six under the thread sanitizer); the comparison is as strict as before. No fault of the app.

## Time limits in the slow builds
Ordinary build: all pass. Address sanitizer, load average about 1 on 2 cores before and after (nothing else running): Save & Add 194 of 197; the three are limits of 50 ms for one step of the interface. Loudness 283 of 284: the small float library took longer than 15 s to scan (4.5 s in the ordinary build); the steps after it pass. Thread sanitizer: loudness 283 of 283, editor 216, export 58, Save & Add 194 of 197, the same three. Limits not changed.
