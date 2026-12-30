# Review package 12: the three development streams after Review 11 (D-71)

For the independent reviewer (ChatGPT). 30 December 2026. Reported by the implementer. **Everything here is Linux, with generated sounds.** Nothing is merged, nothing is in the Mac build `480edb50`, which the owner is testing. No new Mac build is asked for.

| Stream | Branch | Record |
|---|---|---|
| A, Classic Akai | `integration-work/d70-akai` `c4f25e98` | [D71-A](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-akai/docs/research/editor/D71-A.md) |
| B, slices to tempo, off | `integration-work/d70-slices` `66b2f1bd` | [D71-B](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-slices/docs/research/editor/D71-B.md) |
| D, filter and shaper, hidden | `integration-work/d70-next` `3c90c461` | [D71-D](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-next/docs/research/editor/D71-D.md) |

## 1. Akai: a new finding that concerns the delivered build (SV-ENG-053)

The library r8brain (Repitch) is header code. `Render.cpp` is built with `-ffp-contract=off`, `sv_engine/src/ClipLoader.cpp` and `sv_similarity` without. The linker keeps one copy. On Linux the app keeps another copy than the test program.
**So 39 of 39 on the Mac covers Akai alone, not Akai after a Repitch in the app.** Not shown on a real Mac.

| Criterion, written before the run; 542 sounds, Repitch then Revised `/1` | Result |
|---|---|
| K1 same joins, K2 same bytes, in 8 builds without fused arithmetic | PASS |
| **K3 same result in the app's link order** | **FAIL on arm64 (emulated):** Repitch differs by at most -262 dB; joins in 79 or 80 of 542, 2 of them among 120 breaks (there -38 dB at most) |
| K4 stages by hand equal the renderer, K5 `/1` unchanged | PASS |

The flag does not settle everything: with other maths functions Repitch differs in 51 of 542 runs and the joins in 2.
Proposed repair, not applied: the flag for every user of r8brain, in `third_party/CMakeLists.txt`. On a Mac it could change the last bits of Repitch renders, and sometimes the joins of Revised after them.

**1. Is the repair to go in before the next Mac candidate, and with it a new renderer version, or may existing renders stay beside slightly different new ones?**

## 2. Slices to tempo

- The write outside a transaction is closed; it really could make a wrong link. B6 is met at every place you listed, with exact zeros.
- `/2` with gap is in recipe and renderer, off by two switches; `/1` is unchanged. `/2` with repeat is refused.
- B5 is as before: `/1` **FAIL**; `/2` natural PASS, stress **FAIL**. The supplementary gate, registered first and run once on fresh sounds: natural PASS 8 of 8, stress **FAIL** 6 of 8, both tails.
- On the stress sounds 36 of gap's 37 new onsets at x1.25 lie where the generator cuts a kick off. That describes the failure; it does not remove it.
- Two old test lines said "`/2` is not accepted". They now say it of `/3`, because `/2` exists.
- Not run: real breaks, macOS, sanitizers, the two older apps with `/2`. The editor's play position does not yet follow slices.

**2. In slices under about 12 ms the fade before a gap is steeper than the B6 number (1.2 times at 10 ms, 12 times at 1 ms). It is no turned region. Acceptable, or is a limit needed?**
**3. Does the stress failure hold gap back from a later experimental listening build?** (Review 11 said no; please confirm with these numbers.)

## 3. Filter and transient shaper

- Switching off asks first, is one way, and keeps everything in Undo and history. An unknown stage fails closed.
- Tiny results: 0 new ones in 54 chain renders and 672 runs. 18 hashes unchanged. **48 of 672 stays FAIL.**
- Time in pairs, rule first, one run: 432 medians, largest 1.096 of 1.5, PASS. 139 of 6,480 single ratios were above 1.5, cause unknown. **The 1.58 stays FAIL.**
- One old self-test check, "one click switches off", is now "one click and a yes", as you asked.
- Not run: ARM, Windows, sanitizers, a repeat with the older apps.

**4. `tg.transient/1`: the border is now a 32-bit float's smallest normal number, and a new tiny result becomes +0. Confirmed as part of `/1`?**
**5. The filter makes everything under 2^-100 zero, also from a tiny source. Does that stand beside "never source subnormals"?**
**6. Redo switches a stage off again without asking. Agreed?**
**7. For an unknown stage the lists stay silent with a reason but do not name the original. Enough?**

The proposal for controls and a peak display ([D71-D-CONTROLS](https://github.com/TwistedGenetics/SONIC-VAULT/blob/integration-work/d70-next/docs/research/editor/D71-D-CONTROLS.md)) goes to the owner; nothing visible is built.

## 4. Tests

| | Library suite | App self-tests |
|---|---|---|
| A | not run; 22 Akai and golden tests pass; no product code changed | none |
| B | 1,006: only the 4 intended failures, 4 skipped | saved state 652, 0 failed; the others not repeated |
| D | 978 passed, only the 4 intended failures, 4 skipped | editor, its corrections, integration, export, Save & Add, entry: 0 failed; the others not repeated |

B and D cannot be merged without work: 4 files conflict, `Render.cpp` among them. A joint candidate needs its own full run.

## 5. Next

After the rulings and the owner's test results: the flag repair, one joint candidate with B off and D hidden, its full checks and sanitizers on Linux. Then the owner is asked about a Mac build.
