# Review 04, Stream 1 (Core, Organisation and Stability): for the independent reviewer

Stream 1 since D-53 (22 December 2026), formerly Streams A and B. Branch `integration-work/A-d52`, from
`origin/integration/2026-12-14` at `e392b525`. **Every result here is implementation-reported**: none has been accepted by
the reviewer. Environment for every local figure unless said otherwise: the cloud workspace (Linux x86-64, 2 shared vCPU,
GCC 13.3.0, system SQLite 3.45.1), builds through `svbuild.sh`, runs through `svrun.sh`. Nothing was run on macOS or
Windows by this stream; nothing was run on the owner's computers.

## 1. The intermittent macOS ClipLoader failures (KI-74): application or test harness?

**Status: not resolved.** The cause found is in the tests, in both occurrences. The evidence is below for checking. It has
not been confirmed on macOS: the new tests have not run there yet, and the earlier tests passed there in most runs.

### 1.1 The two occurrences

| | Run, job | Test | Message |
|---|---|---|---|
| 1 | Integration run 20 (49467193172), macOS arm64 app job 152278893955 | `tests/unit/test_library.cpp`, "Scanning a library … (INV-01)" | `libc++abi: terminating due to uncaught exception of type std::__1::system_error: mutex lock failed: Invalid argument`, 32 assertions passed before it |
| 2 | Integration run 50962910116, macOS arm64 app job 157329454161 | `tests/unit/test_engine.cpp`, "ClipLoader: a request still loading when the loader is destroyed …" (the regression test written for 1) | `REQUIRE( calls == 1 )`, "2 == 1" |

### 1.2 What the loader does (source, at this branch)

`modules/sv_engine/src/ClipLoader.cpp`:
- `request` (line 47) replaces the one waiting request; the newest wins.
- `run` (222) takes a request on the loader's own thread; a cached clip calls back at once (235); otherwise `load`.
- `load` reads the file in blocks of 16,384 frames. After each block is fed, `publish` (161) hands the clip over **once**
  when 0.25 s is ready and the file is longer than that: `handedOver = true; cb (c, {})` (169 to 170). Only after the feed
  does the loop look for a newer request or the destructor (`superseded`, 99 and 204), and stop.
- Back in `run`, the end of a load calls back only `if (job.cb && ! handedOver && ! abandoned)` (244); a file that cannot
  be opened calls back with the error (249).
- `~ClipLoader` (33 to 36) sets `stopping` and joins the thread. A load in flight finishes the block it is reading.

So, read from the code: **a request calls back at most once**; a load the destructor stops still calls back (at its
hand-over or at its end) **inside the destructor**; a request still queued is dropped; **nothing can call after the
destructor returns**, because the only thread that calls has been joined. One thing a receiver must expect: a request
that was replaced while its block was being read still hands over if that block brings its hand-over (the check for a
newer request comes after the feed). `AppModel` expects it: it compares the clip's sample with the selection
(`app/gui/AppModel.cpp:2894`).

### 1.3 Occurrence 1: the test's callback state was destroyed before its loader

- INV-01's audition block declared the `ClipLoader` first and the mutex, condition variable and counter used by its
  callbacks after it, made three requests, waited for one callback, and left the block. C++ destroys in reverse order: the
  mutex went first, then the loader, whose in-flight request called back and locked the destroyed mutex. macOS's mutex
  refuses that (`EINVAL`); Linux's and Windows's do not.
- **Evidence a reviewer can repeat** (Linux, `tsan` build, 22 December, at `7a837899` with `tests/unit/test_library.cpp`
  taken from `0b3bd827`, the version before the fix): `ctest -R "Scanning a library: discovery" --repeat until-fail:200`
  beside one busy-loop process stopped at the 168th run with `WARNING: ThreadSanitizer: data race`: the loader thread's
  callback (`test_library.cpp:261`, called from `ClipLoader.cpp:165` as it was then, the hand-over) used the condition
  variable the main thread had destroyed at the end of the block (`test_library.cpp:264`). With the fix: 100 of 100, no
  report.
