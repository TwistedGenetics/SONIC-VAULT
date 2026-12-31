"""tg.slicefit/3 for evaluation, whole arrays (docs/research/editor/SLICEFIT3-SPEC.md). Test tree only: no product code uses it.
The independent frame-by-frame reference is slicefit3_reference.py; laws.py compares the two."""
import numpy as np

METHOD, RULE = "tg.slicefit/3", "tg.slicefit.use/2"


def ms(rate, n): return round(rate * n / 1000)      # an integer or a half: Python rounds a half to even, as rhe


def raised(u): return 0.5 - 0.5 * np.cos(np.pi * np.clip(u, 0.0, 1.0))


def places(starts, frames, ratio): return [round(float(v) * ratio) for v in starts] + [round(float(frames) * ratio)]


def fade_of(m, d, rate): return 0 if m == d else min(ms(rate, 15), max(1, m // 3)) if d > m else min(ms(rate, 3), d // 2)


def run_up(m, d, rate): return min(ms(rate, 5), fade_of(m, d, rate)) if d > m else 0      # before the slice BEHIND this one


def refused(starts, frames, ratio, rate):
    """1-based numbers of the slices that the rule of use refuses."""
    s, o = list(starts) + [frames], places(starts, frames, ratio)
    out = []
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        if ratio == 1 or m == d: continue
        if (d > m and 1000 * m < 25 * rate) or min(m, d) - fade_of(m, d, rate) < ms(rate, 10): out.append(i + 1)
    return out


def render(x, starts, ratio, rate):
    """x: channels by frames. The method itself: refuses nothing for being short."""
    x = np.atleast_2d(np.asarray(x, float))
    frames = x.shape[1]
    if ratio == 1: return x.copy()
    s, o = list(starts) + [frames], places(starts, frames, ratio)
    y = np.zeros((len(x), o[-1]))
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        n, f = min(m, d), fade_of(m, d, rate)
        y[:, o[i]:o[i] + n] = x[:, s[i]:s[i] + n]
        if f:
            y[:, o[i] + n - f:o[i] + n] *= raised(np.arange(f)[::-1] / f)
            y[:, o[i] + n - 1] = 0.0
    for i in range(len(starts) - 1):
        q = run_up(s[i + 1] - s[i], o[i + 1] - o[i], rate)
        if q: y[:, o[i + 1] - q:o[i + 1]] += x[:, s[i + 1] - q:s[i + 1]] * (1 - raised(np.arange(q)[::-1] / q))
    return y
