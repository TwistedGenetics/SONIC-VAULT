#!/usr/bin/env python3
"""Criterion B5 of tg.slicefit (1 or 2) by RULES.md, tg.eval.slicefit.b5/2.
  judge.py TOOL VERSION WORK_DIR natural SEED_DENSE SEED_SEPARATED PATTERNS.json|development
  judge.py TOOL VERSION WORK_DIR stress  SEED_DENSE SEED_SEPARATED TEMPO_OFFSET
Exit code 0 when every gate of every tail passes, 1 when not."""
import json
import subprocess
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "onset2"))
import annotate
import natural
from onset2 import METHOD, attack, detect, match

GATED, BESIDE = (0.8, 0.9, 1.1, 1.25), (0.67, 1.5, 2.0)
RECALL, EXTRA = 0.95, 1 / 7
ATTACK_SHARE, ATTACK_DB, ATTACK_WORST = 0.01, 1.0, 3.0
TAIL_P95, TAIL_WORST = 1.0, 3.0
TEMPOS = [127, 133, 140, 146, 151, 159, 166, 172]


def load_natural(seed_dense: int, seed_separated: int, patterns: str):
    if patterns == "development": p, tempos = natural.DEVELOPMENT, TEMPOS
    else: d = json.loads(Path(patterns).read_text()); p, tempos = d["patterns"], d["tempos"]
    for name, seed, sep in (("dense", seed_dense, False), ("separated", seed_separated, True)):
        yield name, [{"x": q["x"], "rate": q["rate"], "hits": annotate.annotate(q["stems"], q["rate"]), "name": q["name"]} for q in natural.series(seed, p, tempos, sep)]


def load_stress(tool: str, work: Path, *args: str):
    subprocess.run([tool, "stress", *args, str(work / "stress")], check=True)
    for name, first in (("dense", "D"), ("separated", "S")):
        out = []
        for j in sorted((work / "stress").glob(f"{first}??.json")):
            d = json.loads(j.read_text())
            out.append({"x": np.fromfile(j.with_suffix(".f64")).reshape(d["channels"], -1), "rate": d["rate"], "hits": d["hits"], "name": d["name"]})
        yield name, out


