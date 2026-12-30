"""Measurements of docs/research/editor/AKAI-CHARACTER-CRITERIA-1.md (Classic, Revised and Hard only). Every definition, limit, seed
and tolerance is in that document and was committed before the first run on the product.

  character.py validate OUTDIR                                  known detunings only; the product is not run
  character.py grid MODE RATE PORT REF WORKDIR OUTDIR DSPLAB    MODE 0, 1, 2; RATE in Hz
  character.py report OUTDIR                                    verdicts from the tables
  character.py short|tail|half|loop PORT REF WORKDIR OUTDIR
"""
import csv, itertools, math, os, subprocess, sys
import numpy as np
from scipy.optimize import minimize_scalar

MODES = ("CLASSIC", "REVISED", "HARD")
RATES = (22050, 44100, 48000, 88200, 96000, 192000)
CYCLES = (20, 50, 100, 200, 400, 700, 1000, 1400, 2000)
RATIOS = (.25, .3737, .5, .8, 1.0, 1.0375, 1.25, 1.618, 2.0, 4.0)
SEED_VALIDATE, SEED_GRID, SEED_SHORT = 6901, 6903, 6904
AMP = .5
SIGMA = 2.0 ** -24 / math.sqrt(12)          # rounding of a 32-bit float between 0.5 and 1, taken for every sample
SPAN, LIMIT, UNSURE = 200.0, 1.0, .1        # cents: search each way; the criterion; 3 standard errors at most
CONTAMINATED = 1e-5                         # RMS of what the fit leaves, in full scale
FIRST_TOL_DB = .001

