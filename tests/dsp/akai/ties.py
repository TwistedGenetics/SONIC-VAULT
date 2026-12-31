"""Measurements of docs/research/editor/AKAI-TIE-CRITERIA-1.md and -2.md (D-70): how much the choice between equally good joins depends on the build,
for tg.akai.*/1 and for the prototype of /2. Every limit and family is in that document; the seeds are here.

  ties.py run SET FAMILY BUILDSDIR WORKDIR OUTDIR    SET dev or held; FAMILY G-<rate>, T, E, B, L, C-<rate>
  ties.py report SET OUTDIR BUILDS.TXT                      verdicts from the tables; exit code 1 while a criterion fails

BUILDSDIR holds what build_ties.sh made: one program per build, and builds.txt (name, group, how to start it)."""
import csv, glob, itertools, json, math, os, subprocess, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import character as ch

SEEDS = {"dev": dict(G=None, C=7002, T=7003, E=7004, B=7005), "held": dict(G=7201, C=7202, T=7203, E=7204, B=7205)}
BASE = "x64-gcc-O2"          # what the app is on Linux
f32 = ch.f32

# ---- section 2 of the criteria (version 2), written from the text; whole numbers throughout
def whole(block):
    p = float(np.abs(block).max())
    if p == 0: return np.zeros(len(block), np.int64)
    v = np.ldexp(block, 20 - math.frexp(p)[1]); return (np.sign(v) * np.floor(np.abs(v) + .5)).astype(np.int64)
def places(x, T, C, F, R, N):
    """The source frame where every output cycle of revised/2 begins, and how many candidates were as good as the best one."""
    n = len(x); g = np.zeros(n)
    for c in range(x.shape[1]): g = g + x[:, c].astype(np.float64)
    g = g / x.shape[1]; M = max(32, F); out = [0]; good = [1]; last, lf = min(C, N), 0.0
    def block(a, m):
        i = np.arange(a, a + m); inside = (i >= 0) & (i < n); return np.where(inside, g[np.clip(i, 0, n - 1)], 0.0), i
    def read(a, m, f):
        """m values from frame a on, at the fraction f"""
        b, i = block(a, m + 1); q = whole(b); phi = int(math.floor(f * 2 ** 20 + .5)); v = (q[:-1] * (2 ** 20 - phi) + q[1:] * phi + 2 ** 19) // 2 ** 20
        i = i[:-1]; return np.where(i == n - 1, q[:-1], np.where((i < 0) | (i >= n), 0, v))
    for o in range(C, N, C):
        ideal = o / T; centre = math.floor(ideal); f = ideal - centre
        a = read(last, M, lf)[::2]; b = read(centre - R, M + 2 * R, f); W = np.lib.stride_tricks.sliding_window_view(b, M)[:2 * R + 1, ::2]
        xx = int((a * a).sum()); xy = W @ a; yy = (W * W).sum(1); s = np.where(yy > 0, np.sign(xy) * (xy.astype(float) * xy.astype(float)) / np.maximum(yy, 1), 0.0)
        s[np.arange(centre - R, centre + R + 1) < 0] = -np.inf
        ok = np.flatnonzero(s >= s.max() - xx / 4096); out.append(centre - R + int(ok[0])); good.append(len(ok)); last, lf = out[-1] + min(C, N - o), f
    return out, good
def squared(x, T, C, F, R, o, last, lf, place):
    """The signed squared correlation of one place, in double precision."""
    import akai_reference as ref
    g = x.astype(np.float64).mean(1); j = np.arange(0, max(32, F), 2); f = o / T - math.floor(o / T); a = ref.rd(g, last + lf + j) if lf else np.array([g[i] if 0 <= i < len(g) else 0.0 for i in last + j])
    b = ref.rd(g, place + f + j); d = (a @ a) * (b @ b); r = (a @ b) / math.sqrt(d) if d > 0 else 0.0; return math.copysign(r * r, r)

