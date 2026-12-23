#!/usr/bin/env python3
"""D-59: the width dragged from 200 % to 0 % in 2 s without a stop. Measures, on what the device got: how many steps of the side are heard and the
longest gap between them, and what each exchange of the sound does to it (a click?).
    measure_sweep.py OUT LIBRARY [--json FILE]     exit 0 only when every row passes
The width never touches the middle M = (L+R)/2, so whatever M does beyond the source's own M is the exchange's doing and nothing else's. And each
channel lies between M and M +- 2 S at every moment: a value outside that is the exchange's doing too. Both limits: 1/1000 of the peak (ADR-0038)."""
import json, sys
from pathlib import Path
import numpy as np
from material import load, db

out, lib = Path(sys.argv[1]), Path(sys.argv[2]); R = 44100; rows, bad = [], 0
def cycle(y):
    """What the engine repeats: the file with its seam of 64 frames cross-faded into its own head."""
    a = np.pi / 2 * (np.arange(64) + 0.5) / 64; return np.r_[y[64:-64], y[-64:] * np.cos(a) + y[:64] * np.sin(a)]
def high(x, n=1024):
    """The highest power above 5 kHz in a window of 23 ms, in dB of full scale: a click is broad, the tones and their cross-fades are not."""
    f = np.fft.rfftfreq(n, 1 / R) > 5000; w = np.hanning(n); return max(db(np.sqrt(np.sum(np.abs(np.fft.rfft(x[i:i + n] * w)[f]) ** 2) * 2) / n * 1.63 + 1e-12) for i in range(0, len(x) - n, n // 4))
for l in (out / "captures.tsv").read_text().splitlines():
    name, file, kind, _ = l.split("\t")
    if kind != "sweep": continue
    cap = np.fromfile(out / "cap" / f"{name}.f32", "<f4").reshape(-1, 2).astype(float); x = load(lib / file)[1]
    m, s = cap.sum(1) / 2, (cap[:, 0] - cap[:, 1]) / 2; M, S = cycle(x.sum(1) / 2), cycle((x[:, 0] - x[:, 1]) / 2)
    # where in the loop the capture begins: its first 0.19 s, middle and side (still at 200 %) together; tones repeat, so of the places that fit
    # equally well the one that fits the whole capture best
    n = 1 << int(np.ceil(np.log2(len(M) + 16384))); score = 0
    for y, Y, q in ((m[:8192], M, 1.0), (s[:8192], S, 2.0)):
        ref = np.resize(Y, len(Y) + 8192) * q; e = np.cumsum(np.r_[0, ref ** 2]); score = score + e[8192:8192 + len(Y)] - e[: len(Y)] - 2 * np.fft.irfft(np.fft.rfft(ref, n) * np.conj(np.fft.rfft(y, n)), n)[: len(Y)] + np.sum(y ** 2)
    at = np.flatnonzero(score < np.min(score) + 1e-3)[:400]
    k = min(at, key=lambda c: int(np.sum(np.abs(m - M[(c + np.arange(len(m))) % len(M)]) > 1e-4))); idx = (k + np.arange(len(m))) % len(M); M, S = M[idx], S[idx]
    # the width at each moment, from the side alone, in windows of 10 ms where the source has a side
    w = 441; g = np.array([np.dot(s[i:i + w], S[i:i + w]) / np.dot(S[i:i + w], S[i:i + w]) if np.dot(S[i:i + w], S[i:i + w]) > 1e-9 * w else np.nan for i in range(0, len(s) - w, w)])
    flat = [(i, g[i]) for i in range(len(g) - 1) if np.isfinite(g[i]) and np.isfinite(g[i + 1]) and abs(g[i] - g[i + 1]) < 2e-3]
    steps = [flat[0]]
    for i, v in flat:
        if abs(v - steps[-1][1]) > 5e-3: steps.append((i, v))
    gaps = [(b[0] - a[0]) * w / R * 1000 for a, b in zip(steps[1:], steps[2:])]; values = [round(v * 100) for _, v in steps]
    # clicks: M against the source's own
    d = m - M; hit = np.flatnonzero(np.abs(d) > 1e-4); parts = np.split(hit, np.flatnonzero(np.diff(hit) > 1000) + 1) if len(hit) else []; tone = np.max(np.abs(M))
    calm = np.ones(len(m), bool)
    for p in parts: calm[max(0, p[0] - 5):p[-1] + 5] = False
    edge = [np.abs(cap[:, i]) - np.maximum(np.abs(M), np.abs(M + q * 2 * S)) for i, q in ((0, 1), (1, -1))]; outside = max(0.0, float(max(np.max(e) for e in edge))); peak2 = float(max(np.max(np.abs(M + 2 * S)), np.max(np.abs(M - 2 * S))))
    r = dict(name=name, outside=outside, channel_peak=peak2, steps=len(steps) - 1, values=values, longest_gap_ms=max(gaps, default=float("nan")), last=float(np.nanmedian(g[-20:])), exchanges_seen=len(parts), middle_peak=float(tone),
             largest_deviation=float(np.max(np.abs(d))), deviation_ms=float(np.median([(p[-1] - p[0] + 1) / R * 1000 for p in parts])) if parts else 0.0,
             largest_step=float(np.max(np.abs(np.diff(m)))), own_largest_step=float(np.max(np.abs(np.diff(M)))), between_exchanges=float(np.max(np.abs(d[calm]))),
             above_5k=high(m), above_5k_source=high(M)); rows.append(r)
    ok = r["last"] < 1e-3 and values == sorted(values, reverse=True) and (not name.startswith("sweep") or name == "sweep-5min" or r["steps"] >= 10) and r["between_exchanges"] < 1e-4 and r["largest_deviation"] <= tone / 1000 and outside <= peak2 / 1000; bad += not ok
    print("PASS" if ok else "FAIL", f"{name}: {r['steps']} steps of the side on the way from {values[0]} to {values[-1]} %, longest gap {r['longest_gap_ms']:.0f} ms; values {values}")
    print("     ", f"{name}: {len(parts)} exchanges change the middle, for {r['deviation_ms']:.1f} ms each, by at most {r['largest_deviation']:.4f} = {100 * r['largest_deviation'] / tone:.0f} % of its peak {tone:.3f}; "
          f"largest step between two samples {r['largest_step']:.4f} (the sound's own: {r['own_largest_step']:.4f}); above 5 kHz {r['above_5k']:.1f} dB (its own: {r['above_5k_source']:.1f}); elsewhere {r['between_exchanges']:.1e}")
    print("     ", f"{name}: highest value of a channel beyond what 0 to 200 % can give at that moment: {outside:.5f} = {100 * outside / peak2:.1f} % of the peak {peak2:.3f}")
if "--json" in sys.argv: Path(sys.argv[sys.argv.index("--json") + 1]).write_text(json.dumps(rows, indent=1) + "\n")
print(f"{len(rows)} sweeps, {bad} FAIL"); sys.exit(1 if bad or len(rows) < 6 else 0)
