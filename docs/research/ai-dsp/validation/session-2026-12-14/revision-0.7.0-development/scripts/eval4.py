"""Offline evaluation of key/0.6.0 rule variants on study4.py's features (development material only; never fresh11)."""
import json, sys
import numpy as np
MINOR = (0, 2, 3, 5, 7, 8, 10, 11)
NAMES = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
# study4.py output (not committed; study4-summary.jsonl holds the outcome)
rows = [json.loads(l) for l in open(sys.argv[1] if len(sys.argv) > 1 else "/tmp/d-dev3/study4.jsonl") if l.startswith("{")]
def pairs_presence(R):
    pres = R.max(axis=0)
    out = []
    for M in range(12):
        m = (M + 9) % 12
        sc = {(m + d) % 12 for d in MINOR}
        out.append((max(pres[k] for k in range(12) if k not in sc), M))
    return sorted(out)
def pair_share(share, M):
    m = (M + 9) % 12
    sc = {(m + d) % 12 for d in MINOR}
    return sum(share[k] for k in range(12) if k not in sc)
def one_chord(R, used=0.2, ratio=0.2):
    if len(R) < 2: return False
    hi, lo = R.max(axis=0), R.min(axis=0)
    u = hi >= used
    return bool(np.all(lo[u] >= ratio * hi[u]))
def outcome(r, tau, delta, ratio):
    g = r["gate"]
    if g in ("percussive", "atonal", "static_harmony", "too_short", "silent"):
        return g, None
    R = np.array(r["rel"]) if r["rel"] else np.zeros((0, 12))
    if len(R) and one_chord(R, 0.2, ratio):
        return "static_harmony", None
    if len(R) and r["share"]:
        pp = pairs_presence(R)
        fit = [M for v, M in pp if v < tau]
        if len(fit) > 1:
            sh = sorted(pair_share(r["share"], M) for M in fit)
            if delta is None or sh[1] - sh[0] < delta:
                return "scale_ambiguous", None
    return g, r["name"]
def judge(r, g, name):
    tol = r["tol"]; exp = r["expected"]
    if tol == "exact":
        return "PASS" if g == "ok" and name == exp else "FAIL"
    if "any gate except ok" in tol:
        if "relative_ambiguous" in tol:
            return "PASS" if g not in ("ok", "relative_ambiguous") else "FAIL"
        return "PASS" if g != "ok" else "FAIL"
    return None
def run(tau, delta, ratio, show=False):
    flips = []; ch = {"right->refused": 0, "wrong->refused": 0}
    for r in rows:
        g, nm = outcome(r, tau, delta, ratio)
        old = (r["gate"], r["name"])
        exp = r["expected"]
        if (g, nm) == old: continue
        v_old = judge(r, *old); v_new = judge(r, g, nm)
        if v_old is not None and v_new is not None and v_old != v_new:
            flips.append((r["id"], v_old, v_new, old, g))
        if old[0] == "ok" and old[1] == exp: ch["right->refused"] += 1
        elif old[0] in ("ok", "relative_ambiguous"): ch["wrong->refused"] += 1
    p2f = [f for f in flips if f[1] == "PASS" and f[2] == "FAIL"]
    f2p = [f for f in flips if f[1] == "FAIL" and f[2] == "PASS"]
    print(f"tau {tau} delta {delta} ratio {ratio}: PASS->FAIL {len(p2f)}, FAIL->PASS {len(f2p)}, changes {ch}")
    if show:
        for f in p2f: print("   ", f)
    return p2f
if __name__ == "__main__":
    print(len(rows), "rows")
    for tau, delta, ratio in ((0.2, None, 0.2), (0.2, 0.03, 0.2), (0.2, 0.025, 0.2), (0.2, 0.02, 0.2), (0.15, None, 0.2)):
        run(tau, delta, ratio, show=True)
