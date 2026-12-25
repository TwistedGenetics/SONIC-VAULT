# Time-stretch algorithms: one-page comparison (22 December 2026)

**To be completed after the beta** (D-53: future development). This page only gathers what is already
measured and recorded. No new measurement and no new licence research was done for it. Every figure is
implementation-reported, on synthetic material, and says nothing about musical quality. **No candidate
passes S-5**, so time stretch and length-preserving pitch shift stay refused in the app.

| | WSOLA baseline `tg.eval.wsola/1` | PGHI `tg.eval.pghi/1` | Signalsmith Stretch 1.4.0 | Bungee 2.4.43 Basic |
|---|---|---|---|---|
| What it is | own code, evaluation baseline | own code from two papers, research only | library | library |
| Conditions processed (of 16) | 8 (refuses pitch shifts) | 16 | 16 | 16 |
| T1 length | 0 fail | 0 fail | 0 fail | 0 fail |
| T2 pitch ±1 cent | 0 fail | 8 fail | 5 fail | 0 fail |
| T3 onset recall | 0 fail | 10 fail | 4 fail | 7 fail |
| T4 onset timing | 2 fail | 8 fail | 3 fail | 10 fail |
| T5 extra onsets | 2 fail | 3 fail | 4 fail | 4 fail |
| T6 attack sharpness | 2 fail | 16 fail | 16 fail | 14 fail |
| T7 pre-echo | 4 fail | 13 fail | 12 fail | 13 fail |
| T8 spectral distance | 8 fail | 4 fail | 4 fail | 2 fail |
| T9 stereo (instrument not reviewed) | 0 fail of 8; 8 ERROR | 15 fail | 8 fail (every pitch shift) | 16 fail |
| T10 determinism | 0 fail | 0 fail | 0 fail | 0 fail |
| T11 listening | ERROR (owner's test, Q26) | ERROR | ERROR | ERROR |
| Conditions failing at least one of T1–T8, T10 | 8 of 8 processed | 16 of 16 | 16 of 16 | 16 of 16 |
| Speed | not measured | not measured | not measured | not measured |
| Licence, as recorded | own code | own code | MIT (licence-register line 34) | MPL-2.0, file-level copyleft (line 35) |
| Cost class | none | none | free, notice required | free, changes to its files published |
| In the build? | test tree only | test tree only | evaluation only, off by default | evaluation only, off by default |

Sources: `S5-CANDIDATES-run2.txt` (T1–T8, T10 for the first, third and fourth columns),
`S5-PGHI-run1.txt`, `S5-STEREO-run2.txt` (T9). Seven of the T2 values rest on a fit that did not converge
(`S5-CORRECTION-2026-12-22.md`); no T2 pass or fail changes. T2 counts here are the recorded verdicts.

**Not measured, and not in the build or the registers:**

| Library | Licence as last read (S5-LICENCES.md, 13–14 December) | Cost class | What it needs before any evaluation |
|---|---|---|---|
| Rubber Band | GPL-2.0-or-later, or a commercial licence from its publisher; no price published | GPL excluded by rule 6; commercial is paid | owner decision (Q27) and a register row |
| SoundTouch | LGPL-2.1-or-later (read from Debian's copyright file; the publisher's page could not be fetched) | free, with LGPL linking conditions | owner decision (Q27) and a register row |
| élastique (zplane) | commercial SDK; fees quoted on request; three-week evaluation period | paid | owner decision on cost, a quote |
| ZTX (Zynaptiq) | **not read** | unknown, presumed paid | licence to be read from its publisher first |
| Bungee Pro | commercial edition of Bungee | paid | owner decision on cost |
| Sonic, tmdarwen/PhaseVocoder | Apache-2.0 and MIT as read on 15 December | free | a register row; not evaluated |

Two of these were re-read on 22 December before the instruction to stop web research: Rubber Band's licence
page (GPL version 2 or later, commercial licences with "No expiry date, no royalties", no price) and zplane's
licensing page (commercial, server, in-house and academic models, no prices, three-week evaluation). Both
match the earlier record. Nothing else was re-read.

**After the beta:** measure speed (the tool `eval/s5_perf.cpp` is written and has never been run), re-read every
licence from its publisher, and decide with the owner which paid or copyleft options may be evaluated at
all. An own method with transient handling would be a new preregistration.
