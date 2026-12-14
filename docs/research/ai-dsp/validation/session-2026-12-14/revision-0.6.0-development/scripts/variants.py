import json, sys
rows = [json.loads(l) for l in open(sys.argv[1]) if l.startswith("{")]
def snaps(r, Tp, grid, Tr):
    if "b" not in r: return False
    if r["seam"] == r["seam"] and r["seam"] >= 0.7: return True          # the bar-level seam (0.5.0), NaN-safe
    if r["n"] >= 16 and Tp is not None and r.get("phrase_seam", -1) >= Tp: return True
    if grid and r["n"] == 8 and r.get("hits", 0) >= 6 and r.get("align", 0) >= 0.95 and r["rel"] <= Tr: return True
    return False
def score(Tp, grid, Tr):
    fe = le = l9 = 0
    new_fe = []
    for r in rows:
        s = snaps(r, Tp, grid, Tr)
        exact = s and abs(r["b"] - r["truth"]) <= 0.01
        if r["kind"] == "excerpt" and s and not exact:
            fe += 1
            if not snaps(r, None, False, 0): new_fe.append((r["name"], r.get("phrase_seam"), r.get("align"), r["rel"]))
        if r["kind"] == "loop" and exact: le += 1
        if r["kind"] == "loop9" and exact: l9 += 1
    return fe, le, l9, new_fe
n_exc = sum(r["kind"] == "excerpt" for r in rows); n_loop = sum(r["kind"] == "loop" for r in rows); n9 = sum(r["kind"] == "loop9" for r in rows)
print(f"cases: excerpts {n_exc}, loops {n_loop}, fresh9 loops {n9}")
print("variant                              false-exact  loops-exact  f9-exact  new false-exact")
for name, Tp, grid, Tr in (("0.5.0 bar seam only", None, False, 0), ("0.6.0 as built (0.7, grid 0.2%)", 0.7, True, 0.002),
                           ("phrase 0.90, no grid", 0.90, False, 0), ("phrase 0.95, no grid", 0.95, False, 0), ("phrase 0.975, no grid", 0.975, False, 0),
                           ("phrase 0.98, no grid", 0.98, False, 0), ("phrase 0.99, no grid", 0.99, False, 0),
                           ("phrase 0.98, grid 0.1%", 0.98, True, 0.001), ("phrase 0.98, grid 0.05%", 0.98, True, 0.0005)):
    fe, le, l9, new = score(Tp, grid, Tr)
    print(f"{name:36s} {fe:5d}        {le:5d}        {l9:5d}    {len(new)}")
    if new and len(new) <= 16:
        for x in new: print("      ", x)
# distributions
import math
ps_l = sorted(r["phrase_seam"] for r in rows if r["kind"] in ("loop", "loop9") and "phrase_seam" in r and not (r["seam"] >= 0.7))
ps_e = sorted(r["phrase_seam"] for r in rows if r["kind"] == "excerpt" and "phrase_seam" in r and not (r["seam"] >= 0.7) and abs(r["b"] - r["truth"]) > 0.01)
print("phrase seam, loops whose bar seam fails:", [round(v, 3) for v in ps_l])
print("phrase seam, excerpts (wrong b) whose bar seam fails:", [round(v, 3) for v in ps_e])
