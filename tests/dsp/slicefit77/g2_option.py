#!/usr/bin/env python3
"""G2-RULES.md, clause e: what if the run-up of /3 were never longer than the gap? A look on known sounds, no gate and no new method.
  g2_option.py"""
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "slicefit3"), str(HERE.parent / "slicefit2")]
import judge
import judge3
import slicefit3

right = slicefit3.run_up
for name, breaks in judge.load_natural(874100001, 874100101, str(HERE.parent / "slicefit3" / "heldout-d74.json")):
    for ratio in (1.01, 1.02, 1.05, 1.1, 1.25):
        for label, f in (("as it is", right), ("never longer than the gap", lambda m, d, rate: min(right(m, d, rate), d - m) if d > m else 0)):
            slicefit3.run_up, step, length = f, [], []
            for b in breaks:
                x, rate, starts = b["x"], b["rate"], judge3.cuts(b["hits"], b["rate"], "natural")
                s, o = starts + [x.shape[1]], slicefit3.places(starts, x.shape[1], ratio)
                y = slicefit3.render(x, starts, ratio, rate)
                for i in range(1, len(starts)):
                    m, d = s[i] - s[i - 1], o[i] - o[i - 1]
                    if d <= m: continue
                    q = f(m, d, rate)
                    step.append(np.abs(y[:, o[i] - q] - y[:, o[i] - q - 1]).max() / np.abs(x[:, s[i]:s[i + 1]]).max()); length.append(1000 * q / rate)
            print(f"{name} x{ratio}, run-up {label}: G4 {100 * np.mean(np.array(step) <= 0.1):.1f} %, worst {max(step):.2f}; run-up shortest {min(length):.2f}, median {np.median(length):.2f} ms; under 5 ms in {100 * np.mean(np.array(length) < 4.95):.0f} %")
slicefit3.run_up = right