- Fix (`7a837899`): the state is declared before the loader, in INV-01 and in every other loader test with that order.
- The macOS abort itself was not reproduced (it needs macOS's mutex check).

### 1.4 Occurrence 2: the regression test assumed a timing

- The test started a long file's load with 0.1 s added to each block read, **slept 60 ms**, and required that the request
  had not called back. Its hand-over comes with the first block, about 0.1 s after the load begins. When the sleep takes
  longer, the one legitimate callback has happened: "2 == 1" (the first request's callback and this one).
- **Evidence a reviewer can repeat:** at `43581aea`, change that sleep in `tests/unit/test_engine.cpp` from 60 to 150 ms:
  the test fails every time with the identical message (1 of 1 here, 22 December). Unchanged, it passed 150 of 150 beside
  12 busy loops on Linux: the Linux workspace never slept that long. That the macOS runner did is inferred from the
  message, not measured.
- No request called back twice. Section 1.5's tests now pin that count without any timing.

### 1.5 Deterministic tests of every lifetime and cancellation path (this branch)

**Seams** (test-only, null in the app; `Audition.h` `ClipLoader::TestSeams`): `loadBegun` (loader thread, a request
taken), `blockRead` (loader thread, block n read and not yet fed), `destructionBegun` (destroying thread, after the stop
flag, before the join). A test holds the loader at a seam with a gate and opens it itself. **No test sleeps or depends on
how long anything takes**; every wait is for an event, bounded at 60 s for a hang.

`tests/unit/test_engine.cpp`, five test cases, eleven paths:

| Path | Test, section | What is required |
|---|---|---|
| Destroyed while loading, before the hand-over is due | "…calls back inside the destructor, never after it" / "stopped before the early hand-over was due" | exactly 1 callback, during destruction, with the 16,384 frames loaded |
| Destroyed as the hand-over becomes due | same / "stopped as the early hand-over became due" | exactly 1 callback (the hand-over), during destruction; the load's end does not call again |
| Destroyed after the hand-over | same / "stopped after the early hand-over" | 1 callback before destruction, none after; the clip ends at the 2 blocks loaded |
| The INV-01 pattern written correctly | same / "the INV-01 pattern, as it must be written" | no request answers twice; which answers is not assumed |
| Destroyed while queued (not begun) | "a request not begun when the loader is destroyed is dropped" | 0 callbacks; its file is never opened |
| Cancel, then ask again | "a newer request makes the older ones obsolete" / "cancel, then ask again" | the stopped request and the never-begun one: 0 callbacks; the last: 1 |
| Replaced while its hand-over block is read | same / "an obsolete request whose hand-over comes with the block it was reading" | that request: exactly 1 callback, with its own sample id |
| Two requests for one clip | same / "two requests for one clip" | 1 callback each, different clip objects; the first ends where it stopped |
| Cached hit | "a cached clip, a missing file and a damaged file" | 1 callback with the cached clip itself; no file read |
| Missing file; damaged file | same | 1 callback each, no clip, an error text |
| A callback that asks for the next clip | "a callback may ask for the next clip" | no deadlock; 1 callback each |

Not covered: the path for a file whose length is unknown before decoding (`ClipLoader.cpp:127` to 143; no seam in it);
`prefetch` beyond its use as the busy load; anything on macOS or Windows.

**Results** (implementation-reported; code at `51e8cd76`):

| Run | Command | Result |
|---|---|---|
| gui build, once | `ctest -R "ClipLoader: "` | 5 of 5 |
| gui build, repeated under load | `ctest -R "ClipLoader: " --repeat until-fail:200` beside 8 busy-loop processes | 1,000 of 1,000 (200 of each), 737 s |
| ThreadSanitizer, repeated under load | the same with `until-fail:100`, `tsan` build, 4 busy loops | TSAN-RESULT |

**For the reviewer to decide:** whether this evidence settles "test harness, not application"; whether the loader should
also check for a newer request before handing over (it would end the one answer to a replaced request; the app does not
need it); and how many clean macOS runs of the new tests are wanted before KI-74 closes.

**Reproduce:** `svbuild.sh <worktree> gui`, then `ctest --test-dir build/local-gui -R "ClipLoader: " --repeat
until-fail:200`; for TSan `svbuild.sh <worktree> tsan` and the same in `build/local-tsan`.
