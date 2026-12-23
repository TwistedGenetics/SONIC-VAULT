#!/usr/bin/env python3
"""D-59 section 2: measures what the app's width self-test kept of the device's two channels, against the signals' own formula, outside the app.
    measure_width_output.py OUT LIBRARY [--json FILE]     exit 0 only when every row passes
Expected, from the source file alone: M = (L+R)/2 as it is, S = (L-R)/2 times the width. 'width' captures are lined up with that and compared sample
by sample; 'steady' ones (a loop, a held key) by their middle and side level."""
import json, sys
from pathlib import Path
import numpy as np
from material import load, figures, db

LIMIT, LEVEL = 2.0 ** -20, 0.1            # full scale; dB
out, lib = Path(sys.argv[1]), Path(sys.argv[2]); rows = []
def row(ok, name, what, **k): rows.append(dict(ok=bool(ok), name=name, what=what, **k)); print(("PASS" if ok else "FAIL"), name + ":", what)
def expected(file, w):
    x = load(lib / file)[1]; m, s = (x[:, 0] + x[:, 1]) / 2, (x[:, 0] - x[:, 1]) / 2; return np.stack([m + w / 100 * s, m - w / 100 * s], 1)
def line_up(cap, ref):
    n = 1 << int(np.ceil(np.log2(len(cap) + len(ref)))); c = np.fft.irfft(np.fft.rfft(cap.sum(1) + cap[:, 0], n) * np.conj(np.fft.rfft(ref.sum(1) + ref[:, 0], n)), n)
    k = int(np.argmax(c)); return k if k < n // 2 else k - n
