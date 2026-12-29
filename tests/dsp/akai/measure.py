"""Package A, criteria A2 to A6 and A8 of docs/parallel/package-d66/README.md, measured from outside on the app's port.
A1 and A7 are held by the unit tests (tests/streams/editor/test_akai.cpp).

  measure.py PORT REF WORKDIR [DSPLAB_SRC]     (PORT: sv_akai_port; REF: ref.cpp built beside Paula's Revenge, see README.md)

How each is judged, fixed before the first run:
  A2  largest |port - reference| <= 1e-9 of full scale, over every run. The reference is akai_reference.py.
  A3  both outputs made 16 bit the same way, clip (round-half-even (x * 32768)); every difference above 1 is listed. A length that
      differs from the original's is listed with its cause.
  A4  a 440 Hz sine; DSP-Lab's estimate_frequency (its defaults) over a whole number of the sine's periods from the output's start,
      the source going on beyond it. Within 1 cent: PASS. An error of the instrument: ERROR, never PASS.
  A5  cycles start at k * C exactly; CLASSIC and HARD read from k * C / T, REVISED from at most C // 20 frames beside it. Outside a
      join (the cross-fade; for HARD the one step into the cycle) no step is greater than the source's own greatest step. The source
      is followed by silence, so its last step is the one from its last frame to 0. 1e-12 is allowed for rounding.
  A6  440 Hz sine; level (RMS) of whole cycles; every pair of neighbours, the first included, within 1 dB. HARD is only reported.
  A8  the same signal twice gives the same channel twice, bit for bit, and the same as alone. A pair and its swap give swapped
      channels, bit for bit.
"""
import itertools, os, subprocess, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import akai_reference as ref

PORT, REF, W = sys.argv[1:4]
if len(sys.argv) > 4: sys.path.insert(0, sys.argv[4])
MODES = ("CLASSIC", "REVISED", "HARD"); RATIOS = (.25, .5, .8, 1, 1.25, 2, 4); RATES = (44100, 48000, 96000)
os.makedirs(W, exist_ok=True); p = lambda n: os.path.join(W, n)
def port(x, mode, T, cyc, fs):
    x = np.asarray(x, np.float32); x = x[:, None] if x.ndim == 1 else x; n = max(1, int(np.round(len(x) * T)))
    x.tofile(p("i.f32")); subprocess.run([PORT, p("i.f32"), str(x.shape[1]), str(mode), repr(float(T)), str(cyc), str(fs), str(n), p("o.f64"), p("j.txt")], check=True)
    return np.fromfile(p("o.f64"), np.float64).reshape(-1, x.shape[1]), np.loadtxt(p("j.txt"), ndmin=2)
def original(x, mode, T, cyc, fs):
    x = np.asarray(x, np.float32); x = x[:, None] if x.ndim == 1 else x
    x.tofile(p("i.f32")); subprocess.run([REF, p("i.f32"), str(x.shape[1]), str(mode), repr(float(T)), str(cyc), str(fs), p("r.f32")], check=True)
    return np.fromfile(p("r.f32"), np.float32).reshape(-1, x.shape[1])
q16 = lambda y: np.clip(np.rint(np.asarray(y, np.float64) * 32768), -32768, 32767).astype(np.int64)
def materials(fs, seconds=.4):
    rng = np.random.default_rng(6701); n = int(seconds * fs) + 1; t = np.arange(n) / fs
    hits = rng.normal(0, .3, (n, 2)) * np.exp(-((t * 8) % 1) * 6)[:, None]
    chord = sum(.18 * np.sin(2 * np.pi * f * t + i) for i, f in enumerate((55, 220.5, 1470, 6100)))
    gap = np.where((t > .1) & (t < .3), 0, .6 * np.sin(2 * np.pi * 97 * t))
    return {"sine": .5 * np.sin(2 * np.pi * 440 * t), "chord": np.stack([chord, np.roll(chord, 31)], 1), "hits": np.clip(hits, -1, 1),
            "loud noise": np.clip(rng.normal(0, .8, (n, 2)), -1, 1), "sound and silence": gap}
fail = 0
def verdict(name, ok, text):
    global fail; fail += not ok; print(f"{name} {'PASS' if ok else 'FAIL'}: {text}", flush=True)

