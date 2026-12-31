"""D-73: the filter and the shaper in the whole chain, against an independent reference (python chain.py <path of sv_effect_tool>). Exit 1 when a criterion fails.
The product gives the sound after pitch and stretch (a chain without effects, fades, gain or normalising); everything after that is made here, in Python, from the
specifications: equaliser (DSP-SPECIFICATIONS 10), width (11), SPEC-SVF-1, SPEC-TRANSIENT-1, linear fades, gain, peak normalising. Limit fixed before the first run:
C1  the largest difference at most 1e-9 of full scale, or of the largest value where that is over full scale; the length equal; nothing that is not finite
C2  a chain with every effect in bypass, and one without effects, are the same bytes
C3  the same chain twice gives the same bytes"""
import itertools, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tool as T
S = T.load("svf_reference", "..", "svf", "reference.py"); X = T.load("transient_reference", "..", "transient", "reference.py")

def peak_eq(x, fs, f, db, q):
    w = 2 * np.pi * f / fs; c = np.cos(w); al = np.sin(w) / (2 * q); a = 10 ** (db / 40); b0, b1, b2, a0, a1, a2 = 1 + al * a, -2 * c, 1 - al * a, 1 + al / a, -2 * c, 1 - al / a
    from scipy.signal import lfilter
    return np.array([lfilter([b0 / a0, b1 / a0, b2 / a0], [1, a1 / a0, a2 / a0], ch) for ch in x])
def effect(x, fs, e):
    w = e.split()
    if w[0] == "bypass": return x
    if w[0] == "filter": return np.array([S.run(ch, w[1], float(w[2]), float(w[3]), int(w[4]), fs) for ch in x])
    if w[0] == "transient": return X.apply(x, fs, float(w[1]), float(w[2]), float(w[3]))[0]
    if w[0] == "peak": return peak_eq(x, fs, *map(float, w[1:]))
    a, b = (1 + float(w[1])) / 2, (1 - float(w[1])) / 2; return np.array([a * x[0] + b * x[1], b * x[0] + a * x[1]])
def finish(x, fin, fout, gain, target):
    x = x.copy(); n = x.shape[1]
    for k in range(min(fin, n)): x[:, k] *= k / fin
    for k in range(min(fout, n)): x[:, n - 1 - k] *= k / fout
    x = x * 10 ** (gain / 20)
    if target != "-" and np.abs(x).max() > 0: x = x * (10 ** (float(target) / 20) / np.abs(x).max())
    return x

def main():
    t = T.Tool(sys.argv[1]); v = T.Table(); rng = np.random.default_rng(0xD73)
    def run(x, fs, st, ratio, rev, fin, fout, gain, target, effects):
        np.asarray(x, np.float32).tofile(t.a); t.ask(f"chain {fs} {len(x)} {t.a} {t.b} {st} {ratio} {rev} {fin} {fout} {gain} {target} {' + '.join(effects) or 'none'}"); return np.fromfile(t.b).reshape(len(x), -1)
    worst = (0, ""); bad = []; changed = []; again = []; n = 0; over = 0
    orders = [["filter lowpass 420.0 0.65 24", "transient 6.0 -3.0 0.5"], ["transient -12.0 12.0 0.2", "filter highpass 3000.0 1.0 12"],
              ["peak 200.0 6.0 1.4", "filter bandpass 900.0 0.4 24", "width 1.6", "transient 12.0 5.0 0.9"], ["transient 12.0 12.0 0.0", "width 0.3", "filter notch 60.0 0.0 12", "peak 5000.0 -9.0 3.0"]]
    for fs, (st, ratio), rev, fx, (fin, fout, gain, target) in itertools.product((44100, 96000), ((0, "-"), (5, "-"), (-7, "-"), (0, "1.5"), (3, "0.8")), (0, 1), orders, ((0, 0, 0.0, "-"), (700, 4000, -4.5, "-"), (0, 900, 9.0, "0.0"))):
        m = fs // 4; at = np.arange(m) / fs; hits = np.exp(-(at % .06) * 70)
        x = np.array([hits * rng.uniform(-1, 1, m) * .9, .5 * hits * rng.uniform(-1, 1, m) + .3 * np.sin(2 * np.pi * 97 * at)], np.float32)
        base = run(x, fs, st, ratio, rev, 0, 0, 0.0, "-", []); want = base
        for e in fx: want = effect(want, fs, e)
        want = finish(want, fin, fout, gain, target); got = run(x, fs, st, ratio, rev, fin, fout, gain, target, fx); name = f"{fs} {st} {ratio} {rev} {fx} {fin} {gain} {target}"; n += 1
        if got.shape != want.shape or not np.isfinite(got).all(): bad.append(name); continue
        top = np.abs(want).max(); over += top > 1; d = np.abs(got - want).max() / max(1.0, top)
        if d > worst[0]: worst = (d, name)
        plain = run(x, fs, st, ratio, rev, fin, fout, gain, target, []); off = run(x, fs, st, ratio, rev, fin, fout, gain, target, ["bypass " + e for e in fx])
        if plain.tobytes() != off.tobytes(): changed.append(name)
        if run(x, fs, st, ratio, rev, fin, fout, gain, target, fx).tobytes() != got.tobytes(): again.append(name)
    v.verdict("C1", not bad and worst[0] <= 1e-9, f"{n} chains, {over} of them over full scale; largest difference {worst[0]:.3g} at {worst[1]}; wrong length or not finite: {bad[:3]}")
    v.verdict("C2", not changed, f"{len(changed)} of {n} chains in bypass are not the bytes of the chain without effects")
    v.verdict("C3", not again, f"{len(again)} of {n} chains differ the second time")
    sys.exit(1 if v.failed else 0)
main()
