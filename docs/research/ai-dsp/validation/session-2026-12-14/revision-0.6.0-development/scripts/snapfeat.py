"""Development (F-D22, tempo/0.6.0 variants): per-case snap evidence on the excerpt null (seeds 67100+) and the loop set
(67500+) of snapnull.py, plus fresh9's sparse loops (development since 14 December) and fresh4/fresh5 chopped and
half-time loops are covered by the matrix runs. Writes one JSON line per case."""
import json, sys
import numpy as np
sys.path.insert(0, sys.argv[1])
from scipy.signal import find_peaks
from svproto import signals as S, tempo as T

def features(x, sr, truth, kind, name):
    r5 = T.estimate_tempo(x, sr, version=T.V050)
    out = {"name": name, "kind": kind, "truth": truth, "v050_gate": r5.gate, "v050_bpm": r5.bpm, "v050_snapped": bool(r5.snapped)}
    if r5.gate != "ok":
        return out
    est = r5.unsnapped_bpm if r5.snapped else r5.bpm
    dur = len(x) / sr
    best = None
    for n in T.LOOP_BEATS:
        b = 60.0 * n / dur
        rel = abs(est - b) / b
        if rel <= T.SNAP_TOLERANCE and (best is None or rel < best[0]):
            best = (rel, n, b)
    if best is None:
        return out
    rel, n, b = best
    out.update(n=n, b=b, rel=rel, seam=T.seam_correlation(x, sr, b, n))
    if n >= 16:
        out["phrase_seam"] = T.seam_correlation(x, sr, b, n, bars_back=2)
    env, fps = T.onset_strength(x, sr)
    top = float(np.percentile(env, 99))
    pk, _ = find_peaks(env, height=0.3 * top if top > 0 else 1.0, distance=max(1, int(0.05 * fps)))
    flags = T.hit_flags(x, sr, pk)
    times = np.array([T.frame_time(p) for p, f in zip(pk, flags) if f])
    out["hits"] = int(len(times))
    if len(times):
        out["align"] = T._grid_alignment(times, 15.0 / b)
    return out

rng = np.random.default_rng(67000)
pats = ["jungle_a", "jungle_b", "rolled", "halftime"] + list(S.FRESH4_PATTERNS) + list(S.FRESH5_PATTERNS) + list(S.FRESH6_PATTERNS) \
    + list(S.FRESH8_PATTERNS) + list(S.FRESH9_PATTERNS)
kits = list(S.FRESH5_KITS) + list(S.FRESH6_KITS) + list(S.FRESH8_KITS) + list(S.FRESH9_KITS)
for i in range(200):                     # the same draws as snapnull.py
    pat = pats[i % len(pats)]; bpm = float(rng.uniform(156, 175)); sr = int(rng.choice([44100, 48000]))
    kit = kits[int(rng.integers(0, len(kits)))]
    loop = S.jungle_break(bpm, 8, sr, pat, seed=67100 + i, kit=kit)
    beat = 60.0 / bpm
    nb = int(rng.choice([8, 16]))
    e = float(rng.choice([-1, 1]) * rng.choice([0.0005, 0.001, 0.002, 0.003, 0.005, 0.008, 0.012, 0.015]))
    off = 0.0 if i % 3 == 0 else float(rng.uniform(0.05, 4 * beat))
    x = loop[int(off * sr): int(off * sr) + int(nb * beat * (1 + e) * sr)]
    print(json.dumps(features(x, sr, bpm, "excerpt", f"exc-{i}-{pat}-e{e}-off{off:.2f}")), flush=True)
for i in range(120):
    pat = pats[i % len(pats)]; bpm = float(rng.uniform(156, 175)); sr = int(rng.choice([44100, 48000]))
    bars = int(rng.choice([2, 4]))
    x = S.jungle_break(bpm, bars, sr, pat, seed=67500 + i, kit=kits[int(rng.integers(0, len(kits)))])
    print(json.dumps(features(x, sr, bpm, "loop", f"loop-{i}-{pat}-{bars}bar")), flush=True)
kits9 = S.FRESH9_KITS
seed, k = 19500, 0
for pat in ("kd9_a", "kd9_b", "kdg9_a", "kd1h9_a"):
    for bpm in (158.5, 163, 167, 171.5, 174.5):
        k += 1; seed += 1; sr = 48000 if k % 2 else 44100
        print(json.dumps(features(S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kits9[k % 3]), sr, bpm, "loop9", f"f9-S2-{pat}-{bpm}")), flush=True)
for pat in ("kd9_a", "kd9_b", "kdg9_a", "kd1h9_a"):
    for bpm in (160, 169.5):
        k += 1; seed += 1
        print(json.dumps(features(S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kits9[k % 3]), 44100, bpm, "loop9", f"f9-S4-{pat}-{bpm}")), flush=True)
