"""Criteria F1 to F11 and F13 of SPEC-SVF-1 with addendum 1, on the product. F12's bytes are held by the unit tests; F14 and F15 are not measured here.
    measure.py SV_EFFECT_TOOL [part ...]     parts: response tones notch reference silence headroom rest; exit 1 when one fails"""
import math, os, sys, time
import numpy as np
from scipy.signal import sosfilt
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "effects"))
from tool import Tool, Table, Refused, filt, load
R = load("svf_reference", "..", "svf", "reference.py"); F = load("fixtures", "fixtures.py")
tool = Tool(sys.argv[1]); T = Table(); parts = sys.argv[2:]; on = lambda p: not parts or p in parts
RATES = (8000, 44100, 48000, 96000, 192000); SHAPES = F.SHAPES; FOUR = (0, 0.0939509, 0.5, 1); SIX = (0, 0.0939509, .25, .5, .75, 1); db = lambda v: 20 * np.log10(np.abs(v) + 1e-300)
def cuts(fs): return [f for f in (20, 100, 1000, 8000) if f < R.limit(fs)] + [R.limit(fs)]
def impulse(shape, fc, r, slope, fs, nepers=45):
    x = np.zeros(int(nepers / R.fall(shape, fc, r, slope, fs)) + 256, np.float32); x[0] = 1; return tool.render(filt(shape, fc, r, slope), x, fs)[0]
