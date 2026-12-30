#!/usr/bin/env python3
"""Criterion B5 of tg.slicefit/1 with tg.eval.onset/2 and tg.eval.match/2.   judge.py DUMP_DIR     (dump.cpp ... products)
R1: against all annotated hits. R2: against the hits that the instrument hears in the unprocessed break. Extra: every detection without a pair."""
import json
import sys
from pathlib import Path

import numpy as np

from onset2 import METHOD, attack, detect, match

LIMIT = 0.95


def main() -> int:
    folder, good = Path(sys.argv[1]), []
    print(f"B5 with {METHOD}, {folder.name}\n")
    for first, name in (("D", "dense"), ("S", "separated")):
        breaks = []
        for j in sorted(folder.glob(f"{first}??.json")):
            d = json.loads(j.read_text())
            x, rate = np.fromfile(j.with_suffix(".f64")), d["rate"]
            found = detect(x, rate)
            pairs = match([h / rate for h in d["hits"]], found)
            breaks.append((j, d, x, rate, {a for a, _ in pairs}, len(found) - len(pairs)))
        hits = sum(len(b[1]["hits"]) for b in breaks)
        print(f"{name}: {len(breaks)} breaks, {hits} hits; unprocessed: recall {sum(len(b[4]) for b in breaks) / hits:.4f}, extra {sum(b[5] for b in breaks)} (limit {hits / 7:.1f})")
        for key in breaks[0][1]["places"]:
            found = heard = both = extra = 0
            each, errors, drop = [], [], []
            for j, d, x, rate, before, _ in breaks:
                y = np.fromfile(j.with_name(f"{j.stem}-{key}.f64"))
                at = [p / rate for p in d["places"][key]]
                got = detect(y, rate)
                pairs = match(at, got)
                now = {a for a, _ in pairs}
                found, heard, both, extra = found + len(now), heard + len(before), both + len(now & before), extra + len(got) - len(pairs)
                each.append((len(now) / len(at), len(now & before) / max(1, len(before)), 7 * (len(got) - len(pairs)) / len(at), d["name"]))
                errors += [1000 * (got[b] - at[a]) for a, b in pairs]
                drop += [attack(y, rate, p) - attack(x, rate, h / rate) for p, h in zip(at, d["hits"])]
            r1, r2, few = found >= LIMIT * hits, both >= LIMIT * heard, extra <= hits / 7
            good += [r1 and r2 and few]
            a, b, c = (np.array([e[k] for e in each]) for k in range(3))
            print(f"  x{key:12s} R1 {found}/{hits} = {found / hits:.4f} {'PASS' if r1 else 'FAIL'}   R2 {both}/{heard} = {both / heard:.4f} {'PASS' if r2 else 'FAIL'}   extra {extra} {'PASS' if few else 'FAIL'}")
            print(f"      by break, R1: lowest {a.min():.3f}, 10th percentile {np.percentile(a, 10):.3f}, median {np.median(a):.3f}; R2: lowest {b.min():.3f}, 10th percentile {np.percentile(b, 10):.3f}, median"
                  f" {np.median(b):.3f}; extra / limit: median {np.median(c):.2f}, highest {c.max():.2f}; timing 5 to 95 %: {np.percentile(errors, 5):+.1f} to {np.percentile(errors, 95):+.1f} ms;"
                  f" attacks 3 dB weaker: {sum(v <= -3 for v in drop)}, largest loss {min(drop):+.2f} dB")
            for r, s, e, n in each:
                if r < LIMIT or s < LIMIT or e > 1: print(f"      alone under a limit: {n}: R1 {r:.3f}, R2 {s:.3f}, extra {e:.2f} of the limit")
        print()
    print("B5 (R1, R2 and extra, every set, ratio and tail):", "PASS" if all(good) else "FAIL")
    return 0 if all(good) else 1


if __name__ == "__main__":
    sys.exit(main())
