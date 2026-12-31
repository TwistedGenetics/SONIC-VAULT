#!/usr/bin/env python3
"""tg.eval.slicefit3.attribution/1 (ATTRIBUTION-RULES.md).
  attribution.py freeze TOOLS WORK_DIR EVENTS.json natural|stress|clean SEED_DENSE SEED_SEPARATED LAST      the source's events, before any method runs
  attribution.py score  TOOLS WORK_DIR EVENTS.json OUT_BASE                                                  stops if a sound is not the one whose events were frozen
TOOLS: the folder of build.sh. LAST: patterns file (or development) for natural, tempo offset for stress and clean."""
import hashlib
import json
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "slicefit3"), str(HERE.parent / "slicefit2")]
import judge
import judge3
import slicefit3
from baseline import left_over
from onset2 import detect, match

NEAR, MOVE = 0.020, 0.060
RATIOS = (0.8, 0.9, 1.1, 1.25)


def load(tools, work, kind, *args):
    """name, breaks, and for each break the generator's cut-offs."""
    work.mkdir(parents=True, exist_ok=True)
    if kind == "natural":
        for name, breaks in judge.load_natural(int(args[0]), int(args[1]), str(HERE / args[2]) if args[2] != "development" and not Path(args[2]).exists() else args[2]): yield name, breaks, [[] for _ in breaks]
    elif kind == "stress":
        cuts = [[(int(v.split(":")[0]), v[-1]) for v in line.split(",")] for line in subprocess.run([str(tools / "events"), args[0], args[2]], check=True, capture_output=True, text=True).stdout.splitlines()]
        for name, breaks in judge.load_stress(str(tools / "tool"), work, *args): yield name, breaks, cuts if name == "dense" else [[] for _ in breaks]
    else:                                                              # clean: the dense set only; the separated one has no cut-offs
        folder = work / "clean"
        subprocess.run([str(tools / "clean"), args[0], args[2], str(folder)], check=True)
        out = []
        for j in sorted(folder.glob("C??.json")):
            d = json.loads(j.read_text())
            out.append({"x": np.fromfile(j.with_suffix(".f64")).reshape(d["channels"], -1), "rate": d["rate"], "hits": d["hits"], "name": d["name"]})
        yield "dense, clean tails", out, [[] for _ in out]


def sha(x): return hashlib.sha256(np.ascontiguousarray(x, "<f8").tobytes()).hexdigest()


def events_of(b, cuts):
    """[frame, what, heard in the source]: cut-offs, and what the instrument hears beside the hits."""
    rate = b["rate"]
    extra = left_over(b["hits"], detect(b["x"].mean(0), rate), rate)[1]
    merged = []
    for t, k in sorted(cuts):
        if not merged or t - merged[-1][0] > 0: merged.append((t, k))
    same = dict(match([t / rate for t, _ in merged], extra, NEAR))
    out = [[t, "cut " + k, i in same] for i, (t, k) in enumerate(merged)]
    return sorted(out + [[round(e * rate), "heard", True] for i, e in enumerate(extra) if i not in same.values()])


def freeze(tools, work, path, kind, *args):
    if path.exists(): raise SystemExit("ERROR: frozen already")
    sets = []
    for name, breaks, cuts in load(tools, work, kind, *args):
        sets.append({"name": name, "breaks": [{"audio": sha(b["x"]), "rate": b["rate"], "frames": b["x"].shape[1], "hits": b["hits"], "events": events_of(b, c)} for b, c in zip(breaks, cuts)]})
        every = [e for b in sets[-1]["breaks"] for e in b["events"]]
        print(f"{kind} {name}: {len(breaks)} breaks, {sum(len(b['hits']) for b in breaks)} hits, {len(every)} events: {sum(e[1] != 'heard' for e in every)} cut-offs, {sum(e[1] != 'heard' and e[2] for e in every)} of them heard already; {sum(e[1] == 'heard' for e in every)} other heard extras")
    text = ",\n".join(json.dumps(s, separators=(",", ":")) for s in sets)
    path.write_text(f'{{"method":"tg.eval.slicefit3.attribution/1","kind":{json.dumps(kind)},"args":{json.dumps(list(args))},"sets":[\n{text}\n]}}\n')


