#!/usr/bin/env python3
"""tg.eval.slicefit.gapfade/1 (GAP-FADE-RULES.md): what the fade before a gap does on breaks: G1 to G6 and G9. The rule for refusal is worked out here from the text, not taken from the C++ code.
  gapfade.py TOOL WORK_DIR development | held-out
Exit code 0 when every criterion holds, 1 when not."""
import sys
from pathlib import Path

import numpy as np

import judge
from attenuation import db, render

RATIOS = (0.8, 0.9, 1.1, 1.25)


def rhe(rate, ms): return round(rate * ms / 1000)


def main() -> int:
    tool, work, which = sys.argv[1], Path(sys.argv[2]), sys.argv[3]
    work.mkdir(parents=True, exist_ok=True)
    held = which == "held-out"
    here = Path(__file__).parent
    dense, separated, stress, offset, noise = (831100001, 831100101, ("831200001", "831200101"), "0.55", 831300001) if held else (960000, 960100, ("910000", "920000"), "0.0", 960300)
    sets = {f"natural {n}": b for n, b in judge.load_natural(dense, separated, str(here / "heldout-d73.json") if held else "development")}
    sets.update({f"stress {n}": b for n, b in judge.load_stress(tool, work, *stress, offset)})
    print(f"tg.eval.slicefit.gapfade/1, {which} sounds\n")
    ok = {k: True for k in ("G1", "G2", "G3", "G4", "G5", "G6", "G9")}
    for name, breaks in sets.items():
        refused, used, starts_loud, losses, shortest, slots = 0, 0.0, [], [], 1e9, 0
        for b in breaks:
            x, rate, frames = b["x"], b["rate"], b["x"].shape[1]
            s = [0] + [h for h in b["hits"] if h > 0]
            e = s[1:] + [frames]
            P = rhe(rate, 10)
            for r in RATIOS:
                o = [round(v * r) for v in s] + [round(frames * r)]
                y = render(tool, work, 2, "gap", r, rate, x, s)
                if y.shape[1] != o[-1]: raise SystemExit("ERROR: the length is not the specification's")
                bad = False
                for i, (a, z) in enumerate(zip(s, e)):
                    m, d = z - a, o[i + 1] - o[i]
                    shortest = min(shortest, 1000 * m / rate)
                    n, slot, src = min(m, d), y[:, o[i]:o[i + 1]], x[:, a:z]
                    f = 0 if m == d else min(rhe(rate, 15), m // 2) if d > m else min(rhe(rate, 3), d // 2)
                    if f and n - f < P: bad = True
                    slots += 1
                    ok["G5"] &= np.array_equal(slot[:, :min(P, n)], src[:, :min(P, n)]) or (f and n - f < P)
                    ok["G6"] &= np.array_equal(slot[:, :n - f], src[:, :n - f])
                    if f:
                        ok["G2"] &= not slot[:, n - 1:].any() and not np.signbit(slot[:, n - 1:]).any()
                        k = np.arange(max(1, n - f), n)
                        limit = np.abs(src[:, k] - src[:, k - 1]) + np.pi / (2 * f) * np.maximum(np.abs(src[:, k]), np.abs(src[:, k - 1])) + 1e-15
                        used = max(used, (np.abs(slot[:, k] - slot[:, k - 1]) / limit).max())
                    if i + 1 < len(s): ok["G3"] &= np.array_equal(y[:, o[i + 1]], x[:, z])
                    if d > m:
                        if i > 0 or b["hits"][0] == 0: losses.append(db(src, slot[:, :m]))
                        if i + 1 < len(s) and r == 1.25: starts_loud.append(np.abs(x[:, z]).max() / np.abs(x[:, z:e[i + 1]]).max())
                refused += bad
        ok["G1"] &= used <= 1
        ok["G9"] &= refused == 0
        loud, losses = np.array(starts_loud), np.array(losses)
        if name.startswith("natural"):
            ok["G4"] &= (loud <= 0.1).mean() >= 0.95
            ok["G6"] &= np.percentile(losses, 95) <= 1.0 and losses.max() <= 3.0
        print(f"{name}: {len(breaks)} breaks, {slots} slots, shortest slice {shortest:.1f} ms; refused (of {len(breaks) * len(RATIOS)}): {refused}; largest part of G1's limit used {used:.3f}")
        print(f"   whole slice before a gap loses: median {np.median(losses):.2f}, 95 % {np.percentile(losses, 95):.2f}, worst {losses.max():.2f} dB")
        print(f"   step into the next slice from silence, against that slice's peak: at most 0.1 in {100 * (loud <= 0.1).mean():.1f} % of {len(loud)}; median {np.median(loud):.3f}, 95 % {np.percentile(loud, 95):.3f}, worst {loud.max():.3f}")
    rng, rate, worst = np.random.default_rng(noise), 48000, []
    for ms in (20, 25, 30, 40, 59, 60, 90, 120, 250):
        m = rate * ms // 1000
        got = [db(v, render(tool, work, 2, "gap", 1.25, rate, np.concatenate([v, v]), [0, m])[0][:m]) for v in rng.standard_normal((40, m))]
        worst.append(f"{ms} ms {max(got):.2f}")
        ok["G6"] &= max(got) <= (2.0 if ms < 60 else 1.0)
    print("steady noise, 40 each, the most a whole slice loses (dB):", ", ".join(worst), "\n")
    for k, v in ok.items(): print(k, "PASS" if v else "FAIL")
    return 0 if all(ok.values()) else 1


if __name__ == "__main__": sys.exit(main())
