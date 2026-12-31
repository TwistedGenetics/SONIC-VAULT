"""Reference for tg.svf/1, written from docs/research/editor/SPEC-SVF-1.md before the product code. It shares no code with the product.
  response(...)  section 4, the analytic digital response: what F1 to F5 are judged against
  run(...)       section 3, the recursion, in plain Python floats and math.tan: what F6 is judged against
  biquads(...)   the same response as ordinary second-order sections by the bilinear transform, for long sums (headroom)
  bound(...)     addendum 1, F7: frames until every state must be exactly 0"""
import math
import numpy as np

QA = 1 / (2 * math.cos(math.pi / 8))
W2 = math.sqrt(math.sqrt(2) - 1)
TINY = 2.0 ** -100

def limit(fs): return min(30000.0, 0.45 * fs)
def stage_q(shape, r, slope):
    q = 0.5 * 40.0 ** r
    if slope == 12: return (q,)
    return {"lowpass": (QA, q / QA), "highpass": (QA, q / QA), "bandpass": (q * W2, q * W2), "notch": (q / W2, q / W2)}[shape]

def response(f, shape, fc, r, slope, fs):
    s = 1j * np.tan(np.pi * np.asarray(f, float) / fs) / math.tan(math.pi * fc / fs); h = np.ones(s.shape, complex)
    for q in stage_q(shape, r, slope):
        top = {"lowpass": 1, "highpass": s ** 2, "bandpass": s / q, "notch": s ** 2 + 1}[shape]; h *= top / (s ** 2 + s / q + 1)
    return h

def run(x, shape, fc, r, slope, fs):
    y = np.asarray(x, float).tolist(); g = math.tan(math.pi * fc / fs)
    for q in stage_q(shape, r, slope):
        k = 1 / q; a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; ic1 = ic2 = 0.0; out = []; put = out.append
        for v0 in y:
            v3 = v0 - ic2; v1 = a1 * ic1 + a2 * v3; v2 = ic2 + a2 * ic1 + a3 * v3; ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2
            if -TINY < ic1 < TINY: ic1 = 0.0
            if -TINY < ic2 < TINY: ic2 = 0.0
            if shape == "lowpass": o = v2
            elif shape == "bandpass": o = k * v1
            elif shape == "notch": o = v0 - k * v1
            else: o = (v0 - k * v1) - v2
            put(0.0 if -TINY < o < TINY else o)
        y = out
    return np.array(y)

def biquads(shape, fc, r, slope, fs):
    """scipy 'sos' rows. s = (1 - 1/z) / (1 + 1/z) / g."""
    g = math.tan(math.pi * fc / fs); rows = []
    for q in stage_q(shape, r, slope):
        a = np.array([1 + g / q + g * g, 2 * g * g - 2, 1 - g / q + g * g])
        b = {"lowpass": [g * g, 2 * g * g, g * g], "highpass": [1, -2, 1], "bandpass": [g / q, 0, -g / q], "notch": [1 + g * g, 2 * g * g - 2, 1 + g * g]}[shape]
        rows.append(np.r_[np.array(b, float), a] / a[0])
    return np.array(rows)

def fall(shape, fc, r, slope, fs):
    """Nepers a frame by which the slowest stage falls."""
    g = math.tan(math.pi * fc / fs); out = []
    for q in stage_q(shape, r, slope):
        k = 1 / q
        if k < 2: out.append(-.5 * math.log((1 + g * g - g * k) / (1 + g * g + g * k)))
        else: w = (k - math.sqrt(k * k - 4)) / 2; out.append(-math.log(max(abs((1 - g * p) / (1 + g * p)) for p in (w, 1 / w))))
    return min(out)

def bound(shape, fc, r, slope, fs):
    g = math.tan(math.pi * fc / fs); b = 100 / fall(shape, fc, r, slope, fs) + 16
    for q in stage_q(shape, r, slope):
        a1 = 1 / (1 + g * (g + 1 / q)); a2 = g * a1; a3 = g * a2; b += max(0, -math.log(2 * a2)) / -math.log(abs(1 - 2 * a3))
    return math.ceil(b)
