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