def places(events, starts, frames, ratio, rate, version):
    s, o = starts + [frames], slicefit3.places(starts, frames, ratio)
    first, second = [], []
    for t, what, heard in events:
        if not 0 <= t < frames: continue
        i = int(np.searchsorted(s, t, "right")) - 1
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        if t - s[i] < min(m, d): first.append(((o[i] + t - s[i]) / rate, what, heard))
        if version == 3 and i + 1 < len(starts) and d > m and s[i + 1] - t <= slicefit3.run_up(m, d, rate): second.append((o[i + 1] - s[i + 1] + t) / rate)
    return sorted(first), sorted(second)


def classes(extra, first, second):
    pairs = match([t for t, _, _ in first], extra, NEAR)
    left = [u for k, u in enumerate(extra) if k not in {q for _, q in pairs}]
    twice = match(second, left, NEAR)
    return {"heard already": sum(first[a][2] for a, _ in pairs), "exposed": sum(not first[a][2] for a, _ in pairs), "doubled": len(twice), "made": len(left) - len(twice)}


def score(tools, work, path, base):
    data = json.loads(path.read_text())
    kind, lines, rows = data["kind"], [], []
    say = lambda t="": (lines.append(t), print(t, flush=True))
    say(f"tg.eval.slicefit3.attribution/1: /3 beside /2, tail gap, {kind} ({' '.join(data['args'])}); events frozen in {path.name}, SHA-256 {hashlib.sha256(path.read_bytes()).hexdigest()[:16]}\n")
    raw_ok, rng = {2: True, 3: True}, np.random.default_rng(77)
    asked = found_ = 0
    for (name, breaks, _), frozen in zip(load(tools, work, kind, *data["args"]), data["sets"], strict=True):
        hits = sum(len(b["hits"]) for b in breaks)
        for b, f in zip(breaks, frozen["breaks"], strict=True):
            if sha(b["x"]) != f["audio"] or b["hits"] != f["hits"]: raise SystemExit("ERROR: not the sound whose events were frozen")
            b["mono"], b["starts"], b["events"] = b["x"].mean(0), judge3.cuts(b["hits"], b["rate"], kind), f["events"]
            b["found"] = detect(b["mono"], b["rate"])
            pairs, b["base"] = left_over(b["hits"], b["found"], b["rate"]); b["before"] = dict(pairs)
        heard, was = sum(len(b["before"]) for b in breaks), sum(len(b["base"]) for b in breaks)
        good = heard >= judge.RECALL * hits and was <= judge.EXTRA * hits
        say(f"{name}: {len(breaks)} breaks, {hits} hits; unprocessed: recall {heard / hits:.4f}, extra {was}: the instrument {'QUALIFIES' if good else 'DOES NOT QUALIFY'}. Old limits: all extra {judge.EXTRA * hits:.1f}, new {hits / 20:.1f}")
        for ratio in RATIOS:
            for version in (2, 3):
                all_, moved, every, alone = dict.fromkeys(("heard already", "exposed", "doubled", "made"), 0), dict.fromkeys(("heard already", "exposed", "doubled", "made"), 0), [], 0
                for i, b in enumerate(breaks):
                    rate, frames = b["rate"], b["x"].shape[1]
                    at = judge3.lies(b["hits"], b["starts"], frames, ratio)
                    r = judge3.one(str(tools / "tool"), work, version, b, b["starts"], ratio, at)
                    every.append(r)
                    y = judge3.render(str(tools / "tool"), work, version, b["x"], b["starts"], ratio, rate)
                    extra = left_over(at, detect(y.mean(0), rate), rate)[1]
                    first, second = places(b["events"], b["starts"], frames, ratio, rate, version)
                    c = classes(extra, first, second)
                    if sum(c.values()) != len(extra) or len(extra) != r["extra"]: raise SystemExit("ERROR: the classes do not add up to B5's extra onsets")
                    k = classes(extra, [(t + MOVE, w, h) for t, w, h in first], [t + MOVE for t in second])
                    for q in all_: all_[q] += c[q]; moved[q] += k[q]
                    alone += 7 * (c["doubled"] + c["made"]) > len(b["hits"])
                    rows.append("\t".join(map(str, [name, i, len(b["hits"]), ratio, version, r["extra"], r["new"], *c.values()])))
                    if version == 3:                                   # the control
                        spots = [t for t in range(int(0.03 * rate), y.shape[1] - int(0.03 * rate), rate // 500) if min(abs(t - p) for p in at) >= 0.040 * rate and all(abs(t / rate - u) > 0.040 for u in extra)]
                        if spots:
                            t = int(rng.choice(spots)); z = y.copy(); z[:, t] += 0.3 * (1 if rng.random() < 0.5 else -1)
                            more = left_over(at, detect(z.mean(0), rate), rate)[1]
                            if any(abs(u - t / rate) <= NEAR for u in more):
                                asked += 1; g = classes(more, first, second)
                                found_ += g["made"] + g["doubled"] > c["made"] + c["doubled"]
                n, both = sum(len(r["now"]) for r in every), sum(len(r["now"] & set(b["before"])) for r, b in zip(every, breaks))
                ex, new, loss, tails = sum(r["extra"] for r in every), sum(r["new"] for r in every), np.array([v for r in every for v in r["loss"]]), np.array([v for r in every for v in r["tails"]])
                rest = n >= judge.RECALL * hits and both >= judge.RECALL * heard and (loss >= judge.ATTACK_DB).mean() <= judge.ATTACK_SHARE and loss.max() < judge.ATTACK_WORST and (not len(tails) or np.percentile(tails, 95) <= judge.TAIL_P95 and tails.max() <= judge.TAIL_WORST)
                over = sum(7 * r["new"] > len(b["hits"]) for r, b in zip(every, breaks))
                b5, sup = good and rest and ex <= judge.EXTRA * hits, good and rest and new <= hits / 20 and over == 0
                raw_ok[version] &= b5 and sup
                own = all_["doubled"] + all_["made"]
                say(f"  x{ratio:<4} /{version}  OLD GATES: B5 {'PASS' if b5 else 'FAIL'} (extra {ex}), supplementary {'PASS' if sup else 'FAIL'} (new {new}, breaks alone over {over}); R1 {n / hits:.4f}, R2 {both / heard:.4f}"
                    f" | inherited: heard already {all_['heard already']}, EXPOSED {all_['exposed']} | the method's own: doubled {all_['doubled']}, made {all_['made']}; {own} in all, breaks alone over hits / 7: {alone} | with the events moved by 60 ms: inherited {moved['heard already'] + moved['exposed']}, own {moved['doubled'] + moved['made']}")
        say()
    for v in (2, 3): say(f"Old gates, all extra and all new onsets, /{v}, {kind}: {'PASS' if raw_ok[v] else 'FAIL'}")
    say(f"Control: {asked} clicks put in were heard, {found_} of them were counted as the method's own ({100 * found_ / max(1, asked):.0f} %, wanted 75): {'the attribution can be read' if found_ >= 0.75 * asked and asked >= 20 else 'THE ATTRIBUTION IS WORTH NOTHING HERE'}")
    base.parent.mkdir(parents=True, exist_ok=True)
    base.with_suffix(".txt").write_text("\n".join(lines) + "\n")
    base.with_suffix(".tsv").write_text("set\tbreak\thits\tratio\tversion\textra\tnew\theard_already\texposed\tdoubled\tmade\n" + "\n".join(rows) + "\n")


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["freeze"] and len(a) == 8: freeze(Path(a[1]), Path(a[2]), Path(a[3]), *a[4:])
    elif a[:1] == ["score"] and len(a) == 5: score(Path(a[1]), Path(a[2]), Path(a[3]), Path(a[4]))
    else: raise SystemExit(__doc__)
