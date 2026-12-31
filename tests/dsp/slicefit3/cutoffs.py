#!/usr/bin/env python3
"""After the verdict, no gate: how many of /3's new onsets on dense stress breaks lie within 20 ms of a place where the generator cuts a sound off (../slicefit2/events.cpp)? Those clicks are in the source.
  cutoffs.py TOOL EVENTS WORK_DIR SEED_DENSE SEED_SEPARATED TEMPO_OFFSET"""
import subprocess
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "slicefit2"))
import judge
import judge3
import slicefit3
from baseline import left_over, near
from onset2 import detect, match

tool, events, work, args = sys.argv[1], sys.argv[2], Path(sys.argv[3]), sys.argv[4:7]
breaks = next(b for n, b in judge.load_stress(tool, work, *args) if n == "dense")
cuts = [[(int(v.split(":")[0]), v[-1]) for v in line.split(",")] for line in subprocess.run([events, args[0], args[2]], check=True, capture_output=True, text=True).stdout.splitlines()]
for ratio in (1.1, 1.25):
    new = at_cut = kick = chance = 0
    for b, cut in zip(breaks, cuts):
        rate, frames = b["rate"], b["x"].shape[1]
        starts = judge3.cuts(b["hits"], rate, "stress")
        s, o = starts + [frames], slicefit3.places(starts, frames, ratio)
        def moved(frame):
            i = int(np.searchsorted(s, frame, "right")) - 1
            return o[i] + frame - s[i]
        base = left_over(b["hits"], detect(b["x"].mean(0), rate), rate)[1]
        extra = left_over(judge3.lies(b["hits"], starts, frames, ratio), detect(slicefit3.render(b["x"], starts, ratio, rate).mean(0), rate), rate)[1]
        used = {k for _, k in match([moved(t * rate) / rate for t in base], extra, 0.020)}
        for u in (v for k, v in enumerate(extra) if k not in used):
            new += 1
            at_cut += near(u, [moved(t) for t, _ in cut], rate)
            kick += near(u, [moved(t) for t, k in cut if k == "K"], rate)
            chance += near(u, [moved(t) + 0.060 * rate for t, _ in cut], rate)
    print(f"/3, stress {' '.join(args)}, x{ratio}: {new} new onsets; within 20 ms of a cut-off {at_cut}, of a kick's {kick}; with the places moved by 60 ms {chance}")
