#!/usr/bin/env python3
"""Qualification of tg.eval.onset/2 on UNPROCESSED sounds, before it may judge anything.   qualify.py DUMP_DIR FIRST_SEED
DUMP_DIR: what dump.cpp wrote (24 dense and 24 separated breaks). FIRST_SEED: for sounds.py (36 sounds without fault, 36 with each fault). Criteria: PREREGISTRATION.md."""
import json
import sys
from pathlib import Path

import numpy as np

import sounds
from onset2 import METHOD, attack, detect, match

LIMIT, SOFT_DB = 0.95, 3.0


def dumped(folder: Path, first: str):
    for j in sorted(folder.glob(f"{first}??.json")):
        d = json.loads(j.read_text())
        yield {"x": np.fromfile(j.with_suffix(".f64")), "rate": d["rate"], "hits": [h / d["rate"] for h in d["hits"]], "name": d["name"]}


def score(name: str, items: list, gate: bool = True) -> bool:
    each, errors, hits, found, extra = [], [], 0, 0, 0
    for q in items:
        d = detect(q["x"], q["rate"])
        p = match(q["hits"], d)
        hits, found, extra = hits + len(q["hits"]), found + len(p), extra + len(d) - len(p)
        errors += [1000 * (d[b] - q["hits"][a]) for a, b in p]
        each.append((len(p) / len(q["hits"]), (len(d) - len(p)) / len(q["hits"]) * 7, q["name"]))
    ok = found >= LIMIT * hits and extra <= hits / 7
    r, e = np.array([x[0] for x in each]), np.array([x[1] for x in each])
    print(f"{name}: {len(items)} sounds, {hits} hits, recall {found / hits:.4f}, extra {extra} (limit {hits / 7:.1f})  {('PASS' if ok else 'FAIL') if gate else ''}")
    print(f"    recall by sound: lowest {r.min():.3f}, 10th percentile {np.percentile(r, 10):.3f}, median {np.median(r):.3f}; extra as a share of the limit: median {np.median(e):.2f}, highest {e.max():.2f};"
          f" timing error 5 % to 95 %: {np.percentile(errors, 5):+.1f} to {np.percentile(errors, 95):+.1f} ms")
    for a, b, n in each:
        if a < LIMIT or b > 1: print(f"    alone under a limit: {n}: recall {a:.3f}, extra {b:.2f} of the limit")
    return ok or not gate


def near(q: dict, d: np.ndarray) -> list[bool]: return [bool(len(d)) and float(np.abs(d - c).min()) <= 0.020 for c in q["changed"]]


def main() -> int:
    folder, seed = Path(sys.argv[1]), int(sys.argv[2])
    print(f"{METHOD}, {folder.name}, Python sounds from seed {seed}\n")
    ok = [score("Q1 dense", list(dumped(folder, "D"))), score("Q2 separated", list(dumped(folder, "S")))]
    clean = sounds.grid(seed)
    ok += [score("Q3 dense, varied", clean[:18]), score("Q3 separated, varied", clean[18:])]
    for word, value in (("decay x0.5", "x0.5,"), ("decay x1", "x1,"), ("decay x1.6", "x1.6,"), ("equal levels", "to -0 "), ("levels over 12 dB", "to -12 ")): score("    " + word, [q for q in clean if value in q["name"]], False)

    def rule(name, value, passed): print(f"{name}: {value:.3f}  {'PASS' if passed else 'FAIL'}"); ok.append(passed)
    for part, cut, least, soft_least in (("dense", slice(0, 18), 0.70, 0.65), ("separated", slice(18, 36), 0.95, 0.95)):
        gone = np.mean(sum((near(q, detect(q["x"], q["rate"])) for q in sounds.grid(seed, "removed")[cut]), []))
        rule(f"Q4 removed hits still reported, {part} (at most 0.05)", gone, gone <= 0.05)
        more = np.mean(sum((near(q, detect(q["x"], q["rate"])) for q in sounds.grid(seed, "extra")[cut]), []))
        rule(f"Q5 added hits reported, {part} (at least {least})", more, more >= least)
        soft, same, heard = [], [], []
        for q, c in zip(sounds.grid(seed, "softened")[cut], clean[cut]):
            heard += near(q, detect(q["x"], q["rate"]))
            for h in q["hits"]: (soft if h in q["changed"] else same).append(attack(q["x"], q["rate"], h) - attack(c["x"], c["rate"], h) <= -SOFT_DB)
        rule(f"Q6 softened attacks (30 ms) noticed by the attack energy, {part} (at least {soft_least})", np.mean(soft), np.mean(soft) >= soft_least)
        rule(f"Q6 unchanged attacks called softened, {part} (at most 0.05)", np.mean(same), np.mean(same) <= 0.05)
        print(f"    of the softened hits the onset detector alone still reports {np.mean(heard):.3f}: it hears that a hit is there, not that it is soft")
    print("\nQUALIFIED" if all(ok) else "\nNOT QUALIFIED")
    return 0 if all(ok) else 1


if __name__ == "__main__":
    sys.exit(main())
