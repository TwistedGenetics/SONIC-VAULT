"""Measurements of docs/research/editor/AKAI-CHAIN-CRITERIA-1.md (D-71): Repitch in front of tg.akai.revised/1, in the app's own renderer, in many builds.
  chain.py run BUILDSDIR WORKDIR OUT.csv [PARTS]      PARTS: stop after so many parts of 60 runs; the next call goes on
  chain.py report OUT.csv BUILDS.TXT     (exit code 1 while a criterion fails)"""
import csv, itertools, os, subprocess, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import ties, character as ch

SEED = 7306; ties.SEEDS["chain"] = dict(T=7303, E=7304, B=7305)      # new: used by nothing before this
FAMILIES = dict(T=240, E=60, B=120, L=122); PITCHES = (-12, -7, -5, -3, -1, 1, 2, 3, 5, 7, 12); BASE = ties.BASE

def sounds():
    g = np.random.default_rng(SEED)
    for f in FAMILIES:
        for c, x in ties.family("chain", f):
            if c["kind"] != f: continue                              # of family T only the exact ties
            c["semitones"] = int(g.choice(PITCHES)); c["cents"] = float(g.integers(-50, 51)) if g.uniform() < .5 else 0.0; yield c, x
def run(builds, work, out, parts="99"):
    os.makedirs(work, exist_ok=True); rows = list(csv.DictReader(open(out))) if os.path.exists(out) else []; parts = int(parts); B = ties.programs(builds); todo = itertools.islice(enumerate(sounds()), len(rows), None)
    while parts > 0 and (part := list(itertools.islice(todo, 60))):
        parts -= 1; L = os.path.join(work, "list.txt"); got = {}
        with open(L, "w") as f:
            for i, (c, x) in part: p = os.path.join(work, f"{i}.f32"); x.tofile(p); print(i, p, x.shape[1], c["semitones"], c["cents"], repr(c["ratio"]), c["cycle"], c["rate"], file=f)
        for name, group, command in B:
            d = os.path.join(work, name); os.makedirs(d, exist_ok=True); r = subprocess.run(command.split() + [L, d], check=True, capture_output=True, text=True); got[name] = {int(l.split(" ")[0]): l.split(" ")[1:] for l in r.stdout.splitlines()}
        for i, (c, x) in part:
            b = got[BASE][i]; row = {k: c.get(k, "") for k in ("kind", "rate", "cycle", "ratio", "period", "what", "semitones", "cents")} | dict(channels=x.shape[1], cycles=len(b[1].split(",")), near_ties=b[4], stages_same=int(all(got[n][i][3] == "1" for n, _, _ in B)))
            for k, what in enumerate(("repitch", "joins", "output")): row[f"{what}_differ"] = " ".join(n for n, _, _ in B if got[n][i][k] != b[k])
            for what in ("pitched", "whole"):
                y = {n: np.fromfile(os.path.join(work, n, f"{i}.{what}"), np.float64) for n, _, _ in B}; row[f"{what}_db"] = " ".join(f"{n}={20 * np.log10(np.abs(y[n] - y[BASE]).max()):.1f}" for n in y if not np.array_equal(y[n], y[BASE]))
                for n in y: os.remove(os.path.join(work, n, f"{i}.{what}"))
            rows.append(row); os.remove(os.path.join(work, f"{i}.f32"))
        ch.table(out, rows)
    print(len(rows), "runs")
def report(table, builds):
    rows = list(csv.DictReader(open(table))); B = [l.split("\t")[:2] for l in open(builds)]; full = {k: sum(r["kind"] == k for r in rows) for k in FAMILIES} == FAMILIES; verdicts = []
    print(f"{len(rows)} runs, {'complete' if full else 'NOT COMPLETE'}; {sum(int(r['cycles']) for r in rows)} cycles; joins with a runner-up within 1e-12: {sum(int(r['near_ties']) for r in rows)}, in {sum(r['near_ties'] != '0' for r in rows)} runs")
    print(f"\nRuns not as {BASE}\n| build | group | Repitch, bytes | joins | output, bytes | greatest difference after Repitch / of the output, dB of full scale |\n|---|---|---|---|---|---|")
    count = lambda k, b: sum(b in r[k].split() for r in rows); most = lambda k, b: max((float(p.split("=")[1]) for r in rows for p in r[k].split() if p.split("=")[0] == b), default=None); total = {}
    for b, g in B:
        v = [count(f"{k}_differ", b) for k in ("repitch", "joins", "output")]; total[b] = v; print(f"| {b} | {g} | {v[0]} | {v[1]} | {v[2]} | {most('pitched_db', b)} / {most('whole_db', b)} |")
    of = lambda g, k: sum(total[b][k] for b, h in B if h == g)
    def verdict(n, good, text): verdicts.append(good and full); print(f"{n} {'PASS' if good and full else 'FAIL'}: {text}")
    print(); verdict("K1", of("app", 1) == 0, f"other joins in the builds as the app: {of('app', 1)}"); verdict("K2", of("app", 0) == of("app", 2) == 0, f"other bytes there: after Repitch {of('app', 0)}, output {of('app', 2)}")
    verdict("K3", of("link", 0) == of("link", 1) == of("link", 2) == 0, f"in the app's own link order: Repitch {of('link', 0)}, joins {of('link', 1)}, output {of('link', 2)}")
    verdict("K4", all(r["stages_same"] == "1" for r in rows), "the two stages by hand give the renderer's own output in every build")
    for k in FAMILIES: q = [r for r in rows if r["kind"] == k]; print(f"   {k}: other joins in any build {sum(bool(r['joins_differ']) for r in q)} of {len(q)}; with near-ties {sum(r['near_ties'] != '0' for r in q)}")
    return all(verdicts)

if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "run": run(*a[1:5])
    else: sys.exit(0 if report(a[1], a[2]) else 1)