rnd = lambda x: int(math.floor(x + .5))
def geometry(mode, cyc, fs):
    C = max(4, rnd(cyc * fs / 44100)); F = {0: max(1, rnd(C * 2 / 3)), 1: max(2, rnd(C * .3)), 2: 0}[mode]
    return C, F, max(1, C // 20) if mode == 1 else 0
db = lambda r: 10 * np.log10(np.maximum(r, 1e-30))
q16 = lambda y: np.clip(np.rint(np.asarray(y, np.float64) * 32768), -32768, 32767)
f32 = lambda x: np.asarray(x, np.float32)
def tone(f, fs, n, phase): t = 2 * np.pi * f / fs * np.arange(n) + phase; return f32(AMP * np.stack([np.sin(t), np.cos(t)], 1))

# ---- the estimator: one frequency, and an own amplitude and phase for every segment
def basis(w, L): m = np.arange(L) - (L - 1) / 2; return np.linalg.qr(np.stack([np.cos(w * m), np.sin(w * m)], 1))[0]
def residual(groups, w):
    r = 0.0
    for Y in groups: Q = basis(w, Y.shape[1]); e = Y - (Y @ Q) @ Q.T; r += float((e * e).sum())
    return r
def standard_error_cents(groups, w):
    J = 0.0
    for Y in groups:
        L = Y.shape[1]; m = np.arange(L) - (L - 1) / 2; B = np.stack([np.cos(w * m), np.sin(w * m)], 1); c = np.linalg.lstsq(B, Y.T, rcond=None)[0]
        d = -np.outer(m * np.sin(w * m), c[0]) + np.outer(m * np.cos(w * m), c[1]); Q = np.linalg.qr(B)[0]; d -= Q @ (Q.T @ d); J += float((d * d).sum())
    return math.inf if J <= 0 else SIGMA / math.sqrt(J) / w * 1200 / math.log(2)
def estimate(segments, fs, nominal, overlap=1.0):
    """(cents from nominal, 3 standard errors in cents, status, second method's cents). Segments of any lengths; under 3 frames is not used."""
    by = {}
    for s in segments:
        if len(s) >= 3: by.setdefault(len(s), []).append(np.asarray(s, np.float64))
    if not by: return math.nan, math.inf, "TOO_SHORT", math.nan
    groups = [np.array(v) for v in by.values()]; w0 = 2 * np.pi * nominal / fs; at = lambda c: w0 * 2 ** (c / 1200); L = max(by)
    total = sum(Y.size for Y in groups)
    if sum(len(Y) * (Y.shape[1] - 2) for Y in groups) < 2: return math.nan, math.inf, "TOO_SHORT", math.nan
    top = min(SPAN, 1200 * math.log2(math.pi * .999 / w0)); step = min(20.0, 1200 / math.log(2) * (2 * np.pi / (8 * L)) / w0)
    grid = np.linspace(-SPAN, top, int(math.ceil((SPAN + top) / step)) + 1); r = [residual(groups, at(c)) for c in grid]; i = int(np.argmin(r))
    if i in (0, len(grid) - 1): return grid[i], math.inf, "OUT_OF_RANGE", math.nan
    c = float(minimize_scalar(lambda u: residual(groups, at(u)), bounds=(grid[i - 1], grid[i + 1]), method="bounded", options={"xatol": 1e-9, "maxiter": 300}).x)
    e3 = 3 * standard_error_cents(groups, at(c)) * math.sqrt(max(1.0, overlap)); rms = math.sqrt(residual(groups, at(c)) / total)
    # second method, reported only: x[n-d] + x[n+d] = 2 cos(w d) x[n], which needs no phase and no search
    a = b = 0.0; d = max(1, min((L - 1) // 2, int(round(math.pi / 2 / w0))))
    for Y in groups:
        if Y.shape[1] > 2 * d: m = Y[:, d:-d]; a += float(((Y[:, :-2 * d] + Y[:, 2 * d:]) * m).sum()); b += float((m * m).sum())
    v = a / b / 2 if b > 0 else 2; second = 1200 * math.log2(math.acos(v) / d / w0) if -1 < v < 1 else math.nan
    return c, e3, "CONTAMINATED" if rms > CONTAMINATED else "UNSURE" if e3 > UNSURE else "OK", second
def pick(total, length):
    """Which interiors are fitted: all, or spread evenly when they hold more than 40,000 frames (never fewer than 8)."""
    most = max(8, 40000 // max(1, length)); return range(total) if total <= most else [int(v) for v in np.linspace(0, total - 1, most)]
def interiors(y, n, mode, T, C, F, R, first=1):
    """The uncontaminated interior of every cycle from `first`: after the cross-fade, before the next cycle, and no read at or past the source's last frame."""
    ks = range(first, -(-len(y) // C)); ks = [ks[i] for i in pick(len(ks), C - F)]; out = []
    for k in ks:
        begin = k * C + (F if k else 0); end = min((k + 1) * C, len(y), k * C + n - 2 - int(math.floor(k * C / T)) - (R if k else 0))
        if end - begin >= 3: out.append(y[begin:end])
    return out

# ---- the product and the original
class Programs:
    def __init__(self, port, ref, work): self.port, self.ref, self.w = port, ref, work; os.makedirs(work, exist_ok=True)
    def p(self, n): return os.path.join(self.w, n)
    def run(self, x, mode, T, cyc, fs, frames=None):
        """(ours in double, the original's in single precision, our joins)"""
        x = f32(x); x = x[:, None] if x.ndim == 1 else x; nc = str(x.shape[1]); x.tofile(self.p("i.f32"))
        N = int(np.rint(len(x) * T)) if frames is None else frames
        subprocess.run([self.port, self.p("i.f32"), nc, str(mode), repr(float(T)), str(cyc), str(fs), str(N), self.p("o.f64"), self.p("j.txt")], check=True)
        subprocess.run([self.ref, self.p("i.f32"), nc, str(mode), repr(float(T)), str(cyc), str(fs), self.p("r.f32")], check=True)
        return (np.fromfile(self.p("o.f64"), np.float64).reshape(-1, x.shape[1]), np.fromfile(self.p("r.f32"), np.float32).astype(float).reshape(-1, x.shape[1]),
                np.loadtxt(self.p("j.txt"), ndmin=2))
def lsb(a, b): m = min(len(a), len(b)); return int(np.abs(q16(a[:m]) - q16(b[:m])).max())
def table(path, rows):
    with open(path, "w", newline="") as f: w = csv.DictWriter(f, rows[0].keys(), lineterminator="\n"); w.writeheader(); w.writerows(rows)
num = lambda v, d=4: "" if v is None or (isinstance(v, float) and math.isnan(v)) else f"{v:.{d}f}"

def levels(y, C): m = len(y) // C; return db((y[:m * C] ** 2).sum(1).reshape(m, C).mean(1) / AMP ** 2)
def whole_cycles(n, N, T, C, F, R):
    """How many cycles from the start are whole and read nothing at or past the source's last frame, themselves and what they fade from."""
    k = 0
    while (k + 1) * C <= N and k * C / T + C + R + 1 <= n - 1 and (k == 0 or (k - 1) * C / T + R + C + F + 1 <= n - 1): k += 1
    return k

def whole_output(y, fs, f, C, est):
    """Cents of the strongest tone (DSP-Lab, its defaults), and the lines beside the tone."""
    y = y[:100000]; M = len(y)
    try: from_f = 1200 * math.log2(est(y, fs).frequency_hz / f); cents = num(from_f, 3)
    except Exception as e: cents = "ERROR " + str(getattr(e, "code", type(e).__name__))
    m = np.arange(M); u = 2 * np.pi * m / M; win = .35875 - .48829 * np.cos(u) + .14128 * np.cos(2 * u) - .01168 * np.cos(3 * u)
    Z = 1 << int(math.ceil(math.log2(4 * M))); S = np.abs(np.fft.rfft(y * win, Z)) ** 2; hz = np.arange(len(S)) * fs / Z
    own = abs(np.dot(y * win, np.exp(-2j * np.pi * f / fs * m))) ** 2; beside = (np.abs(hz - f) > 4 * fs / M) & (hz > 4 * fs / M); i = int(np.argmax(np.where(beside, S, 0)))
    return cents, num(float(db(S[i] / max(own, 1e-300))), 2), num(float(hz[i] - f), 2), num((hz[i] - f) * C / fs, 2), num(100 * S[beside].sum() / S.sum(), 2), num(M / C, 1)

def fixtures():
    """Three tones for every setting of the grid, drawn once in this order. The first one also serves the whole-output measures."""
    g = np.random.default_rng(SEED_GRID); out = {}
    for mode, fs, cyc, T in itertools.product(range(3), RATES, CYCLES, RATIOS):
        out[mode, fs, cyc, T] = [(float(np.exp(g.uniform(math.log(55), math.log(min(10000, .4 * fs))))), float(g.uniform(0, 2 * np.pi))) for _ in range(3)]
    return out

def grid(mode, fs, P, outdir, dsplab):
    sys.path.insert(0, dsplab); from dsp_lab.analysis.frequency import estimate_frequency as est
    rows = []; tones = fixtures()
    for cyc, T in itertools.product(CYCLES, RATIOS):
        C, F, R = geometry(mode, cyc, fs); n = max(int(.4 * fs), int(math.ceil(14 * C / T)) + 2 * C)
        for i, (f, phase) in enumerate(tones[mode, fs, cyc, T]):
            x = tone(f, fs, n, phase); y, o, _ = P.run(x, mode, T, cyc, fs); N = min(len(y), len(o))
            c, e3, status, second = estimate(interiors(y[:, 0], n, mode, T, C, F, R), fs, f, T); co, _, so, _ = estimate(interiors(o[:N, 0], n, mode, T, C, F, R), fs, f, T)
            k = whole_cycles(n, N, T, C, F, R); a, b = levels(y[:k * C], C), levels(o[:k * C], C); qa, qb = levels(q16(y[:k * C]) / 32768, C), levels(q16(o[:k * C]) / 32768, C)
            da, dbb = np.diff(a), np.diff(b); s = np.abs(da[1:]); so_ = np.abs(dbb[1:])
            row = dict(mode=MODES[mode], rate=fs, cycle=cyc, ratio=T, tone=i, hz=num(f, 3), frames_in=n, frames_out=len(y), interior=C - F, status=status, cents=num(c, 5), three_se=num(e3, 5),
                       second_method=num(second, 5), original_status=so, original_cents=num(co, 5), cycles=k, steady_db=num(float(s.max()), 4), steady_original_db=num(float(so_.max()), 4),
                       lowest_db=num(float(a.min()), 4), first_db=num(float(da[0]), 5), first_original_db=num(float(dbb[0]), 5), first_16bit_db=num(float(qa[1] - qa[0]), 5),
                       first_16bit_original_db=num(float(qb[1] - qb[0]), 5), lsb=lsb(y, o), start_same=int(np.array_equal(y[:C], x[:C].astype(float))))
            w = [""] * 6; v = [""] * 6
            if i == 0: good = k * C; w = whole_output(y[:good, 0], fs, f, C, est); v = whole_output(o[:good, 0], fs, f, C, est)
            for name, a1, b1 in zip(("whole_cents", "side_db", "side_hz", "side_in_cycle_rates", "beside_percent", "cycles_in_view"), w, v): row[name] = a1; row["original_" + name] = b1
            rows.append(row)
    table(os.path.join(outdir, f"D69-A-grid-{MODES[mode].lower()}-{fs}.csv"), rows)

def short(P, outdir):
    g = np.random.default_rng(SEED_SHORT); rows = []
    for i in range(900):
        mode = i % 3; fs = int(g.choice(RATES)); cyc = int(round(math.exp(g.uniform(math.log(20), math.log(2000))))); T = float(round(math.exp(g.uniform(math.log(.25), math.log(4))), 4))
        n = int(round(math.exp(g.uniform(math.log(2), math.log(6000))))); f = float(np.exp(g.uniform(math.log(55), math.log(min(10000, .4 * fs))))); phase = float(g.uniform(0, 2 * np.pi))
        C, F, R = geometry(mode, cyc, fs); N = int(np.rint(n * T)); x = tone(f, fs, n, phase)
        row = dict(mode=MODES[mode], rate=fs, cycle=cyc, ratio=T, hz=num(f, 3), frames_in=n, frames_out=N)
        if N < 1: rows.append(row | dict(kind="refused: no frames", status="", cents="", three_se="", original_cents="", steady_db="", first_db="", first_original_db="", lsb="", start_same="", last="", last_original="")); continue
        y, o, _ = P.run(x, mode, T, cyc, fs); m = min(len(y), len(o)); joined = N > C
        c, e3, status, _ = estimate(interiors(y[:, 0], n, mode, T, C, F, R, 1 if joined else 0), fs, f, T); co = estimate(interiors(o[:m, 0], n, mode, T, C, F, R, 1 if joined else 0), fs, f, T)[0]
        k = whole_cycles(n, m, T, C, F, R); a, b = levels(y[:k * C], C), levels(o[:k * C], C); s = np.abs(np.diff(a)[1:]); h = min(C, n, N)
        rows.append(row | dict(kind="joined" if joined else "one cycle", status=status, cents=num(c, 5), three_se=num(e3, 5) if e3 < 1e9 else "", original_cents=num(co, 5), steady_db=num(float(s.max()), 4) if len(s) else "",
                               first_db=num(float(a[1] - a[0]), 5) if k > 1 else "", first_original_db=num(float(b[1] - b[0]), 5) if k > 1 else "", lsb=lsb(y, o),
                               start_same=int(np.array_equal(y[:h], x[:h].astype(float))), last=num(float(np.abs(y[m - 1]).max()), 6), last_original=num(float(np.abs(o[m - 1]).max()), 6)))
    table(os.path.join(outdir, "D69-A-short.csv"), rows)

def runs_of(b): d = np.diff(np.concatenate([[0], b.astype(int), [0]])); return np.flatnonzero(d == 1), np.flatnonzero(d == -1)
def tail(P, outdir):
    """A source of ones: the output is the share of the sound that is there, 1 where nothing is missing, 0 where there is silence."""
    rows = []
    for mode, fs, cyc, T, sec in itertools.product(range(3), (44100, 48000, 96000), (20, 100, 400, 1000, 2000), RATIOS, (.05, .35, 1.7)):
        C, F, R = geometry(mode, cyc, fs); n = int(sec * fs) + 7; y, o, j = P.run(np.ones(n), mode, T, cyc, fs); y = y[:, 0]; o = o[:len(y), 0]; N = len(y)
        less = np.flatnonzero(y < 1 - 1e-9); a, b = runs_of(np.abs(y) < 1e-12); k = len(j) - 1; reach = int(j[k, 1]) + N - k * C
        ao, bo = runs_of(np.abs(o) < 1e-12)
        rows.append(dict(mode=MODES[mode], rate=fs, cycle=cyc, ratio=T, frames_in=n, frames_out=N, cycle_frames=C, affected_from_end=N - int(less[0]) if len(less) else 0, bound=num((C + F + R) * max(0, T - 1) + R + 2 * T + 2, 1),
                         partial_frames=int(len(less) - (b - a).sum()), silent_frames=int((b - a).sum()), gaps=len(a), longest_gap=int((b - a).max()) if len(a) else 0, silent_at_end=int(len(b) > 0 and b[-1] == N),
                         original_same=int(np.abs(y - o).max() < 1e-6 and len(a) == len(ao) and np.array_equal(a, ao) and np.array_equal(b, bo)), source_end_not_played=max(0, n - reach)))
    table(os.path.join(outdir, "D69-A-tail.csv"), rows)

def loop(P, outdir):
    """The whole output looped: the seam from its last frame to its first. The source is a tone of whole periods, so it loops without a step."""
    rows = []
    for mode, cyc, T, period in itertools.product(range(3), (100, 400, 1000, 2000), RATIOS, (45, 100, 441)):
        fs = 44100; n = period * (22050 // period); x = f32(AMP * np.sin(2 * np.pi * np.arange(n) / period)); y, o, _ = P.run(x, mode, T, cyc, fs); y = y[:, 0]; o = o[:len(y), 0]
        one = P.run(np.ones(n), mode, T, cyc, fs)[0][:, 0]; a, b = runs_of(np.abs(one) < 1e-12); own = float(np.abs(np.diff(np.append(x, x[0]))).max())
        rows.append(dict(mode=MODES[mode], cycle=cyc, ratio=T, period=period, frames_in=n, frames_out=len(y), seam_step=num(abs(float(y[0] - y[-1])) / own, 3), seam_step_original=num(abs(float(o[0] - o[-1])) / own, 3),
                         silence_before_seam=int(b[-1] - a[-1]) if len(b) and b[-1] == len(y) else 0, lsb=lsb(y[:, None], o[:, None])))
    table(os.path.join(outdir, "D69-A-loop.csv"), rows)

def half(P, outdir):
    from fractions import Fraction
    rows = []
    for T in (.25, .5, .75, .8, 1.25, 1.5, 1.7, 2.5, 3.75):
        for n in range(1, 202):
            q = n * T; exact = Fraction(n) * Fraction(repr(T))
            if q - math.floor(q) != .5 and exact - math.floor(exact) != Fraction(1, 2): continue
            np.full(n, .5, np.float32).tofile(P.p("i.f32")); subprocess.run([P.ref, P.p("i.f32"), "1", "2", repr(T), "100", "44100", P.p("r.f32")], check=True)
            o = np.fromfile(P.p("r.f32"), np.float32); ours = round(exact); same = ""
            if ours > 0: y = P.run(np.full(n, .5), 2, T, 100, 44100, ours)[0][:, 0]; m = min(len(o), ours); same = int(np.array_equal(y[:m], o[:m]))
            rows.append(dict(ratio=T, frames_in=n, exact=str(exact), double=repr(q), ours=ours, original=len(o), difference=len(o) - ours, common_same=same))
    table(os.path.join(outdir, "D69-A-half.csv"), rows)

def validate(outdir):
    """Segments of the grid's own shapes (length, number, spacing of the source positions), each with its own phase, and a known detuning."""
    g = np.random.default_rng(SEED_VALIDATE); rows = []; DETUNE = (0, .1, -.1, .5, -.5, .9, -.9, 1.1, -1.1, 2, -5, 50, -86, 150)
    for mode, fs, cyc, T in itertools.product(range(3), RATES, CYCLES, (.25, .8, 1.25, 4.0)):
        C, F, R = geometry(mode, cyc, fs); n = max(int(.4 * fs), int(math.ceil(14 * C / T)) + 2 * C); N = int(np.rint(n * T))
        for d in (DETUNE[int(g.integers(len(DETUNE)))], DETUNE[int(g.integers(len(DETUNE)))]):
            nominal = float(np.exp(g.uniform(math.log(55), math.log(min(10000, .4 * fs))))); w = 2 * np.pi * nominal * 2 ** (d / 1200) / fs; total = -(-N // C) - 1
            segments = [f32(AMP * np.sin(w * np.arange(C - F) + g.uniform(0, 2 * np.pi))) for _ in pick(total, C - F)]
            c, e3, status, second = estimate(segments, fs, nominal, T)
            rows.append(dict(kind="own phases", mode=MODES[mode], rate=fs, cycle=cyc, ratio=T, hz=num(nominal, 3), known=d, cents=num(c, 5), error=num(c - d, 5), three_se=num(e3, 5), status=status, second_error=num(second - d, 5)))
    # through the description's own stretch (akai_reference.py, not the product): a detuned tone, cut by the same rule as the product's output will be
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import akai_reference as ref
    for i in range(180):
        mode = i % 3; fs = int(g.choice(RATES[:5])); cyc = int(g.choice(CYCLES)); T = float(g.choice(RATIOS)); d = DETUNE[i % len(DETUNE)]; C, F, R = geometry(mode, cyc, fs)
        nominal = float(np.exp(g.uniform(math.log(55), math.log(min(10000, .4 * fs))))); n = max(int(.1 * fs), int(math.ceil(8 * C / T)) + 2 * C)
        y = ref.stretch(tone(nominal * 2 ** (d / 1200), fs, n, float(g.uniform(0, 6))).astype(float), mode, T, cyc, fs); c, e3, status, second = estimate(interiors(y[:, 0], n, mode, T, C, F, R), fs, nominal, T)
        rows.append(dict(kind="through the reference", mode=MODES[mode], rate=fs, cycle=cyc, ratio=T, hz=num(nominal, 3), known=d, cents=num(c, 5), error=num(c - d, 5), three_se=num(e3, 5), status=status, second_error=num(second - d, 5)))
    table(os.path.join(outdir, "D69-A-validate.csv"), rows)
    ok = [r for r in rows if r["status"] == "OK"]; print(f"{len(rows)} cases, {len(ok)} measurable; the others: " + ", ".join(f"{s} {sum(r['status'] == s for r in rows)}" for s in sorted({r["status"] for r in rows} - {"OK"})))
    worst = max(ok, key=lambda r: abs(float(r["error"]))); print("worst error of a measurable case, cents:", worst["error"], worst)
    wrong = [r for r in ok if (abs(float(r["cents"])) <= LIMIT) != (abs(r["known"]) <= LIMIT)]; print("measurable cases on the wrong side of 1 cent:", len(wrong))
    good = abs(float(worst["error"])) <= UNSURE and not wrong; print("ESTIMATOR", "PASS" if good else "FAIL"); return good

def report(outdir):
    """The verdicts of AKAI-CHARACTER-CRITERIA-1, from the tables. ERROR (every status but OK) is never PASS."""
    import glob
    read = lambda n: list(csv.DictReader(open(os.path.join(outdir, n)))); G = [r for p in sorted(glob.glob(os.path.join(outdir, "D69-A-grid-*.csv"))) for r in read(os.path.basename(p))]
    F = lambda r, k: float(r[k]); key = lambda r: (r["mode"], r["rate"], r["cycle"], r["ratio"]); line = lambda r: f"{r['mode']} rate {r['rate']} cycle {r['cycle']} x{r['ratio']} {r['hz']} Hz"
    full = len(set(map(key, G))) == 3 * len(RATES) * len(CYCLES) * len(RATIOS) and len(G) == 3 * len(set(map(key, G))); print(f"grid: {len(G)} runs, {len(set(map(key, G)))} settings, " + ("complete" if full else "NOT COMPLETE"))
    def count(rows, bad, name):
        for m in MODES:
            for what, some in (("all ratios", lambda r: True), ("without x1", lambda r: float(r["ratio"]) != 1)):
                q = [r for r in rows if r["mode"] == m and some(r)]; print(f"  {name} {m}, {what}: {sum(not bad(r) for r in q)} of {len(q)} runs pass, {len(set(map(key, q)) - {key(r) for r in q if bad(r)})} of {len(set(map(key, q)))} settings")
    # P2
    err = [r for r in G if r["status"] != "OK"]; bad = [r for r in G if r["status"] == "OK" and abs(F(r, "cents")) > LIMIT]; ok = [r for r in G if r["status"] == "OK"]
    print(f"P2 {'PASS' if full and not err and not bad else 'FAIL'}: {len(ok) - len(bad)} within 1 cent, {len(bad)} not, {len(err)} ERROR"); count(G, lambda r: r["status"] != "OK" or abs(F(r, "cents")) > LIMIT, "P2")
    for r in err + bad: print("   ", r["status"], line(r), r["cents"])
    for m in MODES: q = [r for r in ok if r["mode"] == m]; w = max(q, key=lambda r: abs(F(r, "cents"))); print(f"  {m}: worst {w['cents']} cents ({line(w)}); greatest 3 standard errors {max(F(r, 'three_se') for r in q):.4f}; shortest interior {min(int(r['interior']) for r in q)} frames; second method's worst {max(abs(F(r, 'second_method')) for r in q if r['second_method']):.4f}; original's worst {max(abs(F(r, 'original_cents')) for r in q):.5f}")
    # P3
    W = [r for r in G if r["tone"] == "0"]; isn = lambda v: v and not v.startswith("ERROR"); differ = [r for r in W if isn(r["whole_cents"]) != isn(r["original_whole_cents"]) or (isn(r["whole_cents"]) and abs(F(r, "whole_cents") - F(r, "original_whole_cents")) > .01)]
    print(f"P3 (reported) whole output, {len(W)} settings; differs from the original by over 0.01 cent or in ERROR: {len(differ)}; side lines differ by over 0.1 dB: {sum(abs(F(r, 'side_db') - F(r, 'original_side_db')) > .1 for r in W)}")
    for r in differ: print("    differs:", line(r), r["whole_cents"], r["original_whole_cents"])
    for by in ("mode", "rate", "ratio", "cycle"):
        for m in MODES:
            for v in ([m] if by == "mode" else sorted({r[by] for r in W}, key=float)):
                q = [r for r in W if r["mode"] == m and r[by] == v]; c = [r for r in q if isn(r["whole_cents"])]; w = max(c, key=lambda r: abs(F(r, "whole_cents"))); s = max(q, key=lambda r: F(r, "side_db"))
                print(f"  {m} {by} {v}: {sum(abs(F(r, 'whole_cents')) <= 1 for r in c)} of {len(q)} within 1 cent, {len(q) - len(c)} ERROR; worst {w['whole_cents']} (original {w['original_whole_cents']}) at rate {w['rate']} cycle {w['cycle']} x{w['ratio']} {w['hz']} Hz; "
                      f"median side line {np.median([F(r, 'side_db') for r in q]):.1f} dB, worst {s['side_db']} (original {s['original_side_db']}) at {s['side_in_cycle_rates']} cycle rates, rate {s['rate']} cycle {s['cycle']} x{s['ratio']} {s['hz']} Hz")
    # L1
    judged = [r for r in G if r["mode"] != "HARD"]; few = [r for r in judged if int(r["cycles"]) < 3]; bad = [r for r in judged if r not in few and F(r, "steady_db") > 1]
    print(f"L1 {'PASS' if full and not few and not bad else 'FAIL'}: CLASSIC and REVISED, {len(judged) - len(bad) - len(few)} of {len(judged)} within 1 dB from the second cycle on, {len(few)} without two steady cycles"); count(G, lambda r: F(r, "steady_db") > 1, "L1" )
    whole = lambda r: (lambda q: q == int(q))(geometry(MODES.index(r["mode"]), int(r["cycle"]), int(r["rate"]))[0] / float(r["ratio"]))
    for m in MODES:
        for lo, hi in ((55, 500), (500, 2000), (2000, 5000), (5000, 10001)):
            for name, some in (("whole-frame step", whole), ("step with a fraction", lambda r: not whole(r))):
                q = [r for r in G if r["mode"] == m and lo <= F(r, "hz") < hi and some(r)]
                if q: w = max(q, key=lambda r: F(r, "steady_db")); print(f"  {m} {lo} to {hi - hi % 10} Hz, {name}: {sum(F(r, 'steady_db') <= 1 for r in q)} of {len(q)}; worst {w['steady_db']} dB (original {w['steady_original_db']}), {line(w)}")
    for r in bad: print("    over 1 dB:", line(r), r["steady_db"], "original", r["steady_original_db"])
    # L2
    d = lambda r, a, b: F(r, a) - F(r, b); worse = [r for r in G if d(r, "first_db", "first_original_db") < -FIRST_TOL_DB or d(r, "first_16bit_db", "first_16bit_original_db") < -FIRST_TOL_DB]
    print(f"L2 {'PASS' if full and not worse else 'FAIL'}: first to second cycle, {len(G) - len(worse)} of {len(G)} not worse than the original by over {FIRST_TOL_DB} dB; greatest difference {max(abs(d(r, 'first_db', 'first_original_db')) for r in G):.6f} dB, at 16 bit {max(abs(d(r, 'first_16bit_db', 'first_16bit_original_db')) for r in G):.6f}")
    for r in worse: print("    worse:", line(r), r["first_db"], r["first_original_db"], r["first_16bit_db"], r["first_16bit_original_db"])
    for m in MODES: q = [r for r in G if r["mode"] == m]; w = min(q, key=lambda r: F(r, "first_db")); print(f"  {m}: worst loss {w['first_db']} dB (original {w['first_original_db']}), {line(w)}; over 1 dB either way: {sum(abs(F(r, 'first_db')) > 1 for r in q)} of {len(q)}")
    # L3
    S = read("D69-A-short.csv"); T = read("D69-A-tail.csv"); L = read("D69-A-loop.csv"); H = read("D69-A-half.csv"); run = [r for r in S if not r["kind"].startswith("refused")]
    far = [r for r in G + run + L if int(r["lsb"]) > 1]; begin = [r for r in G + run if r["start_same"] != "1"]
    print(f"L3 {'PASS' if full and not far and not begin else 'FAIL'}: over 1 LSB at 16 bit from the original: {len(far)} of {len(G + run + L)} runs; first cycle not the source bit for bit: {len(begin)}")
    for r in far: print("    over 1 LSB:", dict(r))
    # P4
    print(f"P4 short samples: {len(S)}, refused (no frames) {len(S) - len(run)}")
    for kind in ("joined", "one cycle"):
        q = [r for r in run if r["kind"] == kind]; o = [r for r in q if r["status"] == "OK"]; b = [r for r in o if abs(F(r, "cents")) > LIMIT]
        print(f"  {kind}: {len(q)}; within 1 cent {len(o) - len(b)}, not {len(b)}, not measurable {len(q) - len(o)} (" + ", ".join(f"{s} {sum(r['status'] == s for r in q)}" for s in sorted({r["status"] for r in q} - {"OK"})) + f"); worst {max((abs(F(r, 'cents')) for r in o), default=0):.5f} cents")
        for r in b: print("    not within 1 cent:", dict(r))
    q = [r for r in run if r["steady_db"] and r["mode"] != "HARD"]; b = [r for r in q if F(r, "steady_db") > 1]; f = [r for r in run if r["first_db"]]
    print(f"  steady level, CLASSIC and REVISED: {len(q) - len(b)} of {len(q)} within 1 dB; first pair worse than the original by over {FIRST_TOL_DB} dB: {sum(d(r, 'first_db', 'first_original_db') < -FIRST_TOL_DB for r in f)} of {len(f)}, worst loss {min(F(r, 'first_db') for r in f)} dB")
    for r in b: print("    over 1 dB:", line(r), r["steady_db"])
    # T1, T2, T3
    print(f"T1 tail (reported): {len(T)} runs; the same as the original's: {sum(r['original_same'] == '1' for r in T)}; begins earlier than the rule's bound: {sum(F(r, 'affected_from_end') > F(r, 'bound') for r in T)}; at ratios of 1 or less with missing sound: {sum(float(r['ratio']) <= 1 and int(r['affected_from_end']) > 0 for r in T)}")
    for m in MODES:
        for cyc in ("400", "1000", "2000"):
            for t in ("1.0375", "1.25", "1.618", "2.0", "4.0"):
                q = [r for r in T if r["mode"] == m and r["cycle"] == cyc and r["ratio"] == t]; ms = lambda r, k: 1000 * int(r[k]) / int(r["rate"])
                print(f"  {m} cycle {cyc} x{t}: affected over the last {max(ms(r, 'affected_from_end') for r in q):.1f} ms at most; silence up to {max(ms(r, 'silent_frames') for r in q):.1f} ms in up to {max(int(r['gaps']) for r in q)} gaps, longest {max(ms(r, 'longest_gap') for r in q):.1f} ms; output ends in silence {sum(r['silent_at_end'] == '1' for r in q)} of {len(q)}")
    q = [r for r in T if float(r["ratio"]) < 1]; w = max(q, key=lambda r: int(r["source_end_not_played"]) / int(r["rate"])); print(f"  below x1: the source's last frames are never played in {sum(int(r['source_end_not_played']) > 0 for r in q)} of {len(q)}; most {1000 * int(w['source_end_not_played']) / int(w['rate']):.1f} ms ({w['mode']} cycle {w['cycle']} x{w['ratio']})")
    print("T2 loop of the whole output (reported): step at the seam as a share of the source's greatest step; silence before it")
    for m in MODES:
        for some, name in ((lambda t: t < 1, "below x1"), (lambda t: t == 1, "x1"), (lambda t: t > 1, "above x1")):
            q = [r for r in L if r["mode"] == m and some(float(r["ratio"]))]; print(f"  {m} {name}: seam no greater than the source's own step in {sum(F(r, 'seam_step') <= 1 for r in q)} of {len(q)}, worst {max(F(r, 'seam_step') for r in q)} (original {max(F(r, 'seam_step_original') for r in q)}); silence right before it in {sum(int(r['silence_before_seam']) > 0 for r in q)}, up to {max(int(r['silence_before_seam']) for r in q) / 44.1:.1f} ms")
    print(f"T3 halves: {len(H)} exact halves; ours one frame shorter {sum(r['difference'] == '1' for r in H)}, same length {sum(r['difference'] == '0' for r in H)}, other {sum(r['difference'] not in '01' for r in H)}; the frames both have are equal: {sum(r['common_same'] == '1' for r in H)} of {sum(r['common_same'] != '' for r in H)}; refused {sum(r['ours'] == '0' for r in H)}")
    for t in sorted({r["ratio"] for r in H}, key=float): q = [r for r in H if r["ratio"] == t]; print(f"  x{t}: {len(q)} halves among 1 to 201 frames, {sum(r['difference'] == '1' for r in q)} shorter; not a half in double arithmetic: {sum(not r['double'].endswith('.5') for r in q)}")

if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "validate": sys.exit(0 if validate(a[1]) else 1)
    if a[0] == "report": report(a[1]); sys.exit(0)
    if a[0] == "grid": grid(int(a[1]), int(a[2]), Programs(a[3], a[4], a[5]), a[6], a[7])
    else: {"short": short, "tail": tail, "half": half, "loop": loop}[a[0]](Programs(a[1], a[2], a[3]), a[4])