def main() -> int:
    tool, version, work, kind = sys.argv[1], int(sys.argv[2]), Path(sys.argv[3]), sys.argv[4]
    work.mkdir(parents=True, exist_ok=True)
    sets = load_natural(int(sys.argv[5]), int(sys.argv[6]), sys.argv[7]) if kind == "natural" else load_stress(tool, work, *sys.argv[5:8])
    print(f"tg.eval.slicefit.b5/2: tg.slicefit/{version}, {kind} set ({' '.join(sys.argv[5:8])}), {METHOD}" + (f", {natural.METHOD}, {annotate.METHOD}" if kind == "natural" else ", old generators") + "\n")
    verdict = {"gap": [], "repeat": []}
    qualified = True
    for name, breaks in sets:
        hits = sum(len(b["hits"]) for b in breaks)
        heard = extra = 0
        for i, b in enumerate(breaks):
            b["file"] = work / f"{name}{i:02d}.f64"
            b["x"].astype("<f8").tofile(b["file"])
            b["starts"] = [0] + [h for h in b["hits"] if h > 0]
            b["mono"] = b["x"].mean(0)
            found = detect(b["mono"], b["rate"])
            pairs = match([h / b["rate"] for h in b["hits"]], found)
            b["before"] = {a for a, _ in pairs}
            heard, extra = heard + len(pairs), extra + len(found) - len(pairs)
        good = heard >= RECALL * hits and extra <= EXTRA * hits
        qualified &= good
        print(f"{name}: {len(breaks)} breaks, {hits} hits; UNPROCESSED: recall {heard / hits:.4f}, extra {extra} (limit {EXTRA * hits:.1f}): the instrument {'QUALIFIES' if good else 'DOES NOT QUALIFY'} here")
        jobs = [f"{version} {tail} {r!r} {b['rate']} {len(b['x'])} {b['x'].shape[1]} {b['file']} {work}/{name}{i:02d}-{r}-{tail}.f64 {','.join(map(str, b['starts']))}"
                for r in GATED + BESIDE for tail in verdict for i, b in enumerate(breaks)]
        (work / "jobs.txt").write_text("\n".join(jobs) + "\n")
        subprocess.run([tool, "render", str(work / "jobs.txt")], check=True, stdout=subprocess.DEVNULL)
        for r in GATED + BESIDE:
            for tail in verdict:
                n = both = more = 0
                each, weaker, tails, ends = [], [], [], []
                for i, b in enumerate(breaks):
                    f = work / f"{name}{i:02d}-{r}-{tail}.f64"
                    y = np.fromfile(f).reshape(len(b["x"]), -1)
                    f.unlink()
                    rate, mono = b["rate"], y.mean(0)
                    places = [round(float(h) * r) for h in b["hits"]]              # of the slices, by the specification: never from the audio
                    got = detect(mono, rate)
                    pairs = match([p / rate for p in places], got)
                    now = {a for a, _ in pairs}
                    n, both, more = n + len(now), both + len(now & b["before"]), more + len(got) - len(pairs)
                    each.append((len(now) / len(places), 7 * (len(got) - len(pairs)) / len(places), b["name"]))
                    weaker += [attack(b["mono"], rate, h / rate) - attack(mono, rate, p / rate) for h, p in zip(b["hits"], places)]
                    if r > 1:                                                        # what is lost of the hits' own sound (a silent start before the first hit is no hit)
                        for a, e in zip(b["hits"], b["hits"][1:] + [b["x"].shape[1]]):
                            o, m = round(a * r), e - a
                            whole, last = b["x"][:, a:e], min(m, int(0.030 * rate))
                            db = lambda p, q: 10 * np.log10(((p * p).sum() + 1e-9) / ((q * q).sum() + 1e-9))
                            tails.append(db(whole, y[:, o:o + m])); ends.append(db(whole[:, -last:], y[:, o + m - last:o + m]))
                weaker = np.array(weaker)
                gates = {"R1": n >= RECALL * hits, "R2": both >= RECALL * heard, "extra": more <= EXTRA * hits,
                         "attacks": (weaker >= ATTACK_DB).mean() <= ATTACK_SHARE and weaker.max() < ATTACK_WORST}
                if r > 1: gates["tails"] = np.percentile(tails, 95) <= TAIL_P95 and max(tails) <= TAIL_WORST
                ok = all(gates.values())
                if r in GATED: verdict[tail].append(ok)
                mark = lambda g: "" if gates[g] else " FAIL"
                e = np.array([q[1] for q in each])
                print(f"  x{r:<4} {tail:6} {'PASS' if ok else 'FAIL'}{'' if r in GATED else ' (beside, no gate)'}  R1 {n / hits:.4f}{mark('R1')}  R2 {both / max(1, heard):.4f}{mark('R2')}  extra {more}{mark('extra')}"
                      f"  attacks: 1 dB weaker {(weaker >= ATTACK_DB).sum()}, worst {weaker.max():+.2f} dB{mark('attacks')}"
                      + (f"  slices lose: median {np.median(tails):.2f}, 95 % {np.percentile(tails, 95):.2f}, worst {max(tails):.2f} dB; their last 30 ms: median {np.median(ends):.1f} dB{mark('tails')}" if r > 1 else ""))
                print(f"         by break: recall lowest {min(q[0] for q in each):.3f}; extra / limit median {np.median(e):.2f}, highest {e.max():.2f}, breaks alone over the limit {(e > 1).sum()}")
        for b in breaks: b["file"].unlink()
        print()
    print("The instrument:", "qualified" if qualified else "NOT QUALIFIED, B5 stays unresolved")
    for tail, v in verdict.items(): print(f"B5, tail {tail}, {kind} set: {'PASS' if all(v) and qualified else 'FAIL'} ({sum(v)} of {len(v)} conditions)")
    return 0 if qualified and all(all(v) for v in verdict.values()) else 1


if __name__ == "__main__": sys.exit(main())
