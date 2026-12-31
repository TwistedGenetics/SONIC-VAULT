# AKAI-CHAIN-CRITERIA, version 1

30 December 2026, D-71, asked for by Independent Review 11, section 3: "including upstream Repitch composition, not just standalone synthetic fixtures".
**Committed before the first run.** It judges `tg.akai.revised/1` as it is. Nothing in `/1` is changed by it, and no FAIL of `/1` (A4, A6, L1, L3) is touched by a pass here.

## 1. Question
Repitch (stage 5a, r8brain) stands in front of the stretch. It changes the last digits of every frame, and D-70 showed that such a change moves the joins of `/1`. So: **do Repitch and the stretch together give one answer in every build made with the project's flags?**

## 2. What runs
`tests/dsp/akai/chain_runs.cpp`: the app's own renderer (`renderAudio`), pitch and Akai Revised in one recipe. The joins are read by running the two stages one after the other; K4 checks that this gives the renderer's own output.

Fixtures (`chain.py`; seeds 7303 to 7306, used by nothing before), 32-bit float sources:

| Family (as in AKAI-TIE-CRITERIA-1) | Runs |
|---|---|
| T: exact ties, a period repeated bit for bit | 240 |
| E: flat cases (decays, a constant, sound after silence) | 60 |
| B: made-up breaks, stereo. **Not real breaks** | 120 |
| L: the loop tones of D-69, with the two of L3 as measured and repeated | 122 |

Every run gets a pitch of −12, −7, −5, −3, −1, 1, 2, 3, 5, 7 or 12 semitones; half of them also −50 to 50 cents.

## 3. Builds (`build_chain.sh`)
| Group | Builds |
|---|---|
| **as the app** (`-ffp-contract=off` on every file) | the eight of D-70: x86-64 GCC −O0, −O2, −O3, −O3 native; Clang −O2, −O3 native; arm64 (QEMU) GCC −O2, Clang −O2 |
| **the app's link order** | as the app, but with `sv_engine/ClipLoader.cpp` linked in front, compiled as the project compiles it: **without** the flag. x86-64 GCC; arm64 GCC and Clang |
| other maths functions, reported | x86-64 GCC −O2, with glibc told not to use its FMA versions of sin, cos, exp and log |
| fused, reported | x86-64 GCC with FMA; arm64 GCC and Clang with their defaults |

*Why the link order:* r8brain is header code. Render.cpp and ClipLoader.cpp each hold a copy of the same functions, and the linker keeps **one**, usually the first. In the app's link line `sv_engine` comes first; in the tests' line `sv_render` does. That was found while the flags were read, before any run.

## 4. Criteria
| # | Criterion | Limit |
|---|---|---|
| **K1** | joins, builds as the app | equal in every run |
| **K2** | bytes after Repitch and of the output, builds as the app | equal in every run |
| **K3** | the app's link order | Repitch, joins and output equal in every run |
| **K4** | the two stages by hand | the renderer's own output, bit for bit, in every run and build |
| **K5** | `/1` unchanged | no source line of `sv_dsp` or `sv_render` changed; 39 of 39 golden hashes equal |

**Note on K5, added on 31 December 2026 (D-74). The row above is the text as committed before the first run and is not changed.**
In D-73 the literal K5 was **not met**: its hashes are equal (39 of 39), but source lines of `sv_render` did change. Independent Review 13, ruling 1, gave a **narrow exception, for these lines only**: the two functions
that name the renderer in a render key (`keyVersion`, `conversionKeyVersion`), their two uses, the constant `0.3.1` and the comments beside them (`4ada34c8`). No line that makes sound changed, and none in `sv_dsp`.
So the result reads "literal gate not met, exception given", never "PASS". A later change of `sv_dsp` or `sv_render` is judged by the row as it stands.

Reported: how many joins have a runner-up within 1e-12, and the size of every difference.

## 5. Limits known beforehand
arm64 under QEMU, with GNU's maths functions, is not a Mac. Apple's sin, cos and exp, Microsoft's, Apple's Clang and its linker are **not verified** by this.