# ---- A2 and A3
worst = {}; outliers = []; lengths = []; runs = 0; over = 0; total = 0
def compare(name, x, mode, T, cyc, fs):
    global runs, over, total
    y, _ = port(x, mode, T, cyc, fs); xx = np.asarray(np.asarray(x, np.float32), float); xx = xx[:, None] if xx.ndim == 1 else xx
    r = ref.stretch(xx, mode, T, cyc, fs); assert len(y) == len(r); d = np.abs(y - r).max(); k = MODES[mode]
    w = worst.setdefault(k, [0, 0]); w[0] = max(w[0], d)
    if d > 1e-9: print("  A2 over:", name, k, T, cyc, fs, f"{d:.3g}", "at", int(np.argmax(np.abs(y - r).max(1))))
    o = original(x, mode, T, cyc, fs); runs += 1
    if len(o) != len(y): lengths.append((name, k, T, cyc, fs, len(o), len(y)))
    n = min(len(o), len(y)); e = np.abs(q16(o[:n]) - q16(y[:n])); w[1] = max(w[1], int(e.max())); total += e.size; over += int((e > 1).sum())
    for i, c in np.argwhere(e > 1): outliers.append((name, k, T, cyc, fs, int(i), int(c), int(e[i, c])))
for fs in RATES:
    for (name, x), mode, T, cyc in itertools.product(materials(fs).items(), range(3), RATIOS, (400, 1000)): compare(name, x, mode, T, cyc, fs)
    x = materials(fs)["hits"][:int(.05 * fs)]
    for mode, T, cyc in itertools.product(range(3), (.25, 1.25, 4), (20, 2000)): compare("hits, end cycle lengths", x, mode, T, cyc, fs)
rng = np.random.default_rng(6702)
for n, mode, T in itertools.product((1, 2, 3, 99, 100, 101, 199, 200, 201), range(3), RATIOS): compare(f"{n} frames", rng.uniform(-.9, .9, (n, 2)), mode, T, 100, 44100)
long = np.concatenate([materials(44100, 5)["hits"]] * 6)          # 30 s: positions far from 0
for mode, T in itertools.product(range(3), (.8, 1.25)): compare("30 s of hits", long, mode, T, 1000, 44100)
for k, w in worst.items(): print(f"  {k}: largest difference to the reference {w[0]:.3g}; to the original at 16 bit {w[1]} LSB")
verdict("A2", max(w[0] for w in worst.values()) <= 1e-9, f"{runs} runs, largest difference {max(w[0] for w in worst.values()):.3g} of full scale")
verdict("A3", not outliers, f"{over} of {total} samples differ by more than 1 LSB at 16 bit")
for o in outliers[:200]: print("   outlier:", o)
print(f"  lengths other than the original's: {len(lengths)} (material, mode, ratio, cycle, rate, original, ours)")
for l in lengths: print("   ", l)

# ---- A4 and A6
from dsp_lab.analysis.frequency import estimate_frequency, cents
from dsp_lab.errors import MeasurementError
print("A4, cents from 440 Hz over the whole output (port | original); inside a cycle, outside its cross-fade (worst)")
bad = err = count = 0; level = {}
def fit(y, fs):
    try: return cents(estimate_frequency(y, fs).frequency_hz, 440)
    except MeasurementError as e: return "ERROR " + str(getattr(e, "code", e))[:40]
