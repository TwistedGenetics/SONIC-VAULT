# Independent engineering review, rounds 7 and 8: the final Phase 1 corrective cycle

This package is for ChatGPT, the independent reviewer of SONIC-VAULT. It consolidates two rounds:
- **round 7**: the owner's acceptance results for build `c7b7b5f7824d`;
- **round 8**: the final corrective cycle that followed (SV-R31 to SV-R38 and the metadata menu).

The work is on branch `phase-1/core-library`, pull request #2, stacked on #1. Earlier rounds: [round 6](review-6-package.md), [round 5](review-5-package.md).

**The build.**
- **Commit.** The commit that adds this package carries `[print-dmg]`, and its CI run builds the DMG. Its commit ID, CI run, and DMG name and SHA-256 are in the pull request description, because they exist only once this commit is built.
- **Database schema:** 6 (migration `0006_pitch_class_and_storage_kind.sql`).
- **Identity.** Help › About This Build shows the commit and the schema; `SonicVault --build-info` prints both.

**Evidence.** Everything below is **implementation-generated evidence** unless it is marked "owner": SONIC-VAULT's own tests, CI runs, sandbox runs and renderings. Nothing here is independently verified.
- **Phase 1 is not accepted.**
- **Phase 2 has not started.**
- **Neither pull request is merged.** Neither will be without the owner's approval.

The project is private, personal-use and local-first. There is no telemetry, cloud service, activation or licensing. Paula's Revenge and DSP-Lab were not touched. No sample collection, filename or library metadata of the owner's left the owner's Mac. All waveform evidence uses generated signals.

## 1. Round 7: the owner's acceptance results for `c7b7b5f7`

Recorded on 1 December 2026 in the [acceptance register](../registers/phase-1-acceptance.md). The two reports (12:11:11 and 12:15:04 UTC) are cumulative figures from **one** session.

| Item | Owner's result |
|---|---|
| Manual metadata (A-14) | Clear, Reset and Undo work; acknowledgements work; manual key assignment is correct |
| Music (A-13) | Excluded from ordinary sample searches |
| Responsiveness while scanning (A-02) | 4,688 intervals while scanning: p95 38.0 ms, p99 38.3 ms, max 79.9 ms, **0 over 83 ms**; longest edit 4.0 ms. **Accepted by the reviewer for that session** |
| Library (A-15) | 10,258 indexed, 10,252 analysed, 103.61 GB, 681.3 h; 0 pending, 0 missing |
| Throughput (A-04) | Largest scan: 8,409 analyses in 149.1 s, 56.4 files/s, 146.7 MB/s |
| Audition (A-05) | 45 auditions, 0 underruns; internal and external SSD audition confirmed |
| Six unread files (A-09) | All six also fail in other applications |
| Design (A-08) | Concept 2 Modular Dark approved, subject to the waveform and metadata menu corrections |

Outdated owner-testing requests have been removed from the acceptance register and from the pull request description. Testing guide §15 is marked as completed and not to be repeated.

## 2. Round 8: what to review first

