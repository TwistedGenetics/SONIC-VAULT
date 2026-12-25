#!/usr/bin/env python3
"""D-59 section 2: DSP-Lab, unchanged and with its default configuration, on what the device got and on the exported files of W1 (441 Hz in the
middle, 1050 Hz in the side). It measures one channel at a time and has no stereo measurement: only level, frequency and invalid samples are its own.
    dsplab_width.py OUT --dsp-lab-bin DIR      one second from 0.25 s: whole periods of both tones, so the level is exact"""
import json, math, struct, subprocess, sys
from pathlib import Path
import numpy as np
from material import load
out, bin_ = Path(sys.argv[1]), Path(sys.argv[sys.argv.index("--dsp-lab-bin") + 1]); w_ = out / "dsplab"; w_.mkdir(exist_ok=True); bad = n = 0
def wav(p, x):
    d = x.astype("<f4").tobytes(); p.write_bytes(b"RIFF" + struct.pack("<I", 50 + len(d)) + b"WAVEfmt " + struct.pack("<IHHIIHHH", 18, 3, 2, 44100, 44100 * 8, 8, 32, 0) + b"fact" + struct.pack("<II", 4, len(x)) + b"data" + struct.pack("<I", len(d)) + d)
for w in (0, 25, 50, 100, 150, 200):
    for what in ("device", "export"):
        x = np.fromfile(out / "cap" / f"W1-{w}.f32", "<f4").reshape(-1, 2) if what == "device" else load(out / "exp" / f"W1-{w}.wav")[1]
        if what == "device": x = x[int(np.argmax(np.abs(x).max(1) > 0)):]
        wav(w_ / f"{what}-{w}.wav", x[11025:55125]); rms = 20 * math.log10(math.sqrt((0.3 ** 2 + (0.15 * w / 100) ** 2) / 2)); j = w_ / f"{what}-{w}.json"; j.unlink(missing_ok=True)
        cmd = [str(bin_ / "dsp-lab"), "analyse", str(w_ / f"{what}-{w}.wav"), "--metrics", "integrity,levels" + (",frequency" if w < 200 else ""), "--expect-rms-dbfs", repr(rms), "--tolerance-db", "0.01", "--json", str(j)] + (["--expect-frequency", "441", "--tolerance-cents", "0.1"] if w < 200 else [])
        subprocess.run(cmd, capture_output=True, text=True); r = json.loads(j.read_text()) if j.exists() else None; n += 1
        if r is None: print(f"ERROR {what} {w} %: no report"); bad += 1; continue
        m = {(q["area"], q["channel"], v["metric"]): v["value"] for q in r["results"] for v in q["metrics"]}; ok = r["summary"]["overall"] == "PASS"; bad += not ok
        f = [m.get(("FRQ", c, "dominant_frequency_hz")) for c in (0, 1)]
        print(("PASS" if ok else "FAIL"), f"{what} {w} %: expected {rms:.4f} dBFS in each channel; DSP-Lab L {m[('LVL', 0, 'rms_dbfs')]:.4f}, R {m[('LVL', 1, 'rms_dbfs')]:.4f}" + (f"; {f[0]:.4f} and {f[1]:.4f} Hz" if w < 200 else "; frequency not asked, the two tones are equally loud") + f" (configuration {r['measurement_config']['version']}, {len(r['measurement_config']['overrides'])} overrides)")
print(f"{n} files, {bad} not PASS"); sys.exit(1 if bad else 0)