# ---- the sounds
def grid_tones(set_, rate):
    if SEEDS[set_]["G"] is None: tones = ch.fixtures()
    else:
        g = np.random.default_rng(SEEDS[set_]["G"]); tones = {}
        for fs, cyc, T in itertools.product(ch.RATES, ch.CYCLES, ch.RATIOS): tones[1, fs, cyc, T] = [(float(np.exp(g.uniform(math.log(55), math.log(min(10000, .4 * fs))))), float(g.uniform(0, 2 * np.pi))) for _ in range(3)]
    for cyc, T in itertools.product(ch.CYCLES, ch.RATIOS):
        C, F, R = ch.geometry(1, cyc, rate); n = max(int(.4 * rate), int(math.ceil(14 * C / T)) + 2 * C)
        for i, (f, ph) in enumerate(tones[1, rate, cyc, T]): yield dict(kind="G", mode=1, rate=rate, cycle=cyc, ratio=T, hz=f), ch.tone(f, rate, n, ph)
def others(set_, rate):
    g = np.random.default_rng([SEEDS[set_]["C"], rate])
    for mode, cyc, T in itertools.product((0, 2), ch.CYCLES, ch.RATIOS):
        C, F, R = ch.geometry(mode, cyc, rate); n = max(int(.4 * rate), int(math.ceil(14 * C / T)) + 2 * C); f = float(np.exp(g.uniform(math.log(55), math.log(min(10000, .4 * rate)))))
        yield dict(kind="C", mode=mode, rate=rate, cycle=cyc, ratio=T, hz=f), ch.tone(f, rate, n, float(g.uniform(0, 2 * np.pi)))
def random_ratio(g): return float(round(math.exp(g.uniform(math.log(.25), math.log(4))), 4))
def exact_ties(set_):
    g = np.random.default_rng(SEEDS[set_]["T"])
    for i in range(240):
        rate = int(g.choice((44100, 48000, 88200, 96000))); cyc = int(round(math.exp(g.uniform(math.log(400), math.log(2000))))); T = random_ratio(g); C, F, R = ch.geometry(1, cyc, rate); p = int(g.integers(8, R + 1)); nc = 1 + i % 2
        t = np.arange(p) / p; one = np.zeros((p, nc))
        for k in range(1, 1 + int(g.integers(1, 5))): one += np.stack([g.uniform(.1, 1) / k * np.sin(2 * np.pi * (k * t + g.uniform())) for _ in range(nc)], 1)
        one *= g.uniform(.05, .5) / np.abs(one).max(); n = max(int(.4 * rate), int(math.ceil(14 * C / T)) + 2 * C); x = f32(one)[np.arange(n) % p]; base = dict(mode=1, rate=rate, cycle=cyc, ratio=T, period=p, tie=i)
        yield dict(kind="T", **base), x
        step = g.integers(-1, 2, x.shape); y = np.where(step > 0, np.nextafter(x, np.float32(9)), np.where(step < 0, np.nextafter(x, np.float32(-9)), x)); yield dict(kind="T-ulp", **base), f32(y)
        for bits in (24, 16): s = 2.0 ** (bits - 1); yield dict(kind=f"T-{bits}", **base), f32(np.rint(x.astype(float) * s + g.uniform(-.5, .5, x.shape) + g.uniform(-.5, .5, x.shape)) / s)
        for db in (90, 60): yield dict(kind=f"T-{db}", **base), f32(x + g.normal(0, 10 ** (-db / 20), x.shape))
def flat(set_):
    g = np.random.default_rng(SEEDS[set_]["E"])
    for i in range(60):
        rate = int(g.choice((44100, 48000, 96000))); cyc = int(round(math.exp(g.uniform(math.log(50), math.log(2000))))); T = random_ratio(g); n = int(.5 * rate); t = np.arange(n) / rate; a = float(g.uniform(.05, .5)); what = ("decay", "constant", "after silence")[i % 3]
        x = a * np.exp(-t / g.uniform(.02, .5)) if i % 3 == 0 else np.full(n, a) if i % 3 == 1 else np.where(t >= (b := g.uniform(.05, .3)), a * np.exp(-(t - b) * 9) * np.sin(2 * np.pi * g.uniform(45, 200) * (t - b)), 0)
        yield dict(kind="E", mode=1, rate=rate, cycle=cyc, ratio=T, what=what), f32(x)[:, None]
