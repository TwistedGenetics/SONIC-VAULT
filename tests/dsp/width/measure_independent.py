#!/usr/bin/env python3
"""D-63 (Review 06, finding 1): what the device got of the truly wide sound (left and right share nothing), sample by sample against its file, without
any code of the app.   measure_independent.py OUT FILE [--json FILE] [--dsp-lab-bin DIR]     exit 0 only when every row passes
M = (L + R) / 2 and S = (L - R) / 2 of the FILE; a width w is M + w S and M - w S. Device and file run at 48 kHz, so nothing is resampled.
With --dsp-lab-bin, DSP-Lab, unchanged and with its default configuration, measures the levels of one whole loop: of left and right as the device got
them, and of two files whose channels are the middle and the side (it has no stereo measurement of its own: LIM-12). Expected values: the file's."""
import json, math, struct, subprocess, sys
from pathlib import Path
import numpy as np
from material import load
out, src = Path(sys.argv[1]), Path(sys.argv[2]); rows, bad = [], 0; LIMIT = 1e-6
opt = lambda k: Path(sys.argv[sys.argv.index(k) + 1]) if k in sys.argv else None
def note(ok, name, text): global bad; bad += not ok; print("PASS" if ok else "FAIL", f"{name}: {text}")
def cycle(y): a = np.pi / 2 * (np.arange(64) + 0.5) / 64; return np.r_[y[64:-64], y[-64:] * np.cos(a) + y[:64] * np.sin(a)]    # what Repeat repeats: the seam of 64 frames
rate, x = load(src); assert rate == 48000 and x.shape[1] == 2; M0, S0 = cycle((x[:, 0] + x[:, 1]) / 2), cycle((x[:, 0] - x[:, 1]) / 2); N = len(M0)
rms = lambda y: float(np.sqrt(np.mean(y ** 2))); db = lambda v: 20 * math.log10(v) if v > 0 else -math.inf
def place(m):
    """Where in the loop a capture begins, from its middle, which no width changes."""
    n = 1 << math.ceil(math.log2(N + 40000)); y = m[:16384]; ref = np.resize(M0, N + 16384); e = np.cumsum(np.r_[0, ref ** 2])
    return int(np.argmin(e[16384:16384 + N] - e[:N] - 2 * np.fft.irfft(np.fft.rfft(ref, n) * np.conj(np.fft.rfft(y, n)), n)[:N]))
loops = {}
for l in (out / "independent.tsv").read_text().splitlines():
    name, channels, want = l.split("\t"); cap = np.fromfile(out / "cap" / f"{name}.f32", "<f4").reshape(-1, 2).astype(float); L, R = cap.T; row = dict(name=name, want=want)
    if want == "silence": note(np.max(np.abs(cap)) < 1e-4, name, "silence"); continue
    if np.max(np.abs(cap)) < 1e-3 or len(cap) < 20000: note(False, name, "the device got silence, or too little"); continue
    one = np.zeros(len(L), bool) if channels[0] == "2" else np.ones(len(L), bool)
    if channels.startswith("2-1@"): first = int(channels[4:]); one[first:] = True; channels = "2-1"      # the frame is the device's own word
    m, s = np.where(one, L, (L + R) / 2), (L - R) / 2; idx = (place(m) + np.arange(len(m))) % N; M, S = M0[idx], S0[idx]; d = float(np.max(np.abs(m - M))); row["middle_off"] = d
    if channels == "2-1":
        # The frame from the sound alone, without the app's word: before it (L + R) / 2 is the file's middle, from it on L is. `both`, `left`: where each of the two readings is not.
        z = (place((L + R) / 2) + np.arange(len(L))) % N; both, left = (np.flatnonzero(np.abs(y - M0[z]) > LIMIT) for y in ((L + R) / 2, L)); lo, hi = int(left[-1]) + 1 if len(left) else 0, int(both[0]) if len(both) else len(L)
        note(lo <= hi and lo <= first <= hi, name, f"from the sound alone one channel begins between frame {lo} and {hi}; the device's own word: {first}")
        print(f"      {name}: read as one channel from its beginning, as this script once did, the capture is off by {np.max(np.abs(L - M0[z])):.4f}; the file's own side before the change reaches {np.max(np.abs(S0[z][:first])):.4f}")
    if channels != "2":
        note(d <= LIMIT, name, f"one channel gets (L + R) / 2 of the file: largest difference {d:.1e} (level {db(rms(m)):.2f} dBFS)")
        if channels == "2-1": note(first > 0, name, "the number of channels changed while it was kept"); k = float(np.max(np.abs(np.diff(m)))); own = float(np.max(np.abs(np.diff(M)))); note(first > 4800 and len(L) - first > 4800 and k <= own + LIMIT, name, f"two channels until frame {first}, then one: same place, largest step {k:.4f} (the sound's own {own:.4f})")
        rows.append(row); continue
    note(d <= LIMIT, name, f"the middle is the file's: largest difference {d:.1e}")
    if want.startswith("sweep"):
        w = 480; e = np.array([np.dot(S[i:i + w], S[i:i + w]) for i in range(0, len(S) - w, w)]); g = np.array([np.dot(s[i * w:(i + 1) * w], S[i * w:(i + 1) * w]) / v if v > 1e-7 * w else np.nan for i, v in enumerate(e)])
        steps = []
        for i in range(len(g) - 1):
            if np.isfinite(g[i]) and np.isfinite(g[i + 1]) and abs(g[i] - g[i + 1]) < 2e-3 and (not steps or abs(g[i] - steps[-1]) > 5e-3): steps.append(float(g[i]))
        over = float(max(np.max(np.abs(L) - np.maximum(np.abs(M), np.abs(M + 2 * S))), np.max(np.abs(R) - np.maximum(np.abs(M), np.abs(M - 2 * S)))))
        row.update(values=[round(100 * v) for v in steps], beyond=over)
        note(len(steps) >= 8 and steps == sorted(steps, reverse=True) and abs(steps[0] - 2) < 0.01 and abs(steps[-1]) < 0.01 and over <= LIMIT, name, f"{len(steps) - 1} steps, never back: {row['values']} %; beyond what 0 to 200 % can give: {max(0, over):.1e}")
    else:
        w = float(want.split()[1]) / 100; o = float(np.max(np.abs(s - w * S))); g = float(np.dot(s, S) / np.dot(S, S)); row.update(side_off=o, side=g); exact = want.startswith("original")
        off = np.max(np.abs(np.stack([L - M - S, R - M + S]))[:, idx < N - 64]) if exact else 0.0       # outside the loop's seam: the file itself
        note(o <= LIMIT and off == 0, name, f"side {100 * g:.4f} % of the file's" + (f", {db(rms(s) / rms(S)):+.4f} dB" if w else "") + f"; largest difference {o:.1e}" + ("; every sample is the file's" if exact and off == 0 else ""))
        if w == 0: note(np.array_equal(L, R), name, "left and right are the same, sample for sample")
        note(float(np.max(np.abs(cap))) < 1, name, f"highest sample {np.max(np.abs(cap)):.4f}: nothing clips")
        if len(cap) >= N: k = (-int(idx[0])) % N; loops.setdefault(want, (name, np.roll(cap[:N], -k, 0)))
    rows.append(row)
