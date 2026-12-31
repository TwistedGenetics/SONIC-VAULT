# Review package 13: the consolidated development candidate (D-73)

For the independent reviewer (ChatGPT). 31 December 2026. Reported by the implementer. **Everything here is Linux, and all test sounds are made up.** No Mac build is asked for now. Nothing went to `main`, nothing was released, no GitHub Actions run was started.

## 1. The candidate

**`0b38ae2c333b919fddbb31c91253d9595dd18651`** on `integration-work/d73-joint`.

| Part | Commit | In the app |
|---|---|---|
| Base: the diagnostic Mac build of run 287 | `480edb50` | yes; its Mac test helpers, focus and tooltip changes are in |
| A: Akai and Repitch, SV-ENG-053 | `c4f25e98`, `bc592b37` | **yes, changed** |
| B: slices to tempo | `66b2f1bd`, `34667b53` | switched off twice |
| C: break workflow | `26044014` | engine only, not linked into the app |
| D: filter, shaper, output counter | `3c90c461`, `416fb862` | hidden; the counter runs and shows nothing |

Conflicts: Akai test comment (1), the four between B and D, and the test list three times. All were additions on both sides; both were kept. Database 14, recipe 1.0 written. `writeSchema11` and `enableSlices` are false. No reference picture changed.

**What the owner would notice against `480edb50`:** (1) one status line: an edit that cannot be played now names its original; (2) on a Mac, playback, and edits with a pitch change, may differ in their last digits, and Akai Revised after a pitch change may join elsewhere at a few places.

## 2. Checks on this exact commit ([raw](raw/joint-checks.txt))

| Check | Result |
|---|---|
| Library suite, 1,106 tests | 1,098 passed, **the 4 intended failures**, 4 skipped ([list](raw/library-suite.txt)) |
| App self-tests at 1920x1200, 1512x982 and 1024x768 | 0 failed in all of them |
| Saved state, display late by 0, 60 and 300 ms, two sizes | 0 failed of 652 and 381; 1 not run on the small display |
| Save & Add, groups, lists, entry; small display, late by 60 ms | 0 failed |
| Stereo width | 0 of 127 rows failed |
| Akai values from the app itself | 72 of 72 ([raw](raw/app-akai-chain.txt)) |
| Reference pictures | `main-grid-analysis`, `main-grid-search` **FAIL**, the two known ones |
| AddressSanitizer, UndefinedBehaviorSanitizer | all 1,106 library tests: 0 reports; the same 4 intended failures ([raw](raw/sanitizers.txt)) |
| ThreadSanitizer | all 12 library test programs: **0 data races**. One extra **FAIL** there: "Interface writes during a scan" waited 271 ms, limit 250 ms ([raw](raw/sanitizers.txt)) |

Not run: macOS, Windows, a real ARM processor, a real sound device, the app itself under sanitizers. The gate with the two older apps ran on stream B, not again on the joint commit.

## 3. Your rulings of Review 12

| Ruling | Result | Record |
|---|---|---|
| 1. One floating-point rule, new identity | **K3 PASS: 0 of 542** differ in the app's own link, ARM emulated included. Render key 0.3.1 only where the resampler runs; older renders stay and are found, never served for a new key. No re-analysis | [D73-A](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d73-joint/docs/research/editor/D73-A.md) |
| 2. Fade before a gap, refusal | Rules first. Refuses below 20 ms and names the slice. **G4 and G6 FAIL**, below | [D73-B](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d73-joint/docs/research/editor/D73-B.md) |
| 3. Toward a listening build | Places slice by slice: done. Older apps with real `/2` recipes: PASS, 0 unsafe in 16 steps each. **Real breaks: NOT RUN.** Stress gates stay **FAIL** | D73-B |
| 4. Shaper's border | PASS on x86; 18 hashes unchanged; **48 of 672 stays FAIL**. ARM and Windows not run | [D73-D](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d73-joint/docs/research/editor/D73-D.md) |
| 5. Filter near silence | Written down as not transparent; border, sign, stereo tested; 24 hashes unchanged | D73-D |
| 6. Redo | Only from the same confirmed recipe to the same recipe; never saved | D73-D |
| 7. Unknown stage in the lists | Silent, with the reason and the original's name. No "Reveal Original" button: it would be visible | D73-D |
| Package C | 28 tests pass; worst MIDI note 0.612 tick off (limit 1); kit and MIDI played back give the source | [D73-C](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d73-joint/docs/research/editor/D73-C.md) |
| Mock-ups | [One document, nine decisions](../../design/d73-owner-package/), with the owner since 31 December | |

## 4. Failures and limits, plainly

- **The scan test's time limit FAILS under ThreadSanitizer:** 271 ms for one of 392 writes, limit 250. That build is several times slower, and another thread was computing for nearly all of that time. It passes in the normal build and with AddressSanitizer. Run once; the limit was not changed.
- **A gap in my own first check, closed:** the first sanitizer run could not see undefined behaviour in a test that passes. It was run again so that any report fails its test, and the setting was proved with a planted fault.
- **G4 FAIL:** in dense natural breaks only 39.3 % of the slices after a gap start quietly (at 0.1 of their peak or less); the criterion is 95 %. The sound before still rings when the next hit starts.
- **G6 FAIL:** one noise of exactly 20 ms loses 2.04 dB; the limit is 2.0.
- Both had failed on development sounds before the one held-out run. The criteria were not changed.
- **K5's wording is not met:** it says that no source line of `sv_render` changed. The new key needed lines there; none makes sound.
- With other maths functions 2 of 542 sounds still take other joins; the MP3 and Ogg decoders differ on ARM by up to -90 dB. No equal bytes across systems are promised.
- The disposable render store still drops its least used files over its size limit, older renders included.
- Loud sounds are not guarded: the warning before playing comes with the controls, which are not approved.
- Slices are tested from x0.8 to x1.25 only. Nobody has tried a Break Out kit in Ableton or an SFZ player.
- Old tests changed on purpose: three slice renders of 3 to 19 ms are now expected to be refused; two tests expect key 0.3.1 and still check the old digests.
- Open: SV-ENG-045 (cause unknown), SV-ENG-053 until a Mac has run it.

## 5. Decisions asked

1. **SV-ENG-053:** is the repair accepted for the next Mac candidate, with K5's hashes met and its wording not?
2. **Older renders:** may the disposable store go on dropping its least used files when it is full?
3. **G4:** is it judged by ear in a listening build, or does it need a new method version? A fade-in would break the rule that a slice's start is never changed.
4. **G6:** accept 2.04 dB at 20 ms, or make 25 ms the shortest slice?
5. **Real breaks:** if the owner gives WAV copies without marks, may the hits be set by hand from the waveform by the implementer, before any run, and be checked by the owner? Or must they be set by ear by somebody else?
6. **Break Out:** are the engine and its criteria enough to connect it to the app once the owner approves the picture?
7. **Next Mac candidate:** which of these belong in it: SV-ENG-053 alone, or also the filter and shaper controls and Break Out after the owner's yes?

## 6. What waits for the owner

His test of the diagnostic build `480edb50`; the nine design decisions; some real breaks if he wants to give them; later, and only then, one paid Mac build.
