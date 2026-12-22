# Correction note, 22 December 2026: T2 verdicts in the recorded S-5 runs

This note stands beside the records it corrects. The records themselves are not edited:
[S5-CANDIDATES-run1.txt](S5-CANDIDATES-run1.txt), [S5-CANDIDATES-run2.txt](S5-CANDIDATES-run2.txt) and
[S5-PGHI-run1.txt](S5-PGHI-run1.txt).

**What is wrong.** The criterion's T2 instrument is the four-parameter sine fit (`pitchFitCents`, `SineFit.h`).
The harness starts it at the nominal frequency. Started that way it does not converge once the tone's true
frequency has drifted about 0.78 cycles from the start over the fitted span (S5-EVALUATION-PLAN.md §10.3 and
§11.1; measured limit: right at every fixture up to 0.76 cycles, wrong at every fixture from 0.96). The
zero-crossing instrument printed beside it ("zc") is right to 2e-05 cents on pure sines.

**Which verdicts were decided by the fit.** Run 1's 40 T2 verdicts were decided by the zero crossings (its own
header says so), so this defect does not touch them. Run 2's 40 and the PGHI run's 16 were decided by the fit.

**Unreliable T2 verdicts: 7 of those 56.** Each is listed with the verdict the zero crossings would give.
Full output: [S5-FIT-DRIFT-2026-12-22.txt](S5-FIT-DRIFT-2026-12-22.txt).

| record | candidate | rate | condition | fit (cents) | zero crossings (cents) | drift (cycles) | recorded | by zero crossings |
|---|---|---|---|---|---|---|---|---|
| run 2 | signalsmith.stretch/1.4.0 | 44,100 | pitch −7 st | −1.797 | +5.462 | 1.485 | FAIL | FAIL |
| run 2 | signalsmith.stretch/1.4.0 | 44,100 | pitch +7 st | +19.437 | +2.779 | 1.695 | FAIL | FAIL |
| run 2 | signalsmith.stretch/1.4.0 | 44,100 | pitch +12 st | +0.938 | +0.938 | 0.763 | pass | pass |
| run 2 | signalsmith.stretch/1.4.0 | 48,000 | pitch −12 st | +42.654 | +6.561 | 1.337 | FAIL | FAIL |
| run 2 | signalsmith.stretch/1.4.0 | 48,000 | pitch +12 st | −8.467 | +1.030 | 0.838 | FAIL | FAIL |
| PGHI run 1 | tg.eval.pghi/1 | 48,000 | time ×2 | −4.313 | +1.186 | 0.965 | FAIL | FAIL |
| PGHI run 1 | tg.eval.pghi/1 | 48,000 | pitch +12 st | +7.130 | +1.186 | 0.965 | FAIL | FAIL |

- **No verdict would change:** in all seven, the zero crossings give the same pass or fail. What is
  unreliable is the fit's number, which should not be quoted from these seven rows.
- The Signalsmith +12 st row at 44.1 kHz is listed only because its drift (0.763) is at the measured lower
  limit (0.76); there the fit and the zero crossings agree.
- `tg.eval.wsola/1` (largest drift 0.588) and `bungee.basic/2.4.43` (largest drift 0.004) have no unreliable
  row.
- Limit of this check: the drift is computed as if the output were a steady sine at the zero-crossing
  frequency. A candidate's output is not exactly that, so rows are also listed wherever the two instruments
  differ by more than 0.01 cents; the remaining 49 rows agree within that.
- The zero-crossing value is not the criterion's instrument. Which instrument T2 should use, and the fix
  to the fit's start, are the independent reviewer's.

Nothing here changes S-5: every candidate still fails, and the gating test, its thresholds and its verdict
are unchanged.
