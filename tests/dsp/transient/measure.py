"""Criteria T1 to T10, T12 and T14 of SPEC-TRANSIENT-1 with addendum 1, on the product. T11's bytes are held by the unit tests; T13 and T15 are not measured here.
    measure.py SV_EFFECT_TOOL; exit 1 when one fails"""
import math, os, sys
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "effects"))
from tool import Tool, Table, Refused, shaper, load
R = load("transient_reference", "..", "transient", "reference.py"); F = load("fixtures", "fixtures.py")
tool = Tool(sys.argv[1]); T = Table(); FS = 44100; SIGNS = ((12, 12), (12, -12), (-12, 12), (-12, -12)); SPEEDS = (0, .5, 1); TINY = 2.0 ** -126
out = lambda x, fs, a, s, p=.5: tool.render(shaper(a, s, p), x, fs)
def level(x, a, b): return 10 * math.log10(np.mean(np.asarray(x[a:b], float) ** 2) + 1e-15)
def change(x, y, fs, h, a, b): i, j = h + int(a * fs / 1000), h + int(b * fs / 1000); return level(y, i, j) - level(x, i, j)
def gain_of(x, y):
    """The gain in dB of each frame, read from outside: the channel that is louder there. Where both are 0: nan."""
    x = np.atleast_2d(x).astype(float); y = np.atleast_2d(y); c = np.abs(x).argmax(0); i = np.arange(x.shape[1]); v = x[c, i]
    with np.errstate(all="ignore"): return np.where(v == 0, np.nan, 20 * np.log10(np.abs(y[c, i] / v)))
def tone(f, fs, n, level=.5): return (level * np.sin(2 * np.pi * f * np.arange(n) / fs)).astype(np.float32)
def burst(fs, f, decay, at=.1, length=.8, level=.5):
    t = np.arange(int(length * fs)) / fs - at; u = np.maximum(t, 0); return (np.where(t < 0, 0, np.minimum(1, u * 1000 / .2) * np.exp(-u * 1000 / decay)) * level * np.sin(2 * np.pi * f * t + 1.2)).astype(np.float32)
KINDS = ((60, 120), (200, 60), (3000, 30), (8000, 10)); H = int(.1 * FS); rng = np.random.default_rng(6909); noise = rng.uniform(-1, 1, (2, 3 * FS)).astype(np.float32)