for mode, cyc, fs in itertools.product(range(3), (400, 1000), RATES):
    row = []
    C = max(4, ref.rnd(cyc * fs / 44100)); F = {0: ref.rnd(C * 2 / 3), 1: ref.rnd(C * .3), 2: 0}[mode]; x = .5 * np.sin(2 * np.pi * 440 * np.arange(3 * fs) / fs)
    for T in RATIOS:
        y, _ = port(x, mode, T, cyc, fs); n = int(2 * fs * T); assert abs(n * 440 / fs - round(n * 440 / fs)) < 1e-9
        a = fit(y[:n, 0], fs); b = fit(original(x, mode, T, cyc, fs)[:n, 0].astype(float), fs); inner = 0
        for k in range(1, min(40, n // C)):
            s = y[k * C + F:(k + 1) * C, 0]
            if len(s) >= 200: v = fit(s, fs); inner = max(inner, abs(v)) if not isinstance(v, str) else v
        count += 1; e = isinstance(a, str); err += e; bad += (not e) and abs(a) > 1
        show = lambda v: v if isinstance(v, str) else f"{v:+.3f}"
        row.append(f"x{T}: {show(a)} | {show(b)} ({inner if isinstance(inner, str) else format(inner, '.3f')})")
        r = np.sqrt((y[:n // C * C, 0].reshape(-1, C) ** 2).mean(1)); db = np.abs(np.diff(20 * np.log10(r)))
        level[(mode, cyc, fs, T)] = (db.max(), db[1:].max() if len(db) > 1 else 0)
    print(f"  {MODES[mode]} cycle {cyc} at {fs}: " + "; ".join(row))
verdict("A4", bad + err == 0, f"{count - bad - err} of {count} within 1 cent, {bad} FAIL, {err} ERROR")
print("A6, dB between neighbouring cycles: all pairs | without the first")
for mode in range(3):
    for k, v in level.items():
        if k[0] == mode and v[0] > 1: print(f"  over 1 dB: {MODES[mode]} cycle {k[1]} at {k[2]} x{k[3]}: {v[0]:.3f} | {v[1]:.3f}")
    print(f"  {MODES[mode]}: worst {max(v[0] for k, v in level.items() if k[0] == mode):.3f} | {max(v[1] for k, v in level.items() if k[0] == mode):.3f}")
judged = [v[0] for k, v in level.items() if k[0] < 2]
verdict("A6", max(judged) <= 1, f"CLASSIC and REVISED, {sum(v <= 1 for v in judged)} of {len(judged)} settings within 1 dB, worst {max(judged):.3f} dB")

# ---- A5
wrong = []; joins = 0; inside = {}
for fs in RATES:
    for (name, x), mode, T, cyc in itertools.product(materials(fs).items(), range(3), RATIOS, (400, 1000)):
        y, j = port(x, mode, T, cyc, fs); C = max(4, ref.rnd(cyc * fs / 44100)); F = {0: ref.rnd(C * 2 / 3), 1: ref.rnd(C * .3), 2: 0}[mode]
        k = np.arange(len(j)); at = j[:, 1] + j[:, 2]; off = at - k * C / T; joins += len(j)
        if len(j) != -(-len(y) // C) or (j[:, 0] != k * C).any(): wrong.append((name, MODES[mode], T, cyc, fs, "place"))
        if np.abs(off).max() > (C // 20 if mode == 1 else 0) + 1e-6 or np.abs(off - np.round(off)).max() > 1e-6: wrong.append((name, MODES[mode], T, cyc, fs, "source position"))
        X = np.asarray(np.asarray(x, np.float32), float).reshape(len(x), -1)
        own = np.abs(np.diff(np.vstack([X, np.zeros((1, X.shape[1]))]), axis=0)).max(0); st = np.abs(np.diff(y, axis=0)); i = np.arange(1, len(y))
        joined = (i % C <= F) & (i >= C); out = (st / own)[~joined]; m = inside.setdefault(MODES[mode], [0, 0])
        if (st[~joined] > own + 1e-12).any(): wrong.append((name, MODES[mode], T, cyc, fs, "step", float(out.max())))
        m[0] = max(m[0], out.max()); m[1] = max(m[1], (st / own)[joined].max() if joined.any() else 0)
verdict("A5", not wrong, f"{joins} cycles; {len(wrong)} faults " + str(wrong[:10]))
for k, m in inside.items(): print(f"  {k}: greatest step, as a share of the source's own greatest: outside joins {m[0]:.6f}, in joins {m[1]:.3f}")

# ---- A8
wrong = 0; n = 0
for fs in RATES:
    for (name, x), mode, T in itertools.product(materials(fs).items(), range(3), RATIOS):
        x = x.reshape(len(x), -1); one = x[:, :1]; twice, _ = port(np.hstack([one, one]), mode, T, 1000, fs); alone, _ = port(one, mode, T, 1000, fs); n += 1
        wrong += not (np.array_equal(twice[:, 0], twice[:, 1]) and np.array_equal(twice[:, 0], alone[:, 0]))
        if x.shape[1] == 2:
            a, ja = port(x, mode, T, 1000, fs); b, jb = port(x[:, ::-1], mode, T, 1000, fs); wrong += not (np.array_equal(a, b[:, ::-1]) and np.array_equal(ja, jb))
verdict("A8", wrong == 0, f"{n} settings, {wrong} faults")
sys.exit(1 if fail else 0)
