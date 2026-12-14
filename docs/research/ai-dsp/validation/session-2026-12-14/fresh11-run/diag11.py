"""Post-run diagnosis on fresh11 (used since its single run at 16d6128): which tempo/0.7.0 rule decided the failing SPARSE4
loops, and what tempo/0.6.0 does with them. Nothing is tuned on it for set 0.7.0."""
import sys
sys.path.insert(0, sys.argv[1])
from svproto import signals as S, tempo as T
kits = S.FRESH11_KITS
seed, k = 23500, 0
cases = {}
for pat in ("kd11_a", "kd11_b", "kdg11_a", "kd1h11_a"):
    for bpm in (155.5, 159, 162, 166.5, 170.5):
        k += 1; seed += 1
        sr = 48000 if k % 2 else 44100
        cases[f"SPARSE2-{pat}-{bpm:g}"] = (S.jungle_break(bpm, 2, sr, pat, seed=seed, kit=kits[k % 3]), sr, bpm)
for pat in ("kd11_a", "kd11_b", "kdg11_a", "kd1h11_a"):
    for bpm in (157.5, 164.5):
        k += 1; seed += 1
        cases[f"SPARSE4-{pat}-{bpm:g}"] = (S.jungle_break(bpm, 4, 44100, pat, seed=seed, kit=kits[k % 3]), 44100, bpm)
for name, (x, sr, bpm) in cases.items():
    a = T.estimate_tempo(x, sr, version=T.V060); b = T.estimate_tempo(x, sr, version=T.V070)
    if a.snapped != b.snapped or "SPARSE4" in name:
        print(f"{name:26s} 0.6.0 {a.gate} {a.bpm} snapped {a.snapped} seam {a.seam_correlation} phrase {a.phrase_seam} | 0.7.0 snapped {b.snapped} vetoed {b.snap_vetoed} phase {b.grid_phase}")
print("done")
