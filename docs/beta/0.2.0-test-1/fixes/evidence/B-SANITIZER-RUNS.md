# Sanitizer runs of the combined app (workstream B, 22 and 23 December 2026)

Linux, GCC 13.3, the app with its interface, each run on a scratch library of generated samples:
`tools/integration/gui_sanitizer_runs.sh`. No new suppression was added.

| Run | Tree | Result | Log |
|---|---|---|---|
| ThreadSanitizer 1 | `9a21d380` | 9 runs, no data race; **1 use after free** (selection, SV-ENG-003). Failed checks: 1 editor, 1 MIDI | `B-tsan-1-all-runs.txt`, `B-tsan-1-use-after-free.txt` |
| ThreadSanitizer 2 | `891f4935`, with a temporary trace | selection: 0 reports, the real button clicked. MIDI: 5 runs, 2 with failed checks. Editor: the check of 019 failed | `B-tsan-2-midi-trace.txt` |
| ThreadSanitizer 3 | `750bb397` plus B's corrections, with a temporary trace | 0 reports. MIDI 6 of 6. Editor: the check of 019 failed, which led to SV-ENG-008 | `B-tsan-3-play-trace.txt` |
| AddressSanitizer + UBSan 1 | `f6145a1d` | 10 runs, no memory error, no undefined behaviour; 1 leak at quit; 11 failed checks in the run with 3,000 added rows, whose files did not exist | `B-asan-1-all-runs.txt` |
| AddressSanitizer + UBSan 2 | `f6145a1d` | the same run with 3,000 real files: 55 checks, none failed, 0 reports; gallery 123 ok; 32 editor cases pass | `B-asan-2-real-files.txt` |
| **AddressSanitizer + UBSan 3, the final code candidate** | `d996a7e2` (`lead-next` `59022a02` merged) | **10 runs, all exit 0, no failed check, 0 reports**: editor 148 ok, integration 121, similarity 98, selection 68, selection with 3,000 real files 71, export 47, MIDI 7; gallery 123 ok; 32 editor cases pass (2,684 assertions) | `B-asan-3-final-candidate-d996a7e2.txt` |

- **The leak at quit** stays as it is (lead's decision): message boxes still open when the app quits are not freed by JUCE.
- **MIDI check:** a matter of speed, not of order in the app. Painting held the main thread for 180 to 870 ms in that build, so the test's step ran 2 to 7 ms
  before the editor's next reading. The step is now judged after one further reading; no wait was lengthened.
- **Smart folder editor:** closed twice before the message that deletes it ran, it would have been deleted twice (found by reading, never seen).
  Corrected in `Organisation.cpp`; a check closes it twice.
- **Not covered:** the app under ThreadSanitizer after `f6145a1d` and after the merges of 23 December; macOS.
