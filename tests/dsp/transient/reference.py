"""Reference for tg.transient/1, written from docs/research/editor/SPEC-TRANSIENT-1.md (section 3) before the product code. It shares no code with the product."""
import math
import numpy as np

E = 0.001
TINY = 2.0 ** -100

def look_ahead(fs): return round(fs / 1000)               # Python rounds halves to even
def gain(x, fs, attack, sustain, speed=0.5):
    """The gain in dB of each frame. x: channels x frames."""
    x = np.atleast_2d(np.asarray(x, float)); ahead = look_ahead(fs); m = 4 ** (0.5 - speed)
    step = lambda ms: 1 - math.exp(-1000 / (ms * fs))
    c1, c2, c3, c4, c5 = step(0.5 * m), step(50 * m), step(20 * m), step(400 * m), step(0.5)
    heard = np.concatenate([np.abs(x).max(axis=0), np.zeros(ahead)]).tolist(); dB = lambda v: 20 * math.log10(v); F = U = D = G = 0.0; all_g = []
    k = lambda r: min(1.0, max(0.0, r - 2) / 6)
    for d in heard:
        F += (c1 if d > F else c2) * (d - F)
        if F > U: U += c3 * (F - U)
        else: U = F
        if F > D: D = F
        else: D += c4 * (F - D)
        F, U, D = (0.0 if v < TINY else v for v in (F, U, D)); f, u, h = max(F, E), max(U, E), max(D, E)
        t = attack * k(dB(f / u)) + sustain * k(dB(h / f)) * min(1.0, dB(f / E) / 12); t = max(-12.0, min(12.0, t))
        G += c5 * (t - G)
        if t == 0 and abs(G) < 1e-6: G = 0.0
        all_g.append(G)
    return np.array(all_g[ahead:])

def apply(x, fs, attack, sustain, speed=0.5):
    x = np.atleast_2d(np.asarray(x, float))
    if attack == 0 and sustain == 0: return x.copy(), np.zeros(x.shape[1])
    g = gain(x, fs, attack, sustain, speed); return np.where(g == 0, x, x * 10 ** (g / 20)), g
