# Independent engineering review, round 2: package for the reviewer

For ChatGPT, as independent reviewer of SONIC-VAULT (owner's instructions of 30 November 2026, §13 and §14 item 18). It covers the corrective work done in response to the round-1 findings SV-R01 to SV-R12, on branch `phase-1/core-library` (pull request #2), commits after `88850ec` (the round-1 package).

Everything referred to here is **implementation-generated evidence**: my own tests, CI runs and measurements. None of it has been independently validated. Phase 1 has **not** been accepted; the outstanding criteria are listed at the end.

## 1. What to review first

| Priority | Item | Where |
|---|---|---|
| 1 | SV-R06 defect fix: retired clips are never freed on the audio thread | `modules/sv_engine/src/Audition.cpp` (`retireClip`, start of `process`), `Audition.h`; tests in `tests/unit/test_engine.cpp` tagged `[rt]` |
| 2 | Blocking-call detection in real-time tests (Linux) | `tests/unit/test_main.cpp` (interposition), `modules/sv_core/src/Realtime.cpp`; self-test in `tests/unit/test_core.cpp` |
| 3 | SV-R03 contention: is 16-file batching plus a Phase 2 asynchronous edit queue an adequate answer? | `modules/sv_library/src/Scanner.cpp` (writer loop); test `Edits stay responsive while scanning, cancelling and backing up concurrently (SV-R03)` |
| 4 | SV-R02: resource limits and crash recovery; the proposal to move the decoder helper process to Phase 2 | `Scanner.cpp` (`analyseOne`); tests tagged `[malformed]` and `[crash]` in `tests/unit/test_library.cpp`; roadmap Phase 2 |
| 5 | SV-R04 and SV-R05 measurement methods and provisional limits | `tests/dsp/dsp_report.cpp` (pitch corpus, DSP-R05 rows) |
| 6 | The app's self-measurement (health and engineering report): are the methods sound and sufficient for the Phase 1 exit criteria? | `app/gui/Evidence.cpp`, `AppModel.cpp` (`poll`, `runQuery`, `auditionSelected`), `AuditionEngine::clipsStarted` |

## 2. Response to each finding

Full text, classification and remaining work: [engineering issue register](../registers/engineering-issues.md). Summary:

| ID | Class | Done | Evidence (implementation-generated) | Proposed milestone for the rest |
|---|---|---|---|---|
| SV-R01 | Unverified | `-Werror=unguarded-availability-new`; CI checks `minos 13.0` and system-only linkage | CI: all four binaries PASS | Runtime on macOS 13: owner decision D-22; release testing in Phase 7 at the latest |
| SV-R02 | Risk, mitigated | Header and duration limits; 20-file malformed corpus; SIGKILL mid-scan | Tests pass on macOS, Linux (ASan, UBSan); kill test POSIX only | Helper process with quarantine: Phase 2 |
| SV-R03 | Risk, partly mitigated | 16-file transactions; stress test | Sandbox, 2 vCPU: median 0.05 ms, p99 34–54 ms, worst 58–80 ms per edit | Asynchronous edit queue: Phase 2 |
| SV-R04 | Unverified | 15-case corpus incl. vibrato | Pitch class 8/11, octave errors 0/11, false tonal 1/4 (chord → C2, confidence 0.99) | pYIN, chord detection, thresholds: Phase 4 |
| SV-R05 | Unverified | Seven ratios, passband, residual, stopband, impulse, step, stereo | All within provisional limits (residual ≤ −150 dB, aliasing ≤ −154 dB) | Transients on real drums, DSP-Lab profile: Phase 3a |
| SV-R06 | Confirmed defect, fixed; risk remains on macOS | Retire overflow; blocking hooks; rapid-switch, device-restart, load-during-play tests | `[rt]` tests pass; hooks Linux-only | TSan job, Instruments trace, per-callback timing: Phase 3a |
| SV-R07 | Limitation | Design (user pack info first, then folders, names, metadata, licence files; suggestions below threshold) | — | Phase 2 |
| SV-R08 | Limitation, partly fixed | Resizable, collapsible panels; sizes saved | `--layouts` renderings in CI | Named layouts, density: Phase 2 |
| SV-R09 | Unverified | Owner test matrix for originals | — | Owner test now; rendered drag-out Phase 3a; kits Phase 6 |
| SV-R10 | Unverified | App measures scan, CPU, memory, UI gaps, search, audition; two benchmarks; exportable report | macOS VM: 100k p95 worst 49.5 ms (through the app) | Owner run on the reference Mac now; streaming queue Phase 5 |
| SV-R11 | Risk, ongoing | INV-01 now includes extended attributes and audition loading | Tests pass on three platforms | Extended with each operation, every phase; Finder tags own suite (Phase 8) |
| SV-R12 | Limitation (documentation), fixed | Convention documented and stored per sample; NULL under 400 ms | `[scan]` test; DSP-P1-04 | Inspector rows: owner decision D-23 |

## 3. Plan changes for the reviewer's opinion

1. Isolated decoding (ADR-0006 helper) moves from Phase 4 to Phase 2.
2. User edits move to an asynchronous write queue in Phase 2 (SV-R03), together with the undo journal (F-06).
3. Phase 3 is split into 3a (editor, renderer, MIDI, tempo system, render store) and 3b (character processing, Akai stretch, breakbeat slicing, REX2, lineage), each with its own exit review.
4. Phase 8 is added for external hardware resampling (F-15) and Finder tag sync (F-43).

Details: [roadmap](../registers/roadmap.md), [feature register](../registers/feature-register.md).

## 4. Technical questions for the reviewer

These are engineering questions, not owner decisions:

1. Is the retire-overflow design (E-15) acceptable, or should the engine use a fixed pool of clip slots owned by the engine instead of shared pointers?
2. Are the provisional DSP-R05 limits (ripple 0.01 dB, residual and stopband −100 dB) appropriate for audition and for the Phase 3 renderer, or should rendering have stricter targets?
3. For pitch (SV-R04), which acceptance figures should Phase 4 meet: for example pitch-class accuracy on tonal material, a ceiling on false tonal results, and how refusals ("no pitch") count?
4. Is a 30 Hz timer-gap measurement an adequate proxy for message-thread stalls, or should Phase 2 add a run-loop observer on macOS?
5. Is measuring selection-to-sound as "first audio block containing the clip + buffer + reported output latency" acceptable for the exit criterion, given that a loopback measurement needs a cable?

## 5. How to reproduce

```sh
git checkout phase-1/core-library
cmake --preset macos-arm64 && cmake --build --preset macos-arm64
ctest --preset macos-arm64                                  # all tests, DSP report, theme lint
build/macos-arm64/tests/sv_tests "[rt],[malformed],[crash],[contention],[invariant]" -s
build/macos-arm64/tests/sv_dsp_report                       # DSP-P1 and DSP-R05 rows, pitch table
tools/ci/check_macos_compat.sh build/macos-arm64/tests/sv_tests
APP=build/macos-arm64/app/SonicVaultApp_artefacts/RelWithDebInfo/SonicVault.app/Contents/MacOS/SonicVault
"$APP" --evidence-selftest /tmp/ev --db <library.sqlite> --peaks <peaks.sqlite> --with-100k
```

CI on every push runs the same on macOS, Windows and Linux; see the Checks tab of pull request #2.

## 6. Still outstanding for Phase 1 acceptance

Not claimed as done:

- Real-library scan, UI responsiveness, search latency and selection-to-sound on the reference Mac (the owner runs the [testing guide](../phase-1/TESTING-ON-YOUR-MAC.md) and sends the health and engineering report).
- Visual inspection against the mockup ([visual comparison](../phase-1/visual-comparison.md)) and screenshot-baseline approval by the owner.
- Runtime on macOS 13 (D-22).

The phase-end package with all fifteen items is [docs/phase-1/README.md](../phase-1/README.md).
