"""(L3) of S5-EVALUATION-PLAN.md section 11: which recorded T2 verdicts rest on a four-parameter fit that may
not have converged. Reads the stored verbatim S-5 outputs only; runs no candidate and changes no record.

Usage: s5_fit_drift.py LOWER_LIMIT_CYCLES FILE...
For every condition with a zero-crossing value z (cents): drift = 440 p |2^(z/1200) - 1| * 0.8 * 2 r cycles
(p pitch ratio, r time ratio). A verdict decided by the fit is listed as unreliable when the drift is at or above
LOWER_LIMIT_CYCLES or the fit and the zero crossings differ by more than 0.01 cents.
"""
import re
import sys


def main():
    limit = float(sys.argv[1])
    total = 0
    unreliable = []
    for path in sys.argv[2:]:
        rows = by_fit = 0
        for line in open(path, encoding="utf-8"):
            cells = [c.strip() for c in line.split("|")]
            if len(cells) < 7 or not cells[2].isdigit():
                continue
            algo, rate, cond, t2 = cells[1], int(cells[2]), cells[3], cells[5]
            if "refused" in cond or "refused" in cells[4]:
                continue
            rows += 1
            m = re.match(r"([+-]?[0-9.]+|nan) \(zc ([+-]?[0-9.]+)\)", t2)
            p, r = 1.0, 1.0
            if cond.startswith("time x"):
                r = float(cond[6:])
            else:
                p = 2.0 ** (int(cond.split()[1]) / 12.0)
            if not m:
                # run 1: one value, the zero crossings; the verdict was not decided by the fit
                continue
            by_fit += 1
            fit, zc = float(m.group(1)), float(m.group(2))
            drift = 440.0 * p * abs(2.0 ** (zc / 1200.0) - 1.0) * 0.8 * 2.0 * r
            differ = abs(fit - zc) > 0.01
            fit_pass, zc_pass = abs(fit) <= 1.0, abs(zc) <= 1.0
            recorded_fail = "**FAIL**" in t2
            assert recorded_fail == (not fit_pass), (path, line)
            print(f"{path.split('/')[-1]} | {algo} | {rate} | {cond} | fit {fit:+.3f} | zc {zc:+.3f} | drift {drift:.3f} cycles | "
                  f"{'differ' if differ else 'agree'} | recorded {'FAIL' if recorded_fail else 'pass'} | by zero crossings {'pass' if zc_pass else 'FAIL'}")
            if drift >= limit or differ:
                unreliable.append((path.split("/")[-1], algo, rate, cond, fit, zc, drift, recorded_fail, zc_pass))
        total += by_fit
        print(f"# {path.split('/')[-1]}: {rows} processed conditions, {by_fit} with a T2 verdict decided by the fit")
    print(f"\n{len(unreliable)} of {total} fit-decided T2 verdicts are unreliable (drift >= {limit:g} cycles, or fit and zero crossings differ by more than 0.01 cents):")
    changed = 0
    for f, algo, rate, cond, fit, zc, drift, rec_fail, zc_pass in unreliable:
        flips = rec_fail == zc_pass
        changed += 1 if flips else 0
        print(f"  {f} | {algo} | {rate} | {cond} | fit {fit:+.3f}, zc {zc:+.3f}, drift {drift:.3f} | recorded {'FAIL' if rec_fail else 'pass'}, "
              f"zero crossings would give {'pass' if zc_pass else 'FAIL'}{' (DIFFERENT VERDICT)' if flips else ' (same verdict)'}")
    print(f"{changed} of these would have a different verdict by the zero crossings")
    return 0


if __name__ == "__main__":
    sys.exit(main())
