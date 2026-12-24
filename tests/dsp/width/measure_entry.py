#!/usr/bin/env python3
"""D-62 (SV-BETA-002): what the device got while a person went from the lists into the editor and edited there, measured again outside the app.
    measure_entry.py OUT        exit 0 only when every capture holds what its line in OUT/captures.tsv allows
A tone in the middle, another in the side, each 0.2 in the original. The side's share of the original's is the width that is heard."""
import re, sys
from pathlib import Path
import numpy as np
out = Path(sys.argv[1]); bad = n = 0
def tone(x, hz, rate):
    """The amplitude of one tone, the median over windows of 8192 frames: the loop's seam lies in one of them."""
    w = np.hanning(8192); e = np.exp(-2j * np.pi * hz * np.arange(8192) / rate) * w
    return float(np.median([2 * abs(np.dot(x[i:i + 8192], e)) / w.sum() for i in range(0, len(x) - 8192, 4096)]))
for l in (out / "captures.tsv").read_text().splitlines():
    name, rate, channels, fm, fs, want = l.split("\t"); x = np.fromfile(out / "cap" / f"{name}.f32", "<f4").reshape(-1, 2).astype(float); n += 1
    l_, r_ = x[:, 0], x[:, 1]; one = channels == "1"
    if np.max(np.abs(x)) < 1e-4: got, width, mid, mono = "silence", None, 0.0, 0.0
    else:
        mid = tone(l_ if one else (l_ + r_) / 2, float(fm), float(rate)) / 0.2; width = 100 * tone(l_ if one else (l_ - r_) / 2, float(fs), float(rate)) / 0.2; got = f"width {width:6.2f} %, middle {mid:.4f}"
    w = re.search(r"width (\d+)", want)
    ok = (width is None and "silence" in want) or (width is not None and w is not None and abs(width - float(w[1])) < 1 and abs(mid - 1) < 0.01); bad += not ok
    print("PASS" if ok else "FAIL", f"{name}: allowed {want}; the device got {got}")
print(f"{n} captures, {bad} FAIL"); sys.exit(1 if bad or not n else 0)