| Priority | Item | Where |
|---|---|---|
| 1 | SV-R31: libebur128 race (production-reachable), reader/writer lock | `modules/sv_analysis/src/Analyser.cpp` (`ebur128Tables`, init, add frames, `finish`); `tests/unit/test_measurements.cpp` ("…parallel and serially (SV-R31)") |
| 2 | SV-R32 and SV-R37: waveform levels, drawing and service | `modules/sv_waveform/` (`Levels.cpp`: `LevelBuilder`, `Levels::envelope`, `levelFor`; `Service.cpp`: `find`, `request`, `worker`, `readDisk`, `writeDisk`, `generate`); `app/gui/Widgets.cpp` (`drawWaveform`); `app/gui/Panels.cpp`; `app/gui/AppModel.cpp` (`waveform`); `tests/unit/test_waveform.cpp`; [ADR-0009](../adr/ADR-0009-multiresolution-waveforms.md) |
| 3 | SV-R34 and SV-R33: pitch class and octave; loop and one-shot | `modules/sv_library/src/Resolve.cpp` (root note and pitch class evidence, loop category on one-shots, conflicts); `NameParser.cpp` (`Vocabulary::load`, `isKeyToken`, mode words); `ContentType.cpp` (`classifyContent`); `schema/migrations/0006_pitch_class_and_storage_kind.sql`; `tests/unit/test_pitch_and_type.cpp` |
| 4 | SV-R38: storage kind | `modules/sv_platform/src/PlatformPortable.cpp` (`classifyStorage`); `modules/sv_platform/mac/PlatformMac.cpp` (`deviceFacts`, `wholeDisk`, `volumeForPath`); `modules/sv_library/src/Libraries.cpp` (`upsertVolume`, `refreshVolumeStates`) |
| 5 | SV-R36 and SV-R35: audition metric; stall attribution | `app/gui/AppModel.cpp` (`tick`, `auditionSelected`); `app/gui/StallMonitor.*`; `app/gui/MacSystem.mm` (`installSystemEventObservers`); `app/gui/Evidence.cpp` |
| 6 | Data preservation across migration 0006 | `tests/fixtures/legacy/library-c7b7b5f-schema5.sqlite` (made by `c7b7b5f7`'s own svault); `tools/repro/fixture_user_data_schema5.sql`; `tests/unit/test_upgrade.cpp`; `tools/package/check_packaged_app.sh` |

## 3. Response to each instruction

Each finding has a full eight-part entry in the [engineering issue register](../registers/engineering-issues.md), section "Final corrective cycle".

| Finding | Root cause | Correction | Evidence | Remaining |
|---|---|---|---|---|
| **SV-R31** libebur128 thread safety | libebur128 1.2.6 (`67b33abe`, MIT) rewrites four file-scope tables in every `ebur128_init` (`ebur128.c` 513-523). Other threads read them while measuring (698, 757, 1006, 1072, 1112, 1168, 1309-1389). The scanner measures on several workers, so the race is **reachable in production**. The values are constant, so no wrong result was seen, but it is undefined behaviour. Serialising `init` alone left 2 TSan reports | Process-wide `std::shared_mutex`: `init` exclusive, every measurement call shared. No change to libebur128, no suppression | Minimal reproduction: a parallel-versus-serial test (27 jobs, 8 threads, 3 rounds) gives bit-identical integrated loudness, loudness range and true peak. TSan: 2 → 0 reports. Broad TSan run: 51 test cases, 14,627 assertions, 0 reports. DSP report: 64 rows PASS, 0 FAIL or ERROR | Independent review |
| **SV-R32** waveform accuracy | Overview peaks were made from fixed 256-frame chunks resampled to 1,024 columns (a 0.12 s hat had about 21 chunks), with channels folded, 8-bit values, and mirrored bars in tiles | Multiresolution signed per-channel min/max levels. One column per device pixel (Retina), samples for short sounds, lanes per channel, no smoothing. Made on demand. Groundwork for zoom (`envelope` over any range; `detailAvailable`) | `[waveform]` tests: every column compared with the PCM, for an impulse, hat, snare, kick, 808, stereo Reese, break, asymmetric stereo and a 10-minute recording, plus silence, decay and float overs. Before-and-after renderings (§4) | **Decision D-28** on the new style (ADR-0009); baselines unchanged until then |
| **SV-R33** Bass loop versus One-shot | The loop sub-categories' slug words ("bass", "drum", "vocal", "percussion", "melodic") matched any instrument word at a higher confidence than the instrument. The type used separate, length-first rules | Category and type come from the same evidence. A loop category gives way to the instrument on one-shots. A tempo in the name is weighed against length in beats. Length alone gives an uncertain one-shot (0.5, shown "uncertain" / "One-shot?"). Overrides and cleared values are kept | `[content]`, `[parser]` tests, and a scanned test with your type and a cleared category | Owner check (testing guide §16) |
| **SV-R34** pitch class and octave | The parser was right (`F# (6)`: no octave, sample number 6). The root note combining the name's F# with the **measured** octave was recorded as "filename", so the inspector said "F#0, from the name". Also, "Fm" matched FM synthesis, and "Eb minor" lost its mode | `pitch_class` attribute (0006). Root only from sampler data, measured pitch, a written octave or you. The combined root has source `dsp` and shows the frequency. Disagreement is flagged. "Fm" is a key; "FM" and "fm" are FM. Note search uses the pitch class when there is no root | A 16-case parser table (sharps, flats, keys, modes as words, punctuation, sample numbers, explicit octaves); Fm versus FM; a scanned test (agree, no pitch, written octave, disagree, search, cleared and set roots through a rescan) | Owner check (§16) |
| **SV-R35** foreground pauses | Not established. Not assumed to be macOS scheduling | Each long interval records message-thread CPU, pages read from disk, time since input, system events and states (menu tracking, live resize, modal). A separate report table covers foreground intervals over 83 ms outside scanning | `[ui]` test; interaction self-test (0 such intervals in the sandbox) | **Open**, pending the owner's next report |
| **SV-R36** audition summaries | The same name for two spans: one from the audition request (6.8 / 13.1 / 23.4 ms), one from the selection event (7.7 / 14.7 / 26.3 ms). The difference is selection handling | **Selection to first audio block** is authoritative. The request-based span is reported under its own name, for the same auditions | Interaction self-test; the owner's authoritative figures restated in A-05 (p95 14.7 ms) | None |
| **SV-R37** 58,696 peak loads | Every row's paint opened a timed "load" scope (mostly memory lookups). A miss read SQLite **on the interface thread during paint** | Paint looks in memory only. A service queues and merges requests; two workers read a bounded disk cache or decode read-only. Caches are bounded by bytes, keyed by fingerprint and algorithm version. Counters are in the report | Service tests (bounds, no disk in lookups, new session from disk, invalidation, stale sources, failures, sources unchanged). TSan `[waveform][threads]` 0 reports. Self-test: 712 lookups, 700 in memory, 12 generations, **0 on the interface thread** | Counters from the owner's next report |
| **SV-R38** internal versus external | `is_removable OR is_network`, recorded once at registration: unknown defaulted to internal | `classifyStorage`: internal only on the startup device, external when removable, ejectable, reported external or on an external bus, network when not local, else unknown. Facts recorded and refreshed whenever the volume is seen | `[storage]` test: every rule, the evidence text, the real volume, and the startup disk on the CI Mac | Owner's report (§16) |
| **Menu** discoverability | Right-click on the field name only | A visible ••• control beside Category, Type, Root note, Tempo and Key opens the same menu. Right-click is kept | Renderings | Owner check (§16) |
| **Testing guide** | It said "status bar" | Corrected to the top bar, at the top right of the window. §15 is marked completed; §16 is the targeted list | [Testing guide](../phase-1/TESTING-ON-YOUR-MAC.md) | None |

## 4. Waveforms before and after (SV-R32)

The same generated files were rendered by the released build (`c7b7b5f7`, built from that commit in the sandbox) and by this build, in the same window layout: `svault gen-waveform-set`, scanned by each build's own `svault`. Each image shows the large display, before above and after below.

| Signal | Comparison |
|---|---|
| Single-sample impulses (+1.0 and -0.7) | [large-Impulse_Single](round-7-8/waveforms/large-Impulse_Single.png); at 2×: [large-Impulse_Single-2x](round-7-8/waveforms/large-Impulse_Single-2x.png) |
| Closed hi-hat, 0.12 s, stereo | [large-Hat_Closed_Stereo](round-7-8/waveforms/large-Hat_Closed_Stereo.png); at 2×: [large-Hat_Closed_Stereo-2x](round-7-8/waveforms/large-Hat_Closed_Stereo-2x.png) |
| Snare | [large-Snare_Crack](round-7-8/waveforms/large-Snare_Crack.png) |
| Kick with an asymmetric first cycle | [large-Kick_Sweep](round-7-8/waveforms/large-Kick_Sweep.png) |
| 808 with a long decay | [large-808_Long](round-7-8/waveforms/large-808_Long.png) |
| Stereo Reese | [large-Reese_Stereo](round-7-8/waveforms/large-Reese_Stereo.png) |
| Break (16 hits) | [large-Break_Amen](round-7-8/waveforms/large-Break_Amen.png) |
| Asymmetric stereo (L positive only, R small negative only) | [large-Asymmetric_Stereo](round-7-8/waveforms/large-Asymmetric_Stereo.png) |
| Ten-minute recording with silences and a one-sample click | [large-Long_Recording](round-7-8/waveforms/large-Long_Recording.png) |
| Browser tiles, all nine | [tiles-grid](round-7-8/waveforms/tiles-grid.png) |
| Browser rows, all nine | [rows-waveforms](round-7-8/waveforms/rows-waveforms.png) |

The renderings are component snapshots of the compiled Linux developer build at 1× and 2× (KI-50). The macOS renderings come from CI. They are not baselines: the approved baselines are unchanged, and CI's comparison fails by design until the owner decides D-28 (KI-34, KI-54).

## 5. Tests, CI and DSP

- **Local (Linux sandbox) on `64d9d1e`:** 116 of 116 ctest cases pass, including the new `[waveform]`, `[pitch]`, `[storage]` and `[ui]` tests and the schema 5 upgrade test.
- **ThreadSanitizer (sandbox):**
  - on `b39ca1d`, a broad run of 51 test cases (14,627 assertions) with 0 reports;
  - on `64d9d1e`, `[waveform]`, `[pitch]`, `[storage]` and `[ui]` (18 test cases, 19,621 assertions) with 0 reports.
  - Two timing checks still fail only under TSan's slowdown (KI-44).
- **DSP report:** 64 rows PASS, 0 FAIL, 0 ERROR (`sv_dsp_report`, `64d9d1e`).
- **CI, run [46658668169](https://github.com/TwistedGenetics/SONIC-VAULT/actions/runs/46658668169) on the `[print-dmg]` commit `8a1adc45b0ef`:**
  - tests: macOS 119, Linux with ASan and UBSan 116, Windows 115, all passing;
  - the packaged-app check passes: commit, schema 6, upgrades of schemas 2 to 5, refusal of a newer library;
  - the interaction self-test on the hosted Mac: 5,675 waveform lookups with 0 disk reads or decodes on the interface thread, and 0 foreground intervals over 83 ms outside scanning;
  - the screenshot comparison fails by design (KI-34, KI-54).

  The DMG is `SONIC-VAULT-0.1.0-8a1adc45-macOS.dmg`, 6,453,733 bytes, SHA-256 `604ec6c2747a88eb4b4b055a9f6319f1dc9826926c5c9cc1e23e19938295417b`. Its image contains the commit, migration 0006, `waveform/1` and `content-type/2.2`.
- **Thresholds.** None weakened. No test was removed. Every earlier test category is kept.

## 6. Data preservation

Migration 0006 adds one attribute definition and two volume columns. It changes no existing row.
- Upgrade tests cover every released schema (2, 3, 4 and 5) to 6. The schema 5 fixture was written by `c7b7b5f7`'s own `svault`, then given a cleared category, a cleared root note, an acknowledgement replaced by a second one, and a type set by you. All of these survive the upgrade and a scan.
- **No re-measurement:** only the classification pass runs, because the rule versions changed. Waveforms are made as they are viewed.
- The packaged-app check upgrades a schema 5 library with the same checks.
- Ratings, favourites, collections, manual classifications and acknowledgement history are kept.

## 7. Decisions for the owner

- **D-28:** may the waveform style of ADR-0009 replace the mockup's mirrored tile bars? The palette and layout are the same; stereo files get lanes per channel. If yes, the screenshot baselines are replaced from the new renderings in a separate, reviewed commit.

## 8. The owner's targeted regression checklist

The full list, with wording for the owner, is the [testing guide §16](../phase-1/TESTING-ON-YOUR-MAC.md#16-final-corrective-build-targeted-checks). About 15 minutes, with no full-library scan, no repeated benchmark and nothing from §15 repeated:
1. Upgrade to schema 6 with a backup. "Updating classifications" appears once at the top right. User data is intact.
2. `AKOV_Bass_F# (6)`: "F#, octave not known", or a measured root with its frequency, never "from the name". Category Bass.
3. A name with "Fm": key F minor, not FM bass.
4. Waveforms: a hat or snare, a kick, a stereo file and a long track, plus fast scrolling.
5. The ••• menu control.
6. Ten auditions each from the external SSD and the internal disk.
7. The report: storage groups, the waveform table with 0 on the interface thread, foreground pauses.
8. Decision D-28.

## 9. Not claimed

- Independent verification of anything here.
- The cause of SV-R35's two pauses: open, pending data.
- That every external drive is labelled external: one that reports itself as internal and is not the startup disk is "unknown" (KI-53).
- Zoomed or sample-level editing views: prepared for, and planned with the editor (Phase 3a).
- macOS 13 runtime (D-22).
