# A. Engineering decisions, for ChatGPT's independent review

22 December 2026. 13 items from the 76 questions are about DSP, measurement, algorithms, architecture or technical acceptance.
They go to the reviewer with the lead's recommendation; the owner is not asked to decide them. Evidence for each is in, or
will be added to, `docs/parallel/review-04/`. Every result cited is implementation-reported unless marked accepted.

| Q | Question | Lead's recommendation | Evidence |
|---|---|---|---|
| Q2 | Accept ADR-0028 (export renders in the render cache), 0030 (two-stage rate conversion), 0031 (slice markers, migration 13), 0032 (undo records v2)? Also 0033 (audio-hash successions, migration 14). | Accept all five; each is implemented with tests passing on every platform. | `docs/adr/`, run 26 |
| Q3 | Independent acceptance of the SQLite 3.55.0 pin (ADR-0029; the earlier pin has SQLite's WAL-reset bug, KI-73). | Accept; no test reproduces KI-73 itself, the guard test passes on three platforms, the downgrade check passed on Linux only. | `docs/parallel/SQLITE-3.55.0-ACCEPTANCE.md` |
| Q23 | The editor's acceptance criteria (D-16 adopted DSP-Lab's provisional standards "with independent validation"). | Review as proposed; note the two criteria changed after measurement (vintage Ve, Vg) and tg.channels/1 (Ca). | review-04, stream 2 |
| Q24 | True peak: is a 4x oversampled meter enough? | Yes, 4x. | DSP-SPECIFICATIONS |
| Q25 | Dither default for exports. | TPDF whenever the word length is reduced. | DSP-SPECIFICATIONS |
| Q36 | DC removal: the region's mean now, a high-pass later, or both? | Both; currently refused by default. | REFUSED-STAGES.md |
| Q40 | Which key method the app suggests from: 0.3.0 (214 right, 243 wrong, 75 refused on fresh11) or 0.6.0 (134 right, 0 wrong, 398 refused). Synthetic data. | 0.6.0 if the reviewer accepts its coverage cost; a wrong key is worse than none. | key/0.6.0 reviewer package |
| Q48 | Root note when the fundamental is much weaker than its octave. | Undetermined, both octaves shown. | Stream D records |
| Q49 | Key for full loops with drums. | None until a validated method exists. | Stream D records |
| Q53 | Which budget set applies to similarity search (D-47 provisional): the reviewer's end-to-end targets or the stricter draft figures; at one million sounds memory misses both (1,120 to 1,453 MiB). | The reviewer's targets as acceptance, the draft as goals; the memory budget is confirmed with the owner once options are measured. | RESULTS.md §8 |
| Q56 | May the similarity cache keep fingerprints of every sound (derived data, in the cache folder, about 3 KB each)? | Yes. | Stream E records |
| Q61 | Pack-QA content limits (true peak, DC offset, leading silence, loudness spread, clipping): which values. | F's proposed starting values (true peak ≤ −1.0 dBTP and the rest in F's file); today none is set, so these checks only report. | `docs/parallel/owner-questions/F.md` |
| Q13 (part) | The maximum number of slice markers per sample: 4,096, 16,384 or none. | 4,096. The naming part of Q13 is with the owner. | `review-04/stream-2.md`, Q13. Correction (22 December): the limit is enforced in code only (`sv_virtual` `Slices.h:87`, `Slices.cpp:110` and `:306`), not in ADR-0031 or migration 13, and nothing was measured at the limit |

New engineering items raised since the package, also for the reviewer (not among the 76): the S-5 fit defect H1 and which
instrument T2 should use; the definition of `tg.eval.stereo/1` and how T9 treats pitch shifts; near-duplicate/0.2 and the
near-duplicate validation specification; the tg.channels/1 (Ca) wording; the ClipLoader investigation.