# T1
worst = 0.0; runs = 0; blocks = lambda n: np.where((np.arange(n) // 2000) % 2, 1, 1e-4).astype(np.float32)
for fs in (44100, 48000, 96000):
    for x in (burst(fs, 200, 60), burst(fs, 3000, 30), noise[:1, :fs // 2] * .3, tone(55, fs, fs // 2), blocks(fs // 2), np.array([burst(fs, 60, 120), .1 * noise[0, :int(.8 * fs)]])):
        for p in SPEEDS:
            for a, s in SIGNS + ((6.5, -3), (0, 9), (-4, 0)): worst = max(worst, np.abs(out(x, fs, a, s, p) - R.apply(x, fs, a, s, p)[0]).max()); runs += 1
T.verdict("T1", worst <= 1e-9, f"{runs} runs: largest difference from the reference {worst:.2e} of full scale (limit 1e-9)")
# T2
z = noise[:, :5000].copy(); z[:, ::7] = -0.0; same = lambda e, x: tool.render(e, x, FS).tobytes() == np.atleast_2d(x).astype(float).tobytes()
T.verdict("T2", all(same(e, x) for e in (shaper(0, 0), shaper(0, 0, None), "bypass " + shaper(12, -12)) for x in (z, z[0])), "bypass, and A = S = 0: every byte as before, -0 too, one and two channels")
# T3, T12
x = blocks(3 * FS); g = {a: gain_of(x, out(x, FS, a, a, 1)[0]) for a in (12, -12)}; top = max(np.abs(v).max() for v in g.values()); move = max(np.abs(np.diff(v)).max() for v in g.values())
T.verdict("T3", top <= 12 + 1e-9, f"jumps of 80 dB, p 1: largest gain {top:.6f} dB (limit 12; read from outside within 1e-9)"); T.verdict("T12", move <= .6, f"the same: largest movement between two frames {move:.3f} dB (limit 0.6)")
# T4
bad = 0; end = 0.0; settled = 0.0
for fs in (44100, 48000, 96000):
    L = R.look_ahead(fs)
    for f in (30, 40, 55, 110, 440, 5000):
        for p in SPEEDS:
            x = tone(f, fs, 3 * fs); y = out(x, fs, 12, 12, p)[0]; N = len(x); bad += not np.array_equal(y[2 * fs:N - L], x[2 * fs:N - L].astype(float)); d = np.flatnonzero(y[:N - L] != x[:N - L]); settled = max(settled, (d[-1] + 1) / fs if len(d) else 0); end = max(end, np.nanmax(np.abs(gain_of(x[N - L:], y[N - L:]))))
T.verdict("T4", bad == 0, f"54 steady tones, 2 s to the look-ahead before the end: {bad} not bit-identical"); T.report("T4", f"start: gain 0 for good after at most {settled:.2f} s; end: largest gain in the last 1 ms {end:.3f} dB")
# T5, T6
ok5 = ok6 = True; t5 = []; t6 = []
for f, dec in KINDS:
    x = burst(FS, f, dec); d = {k: out(x, FS, *k)[0] for k in ((12, 0), (-12, 0), (0, 12), (0, -12))}; c = {k: (change(x, y, FS, H, 0, 10), change(x, y, FS, H, 60, 200)) for k, y in d.items()}
    ok5 &= c[12, 0][0] >= 11 and c[-12, 0][0] <= -11 and all(abs(c[a, 0][1]) < .1 for a in (12, -12)); ok6 &= c[0, 12][1] >= 6 and c[0, -12][1] <= -6 and all(abs(c[0, s][0]) < .1 for s in (12, -12))
    t5.append(f"{f} Hz {c[12, 0][0]:+.1f} / {c[-12, 0][0]:+.1f}, later {c[12, 0][1]:+.2f} / {c[-12, 0][1]:+.2f}"); t6.append(f"{f} Hz {c[0, 12][1]:+.1f} / {c[0, -12][1]:+.1f}, first {c[0, 12][0]:+.2f} / {c[0, -12][0]:+.2f}")
T.verdict("T5", ok5, "attack +12 / -12, 0 to 10 ms in dB: " + "; ".join(t5)); T.verdict("T6", ok6, "sustain +12 / -12, 60 to 200 ms in dB: " + "; ".join(t6))
# T7
one = burst(FS, 200, 40, 0, .088); x = np.concatenate([one] * 12); c = change(x, out(x, FS, 12, 0)[0], FS, 8 * len(one), 0, 5); T.verdict("T7", c >= 9, f"the ninth of twelve hits 88 ms apart, attack +12, first 5 ms: {c:+.2f} dB (limit 9)")
# T8
bad = 0; worst = 0.0
def one_gain(x, fs, p):
    global bad, worst
    for a, s in SIGNS:
        y = out(x, fs, a, s, p); u = (np.abs(x) > 1e-6).all(0) & (np.abs(y) > 1e-6).all(0)
        if u.any(): q = y[:, u] / x[:, u].astype(float); worst = max(worst, np.abs(q[0] - q[1]).max())
        bad += not np.array_equal(out(x[::-1], fs, a, s, p), y[::-1])
for x in (np.array([burst(FS, 200, 60), .1 * noise[0, :int(.8 * FS)]]), noise[:, :FS] * np.array([[.5], [.05]], np.float32)): one_gain(x, FS, .5)
y = out(np.array([noise[0], noise[0]]), FS, 12, -12); bad += not np.array_equal(y[0], y[1]); bad += not np.array_equal(y[0], out(noise[0], FS, 12, -12)[0])
T.verdict("T8", bad == 0 and worst <= 1e-12, f"gain of the two channels within {worst:.1e} (limit 1e-12); identical and exchanged channels: {bad} differences")
# T9
bad = 0
for a, s in SIGNS:
    for p in SPEEDS:
        bad += bool(out(np.zeros(FS, np.float32), FS, a, s, p).any()); q = (.001 * noise[0]).astype(np.float32); q[::9] = -0.0; bad += np.abs(q).max() > .001 or out(q, FS, a, s, p).tobytes() != q[None].astype(float).tobytes()
        x = np.r_[burst(FS, 200, 20), np.zeros(FS, np.float32), np.full(FS, 2.0 ** -100, np.float32)]; y = out(x, FS, a, s, p)[0]; bad += bool(((y != 0) & (np.abs(y) < TINY)).any()); bad += bool(y[x == 0].any())
T.verdict("T9", bad == 0, f"silence is exact 0, a sound never over -60 dBFS keeps every byte, no tiny value: {bad} faults")
# T10
spread = 0.0
for a, s in SIGNS:
    v = []
    for fs in (44100, 48000, 96000): x = burst(fs, 200, 60); y = out(x, fs, a, s)[0]; v.append([change(x, y, fs, int(.1 * fs), *w) for w in ((0, 10), (20, 60), (60, 200))])
    spread = max(spread, np.ptp(np.array(v), axis=0).max())
T.verdict("T10", spread <= .1, f"44.1, 48 and 96 kHz: within {spread:.4f} dB (limit 0.1)")
# T14
said = []; let = 0
for a, s in ((12.0001, 0), (0, -12.0001), (24, 0), (-24, 24)):
    try: out(noise[0], FS, a, s); let += 1
    except Refused as e: said.append(str(e))
T.verdict("T14", not let and all(v.startswith("unsupported_stage") for v in said), f"{len(said)} beyond 12 dB refused, {let} rendered (another algorithm, keyFor and old keys: unit tests). First answer: {said[0]}")

# addendum 1: before the hit, short hits, under the floor, latency, headroom
L = R.look_ahead(FS); early = 0
for bed in (-50, -70):
    pre = 0.0; where = ""
    for f, dec in KINDS:
        x = tone(700, FS, int(.8 * FS), 10 ** (bed / 20)) ; hit = burst(FS, f, dec); x[H:] = (x + hit)[H:]
        for a, s in SIGNS:
            g = gain_of(x, out(x, FS, a, s)[0]); near = np.nanmax(np.abs(g[H - L:H])); early += bool(np.nan_to_num(g[H - L - 200:H - L]).any())
            if near > pre: pre, where = near, f"{f} Hz, A {a}, S {s}"
    T.report("before a hit", f"quiet tone of {bed} dBFS: up to {pre:.2f} dB in the last 1 ms before the hit ({where})")
T.verdict("before a hit", early == 0, f"gain exactly 0 in the 200 frames before that: {early} runs not")
for ms in (.5, 1, 2, 5, 10, 20):
    x = np.zeros(FS // 2, np.float32); n = int(ms * FS / 1000); x[5000:5000 + n] = tone(3000, FS, n); r = []
    for a in (12, -12): y = out(x, FS, a, 0)[0]; r.append(f"{'+' if a > 0 else '-'}12: peak {20 * math.log10(np.abs(y).max() / np.abs(x).max()):+.2f}, energy {10 * math.log10((y ** 2).sum() / (x.astype(float) ** 2).sum()):+.2f} dB")
    T.report("short hit", f"{ms:g} ms: attack " + "; ".join(r))
for p in SPEEDS:
    r = []
    for a, s in ((12, 0), (-12, 0), (0, 12), (0, -12)):
        x = tone(700, FS, 3 * FS, 10 ** (-70 / 20)); x[H:H + int(.7 * FS)] += burst(FS, 200, 60, 0, .7); y = out(x, FS, a, s, p)[0]; d = np.flatnonzero(y != x); g = gain_of(x, y); after = H + int(.06 * FS); r.append(f"A {a} S {s}: {(d[-1] + 1 - H) / FS:.2f} s, {g[after:][np.nanargmax(np.abs(g[after:]))]:+.1f} dB")
    T.report("under floor", f"hit of 200 Hz, decay 60 ms, then -70 dBFS, p {p}: unchanged for good after, and largest gain from 60 ms on: " + "; ".join(r))
x = np.zeros(FS, np.float32); x[9000] = 1; y = out(x, FS, 12, 12)[0]; T.verdict("latency", list(np.flatnonzero(y)) == [9000], f"a single frame at 9000 comes out at {list(np.flatnonzero(y))}: 0 frames of delay")

# the separate sounds
far = worst = 0.0; bad = 0; top = 0.0; move = {}; faults = 0; runs = 0; heads = 0; count = 0; peak = (0, ""); ch = {}; low = []; missed = 0; made = passed = altered = other = 0
for name, (fs, x, drawn, hits) in F.make().items():
    for p in SPEEDS:
        for a, s in SIGNS:
            y, enc = tool.render(shaper(a, s, p), x, fs, True); ref, g = R.apply(x, fs, a, s, p); runs += 1; far = max(far, np.abs(y - ref).max()); seen = gain_of(x, y); fin = np.abs(np.r_[0, seen[np.isfinite(seen)]]).max(); top = max(top, fin)
            other += not np.isfinite(y).all(); faults += not np.isfinite(y).all(); faults += bool(((y != 0) & (np.abs(y) < TINY)).any())
            src = x.astype(float); t = (y != 0) & (np.abs(y) < TINY); own = (src != 0) & (np.abs(src) < TINY); made += int((t & ~own).sum()); passed += int((t & own & (y == src)).sum()); altered += int((t & own & (y != src)).sum())  # addendum 2
            if len(x) == 2: turned = "opposed" in name and not np.array_equal(y[0], -y[1]); faults += turned; other += turned; one_gain(x, fs, p) if p == .5 and (a, s) == (12, 12) else None
            if len(g) > 1: move[fs] = max(move.get(fs, 0), np.abs(np.diff(g)).max())
            for bits, said_n in zip((16, 24), enc): q = np.rint(y * 2.0 ** (bits - 1)); count += abs(int(((q > 2 ** (bits - 1) - 1) | (q < -2 ** (bits - 1))).sum()) - said_n)
            if np.abs(x).max() > 0: peak = max(peak, (float(np.abs(y).max() / np.abs(x).max()), f"{name}, A {a}, S {s}, p {p}"))
            if p == .5 and (hits and not name.startswith(("low", "slice", "full"))):
                for h in hits:
                    for w in ((0, 10), (60, 200)):
                        i, j = h + int(w[0] * fs / 1000), h + int(w[1] * fs / 1000)
                        if j > x.shape[1] or 10 * math.log10(np.mean(x[:, i:j].astype(float) ** 2) + 1e-15) < -80: missed += 1; continue
                        ch.setdefault((a, s, w), []).append(10 * math.log10((np.mean(y[:, i:j] ** 2) + 1e-15) / (np.mean(x[:, i:j].astype(float) ** 2) + 1e-15)))
        if name.startswith("low"): f = drawn[0]["tone"]; q = np.abs(R.gain(x, fs, 12, 12, p)[2 * fs:x.shape[1] - R.look_ahead(fs)]).max(); low.append((f, p, q))
T.verdict("separate", far <= 1e-9 and top <= 12 + 1e-6 and not faults and not bad and worst <= 1e-12, f"{runs} runs on the 56 separate sounds: {far:.2e} from the reference; largest gain {top:.6f} dB; {faults} faults; channels' gain within {worst:.1e}")
T.verdict("separate N1", far <= 1e-9 and top <= 12 + 1e-6 and not other and not bad and worst <= 1e-12 and made == 0, f"addendum 2, the same {runs} runs: {made} new tiny values, {passed} passed through, {altered} changed; {other} other faults")
T.verdict("clipping", count == 0, f"the encoder's number of clipped samples at 16 and 24 bit is the number counted from outside in all {runs} runs: {count} differ")
T.verdict("headroom", peak[0] <= 10 ** .6 * (1 + 1e-9), f"largest growth of a peak {20 * math.log10(peak[0]):+.2f} dB (limit 12): {peak[1]}")
T.report("separate", "largest movement of the gain between two frames: " + ", ".join(f"{v:.2f} dB at {k} Hz" for k, v in sorted(move.items())))
for (a, s, w), v in sorted(ch.items()): T.report("separate", f"A {a:+d} S {s:+d}, {w[0]} to {w[1]} ms, {len(v)} hits: 5 %, middle, 95 % of the change {np.percentile(v, 5):+.1f}, {np.median(v):+.1f}, {np.percentile(v, 95):+.1f} dB")
T.report("separate", f"windows not measured (under -80 dBFS or past the end): {missed}")
T.report("low tones", "largest gain from 2 s on: " + ", ".join(f"{f:.1f} Hz p {p}: {q:.2f} dB" for f, p, q in sorted(low)))
print(f"{len(T.failed)} FAIL", *T.failed); sys.exit(bool(T.failed))