def transform(h, f, fs):
    """The Fourier sum of h at the frequencies f, in blocks."""
    B = 2048; n = -(-len(h) // B); p = np.exp(-2j * np.pi * np.outer(np.arange(B), f) / fs); m = np.pad(h, (0, n * B - len(h))).reshape(n, B)
    out = np.zeros(len(f), complex)
    for i in range(0, n, 256): j = np.arange(i, min(n, i + 256)); out += ((m[j] @ p.real + 1j * (m[j] @ p.imag)) * np.exp(-2j * np.pi * np.outer(j * B, f) / fs)).sum(0)
    return out
def fit(y, f, fs, start=0):
    n = np.arange(start, start + len(y)); b = np.c_[np.cos(2 * np.pi * f * n / fs), np.sin(2 * np.pi * f * n / fs)]; c, _, rank, _ = np.linalg.lstsq(b, y, rcond=None)
    if rank < 2: raise ArithmeticError("the fit does not converge")
    return complex(c[1], c[0])            # against sin: size and phase

if on("response"):
    big = small = q_at = wide = phase = 0.0; cases = errors = 0; where = {}
    for fs in RATES:
        for fc in cuts(fs):
            for shape in SHAPES:
                for slope in (12, 24):
                    for r in FOUR:
                        h = impulse(shape, fc, r, slope, fs); rest = np.abs(h[-max(1, len(h) // 100):]).max() / np.abs(h).max()
                        if not rest < 1e-9: errors += 1; print("  ERROR, not measured: rest", rest, fs, fc, shape, slope, r); continue
                        near = [fc * v for v in (.99, .999, .9999, 1, 1.0001, 1.001, 1.01)]; near = [v for v in near if 20 <= v <= .4 * fs]
                        f = np.r_[np.geomspace(20, .4 * fs, 400), near]; got = transform(h, f, fs); a = R.response(f, shape, fc, r, slope, fs); up = np.abs(a) >= 1e-3; cases += 1
                        if up.any():
                            e = np.abs(db(got[up]) - db(a[up])).max()
                            if e > big: big, where["F1"] = e, (fs, fc, shape, slope, r)
                        if (~up).any():
                            e = np.abs(got[~up] - a[~up]).max()
                            if e > small: small, where["F2"] = e, (fs, fc, shape, slope, r)
                        if shape == "notch" and near:
                            i = np.arange(400, len(f)); i = i[np.abs(a[i]) >= 1e-3]
                            if len(i): phase = max(phase, np.abs(np.angle(got[i] / a[i])).max())
                        if shape in ("lowpass", "highpass"): q_at = max(q_at, abs(db(transform(h, [fc], fs))[0] - db(.5 * 40 ** r)))
                        if fc == 1000 and shape in ("bandpass", "notch"):
                            level = lambda v: np.abs(transform(h, [v], fs)[0]) - math.sqrt(.5); edges = []
                            for lo, hi in ((1, 1000), (1000, .4999 * fs)):
                                s = level(lo) > 0
                                for _ in range(50):
                                    mid = math.sqrt(lo * hi)
                                    if (level(mid) > 0) == s: lo = mid
                                    else: hi = mid
                                edges.append(math.tan(math.pi * lo / fs) / math.tan(math.pi * fc / fs))
                            wide = max(wide, abs((edges[1] - edges[0]) * .5 * 40 ** r - 1))
    T.verdict("F1", big <= .01 and not errors, f"{cases} cases, {errors} ERROR; at or above -60 dB: largest error {big:.2e} dB (limit 0.01), at {where.get('F1')}")
    T.verdict("F2", small <= 1.15e-6 and not errors, f"under -60 dB, complex: largest error {small:.2e} (limit 1.15e-6), at {where.get('F2')}")
    T.verdict("F4", q_at <= .01, f"level at the cut-off against Q, low and high: {q_at:.2e} dB (limit 0.01)")
    T.verdict("F5", wide <= .001, f"-3 dB width x Q / fc, band and notch, fc 1 kHz, five rates: {wide:.2e} from 1 (limit 0.001)")
    T.report("near notch", f"largest phase error at fc x 0.99 to 1.01 where the level is -60 dB or more: {phase:.2e} rad")
if on("tones"):
    worst = low = 0.0; errors = 0
    for fs, shape, fc, r, slope, f in F.filter_tones():
        settle = int(30 / R.fall(shape, fc, r, slope, fs)) + 1; n = int(max(1.0, 20 / f) * fs); x = (.5 * np.sin(2 * np.pi * f * np.arange(settle + n) / fs)).astype(np.float32)
        try: got = fit(tool.render(filt(shape, fc, r, slope), x, fs)[0][settle:], f, fs, settle) / fit(x[settle:].astype(float), f, fs, settle)
        except ArithmeticError: errors += 1; continue
        a = R.response([f], shape, fc, r, slope, fs)[0]
        if abs(a) >= 1e-3: worst = max(worst, abs(db(got) - db(a)))
        else: low = max(low, abs(got - a))
    T.verdict("F1 tones", worst <= .01 and low <= 1.15e-6 and not errors, f"24 drawn tones, {errors} ERROR: {worst:.2e} dB; under -60 dB {low:.2e} complex")
if on("notch"):
    worst = 0.0; n = 0
    for fs in RATES:
        for fc in cuts(fs):
            for slope in (12, 24):
                for r in FOUR:
                    settle = int(30 / R.fall("notch", fc, r, slope, fs)) + 1; x = (.5 * np.sin(2 * np.pi * fc * np.arange(settle + fs) / fs)).astype(np.float32); y = tool.render(filt("notch", fc, r, slope), x, fs)[0][settle:]
                    worst = max(worst, abs(fit(y, fc, fs, settle)) / .5); n += 1
    T.verdict("F3", worst <= 1.15e-6, f"{n} notches, tone at fc: {worst:.2e} of the tone (limit 1.15e-6)")
if on("reference"):
    worst = 0.0; runs = 0; rng = np.random.default_rng(6909)
    def compare(x, fs, *s):
        global worst, runs
        y = tool.render(filt(*s), x, fs)
        for c in range(len(y)): worst = max(worst, np.abs(y[c] - R.run(np.atleast_2d(x)[c], *s, fs)).max())
        runs += 1; return y
    for fs in RATES:
        n = 12000; clicks = np.zeros(n); clicks[rng.integers(0, n, 12)] = rng.choice((-1, 1), 12)
        for fc in cuts(fs):
            for shape in SHAPES:
                for slope in (12, 24):
                    for r in (0, .5, 1):
                        for x in (rng.uniform(-1, 1, n), clicks, .9 * np.sin(2 * np.pi * min(fc, .4 * fs) * np.arange(n) / fs)): compare(x.astype(np.float32), fs, shape, fc, r, slope)
    T.verdict("F6", worst <= 1e-9, f"{runs} runs of noise, clicks and tones: largest difference {worst:.2e} of full scale (limit 1e-9)")
    worst = 0.0; runs = 0; faults = 0; peak = (0, "")
    for name, (fs, x, _, _) in (made := F.make()).items():
        for s in F.filter_settings(made)[name]:
            y = compare(x, fs, *s); faults += not np.isfinite(y).all(); faults += bool(((y != 0) & (np.abs(y) < 2.0 ** -126)).any())
            if len(x) == 2: faults += not np.array_equal(tool.render(filt(*s), x[::-1], fs), y[::-1]); faults += "opposed" in name and not np.array_equal(y[0], -y[1])
            g = np.abs(y).max() / np.abs(x).max(); peak = max(peak, (float(g), f"{name}, {s[0]} {s[3]}, {s[1]:.0f} Hz, r {s[2]:.2f}"))
    T.verdict("separate", worst <= 1e-9 and not faults, f"{runs} runs on the 56 separate sounds: {worst:.2e} from the reference; {faults} faults (finite, no tiny values, channels exchanged, opposed channels)")
    T.report("separate", f"largest growth of the peak: {db(peak[0]):+.2f} dB ({peak[1]})")
if on("silence"):
    late = 0; share = 0.0; worst = (0, "", None); slow = {}
    for fs in RATES:
        for fc in cuts(fs):
            top = (0, "", None)
            for shape in SHAPES:
                for slope in (12, 24):
                    for r in SIX:
                        b = R.bound(shape, fc, r, slope, fs)
                        for sound in ("noise", "square"):
                            t = int(tool.ask(f"decay {sound} {fs} {b} {filt(shape, fc, r, slope)}")[0]); late += t < 0 or t > b; share = max(share, t / b if t >= 0 else 9); top = max(top, (t / fs, f"{shape} {slope}, r {r}, {sound}", (shape, fc, r, slope)))
            worst = max(worst, top); slow[fs] = max(slow.get(fs, top), top); T.report("F7", f"{fs} Hz, cut-off {fc:g} Hz: slowest to exact 0 {top[0]:.2f} s ({top[1]})")
    T.verdict("F7", not late, f"{late} later than the bound of the addendum, nothing not finite; at most {share:.2f} of the bound; slowest {worst[0]:.1f} s ({worst[1]})")
    bad = 0; text = []
    for fs in RATES:
        for s in dict.fromkeys((slow[fs][2], ("lowpass", *slow[fs][2][1:]))):
            fc = s[1]; n = int(tool.ask(f"decay square {fs} {R.bound(*s, fs)} {filt(*s)}")[0]); x = np.zeros(10 * fs + n + 1000, np.float32); x[:10 * fs] = np.where(((np.arange(10 * fs) + .5) * fc / fs) % 1 < .5, 1, -1)
            y = tool.render(filt(*s), x, fs)[0]; last = np.flatnonzero(y)[-1]; bad += not np.isfinite(y).all() or last >= 10 * fs + n or bool(((y != 0) & (np.abs(y) < 2.0 ** -126)).any()); text.append(f"{fs} Hz {s[0]} {s[3]} r {s[2]}: {(last - 10 * fs + 1) / fs:.1f} s (states {n / fs:.1f} s)"); del x, y
    T.verdict("F7 render", not bad, "the slowest corner of each rate through renderAudio, exact 0 at the output after: " + "; ".join(text))
if on("headroom"):
    limits = dict(lowpass=28.8, highpass=28.8, bandpass=2.2, notch=8.4); table = {}; off = 0.0; runs = 0; reach = 0.0; count = 0; tried = 0
    for fs in RATES:
        for fc in cuts(fs):
            for shape in SHAPES:
                for slope in (12, 24):
                    for r in SIX:
                        h = impulse(shape, fc, r, slope, fs, 30); x = np.zeros(len(h)); x[0] = 1; total = np.abs(h).sum(); off = max(off, abs(db(total) - db(np.abs(sosfilt(R.biquads(shape, fc, r, slope, fs), x)).sum()))); runs += 1
                        table[shape, slope] = max(table.get((shape, slope), (0,)), (float(total), fs, fc, r))
    T.verdict("headroom", off <= .01, f"{runs} settings: sum of the absolute impulse response within {off:.1e} dB of the reference's (limit 0.01)")
    for (shape, slope), (total, fs, fc, r) in table.items(): T.report("headroom", f"{shape} {slope}: any sound at all grows by at most {db(total):+.2f} dB (at {fs} Hz, cut-off {fc:g} Hz, r {r})")
    f8 = []; ok = True
    for (shape, slope), (total, *at) in list(table.items()) + [((s, sl), (None, 44100, 1000, 1)) for s in SHAPES for sl in (12, 24)]:
        fs, fc, r = at; h = impulse(shape, fc, r, slope, fs, 30); x = np.where(h[::-1] < 0, -1, 1).astype(np.float32); y, enc = tool.render(filt(shape, fc, r, slope), x, fs, True); y = y[0]; reach = max(reach, abs(db(np.abs(y).max()) - db(np.abs(h).sum())))
        for bits, said in zip((16, 24), enc): q = np.rint(y * 2.0 ** (bits - 1)); count += abs(int(((q > 2 ** (bits - 1) - 1) | (q < -2 ** (bits - 1))).sum()) - said); tried += 1
        count += abs(int((np.abs(y) > 1).sum()) - enc[2])
        if total is None:
            rng = np.random.default_rng(6909); sq = np.where(((np.arange(fs) + .5) * fc / fs) % 1 < .5, 1, -1); grows = max(np.abs(tool.render(filt(shape, fc, r, slope), v.astype(np.float32), fs)).max() for v in (rng.uniform(-1, 1, fs), sq, h * 0 + x)); f8.append(f"{shape} {slope} {db(grows):+.2f}"); ok &= db(grows) < limits[shape]
            v = rng.uniform(-1, 1, fs).astype(np.float32); ok &= np.abs(tool.render(filt(shape, fc, r, slope), v / 2, fs) - tool.render(filt(shape, fc, r, slope), v, fs) / 2).max() <= 1e-12
    T.verdict("F8", ok, "fc 1 kHz, 44.1 kHz, r 1, noise, square and the worst sound: " + ", ".join(f8) + " dB; half the input gives half the output")
    T.verdict("no limiter", reach <= .01, f"the worst sound at full scale reaches the sum within {reach:.1e} dB, up to {db(max(v[0] for v in table.values())):+.2f} dBFS")
    T.verdict("clipping", count == 0, f"{tried} encodings at 16 and 24 bit, and float: the encoder's number of clipped (over) samples is the number counted from outside; {count} differ")
if on("rest"):
    ratio = 0.0
    for shape in SHAPES:
        for fs, fc, r in ((44100, 1000, .5), (192000, 20, 0), (44100, 20, 1)):
            a, b = (float(v) for v in tool.ask(f"time {fs} {filt(shape, fc, r, 24)}")); ratio = max(ratio, b / a)
    y = np.abs(tool.render(filt("highpass", 100, 1, 24), np.zeros(44100, np.float32), 44100)).max(); T.verdict("F9", ratio <= 1.5 and y == 0, f"silence gives {y}; 10 s of silence after noise take at most {ratio:.2f} of the time for noise (limit 1.5); tiny values: see F7 and separate")
    v = np.random.default_rng(6909).uniform(-1, 1, (2, 44100)).astype(np.float32); bad = 0
    for shape in SHAPES:
        for slope in (12, 24):
            e = filt(shape, 700, .8, slope); y = tool.render(e, v, 44100); same = tool.render(e, np.array([v[0], v[0]]), 44100); bad += not np.array_equal(same[0], same[1]); bad += not np.array_equal(same[0], y[0]); bad += not np.array_equal(tool.render(e, v[::-1], 44100), y[::-1]); bad += not np.array_equal(tool.render(e, v, 44100), y)
            z = v.copy(); z[0, :5] = -0.0; bad += tool.render("bypass " + e, z, 44100).tobytes() != z.astype(float).tobytes()
    T.verdict("F10 F11", not bad, f"identical, exchanged, alone, twice, bypassed (-0 kept): {bad} differences")
    said = []; let = 0
    for fs, s in [(44100, ("lowpass", 1000, .5, sl)) for sl in (6, 18, 36, 48)] + [(44100, ("lowpass", 19.999, .5, 12)), (44100, ("lowpass", 10, .5, 12))] + [(fs, ("notch", math.nextafter(R.limit(fs), 1e9), 0, 24)) for fs in (8000, 44100, 48000)] + [(48000, ("highpass", 30000, 0, 12))]:
        try: tool.render(filt(*s), np.zeros(100, np.float32), fs); let += 1
        except Refused as e: said.append(str(e))
    for fs in RATES:
        for fc in (20, R.limit(fs)): tool.render(filt("lowpass", fc, 1, 24), np.zeros(100, np.float32), fs)
    T.verdict("F13", not let and all(v.startswith("unsupported_stage") for v in said), f"{len(said)} settings outside the limits refused, {let} rendered; the limits themselves render. First answer: {said[0]}")
print(f"{len(T.failed)} FAIL", *T.failed); sys.exit(bool(T.failed))
