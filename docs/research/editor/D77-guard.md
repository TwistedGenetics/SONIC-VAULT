# D-77, preflight: very loud originals, Details and Clear, the Mac job

31 December 2026. Branch `integration-work/d77-guard` from `0986cfb9`. **Linux x86-64, GCC. Nothing was built or run on macOS; no sanitizer was run on this branch; nobody has listened to it.** Review 14, rulings 1, 3 and 7.
Decision: [ADR-0046](../../adr/ADR-0046-question-before-a-very-loud-sound.md), last section. No change of a render, a recipe or the database.

## 1. Very loud originals in the lists
Red first: [54 checks failed](d77-guard/red-1920x1200.txt) before the correction, 0 after ([1920 x 1200](d77-guard/loudness-1920x1200.txt), [1440 x 900](d77-guard/loudness-1440x900.txt), [1024 x 768 with the Dock](d77-guard/loudness-1024x768.txt); 162 checks each).

| File | What happens |
|---|---|
| WAV, AIFF, CAF with whole numbers, FLAC, ALAC, MP3 | nothing is measured, it starts as before |
| 32- and 64-bit float | measured to its end on the loader's thread, then it starts, or the question comes, or it is refused |
| Vorbis, AAC | starts as before; a block above 1.995 (just under 6 dB) is never made playable: the sound ends before it, the file is measured, the question comes |

| Way, by `--loudness-selftest` | Result |
|---|---|
| Click; Down and Up (next, previous, played by themselves); Space; Return; the strip's Play; Repeat | PASS |
| Similar tab and Listen in the duplicate review: tested at the call both share | PASS |
| Groups; Play in order, which goes on after Cancel | PASS |
| Export sheet, both sides | PASS (was already asked about) |
| Cancel: never starts. Play Anyway: heard at 4.0, as loud as it is. The same file is not asked about twice | PASS |
| NaN, infinity: not started, the status says why | PASS |
| While measuring: the status says so; Stop, Space and another row end it; the newer choice plays, the old one never | PASS |
| File changed after it was measured; drive away; drive back | PASS |
| All 7 test files unchanged, byte for byte | PASS |

Library: `test_loud_originals.cpp`, 8 cases. Also there: a file changed under the same size and time is still never heard above what was measured.

**Time until the first sound can start** (this machine, file in the system's memory, one run, 44.1 to 48 kHz, stereo):

| Length | 16-bit | float |
|---|---|---|
| 0.5 s | 1.1 ms | 1.1 ms |
| 5 s | 1.2 ms | 1.9 ms |
| 60 s | 1.3 ms | 13.5 ms |
| 600 s | 1.9 ms | 95.3 ms |

A slow drive takes as long as reading the file once.

**Two faults found on the way, corrected:** a sound asked for in the Similar tab could start over a newer choice that was already in memory; Stop did not end a sound that was still being loaded.

## 2. Details and Clear
- Where the display does not show 748 px of the editor, all of it is laid out in the part that can be seen (645 px at 1024 x 768 with menu bar and Dock). The window's size is as before; what lies behind the Dock is empty.
- There: toolbar 8 px and dock 12 px lower, overview 41 px, waveform 60 px. With the line of edited versions or the original's line the overview goes; with both the ruler goes too. The Zoom row still moves the view.
- The self-test now needs the whole button above the Dock **and** a real click, on every display. The way out ("not reached, counted") is removed. Both buttons end at 687 of 700 px.
- **Nothing moved at larger sizes:** 13 pictures of the editor and its questions at 1220 x 748, 1680 x 1014 and 115 % are equal, pixel for pixel, before and after; in the 14th only the running time differs.
- Pictures: [Details](d77-guard/seen-1024x768-details.png), [Clear](d77-guard/seen-1024x768-clear.png). This low layout was not drawn before: the owner has not seen it.

## 3. The Mac job (`build.yml`), nothing started
| Asked | How | Gating |
|---|---|---|
| Runner, architecture, not translated | a step before the build; a wrong machine ends the job after a minute | yes |
| The app's own process | `--build-info` says `process arm64, native`; `check_akai_chain.sh` needs that line | yes |
| 72 answers, no fused instruction | `check_akai_chain.sh` on the DMG, as before | yes |
| 39 hashes, 12 near-ties | new `check_akai_hashes.sh`, a step of its own, because the Test step is red for four known reasons. Passes on Linux | yes |
| Loudness, Break view and Break Out | two new steps | yes |
| Scan latency, 250 ms | back in the ThreadSanitizer job; that job is not part of `only=macos` | yes |

`actionlint` 1.7.12: no finding (without shellcheck). The Mac-only lines of code and script have never been compiled or run.
**Minutes:** the last run (52802616870) took 43. New: loudness 40 s and Break 60 s here, hashes and the chain under a minute. Estimate **46 to 48**; the limit is 90.

## 4. Runs, 0 failed everywhere
| Checks | 1920 x 1200 | 1440 x 900 | 1024 x 768 |
|---|---|---|---|
| loudness | 162 | 162 | 162 |
| editor | 223 | 223 | 222 |
| editor-fixes | 159 | 159 | 158 |
| similarity | 98 | 98 | 98 |
| groups | 157 | 157 | 157 |
| lists | 95 | 95 | 95 |
| export | 58 | 58 | 58 |
| save-add | 197 | 197 | 155 |
| integration, selection | 123, 70 | | 123, 70 |
| break, entry | 273, 442 | | 57, 249 |
| midi, pack-drop | 7, 87 | | |

evidence and interaction ran without an error. The gallery of the editor's parts: 0 failed.
Library suite (`gui` build): 1152 tests, 4 failed, the four intended ones (key 0.3.0 opening bass, S-5 harness, S-5 H1, ai_dsp port report).

## 5. Not verified, and limits
- macOS: AAC, the display's real free part, the real window server. ThreadSanitizer on the changed loader. A real slow or unplugged drive (a renamed folder and slowed reading stood in).
- The question for Listen in the duplicate review comes in the main window, which is brought to the front; that step is not tested.
- At 1024 px width the status line has room for a few letters only, so "Measuring" is cut there.
- A float file is measured for its first 10 minutes, which is what a list plays. A file that went away after it was loaded plays from memory, as before, with its own level.
- The main window's reference pictures were not compared.
