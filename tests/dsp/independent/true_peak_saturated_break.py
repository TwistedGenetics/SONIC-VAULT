# Independent check of DSP-R16-17b: the same signal as tests/dsp/dsp_report.cpp, true peak by
# 8x polyphase oversampling (scipy), compared with the sample peak.
import numpy as np
from scipy.signal import resample_poly
fs = 44100
n = fs * 2
seed = 1234567
def noise():
    global seed
    seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
    return (seed >> 8) / 8388608.0 - 1.0
beat = int(fs * 60.0 / 170.0 / 2)
v = np.zeros(n)
for i in range(n):
    step, k = divmod(i, beat); t = k / fs
    s = 0.15 * noise() * np.exp(-t / 0.01)
    if step % 4 == 0: s += np.exp(-t / 0.08) * np.sin(2 * np.pi * 60 * t)
    if step % 4 == 2: s += 0.8 * noise() * np.exp(-t / 0.05) + 0.4 * np.sin(2 * np.pi * 190 * t) * np.exp(-t / 0.04)
    v[i] = s
x = np.tanh(4 * v)
import sys
level = float(sys.argv[1]) if len(sys.argv) > 1 else -3.0
x = x / np.max(np.abs(x)) * 10 ** (level / 20)
x = np.clip(np.round(x * 32768), -32768, 32767) / 32768
up = resample_poly(x, 8, 1)
print("sample peak dBFS %.2f, true peak (8x) dBTP %.2f" % (20 * np.log10(np.max(np.abs(x))), 20 * np.log10(np.max(np.abs(up)))))
