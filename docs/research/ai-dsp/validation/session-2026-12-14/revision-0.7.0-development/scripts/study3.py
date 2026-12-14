"""Development study 3 (Stream D, 14 December 2026): the grid phase of the hits for every snapped tempo, relative to the
file start, on every development matrix's tempo section (original, fresh, dnb, fresh4 to fresh10) and the stress null and
loop set (snapnull draws). Development material only; NEVER fresh11. Writes JSON lines."""
import json, sys
import numpy as np
sys.path.insert(0, sys.argv[1])
from scipy.signal import find_peaks
import run_validation as R
from svproto import signals as S, tempo as T

out = open(sys.argv[2], "w")
last = {}

def phase_features(x, sr, b):
    env, fps = T.onset_strength(x, sr)
    top = float(np.percentile(env, 99))
    pk, _ = find_peaks(env, height=0.3 * top if top > 0 else 1.0, distance=max(1, int(0.05 * fps)))
    flags = T.hit_flags(x, sr, pk)
    times = []
    for p, f in zip(pk, flags):
        if not f: continue
        j = float(p)
        if 0 < p < len(env) - 1:
            a, bb, c = env[p - 1], env[p], env[p + 1]; d = a - 2 * bb + c
            if d != 0: j += 0.5 * (a - c) / d
        times.append(T.frame_time(j))
    times = np.array(times)
    step = 15.0 / b
    res = {"n_hits": int(len(times))}
    if len(times) < 2: return res
    inner = times[times > 0.03]                  # leave out the onset at the very start (a cut excerpt's own edge)
    for nm, t in (("all", times), ("inner", inner)):
        if len(t) < 2: continue
        z = np.mean(np.exp(2j * np.pi * t / step))
        phi = float(np.angle(z)) / (2 * np.pi) * step
        res[f"phi_{nm}_ms"] = phi * 1000.0
        res[f"R_{nm}"] = float(abs(z))
    res["step_ms"] = step * 1000.0
    return res

orig_tempo = T.estimate_tempo
def tempo_wrap(x, sr, **k):
    r = orig_tempo(x, sr, **k); last["tempo"] = (x, sr, r); return r
orig_rec = R._rec
def rec_wrap(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role="self-check", reason=""):
    orig_rec(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role=role, reason=reason)
    if tid.startswith("TEMPO") and "tempo" in last:
        x, sr, r = last.pop("tempo")
        row = {"id": tid, "verdict": verdict, "expected": str(expected), "gate": r.gate, "bpm": r.bpm, "snapped": bool(r.snapped),
               "loop_evidence": bool(r.loop_evidence), "sparse": bool(r.sparse_loop), "est": r.unsnapped_bpm}
        if r.gate == "ok" and r.snapped:
            row.update(phase_features(x, sr, r.bpm))
        out.write(json.dumps(row) + "\n"); out.flush()
R.CFG.clear(); R.CFG.update(R.VERSION_SETS["0.6.0"])
T.estimate_tempo, R._rec = tempo_wrap, rec_wrap
for fn in (R.validate_tempo, R.validate_tempo_fresh, R.validate_tempo_dnb, R.validate_tempo_fresh4, R.validate_tempo_fresh5,
           R.validate_tempo_fresh6, R.validate_tempo_fresh7, R.validate_tempo_fresh8, R.validate_tempo_fresh9, R.validate_tempo_fresh10):
    rep = R.V.Report("study3", "study", {})
    fn(rep, False)
    print(fn.__name__, len(rep.records), flush=True)
rng = np.random.default_rng(67000)
pats = ["jungle_a", "jungle_b", "rolled", "halftime"] + list(S.FRESH4_PATTERNS) + list(S.FRESH5_PATTERNS) + list(S.FRESH6_PATTERNS) \
    + list(S.FRESH8_PATTERNS) + list(S.FRESH9_PATTERNS)
kits = list(S.FRESH5_KITS) + list(S.FRESH6_KITS) + list(S.FRESH8_KITS) + list(S.FRESH9_KITS)
for i in range(200):
    pat = pats[i % len(pats)]; bpm = float(rng.uniform(156, 175)); sr = int(rng.choice([44100, 48000]))
    kit = kits[int(rng.integers(0, len(kits)))]
    loop = S.jungle_break(bpm, 8, sr, pat, seed=67100 + i, kit=kit)
    beat = 60.0 / bpm; nb = int(rng.choice([8, 16]))
    e = float(rng.choice([-1, 1]) * rng.choice([0.0005, 0.001, 0.002, 0.003, 0.005, 0.008, 0.012, 0.015]))
    off = 0.0 if i % 3 == 0 else float(rng.uniform(0.05, 4 * beat))
    x = loop[int(off * sr): int(off * sr) + int(nb * beat * (1 + e) * sr)]
    r = orig_tempo(x, sr, version=T.V060)
    row = {"id": f"NULL-exc-{i}-{pat}-e{e}-off{off:.2f}", "null": True, "truth": bpm, "e": e, "off": off, "gate": r.gate, "bpm": r.bpm,
           "snapped": bool(r.snapped), "loop_evidence": bool(r.loop_evidence), "sparse": bool(r.sparse_loop)}
    if r.gate == "ok" and r.snapped: row.update(phase_features(x, sr, r.bpm))
    out.write(json.dumps(row) + "\n")
for i in range(120):
    pat = pats[i % len(pats)]; bpm = float(rng.uniform(156, 175)); sr = int(rng.choice([44100, 48000]))
    bars = int(rng.choice([2, 4]))
    x = S.jungle_break(bpm, bars, sr, pat, seed=67500 + i, kit=kits[int(rng.integers(0, len(kits)))])
    r = orig_tempo(x, sr, version=T.V060)
    row = {"id": f"NULL-loop-{i}-{pat}-{bars}bar", "loopset": True, "truth": bpm, "gate": r.gate, "bpm": r.bpm, "snapped": bool(r.snapped),
           "loop_evidence": bool(r.loop_evidence), "sparse": bool(r.sparse_loop)}
    if r.gate == "ok" and r.snapped: row.update(phase_features(x, sr, r.bpm))
    out.write(json.dumps(row) + "\n")
print("done", flush=True)
