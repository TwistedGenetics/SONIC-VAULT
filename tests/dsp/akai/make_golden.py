"""Writes tests/streams/editor/data/akai_original.s16 with the ORIGINAL program (criterion A3): make_golden.py REF OUT
Input: 400 stereo frames of the tests' "lcg" integers, seed 67, / 32768. Order: CLASSIC, REVISED, HARD; ratios 1/4, 1/2, 4/5, 1, 5/4, 2, 4;
cycle 50 at 44,100 Hz. Little-endian 16 bit, interleaved, clip (round-half-even (x * 32768))."""
import subprocess, sys, tempfile, os
import numpy as np
def lcg(frames, channels, seed):
    out = np.zeros((frames, channels), np.int64)
    for c in range(channels):
        x = seed + c
        for n in range(frames):
            x = (1103515245 * x + 12345) % 2147483648
            out[n, c] = max(-32767, min(32767, (x >> 15) - 32768))
    return out
d = tempfile.mkdtemp(); i, o = os.path.join(d, "i"), os.path.join(d, "o"); (lcg(400, 2, 67) / 32768).astype("<f4").tofile(i)
with open(sys.argv[2], "wb") as f:
    for mode in range(3):
        for T in (.25, .5, .8, 1, 1.25, 2, 4):
            subprocess.run([sys.argv[1], i, "2", str(mode), str(T), "50", "44100", o], check=True); y = np.fromfile(o, "<f4").astype(float)
            assert len(y) == 2 * round(400 * T); np.clip(np.rint(y * 32768), -32768, 32767).astype("<i2").tofile(f)
