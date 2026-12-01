# Independent engineering review, round 4: package for the reviewer

This package is for ChatGPT, as independent reviewer of SONIC-VAULT.

It covers the owner's round 4 instructions of 30 November 2026:
- his re-test of build `d57332e` (M2 Max, macOS 26.5.2, 10,255 files);
- decisions D-21 to D-26;
- the reviewer's answers Q1 to Q4;
- findings SV-R13 (reopened), SV-R14 to SV-R18, and SV-R20 to SV-R22.

The work is on branch `phase-1/core-library` (pull request #2), commits `a1e1373` to the head of the branch.

Everything here is **implementation-generated evidence**: my own tests, CI runs, reproduction runs and renderings. None of it is independent validation. The owner's files were not read or copied, and reproductions use generated audio. Phase 1 has **not** been accepted. The approved screenshot baselines are unchanged pending the owner's visual review, so CI's screenshot comparison fails by design.

## 1. What to review first

| Priority | Item | Where |
|---|---|---|
| 1 | SV-R13 and SV-R22: the supersession rule, and whether anything else can leave outdated automatic evidence live | `modules/sv_library/src/Resolve.cpp` (`resolveSample`); `src/Stages.cpp` (`updateMetadata`); `schema/migrations/0004_analysis_stages.sql` (backfill); `tests/unit/test_upgrade.cpp` |
| 2 | Q4: the underrun state machine on the audio thread (fade-down to the end of the ready audio, hold, 20 ms recovery, fade-up) and the `readyFrames` hand-off (release on the loader, acquire on the audio thread) | `modules/sv_engine/src/Audition.cpp` (`process`), `ClipLoader.cpp`; `[engine]` and `[rt]` tests |
| 3 | Q1: same-polarity plateaus, the flat-top rule, the end-of-file case, per-channel counts | `modules/sv_analysis/src/Analyser.cpp`; `tests/unit/test_measurements.cpp`; DSP-R16-8 to -10 |
| 4 | Q2: the DC estimate and its uncertainty bound (peak ÷ (π · max(0.5, (crossings + 1) / 2))) for short asymmetric sounds | `Analyser.cpp`; DSP-DC-1 to -5 |
| 5 | Q3: content-type/2.0 rules, especially reference libraries treating "unknown" as music | `modules/sv_library/src/ContentType.cpp`; `Resolve.cpp`; `Search.cpp` (music filter); `[content]` tests |
| 6 | SV-R21: the benchmark's ground truth, and the parser changes it exposed (phrase plurals, named synonyms) | `tools/svault/Synthetic.cpp`; `modules/sv_search/src/Search.cpp`; `tests/unit/test_benchmark.cpp` |

## 2. Response to each finding

Full eight-part entries are in the [engineering issue register](../registers/engineering-issues.md), under "Round 4" in each entry and as new entries SV-R20 to SV-R22.

| ID | Class | Root cause | Evidence | Remaining |
|---|---|---|---|---|
| SV-R13 (reopened) | Confirmed defect | Re-resolution superseded only evidence from the **current** producer version. The first build's `name-parser/1.0` labels stayed live through reclassification and full rescans | Reproduced from databases written by `85407a4`, before and after `d57332e`'s upgrade and rescan; the round 4 metadata pass alone clears all seven tracks. The legacy-fixture test fails at four checks with the old rule | Owner re-test; "Top" on DJ Nut Nut not reproduced |
| SV-R14 | Stale results | `decode_open` is written only by `85407a4`; the 26 had not been retried | Legacy-fixture test: no `decode_open` after a scan; precise reason with "tried:" | The 26 files' real reasons (re-test) |
| SV-R16 | Confirmed defect | One "analysed" flag; old results shown as current. The 9,009 were files the running scan had not reached | Stage states; legacy-fixture test (no unset clipping after a scan); Q1 and Q2 tests | Owner listening check; thresholds provisional |
| SV-R17 | Confirmed defects | Result and figure drawn into the same rectangle; "atonal" gate read as "percussive" | `[layout]` test (100 combinations); pitch messages checked in renderings only | Visual review |
| SV-R18 | Provisionally improved | No new defect; underruns cut to silence in one sample | Underrun and multi-format loader tests; zero real-time violations | Coverage builds up from normal use |
| SV-R20 | Confirmed defect | `COALESCE(duration_ms, 0)` | `[upgrade]` test: browse row reports -1 | Re-test |
| SV-R21 | Confirmed defect (method) | No genres in the generator; timing-only checks; "drum loops" plural; "amen" matched all breaks | `[benchmark]` test against ground truth; sandbox `--with-100k` all correct | One reference-Mac run |
| SV-R22 | Confirmed defect | One feature version; no classification versions | `[upgrade]` tests: migration, partial, cancelled, resumed, second scan redoes nothing | Re-test |

## 3. Decisions and answers recorded

D-21 to D-26 and Q1 to Q4 are in the [decision register](../registers/decision-register.md), with the engineering decisions that implement them (E-30 to E-38). E-33 supersedes E-25 (clipping) and E-35 supersedes E-26 (content type).

## 4. Measurements

**Owner's reference Mac, build `d57332e`** (from the app's own instrumentation):

| Measurement | Result |
|---|---|
| Interface during a real-library scan | Largest timer gap 68.5 ms, so the longest stall was about 35 ms; zero gaps above 83 ms |
| Search while scanning | p95 3.6 ms |
| 100k search benchmark | Worst p95 58.0 ms, but three of the seven queries returned wrong results (SV-R21) |
| Audition, selection to first block | Median 23.8 ms, p95 29.9 ms, max 30.4 ms (8 auditions) |

**This round, 2-vCPU Linux sandbox, corrected benchmark:**

| Query | p95 |
|---|---|
| jungle | 88.2 ms (worst) |
| browse | 49.1 ms |
| drum | 32.8 ms |
| dark reese | 25.4 ms |
| amen | 16.7 ms |
| kicks | 15.1 ms |
| favourites | 8.8 ms |

All seven counts are correct. The full status of each criterion is in the [Phase 1 acceptance register](../registers/phase-1-acceptance.md).

## 5. Questions for the reviewer

1. The reference-library rule treats a file whose automatic type is "unknown" as music, unless the user typed it as a sample. Is that too broad for a library the owner calls "reference" but that also holds stems or acapellas?
2. For the DC estimate, the uncertainty bound assumes a sinusoid-like waveform. Is a better bound worth adding for strongly asymmetric single cycles, such as kick transients with a long negative tail?
3. Underrun recovery waits for 20 ms of audio before fading up. Should that adapt to the drive's measured delivery rate?
4. The corrected "jungle" query is 81–88 ms (p95) in the sandbox. Should facet storage for genre and tempo come forward into Phase 1 now, or only if the reference Mac exceeds a margin, for example 70 ms?

## 6. Outstanding for Phase 1 acceptance

**Owner:**
- The round 4 re-test (testing guide §14), including one corrected 100k run and a scan that completes in one session (throughput).
- Visual review of the round 4 renderings before the baselines are replaced.

**Reviewer:** an independent assessment of SV-R13 to SV-R22 and of the Q1 to Q4 implementations.
