"""Development null and recall study for tempo/0.7.0-proto (F-D28) against 0.6.0; the draws of snapnull.py (F-D22). Excerpts (must not be reported as an exact tempo
unless it is exact) and loops built from development patterns (fresh4 to fresh9; never fresh10's). Seeds 67000+."""
import sys
import numpy as np
sys.path.insert(0, sys.argv[1])
from svproto import signals as S, tempo as T

rng = np.random.default_rng(67000)
pats = ["jungle_a", "jungle_b", "rolled", "halftime"] + list(S.FRESH4_PATTERNS) + list(S.FRESH5_PATTERNS) + list(S.FRESH6_PATTERNS) \
    + list(S.FRESH8_PATTERNS) + list(S.FRESH9_PATTERNS)
kits = list(S.FRESH5_KITS) + list(S.FRESH6_KITS) + list(S.FRESH8_KITS) + list(S.FRESH9_KITS)
res = {v: {"exc_false_exact": 0, "exc_snapped_exact": 0, "exc_n": 0, "loop_exact": 0, "loop_n": 0, "loop_wrong": 0, "vetoed": 0} for v in (T.V060, T.V070)}
detail = []
for i in range(200):
    pat = pats[i % len(pats)]; bpm = float(rng.uniform(156, 175)); sr = int(rng.choice([44100, 48000]))
    kit = kits[int(rng.integers(0, len(kits)))]
    loop = S.jungle_break(bpm, 8, sr, pat, seed=67100 + i, kit=kit)
    beat = 60.0 / bpm
    nb = int(rng.choice([8, 16]))
    e = float(rng.choice([-1, 1]) * rng.choice([0.0005, 0.001, 0.002, 0.003, 0.005, 0.008, 0.012, 0.015]))
    off = 0.0 if i % 3 == 0 else float(rng.uniform(0.05, 4 * beat))
    L = nb * beat * (1 + e)
    x = loop[int(off * sr): int(off * sr) + int(L * sr)]
    for v in (T.V060, T.V070):
        r = T.estimate_tempo(x, sr, version=v)
        c = res[v]; c["exc_n"] += 1
        c["vetoed"] += bool(getattr(r, "snap_vetoed", False))
        if r.gate == "ok" and r.snapped:
            if abs(r.bpm - bpm) > 0.01:
                c["exc_false_exact"] += 1
                detail.append((v, "excerpt", pat, round(bpm, 2), nb, e, round(off, 2), round(r.bpm, 3), r.phrase_evidence, getattr(r, "regression_bpm", None),
                               r.seam_correlation, getattr(r, "phrase_seam", None), getattr(r, "phrase_alignment", None)))
            else:
                c["exc_snapped_exact"] += 1
for i in range(120):
    pat = pats[i % len(pats)]; bpm = float(rng.uniform(156, 175)); sr = int(rng.choice([44100, 48000]))
    bars = int(rng.choice([2, 4]))
    x = S.jungle_break(bpm, bars, sr, pat, seed=67500 + i, kit=kits[int(rng.integers(0, len(kits)))])
    for v in (T.V060, T.V070):
        r = T.estimate_tempo(x, sr, version=v)
        c = res[v]; c["loop_n"] += 1
        c["vetoed"] += bool(getattr(r, "snap_vetoed", False))
        if r.gate == "ok" and not r.snapped and v == T.V070:
            detail.append((v, "loop-not-exact", pat, round(bpm, 3), bars, round(r.bpm, 3), getattr(r, "regression_bpm", None), r.seam_correlation))
        ok = r.gate == "ok" and r.snapped and abs(r.bpm - bpm) <= 0.01
        c["loop_exact"] += ok
        if r.gate == "ok" and r.snapped and not ok:
            c["loop_wrong"] += 1
for v, c in res.items():
    print(v, c)
for d in detail:
    print(d)
