#!/usr/bin/env python3
"""SV-BETA-002: measures the files that worker B's test exports (SV_WIDTH_DUMP) without the app's code.

    python measure_width_dump.py DUMPDIR --dsp-lab-bin DIR --dsp-lab-commit SHA --work DIR --out results.json

The signals' formulas (44.1 kHz, 1 s) are written again here from their description: pure mid 0.3 at 440 Hz; pure side 0.2 at 1 kHz; mid
0.3 at 440 Hz with side 0.15 at 1 kHz; noise, which is judged by the mid and side of its own input file. Mid and side are this
file's reference; level and frequency of each channel are DSP-Lab's, as in verify.py. Fewer than 20 files is ERROR."""
import argparse
import json
import math
import sys
from pathlib import Path

import numpy as np

import verify as v

p = argparse.ArgumentParser()
p.add_argument("dump", type=Path)
p.add_argument("--dsp-lab-bin", type=Path, required=True)
p.add_argument("--dsp-lab-commit", required=True)
p.add_argument("--work", type=Path, required=True)
p.add_argument("--out", type=Path, required=True)
a = p.parse_args()
a.work.mkdir(parents=True, exist_ok=True)
n = np.arange(44100) / 44100
tone = lambda amp, hz: amp * np.sin(2 * np.pi * hz * n)                      # noqa: E731
known = {"pure_mid__440_Hz_": (tone(0.3, 440), 0 * n, 0.3, 440.0), "pure_side__1_kHz_": (0 * n, tone(0.2, 1000), 0.0, 1000.0),
         "mid_440_Hz_and_side_1_kHz": (tone(0.3, 440), tone(0.15, 1000), 0.3, 440.0), "uncorrelated_noise": None}
files = 0
for name, k in known.items():
    src = v.read_wav(a.dump / f"{name}-input.wav")[0].astype(np.float64)
    m, s = (src[:, 0] + src[:, 1]) / 2, (src[:, 0] - src[:, 1]) / 2
    if k:
        v.same("width dump", f"{name}, input, mid", m, k[0], v.SAMPLE)
        v.same("width dump", f"{name}, input, side", s, k[1], v.SAMPLE)
        m, s = k[0], k[1]
    for pc in (0, 50, 100, 150, 200):
        f = a.dump / f"{name}-width-{pc}.wav"
        if not f.exists():
            v.row("width dump", f.name, "reference", "a file", "none", None)
            continue
        files += 1
        y = v.read_wav(f)[0].astype(np.float64)
        v.same("width dump", f"{name}, {pc} %, mid", (y[:, 0] + y[:, 1]) / 2, m, v.SAMPLE)
        v.same("width dump", f"{name}, {pc} %, side", (y[:, 0] - y[:, 1]) / 2, s * pc / 100, v.SAMPLE)
        rms = math.sqrt(np.mean((m + s * pc / 100) ** 2)), math.sqrt(np.mean((m - s * pc / 100) ** 2))
        if min(rms) < 1e-6:
            v.row("width dump", f"{name}, {pc} %: silent", "reference", "largest sample 0", float(np.max(np.abs(y))), float(np.max(np.abs(y))) == 0)
            continue
        tied = name.startswith("mid_440") and pc == 200                      # mid and side equally loud: no dominant tone to ask for
        for ch in (0, 1):
            v.lab(a, f, "width dump", f"{name}, {pc} %", hz=k[3] if k and not tied else None, rms=v.db(rms[ch]), channel=ch)
v.row("width dump", "files measured", "reference", 20, files, True if files == 20 else None)
a.out.write_text(json.dumps(dict(dsp_lab_commit=a.dsp_lab_commit, dsp_lab=v.lab_config, rows=v.rows), indent=1, default=str) + "\n")
bad = [r for r in v.rows if r["verdict"] != "PASS"]
print(len(v.rows), "rows,", len(bad), "not PASS")
sys.exit(1 if bad else 0)
