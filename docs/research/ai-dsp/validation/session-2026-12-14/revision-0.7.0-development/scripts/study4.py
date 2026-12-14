"""Development study 4 (Stream D, 14 December 2026): key features for every key record of the development matrices
(original, fresh, dnb, fresh3, fresh7, fresh8, fresh9, fresh10), computed with key/0.5.0-proto (whose decisions key/0.6.0
keeps outside its two new gates): the loud full segments' chroma relative to their strongest pitch class and the file's
chroma shares. Development material only; NEVER fresh11. Writes JSON lines."""
import json, math, sys
import numpy as np
sys.path.insert(0, sys.argv[1])
from scipy.signal import resample_poly
import run_validation as R
from svproto import key as K, spectral

out = open(sys.argv[2], "w")
last = {}

def features(x, sr):
    if sr != K.ANALYSIS_SR:
        g = math.gcd(int(sr), K.ANALYSIS_SR); x = resample_poly(x, K.ANALYSIS_SR // g, int(sr) // g); sr = K.ANALYSIS_SR
    Sm = spectral.stft_mag(x, K.N_FFT, K.HOP); freqs = np.fft.rfftfreq(K.N_FFT, 1.0 / sr)
    hm, _ = spectral.hpss_masks(Sm); SH = Sm * hm
    tun = spectral.tuning_offset_from(SH, freqs)
    cf = spectral.chroma_frames(SH, freqs, tuning_cents=tun, harmonic_weighting=True, octave_exempt=True)
    c = cf.sum(axis=0); tot = float(c.sum())
    per = max(1, int(round(K.SEGMENT_SECONDS * sr / K.HOP)))
    starts = [i for i in range(0, len(cf), per) if i + per <= len(cf)] or [0]
    segs = [cf[i:i + per].sum(axis=0) for i in starts]
    mags = np.array([np.linalg.norm(v) for v in segs])
    rel = [segs[i] / segs[i].max() for i in range(len(segs)) if mags[i] >= 0.1 * mags.max() and segs[i].max() > 0]
    return {"rel": [[round(float(a), 4) for a in v] for v in rel], "share": [float(v) / tot for v in c] if tot > 0 else None}

orig_key = K.detect_key
def key_wrap(x, sr, **k):
    k["version"] = K.V050
    r = orig_key(x, sr, **k); last["key"] = (x, sr, r); return r
orig_rec = R._rec
def rec_wrap(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role="self-check", reason=""):
    orig_rec(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role=role, reason=reason)
    if tid.startswith("KEY") and "key" in last:
        x, sr, r = last.pop("key")
        row = {"id": tid, "verdict": verdict, "expected": str(expected), "tol": str(tol), "role": role, "gate": r.gate, "name": r.name,
               "pair": [[a, b] for a, b, *_ in r.relative_pair]}
        row.update(features(x, sr))
        out.write(json.dumps(row) + "\n"); out.flush()
orig_add = R.V.Report.add
def add_wrap(self, rec):
    orig_add(self, rec)
    if rec.test_id.startswith("KEY") and "key" in last and not rec.test_id.startswith("KEY-TUNING"):
        x, sr, r = last.pop("key")
        row = {"id": rec.test_id, "verdict": rec.verdict, "expected": str(rec.expected), "tol": str(rec.tolerance), "role": rec.role,
               "gate": r.gate, "name": r.name, "pair": [[a, b] for a, b, *_ in r.relative_pair]}
        row.update(features(x, sr))
        out.write(json.dumps(row) + "\n"); out.flush()
K.detect_key, R.V.Report.add = key_wrap, add_wrap
R.CFG.clear(); R.CFG.update(R.VERSION_SETS["0.6.0"])
for fn in (R.validate_key, R.validate_key_fresh, R.validate_key_dnb, R.validate_key_fresh3, R.validate_key_fresh7, R.validate_key_fresh8,
           R.validate_key_fresh9, R.validate_key_fresh10):
    rep = R.V.Report("study4", "study", {})
    fn(rep, False)
    print(fn.__name__, len(rep.records), flush=True)
print("done", flush=True)