def breaks(set_):
    g = np.random.default_rng(SEEDS[set_]["B"])
    for i in range(120):
        rate = int(g.choice((44100, 48000, 96000))); cyc = int(round(math.exp(g.uniform(math.log(100), math.log(2000))))); T = random_ratio(g); step = int(rate * 60 / g.uniform(130, 180) / 4); n = 8 * step; x = np.zeros((n + rate, 2))
        for k in range(8):
            m = int(rate * .25); t = np.arange(m) / rate; at = k * step
            if k in (0, 5) or g.uniform() < .2: x[at:at + m] += (.8 * np.sin(2 * np.pi * (g.uniform(45, 65) * t + 6 * (1 - np.exp(-t * 40)))) * np.exp(-t * g.uniform(8, 25)))[:, None]
            if k in (2, 6) or g.uniform() < .7: x[at:at + m] += g.normal(0, g.uniform(.05, .3), (m, 2)) * np.exp(-t * g.uniform(15, 120))[:, None] + (.2 * np.sin(2 * np.pi * g.uniform(170, 230) * t) * np.exp(-t * 30))[:, None]
        x = x[:n]; yield dict(kind="B", mode=1, rate=rate, cycle=cyc, ratio=T), f32(x * .5 / np.abs(x).max())
def loops(_):
    for cyc, T, p in itertools.product((100, 400, 1000, 2000), ch.RATIOS, (45, 100, 441)):
        n = p * (22050 // p); x = f32(.5 * np.sin(2 * np.pi * np.arange(n) / p)); near = cyc == 2000 and (T, p) in ((1.0375, 100), (1.618, 45))
        yield dict(kind="L", mode=1, rate=44100, cycle=cyc, ratio=T, period=p, what="L3" if near else ""), x[:, None]
        if near: yield dict(kind="L", mode=1, rate=44100, cycle=cyc, ratio=T, period=p, what="L3 repeated"), x[:p][np.arange(n) % p][:, None]
def family(set_, name):
    if name[0] in "GC": return (grid_tones if name[0] == "G" else others) (set_, int(name[2:]))
    return dict(T=exact_ties, E=flat, B=breaks, L=loops)[name] (set_)

# ---- running
def programs(where): return [l.rstrip("\n").split("\t") for l in open(os.path.join(where, "builds.txt"))]
def start(command, method, listing, dump): 
    begin = time.perf_counter(); r = subprocess.run(command.split() + [listing, str(method), dump], check=True, capture_output=True, text=True)
    out = {}
    for line in r.stdout.splitlines(): i, h, s = line.split(" "); out[int(i)] = (h, s)
    return out, time.perf_counter() - begin
def run(set_, name, builds, work, outdir):
    os.makedirs(work, exist_ok=True); os.makedirs(outdir, exist_ok=True); rows = []; seconds = {}; B = programs(builds); base = next(b for b in B if b[0] == BASE); known = {}; todo = iter(enumerate(family(set_, name)))
    while part := list(itertools.islice(todo, 60)):
        L = os.path.join(work, "list.txt")
        with open(L, "w") as f:
            for i, (c, x) in part: p = os.path.join(work, f"{i}.f32"); x.tofile(p); print(i, p, x.shape[1], c["mode"], repr(c["ratio"]), c["cycle"], c["rate"], int(np.rint(len(x) * c["ratio"])), file=f)
        got = {}
        for m in (1, 2):
            got[base[0], m], s = start(base[2], m, L, work)
            for b in B:
                if b[0] != BASE: got[b[0], m], s = start(b[2], m, L, "-")
                seconds[b[0], m] = seconds.get((b[0], m), 0) + s
        for i, (c, x) in part:
            C, F, R = ch.geometry(c["mode"], c["cycle"], c["rate"]); T = c["ratio"]; n = len(x); N = int(np.rint(n * T)); y1, y2 = (np.fromfile(os.path.join(work, f"{i}.{m}.f64"), np.float64).reshape(N, -1) for m in (1, 2))
            s1, s2 = ([int(v) for v in got[BASE, m][i][1].split(",")] for m in (1, 2)); row = dict(kind=c["kind"], mode=c["mode"], rate=c["rate"], cycle=c["cycle"], ratio=T, period=c.get("period", ""), what=c.get("what", ""), hz=ch.num(c.get("hz"), 3), cycles=len(s1))
            for m in (1, 2):
                row[f"joins_differ_{m}"] = " ".join(b[0] for b in B if got[b[0], m][i][1] != got[BASE, m][i][1]); row[f"bytes_differ_{m}"] = " ".join(b[0] for b in B if got[b[0], m][i][0] != got[BASE, m][i][0])
            other = [k for k in range(len(s1)) if s1[k] != s2[k]]; row |= dict(places_differ=len(other), greatest_shift=max((abs(s1[k] - s2[k]) for k in other), default=0), output_db=ch.num(20 * math.log10(max(float(np.abs(y1 - y2).max()), 1e-15)), 1), same_bytes=int(np.array_equal(y1, y2)))
            row |= dict(reference_same="", as_good="", first_gap="", not_earliest="", cents="", status="", steady_1="", steady_2="")
            if c["mode"] == 1:
                want, good = places(x, T, C, F, R, N); row["reference_same"] = int(want == s2); row["as_good"] = max(good)
                if other: k = other[0]; at = [squared(x, T, C, F, R, k * C, s1[k - 1] + C, (k - 1) * C / T - math.floor((k - 1) * C / T), s[k]) for s in (s1, s2)]; row["first_gap"] = f"{at[0] - at[1]:.3e}"
            if c["kind"] == "T":       # an exactly equal place one period earlier would have been a candidate
                row["not_earliest"] = sum(1 for k in range(1, len(s2)) if (d := s2[k] - math.floor(k * C / T)) - c["period"] >= -R and s2[k] - c["period"] >= 0 and s2[k] + max(32, F) + 1 < n and s2[k - 1] + C + max(32, F) + 1 < n)
            if c["kind"] == "G":
                r = ch.estimate(ch.interiors(y2[:, 0], n, 1, T, C, F, R), c["rate"], c["hz"], T); row["cents"] = ch.num(r[0], 5); row["status"] = r[2]; k = ch.whole_cycles(n, N, T, C, F, R)
                for m, y in ((1, y1), (2, y2)): row[f"steady_{m}"] = ch.num(float(np.abs(np.diff(ch.levels(y[:k * C], C))[1:]).max()), 4)
            if c["kind"][0] == "T":
                if c["kind"] == "T": known = {1: s1, 2: s2}
                for m, s in ((1, s1), (2, s2)): row[f"moved_{m}"] = sum(a != b for a, b in zip(s, known[m]))
            rows.append(row)
            for e in ("f32", "1.f64", "2.f64"): os.remove(os.path.join(work, f"{i}.{e}"))
    ch.table(os.path.join(outdir, f"D70-A-{set_}-{name}.csv"), rows); json.dump({f"{b} /{m}": round(v, 2) for (b, m), v in seconds.items()}, open(os.path.join(outdir, f"D70-A-{set_}-{name}-seconds.json"), "w"), indent=0)
    print(set_, name, len(rows), "runs")

def report(set_, outdir, builds):
    rows = []; seconds = {}
    for p in sorted(glob.glob(os.path.join(outdir, f"D70-A-{set_}-*.csv"))): rows += list(csv.DictReader(open(p)))
    for p in glob.glob(os.path.join(outdir, f"D70-A-{set_}-*-seconds.json")):
        for k, v in json.load(open(p)).items(): seconds[k] = seconds.get(k, 0) + v
    B = [l.split("\t")[:2] for l in open(builds)]; kinds = sorted({r["kind"] for r in rows}); of = lambda *k: [r for r in rows if r["kind"] in k]; revised = [r for r in rows if r["mode"] == "1"]; verdicts = {}
    want = dict(G=1620, C=1080, E=60, B=120, L=122) | {k: 240 for k in ("T", "T-ulp", "T-24", "T-16", "T-90", "T-60")}; full = {k: len(of(k)) for k in kinds} == want
    print(f"{set_}: {len(rows)} runs, {len(revised)} REVISED; " + ("complete" if full else f"NOT COMPLETE {({k: len(of(k)) for k in kinds})}"))
    def verdict(n, good, text): verdicts[n] = good and full; print(f"{n} {'PASS' if good and full else 'FAIL'}: {text}")
    print(f"\nRuns that are not as {BASE}: other places (REVISED, {len(revised)}) | other bytes (all, {len(rows)})\n| build | group | /1 places | /1 bytes | /2 places | /2 bytes |\n|---|---|---|---|---|---|")
    count = lambda some, key, b: sum(b in r[key].split() for r in some); bad = 0
    for b, group in B:
        v = [count(revised, "joins_differ_1", b), count(rows, "bytes_differ_1", b), count(revised, "joins_differ_2", b), count(rows, "bytes_differ_2", b)]; print(f"| {b} | {group} | " + " | ".join(map(str, v)) + " |")
        bad += (v[2] if group in ("app", "fused") else 0) + (v[3] if group == "app" else 0)
    print("\nREVISED /1, runs with other places in any fused build, by family: " + ", ".join(f"{k} {sum(any(b in r['joins_differ_1'].split() for b, g in B if g == 'fused') for r in of(k))} of {len(of(k))}" for k in kinds if k != "C"))
    verdict("T1", bad == 0, f"{bad} differences of /2 in builds as the app (places, bytes) and fused (places)")
    r2 = [r for r in revised if r["reference_same"] != "1"]; late = sum(int(r["not_earliest"]) for r in of("T")); verdict("T2", not r2 and late == 0, f"places equal to the reference in {len(revised) - len(r2)} of {len(revised)} runs; cycles of family T with an exactly equal place earlier: {late}")
    good = True
    for k in ("T-ulp", "T-24", "T-16", "T-90", "T-60"):
        q = of(k); kept = [sum(r[f"moved_{m}"] == "0" for r in q) for m in (1, 2)]; cyc = [sum(int(r[f"moved_{m}"]) for r in q) for m in (1, 2)]; total = sum(int(r["cycles"]) for r in q); need = 1 if k in ("T-ulp", "T-24") else .99 if k != "T-60" else 0
        good = good and len(q) > 0 and kept[1] >= need * len(q); print(f"   {k}: runs that keep every place: /1 {kept[0]}, /2 {kept[1]} of {len(q)} (limit {need:.0%}); cycles moved: /1 {cyc[0]}, /2 {cyc[1]} of {total}")
    verdict("T3", good, "disturbed ties, as above")
    for k in [k for k in kinds if k != "C"]:
        q = of(k); d = [r for r in q if int(r["places_differ"])]; o = [float(r["output_db"]) for r in d]
        print(f"   {k}: /1 and /2 choose other places in {len(d)} of {len(q)} runs, {sum(int(r['places_differ']) for r in d)} of {sum(int(r['cycles']) for r in q)} cycles; the bytes differ in {sum(r['same_bytes'] == '0' for r in q)}" + (f"; greatest shift {max(int(r['greatest_shift']) for r in d)} frames; greatest difference of the output: median {np.median(o):.1f}, worst {max(o):.1f} dB of full scale; over -60 dB in {sum(v > -60 for v in o)}" if d else ""))
    gaps = [abs(float(r["first_gap"])) for r in revised if r["first_gap"]]; verdict("T4", all(v <= 2 ** -12 + 2 ** -15 for v in gaps), f"{len(gaps)} runs differ; greatest difference of the squared correlations where they first differ {max(gaps, default=0):.2e}, limit {2 ** -12 + 2 ** -15:.2e}")
    G = of("G"); b = [r for r in G if r["status"] != "OK" or abs(float(r["cents"])) > 1]; verdict("T5", not b, f"{len(G) - len(b)} of {len(G)} within 1 cent, {sum(r['status'] != 'OK' for r in G)} ERROR, worst {max((abs(float(r['cents'])) for r in G if r['cents']), default=0):.5f}")
    F = lambda r, k: float(r[k]); over = [sum(F(r, f"steady_{m}") > 1 for r in G) for m in (1, 2)]; more = [F(r, "steady_2") - F(r, "steady_1") for r in G]; worse = [r for r in G if F(r, "steady_2") - F(r, "steady_1") > .1]
    verdict("T6", over[1] == 0 and not worse, f"over 1 dB: /1 {over[0]}, /2 {over[1]} of {len(G)}, worst {max(F(r, 'steady_1') for r in G)} and {max(F(r, 'steady_2') for r in G)} dB; worse than /1 by over 0.1 dB: {len(worse)}, most {max(more):.4f} dB")
    for r in worse: print("    worse:", r["rate"], r["cycle"], r["ratio"], r["hz"], r["steady_1"], r["steady_2"])
    C = of("C"); verdict("T7", all(r["same_bytes"] == "1" for r in C), f"CLASSIC and HARD equal to /1, bit for bit: {sum(r['same_bytes'] == '1' for r in C)} of {len(C)}")
    print("T8, T9: test suite (test_akai.cpp, test_akai_ties.cpp)"); print("T10 (reported) seconds for all runs, reading and writing the files included: " + "; ".join(f"{k} {v:.0f}" for k, v in sorted(seconds.items())))
    return all(verdicts.values())

if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "run": run(*a[1:6])
    else: sys.exit(0 if report(a[1], a[2], a[3]) else 1)