if opt("--dsp-lab-bin"):
    lab = out / "dsplab"; lab.mkdir(exist_ok=True)
    def ask(name, a, wanted):
        p = lab / f"{name}.wav"; d = np.stack(a, 1).astype("<f4").tobytes(); j = p.with_suffix(".json"); j.unlink(missing_ok=True)
        p.write_bytes(b"RIFF" + struct.pack("<I", 50 + len(d)) + b"WAVEfmt " + struct.pack("<IHHIIHHH", 18, 3, 2, 48000, 384000, 8, 32, 0) + b"fact" + struct.pack("<II", 4, len(a[0])) + b"data" + struct.pack("<I", len(d)) + d)
        subprocess.run([str(opt("--dsp-lab-bin") / "dsp-lab"), "analyse", str(p), "--metrics", "integrity,levels", "--json", str(j)], capture_output=True)
        if not j.exists(): note(False, f"DSP-Lab {name}", "no report"); return [math.nan] * 2
        r = json.loads(j.read_text()); v = {(q["area"], q["channel"], k["metric"]): k["value"] for q in r["results"] for k in q["metrics"]}; got = [v.get(("LVL", c, "rms_dbfs")) for c in (0, 1)]
        got = [-math.inf if g is None else g for g in got]
        note(all((g == w) or (g < -140 and w == -math.inf) or abs(g - w) <= 0.01 for g, w in zip(got, wanted)), f"DSP-Lab {name}", " and ".join(f"{g:.4f} dBFS (expected {w:.4f})" for g, w in zip(got, wanted)) + f", configuration {r['measurement_config']['version']}"); return got
    side = {}
    for want, (name, c) in sorted(loops.items()):
        w = float(want.split()[1]) / 100; ask(f"{name}, left and right", (c[:, 0], c[:, 1]), (db(rms(M0 + w * S0)), db(rms(M0 - w * S0)))); side[want] = ask(f"{name}, middle and side", ((c[:, 0] + c[:, 1]) / 2, (c[:, 0] - c[:, 1]) / 2), (db(rms(M0)), db(w * rms(S0))))
    note("width 200" in side and "original 100" in side and abs(side["width 200"][1] - side["original 100"][1] - 20 * math.log10(2)) < 0.001, "DSP-Lab", f"the side at 200 % against the original's: {side.get('width 200', [0, math.nan])[1] - side.get('original 100', [0, math.nan])[1]:+.4f} dB (expected +6.0206)")
if opt("--json"): opt("--json").write_text(json.dumps(rows, indent=1) + "\n")
print(f"{len(rows)} captures, {bad} checks FAIL"); sys.exit(1 if bad or not rows else 0)
