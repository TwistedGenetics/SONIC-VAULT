# Cost of the suggestion pass (D-51 item 1)

**Commit** `61a226a6` (integration-work/D-app), Linux GUI build (`svbuild.sh int-D gui`, RelWithDebInfo).
**Environment:** the shared cloud VM (Linux, 2 cores, SQLite 3.45.1), run through `svrun.sh` (exclusive use of both
cores), 15 December 2026, 03:38–03:41 UTC. **Method:** `svault bench-scan` (a first scan of a generated library, files in
the OS cache, 2 worker threads) without and with `--suggestions`; and `svault scan --full --suggestions` of the GUI
showcase library. Script: the stream's local `app_checks.sh` (not in the repository; its commands are below).

| Material | Scan without suggestions | Scan with suggestions | Suggestion pass alone |
|---|---|---|---|
| `gen-library --count 300 --seed 7`: 300 WAV files, 44.1 kHz 16-bit mono, 0.1 to 1 s | 3.06 s (98 files/s) | 16.17 s (19 files/s) | **14.07 s for 300 files, 47 ms per file** (2 threads) |
| GUI showcase: 12 files, 0.12 to 7.06 s (breaks, basses, hits) | — | — | **4.26 s for 12 files, 355 ms per file** (2 threads) |

Raw records: [scan-300-without-suggestions.json](scan-300-without-suggestions.json),
[scan-300-with-suggestions.json](scan-300-with-suggestions.json).

```
svault gen-library GEN --count 300 --seed 7
svault --db OFF/library.sqlite bench-scan GEN --threads 2 --out bench-off.json
svault --db ON/library.sqlite  bench-scan GEN --threads 2 --suggestions --out bench-on.json
svault --db SHOWCASE/library.sqlite scan --threads 2 --full --suggestions     # prints "suggestions: 12 files in 4.26 s"
```

**Reading.** On this VM the pass costs about 4.6 times Phase 1's whole scan of short files, and about a third of a
second per file for loops of a few seconds. Each file is decoded twice more (C1 `PcmReader` hashes the whole file, then
the first 60 s are read) and runs tempo, key, root note and the octave check. Not measured: the reference Mac (more and
faster cores), and libraries of long loops. This is a speed measurement only; it says nothing about accuracy.

## Before and after the cost item (D-51, lead's item of 04:08 UTC)

**What changed (no result changes, not a method revision):** in `sv_analysis`, FFT twiddles are kept per thread instead
of being computed again by every FFT (profile: `sincos` was about 28 % of the pass's instructions); the resampling
filter is designed once per rate pair and thread; the HPSS medians of key (and tempo/0.5.0+) slide a sorted window
instead of copying and selecting every window (26 % of the showcase's instructions); root-note's three analyses of the
same settled-run audio reuse one partial analysis when the input is equal bit for bit. Every change computes the same
values by the same expressions; non-finite input keeps the direct median path.

**Where the time went before** (callgrind, instructions, `svrun` "intD-profile", 04:28 UTC, the gui build of
`61a226a6`'s code, one worker): showcase: FFT 59.5 % (of which `sincos` about 30 %), HPSS medians 26.1 %, partial
analyses 23.2 %; 40 generated short files: FFT 88.0 %, `sincos` about 28 %, partial analyses 41.7 %.

**Measurement:** `svrun` "intD-cost", 15 December 2026, 05:16–05:18 UTC, the shared cloud VM (2 cores, exclusive in the
slot). *Before:* `svault` of the gui build of `61a226a6`'s code (the pass as merged into integration, kept as a copy).
*After:* `svault` of the gui build of `a91df539` (04:40 UTC; the script printed the later head `fd8531bb`, whose
commits after `a91df539` are documents only). Same method for both, twice each: register the library, scan without
suggestions, then `scan --threads 2 --suggestions` (the pass alone; it prints its own time). Script:
[measure_cost.sh](measure_cost.sh) with [gen_loops48k.py](gen_loops48k.py) and [dump_suggestions.py](dump_suggestions.py);
log: [cost-before-after.log](cost-before-after.log).

| Material | Before (2 runs) | After (2 runs) | Change | Stored suggestions before = after |
|---|---|---|---|---|
| `gen-library` 300 files, 0.1–1 s, 44.1 kHz | 15.25 s, 16.00 s | 10.65 s, 10.15 s | about −34 % (52 → 35 ms per file) | identical, 1,511 rows, both runs |
| GUI showcase, 12 files, 0.12–7.06 s, 44.1 kHz | 4.87 s, 4.76 s | 2.40 s, 2.59 s | about −48 % (401 → 208 ms per file) | identical, 65 rows, both runs |
| 20 generated loops, 4–8 s, 48 kHz | 11.45 s, 11.13 s | 5.73 s, 5.81 s | about −49 % (565 → 289 ms per file) | identical, 118 rows, both runs |

"Identical" compares every stored suggestion and suggestion stage, all columns except timestamps (value, source,
confidence, producer, evidence JSON; stage, version, state, detail). The tests check the same in CI:
`test_cost_identity.cpp` (each faster routine against a verbatim copy of the direct code, bit for bit) and the two
"stores exactly what the reference computation stores" cases of `test_app_suggestions.cpp` (fixtures and showcase).

**Not done, proposed instead (each would change stored output):**
- *Compute-time gating by content type* (no root note for loops, no tempo or key for one-shots): root note is about
  half of a loop's cost. The stored stages and evidence would change, and a type changed later would have no
  suggestion until the next measurement. For the owner or the lead to decide.
- *A real-input FFT* (two real FFTs in one complex FFT, or a split-radix FFT): faster, but the arithmetic, and so the
  last bits of raw scores, would change: a new method version with fresh validation, not an optimisation.
