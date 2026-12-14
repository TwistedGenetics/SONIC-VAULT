"""Development study for the revision after set 0.6.0 (Stream D, 14 December 2026). Development material only: fresh8,
fresh9 and fresh10 (all used), the stress null and loops of seeds 67000+ (snapnull.py's draws). NEVER fresh11.
Writes JSON lines: kind key|root|tempo with the evidence each candidate rule needs."""
import json, math, sys
import numpy as np
sys.path.insert(0, sys.argv[1])
from scipy.signal import find_peaks, resample_poly
import run_validation as R
from svproto import key as K, pitch as P, signals as S, spectral, tempo as T

out = open(sys.argv[2], "w")
last = {}

# ---- key: scale-fit margins and per-segment pitch-class sets ----
MAJ, MIN = K.MAJOR_SCALE, K.MINOR_SCALE
def key_features(x, sr):
    if sr != K.ANALYSIS_SR:
        g = math.gcd(int(sr), K.ANALYSIS_SR); x = resample_poly(x, K.ANALYSIS_SR // g, int(sr) // g); sr = K.ANALYSIS_SR
    Sm = spectral.stft_mag(x, K.N_FFT, K.HOP); freqs = np.fft.rfftfreq(K.N_FFT, 1.0 / sr)
    hm, _ = spectral.hpss_masks(Sm); SH = Sm * hm
    tun = spectral.tuning_offset_from(SH, freqs)
    cf = spectral.chroma_frames(SH, freqs, tuning_cents=tun, harmonic_weighting=True, octave_exempt=True)
    c = cf.sum(axis=0); tot = float(c.sum())
    outs = {}
    for t in range(12):
        for m, sc in (("major", MAJ), ("minor", MIN)):
            s = {(t + d) % 12 for d in sc}
            outs[f"{t}{m[0]}"] = float(sum(v for k, v in enumerate(c) if k not in s)) / tot
    per = max(1, int(round(K.SEGMENT_SECONDS * sr / K.HOP)))
    segsets = []
    for frac in (0.5, 0.35):
        sets = []
        for i in range(0, len(cf), per):
            if i + per > len(cf): break
            v = cf[i:i + per].sum(axis=0)
            if np.linalg.norm(v) <= 0: continue
            sets.append(sorted(int(k) for k in np.nonzero(v >= frac * v.max())[0]))
        segsets.append(sets)
    mags = [float(np.linalg.norm(cf[i:i + per].sum(axis=0))) for i in range(0, len(cf), per) if i + per <= len(cf)]
    return {"outs": outs, "segsets50": segsets[0], "segsets35": segsets[1], "segmags": mags, "chroma": [float(v / c.max()) for v in c]}

orig_key = K.detect_key
def key_wrap(x, sr, **k):
    r = orig_key(x, sr, **k); last["key"] = (x, sr, r); return r
orig_root = P.root_note
def root_wrap(x, sr, **k):
    r = orig_root(x, sr, **k); last["root"] = (x, sr, r); return r
orig_tempo = T.estimate_tempo
def tempo_wrap(x, sr, **k):
    r = orig_tempo(x, sr, **k); last["tempo"] = (x, sr, r); return r

def tempo_features(x, sr, r):
    dur = len(x) / sr
    est = r.unsnapped_bpm if (r.gate == "ok" and r.snapped) else r.bpm
    f = {"gate": r.gate, "bpm": r.bpm, "snapped": bool(r.snapped), "est": est, "seam": r.seam_correlation,
         "phrase_seam": getattr(r, "phrase_seam", None), "dur": dur, "onsets": r.onsets, "hits": r.hits}
    env, fps = T.onset_strength(x, sr)
    top = float(np.percentile(env, 99))
    pk, _ = find_peaks(env, height=0.3 * top if top > 0 else 1.0, distance=max(1, int(0.05 * fps)))
    if len(pk) < 4: return f
    flags = T.hit_flags(x, sr, pk)
    # sub-frame peak times by parabolic interpolation of the onset envelope
    def sub(p):
        if 0 < p < len(env) - 1:
            a, b, c = env[p - 1], env[p], env[p + 1]; d = a - 2 * b + c
            return T.frame_time(p + (0.5 * (a - c) / d if d != 0 else 0.0))
        return T.frame_time(p)
    times = np.array([sub(p) for p, fl in zip(pk, flags) if fl])
    f["first_hit"] = float(times[0]) if len(times) else None
    for n in T.LOOP_BEATS:
        b = 60.0 * n / dur
        if not (T.PREFERRED_LO <= b < 2 * T.PREFERRED_LO): continue
        Pp = 15.0 / b
        if len(times) < 4: continue
        ang = 2 * np.pi * (times % Pp) / Pp
        phi = (np.angle(np.mean(np.exp(1j * ang))) % (2 * np.pi)) / (2 * np.pi) * Pp
        kk = np.round((times - phi) / Pp)
        if len(set(kk)) < 4: continue
        A = np.vstack([np.ones_like(kk), kk]).T
        coef, res, *_ = np.linalg.lstsq(A, times, rcond=None)
        resid = times - A @ coef
        f.setdefault("loops", []).append({"n": n, "b": b, "reg_bpm": 15.0 / coef[1], "rms_ms": float(np.sqrt(np.mean(resid ** 2)) * 1000),
                                         "max_ms": float(np.max(np.abs(resid)) * 1000), "align": float(np.mean(np.abs(resid) <= 0.015)),
                                         "seam1": T.seam_correlation(x, sr, b, n), "seam2": T.seam_correlation(x, sr, b, n, bars_back=2) if n >= 16 else None})
    return f

orig_rec = R._rec
def rec_wrap(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role="self-check", reason=""):
    orig_rec(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role=role, reason=reason)
    row = {"id": tid, "verdict": verdict, "role": role, "expected": expected if not isinstance(expected, float) else expected, "measured": str(measured)}
    if tid.startswith("KEY") and "key" in last:
        x, sr, r = last.pop("key"); row.update(kind="key", gate=r.gate, name=r.name, **key_features(x, sr))
    elif tid.startswith("ROOT") and "root" in last and not tid.endswith("-CANDIDATES"):
        x, sr, r = last["root"]
        Pp = P.partials(x[: int(P.MAX_SECONDS * sr)], sr); fc = P.series_centre(Pp)
        row.update(kind="root", gate=r.gate, root=r.root_midi, settled=r.settled_hz, centre=fc,
                   centre_ex60=P.explained(Pp, fc, 60.0) if fc else None, flat=P.spectral_flatness(x[: int(P.MAX_SECONDS * sr)], sr),
                   octave=r.octave.verdict if r.octave else None, poly=r.poly.verdict if r.poly else None)
    elif tid.startswith("TEMPO") and "tempo" in last:
        x, sr, r = last.pop("tempo"); row.update(kind="tempo", **tempo_features(x, sr, r))
    else:
        return
    out.write(json.dumps(row, default=float) + "\n"); out.flush()

K.detect_key, P.root_note, T.estimate_tempo, R._rec = key_wrap, root_wrap, tempo_wrap, rec_wrap
R.CFG.clear(); R.CFG.update(R.VERSION_SETS["0.6.0"])
for m, fns in (("fresh10", (R.validate_tempo_fresh10,)),
               ("fresh9", (R.validate_tempo_fresh9,)), ("fresh8", (R.validate_tempo_fresh8,))):
    for fn in fns:
        rep = R.V.Report(m, "study", {})
        fn(rep, False)
        print(m, fn.__name__, len(rep.records), flush=True)
# the stress null and loop set of snapnull.py (same draws), tempo only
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
    out.write(json.dumps({"id": f"NULL-exc-{i}-{pat}-e{e}-off{off:.2f}", "kind": "tempo", "null": True, "truth": bpm, "e": e, "off": off,
                          **tempo_features(x, sr, r)}, default=float) + "\n")
for i in range(120):
    pat = pats[i % len(pats)]; bpm = float(rng.uniform(156, 175)); sr = int(rng.choice([44100, 48000]))
    bars = int(rng.choice([2, 4]))
    x = S.jungle_break(bpm, bars, sr, pat, seed=67500 + i, kit=kits[int(rng.integers(0, len(kits)))])
    r = orig_tempo(x, sr, version=T.V060)
    out.write(json.dumps({"id": f"NULL-loop-{i}-{pat}-{bars}bar", "kind": "tempo", "loopset": True, "truth": bpm,
                          **tempo_features(x, sr, r)}, default=float) + "\n")
print("done", flush=True)