def windows(x, n=882): return [x[i:i + n] for i in range(0, len(x) - n, n)]
level = lambda x: float(np.sqrt(np.mean(x ** 2)))
got, box = {}, {}
def whole_loops(x, shortest=4000):
    """The capture cut to whole turns of its loop, so that what is measured does not depend on where in the loop it began: the shortest shift at which
    the sound repeats itself (correlation over 0.99). Everything, when it does not repeat within the capture."""
    y = x[:, 0] * 1.1 + x[:, 1]; n = len(y); c = np.fft.irfft(np.abs(np.fft.rfft(y, 2 * n)) ** 2)[:n]; e = np.concatenate([[0], np.cumsum(y ** 2)])
    k = np.arange(shortest, n - shortest); r = c[k] / np.sqrt(np.maximum(e[n - k] * (e[n] - e[k]), 1e-18)); same = np.flatnonzero(r > 0.99)
    if len(same) == 0: return x
    first = same[same < same[0] + 200]; turn = int(k[first[np.argmax(r[first])]]); return x[: n // turn * turn]
def fingerprint(x):
    """What a loop sounds like, wherever in it the capture began: the level's spread over time and the power in octave bands, of middle and side, in dB."""
    x = whole_loops(x); out_ = []
    for y in ((x[:, 0] + x[:, 1]) / 2, (x[:, 0] - x[:, 1]) / 2):
        q = np.sort([level(c) for c in windows(y, 441)]); out_ += [max(-60.0, db(v)) for v in np.percentile(q, (10, 30, 50, 70, 90))]
        p = np.mean([np.abs(np.fft.rfft(c * np.hanning(4096))) ** 2 for c in (y[i:i + 4096] for i in range(0, len(y) - 4096, 512))], 0) / 4096 ** 2 * 5.33; f = np.fft.rfftfreq(4096, 1 / 44100)
        out_ += [max(-60.0, 10 * np.log10(np.sum(p[(f >= lo) & (f < 2 * lo)]) + 1e-12)) for lo in (125, 250, 500, 1000, 2000, 4000)]
    return np.array(out_)
for l in (out / "captures.tsv").read_text().splitlines():
    name, file, kind, w = l.split("\t")
    if kind == "sweep": continue      # measure_sweep.py
    w = float(w); cap = np.fromfile(out / "cap" / f"{name}.f32", "<f4").reshape(-1, 2).astype(np.float64); f = figures(cap[:, 0], cap[:, 1]); over = int(np.sum(np.abs(cap) > 1))
    if kind in ("width", "original"):
        ref = expected(file, w); k = line_up(cap, ref); a = cap[max(0, k):k + len(ref)] if k >= 0 else cap; b = ref[max(0, -k):][: len(a)]; a = a[: len(b)]; skip = 441       # the engine's own 5 ms fade at a start
        d = float(np.max(np.abs(a[skip:-skip] - b[skip:-skip]))) if len(a) > 4 * skip else np.inf; got[name] = a
        row(d <= LIMIT and len(b) >= len(ref) - 512, name, f"device output is the formula at {w:g} %: largest difference {d:.2e}; side {f['side']:.1f} dB, side/mid {f['ratio']:.1f} dB, correlation {f['corr']:.3f}, L-R {f['diff']:.1f} dB, peak {f['peak']:.1f} dBFS, {over} samples above full scale", **f, over=over, difference=d)
        if w == 0: row(np.array_equal(cap[:, 0], cap[:, 1]), name, "0 %: left and right are the same, sample for sample")
        e = out / "exp" / f"{name}.wav"
        if e.exists():
            x = load(e)[1]; d2 = float(np.max(np.abs(x[: len(b)][skip:-skip] - a[skip:-skip]))); row(len(x) == len(ref) and d2 <= LIMIT, name, f"the exported file is what the device got: largest difference {d2:.2e}")
    elif kind == "ratio":      # any place in a long loop: the side against the source's own, over the same second
        m, s = (cap[:, 0] + cap[:, 1]) / 2, (cap[:, 0] - cap[:, 1]) / 2; x = expected(file, 100); M, S = (x[:, 0] + x[:, 1]) / 2, (x[:, 0] - x[:, 1]) / 2
        n = 1 << int(np.ceil(np.log2(len(M) + len(m)))); k = int(np.argmax(np.fft.irfft(np.fft.rfft(M, n) * np.conj(np.fft.rfft(m, n)), n)[: len(M) - len(m)])); q = S[k:k + len(s)]; g = float(np.dot(s, q) / np.dot(q, q))
        row(abs(g - w / 100) < 1e-3, name, f"the last value of the drag is what plays: the side is {g:.4f} of the original's")
    elif kind.startswith("box-"): box.setdefault(name.rsplit("-", 1)[0], {})[kind[4:]] = fingerprint(cap)
    elif kind == "identical": row(f["mid"] > -60 and np.array_equal(cap[:, 0], cap[:, 1]), name, f"0 % beside another stage: left and right are the same, sample for sample (level {f['mid']:.1f} dB)")
    else:
        r = expected(file, 100); want = [level((r[:, 0] + r[:, 1])[20000:40000] / 2), level((r[:, 0] - r[:, 1])[20000:40000] / 2) * w / 100]
        q = [(level((c[:, 0] + c[:, 1]) / 2), level((c[:, 0] - c[:, 1]) / 2)) for c in windows(cap)]; q = [v for v in q if v[0] > want[0] / 2] or [(0.0, 0.0)]; m, s = np.median([v[0] for v in q]), np.median([v[1] for v in q])
        ok = abs(db(m) - db(want[0])) < LEVEL and (s < 1e-6 if want[1] == 0 else s > 0 and abs(db(s) - db(want[1])) < LEVEL)
        row(ok, name, f"middle {db(m):.2f} dB (expected {db(want[0]):.2f}), side {db(s):.2f} dB (expected {db(want[1]):.2f})", mid=db(m), side=db(s))
for name, b in box.items():
    d = lambda p, q: float(np.sqrt(np.mean((b[p] - b[q]) ** 2))); there, back, all_ = d("held", "after"), d("held", "before"), d("before", "after")
    row(all_ > 1 and there < back / 2, name, f"heard while the mouse is still down: the drag changes the sound by {all_:.1f} dB; while held it is {there:.1f} dB from the final sound and {back:.1f} dB from the earlier one", box=True)
for w in (0, 25, 50, 150, 200):
    for i in ("W1", "W2", "W3", "W5"):
        a, b = got.get(f"{i}-{w}"), got.get(f"{i}-100")
        if a is None or b is None: row(False, f"{i}-{w}", "no capture"); continue
        n = min(len(a), len(b)); s, s1 = (a[441:n, 0] - a[441:n, 1]) / 2, (b[441:n, 0] - b[441:n, 1]) / 2; g = float(np.dot(s, s1) / np.dot(s1, s1)); row(abs(g - w / 100) < 1e-4, f"{i}-{w}", f"the side is {g:.5f} of the original's")
o, h = got.get("W1-original"), got.get("W1-100"); row(o is not None and h is not None and len(o) == len(h) and np.array_equal(o[441:-441], h[441:-441]), "W1-100", "100 % is the original bit for bit at the device")
d = out / "drag" / "W1-200.wav"
if d.exists(): x = load(d)[1]; e = expected("W1 Tones.wav", 200); row(len(x) == len(e) and float(np.max(np.abs(x - e))) <= 2.0 ** -21, "drag", f"the file dragged out is the formula at 200 % (24 bit, dithered): largest difference {float(np.max(np.abs(x - e))):.2e}")
else: row(False, "drag", "no file")
if "--json" in sys.argv: Path(sys.argv[sys.argv.index("--json") + 1]).write_text(json.dumps(rows, indent=1, default=float) + "\n")
bad = [r for r in rows if not r["ok"]]; print(f"{len(rows)} rows, {len(bad)} FAIL"); sys.exit(1 if bad or not rows else 0)
