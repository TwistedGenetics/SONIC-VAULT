"""Judges tg.transient/1 by docs/research/editor/SHAPER-CRITERIA-2.md, on the product's render and its 32-bit float file.
    tiny2.py --judge              tries the judge itself on stand-ins with one fault each (no product, none of the judged sounds)
    tiny2.py SV_EFFECT_TOOL       the 672 runs of the separate sounds, then the fresh set; exit 1 when a criterion fails"""
import math, os, sys
from collections import Counter
import numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "effects"))
from tool import Tool, shaper, load
R = load("transient_reference", "..", "transient", "reference.py"); SIGNS = ((12, 12), (12, -12), (-12, 12), (-12, -12)); FULL = [(a, s, p) for p in (0, .5, 1) for a, s in SIGNS]
LOW = 2.0 ** -150; TOP = 2.0 ** -126 * (1 - 2.0 ** -24); EDGE = 2.0 ** -126; REL = 1e-9
tiny = lambda v: (np.abs(v) > LOW) & (np.abs(v) < TOP); same = lambda a, b: a.view(np.uint64) == b.view(np.uint64)
def float_of(y):
    with np.errstate(all="ignore"): return y.astype(np.float32)
def judge(x, fs, setting, y, z, bypass=False):
    """x: the source (float32). y: the product's doubles. z: the samples of its float file. Returns the faults for each criterion, and what was met."""
    a, s, p = setting; src = x.astype(np.float64); own = tiny(src); neutral = bypass or (a == 0 and s == 0); bad = Counter(); met = Counter()
    if y.shape != src.shape or z.shape != src.shape: return Counter({"V4": 1, "V6": 1}), met
    g = np.zeros(x.shape[1]) if neutral else R.gain(x, fs, a, s, p); unity = np.broadcast_to(g == 0, src.shape); zf = z.astype(np.float64)
    for r in (y, zf): bad["V1"] += int((tiny(r) & ~own).sum()); bad["V2"] += int((~same(r, src) & unity).sum()); bad["V3"] += int((~np.isfinite(r)).sum())
    want = src * 10 ** (g / 20); lost = tiny(want) & ~own; expect = np.where(lost, 0.0, want)
    with np.errstate(all="ignore"): close = np.where(expect == 0, same(y, np.where(src == 0, src, 0.0)), np.abs(y - expect) <= REL * np.abs(expect))
    near = ~own & (src != 0) & ((np.abs(np.abs(want) / TOP - 1) < REL)); either = near & ((y == 0) | (np.abs(y - want) <= REL * np.abs(want)))
    bad["V4"] += int((~(close | either) & ~unity).sum()); met["at a border"] += int((near & ~unity).sum())
    if neutral: bad["V5"] += int((~same(y, src)).sum())
    bad["V6"] += int((float_of(y).view(np.uint32) != z.view(np.uint32)).sum()); bad["V7"] += int(np.abs(g).max() > 12)
    with np.errstate(all="ignore"): bad["V7"] += int((np.abs(y) > np.abs(src) * 10 ** .6 * (1 + REL)).sum())
    if len(x) == 2:
        if np.array_equal(x[0], x[1]): bad["V7"] += int((y[0] != y[1]).sum())
        if np.array_equal(x[0], -x[1]): bad["V7"] += int((y[0] != -y[1]).sum())
    met["tiny at unity"] += int((own & unity).sum()); met["tiny under a gain"] += int((own & ~unity).sum())
    met["+ to 0"] += int((lost & (src > 0)).sum()); met["- to 0"] += int((lost & (src < 0)).sum()); met["-0"] += int(((src == 0) & np.signbit(src)).sum())
    for name, v in (("2^-126", EDGE), ("the float below", float(np.nextafter(np.float32(EDGE), np.float32(0)))), ("the float above", float(np.nextafter(np.float32(EDGE), np.float32(1))))): met[name] += int((np.abs(src) == v).sum())
    return +bad, met
MET = ("tiny at unity", "tiny under a gain", "+ to 0", "- to 0", "2^-126", "the float below", "the float above", "-0")

def try_judge():
    fs = 44100; n = 12000; rng = np.random.default_rng(1); v = (np.exp2(rng.uniform(-149, -118, n)) * np.where(rng.uniform(size=n) < .5, -1, 1)).astype(np.float32); v[::17] = -0.0; v[2000:2200] = .8; x = v[None]; src = x.astype(float); st = (-12, -12, .5); g = R.gain(x, fs, *st)
    want = src * 10 ** (g / 20); right = np.where(tiny(want) & ~tiny(src), 0.0, want); at = int(np.flatnonzero((g == 0) & (src[0] != 0))[0]); under = int(np.flatnonzero((g != 0) & (np.abs(src[0]) > .5))[0])
    def but(i, value): y = right.copy(); y[0, i] = value; return y
    cases = [("as specified", right, set()), ("the rule missing", want, {"V1", "V4"}), ("all tiny values set to 0", np.where(tiny(right), 0.0, right), {"V2", "V4"}), ("one value changed at unity", but(at, src[0, at] * (1 + 2.0 ** -20)), {"V2"}),
             ("-0 lost", right + 0.0, {"V2"}), ("one infinite value", but(under, math.inf), {"V3", "V4"}), ("1e-6 too loud", np.where(g == 0, right, right * (1 + 1e-6)), {"V4"})]; wrong = 0
    for name, y, need in cases: b, _ = judge(x, fs, st, y, float_of(y)); ok = need <= set(b) and (need or not b); wrong += not ok; print(f"{'ok  ' if ok else 'FAIL'}  {name}: found by {', '.join(sorted(b)) or 'nothing'}")
    z = float_of(right).copy(); z[0, 2001] += 1e-3; b, _ = judge(x, fs, st, right, z); wrong += "V6" not in b; print(f"{'ok  ' if 'V6' in b else 'FAIL'}  another value in the file: found by {', '.join(sorted(b))}")
    return wrong

def run(tool, title, sounds, settings_of, kind):
    print(f"\n== {title}"); total = Counter(); met = Counter(); rows = {}; cols = {}; runs = 0
    for name, (fs, x) in sounds.items():
        for label, st, bypass in settings_of(name):
            effect = ("bypass " if bypass else "") + shaper(*st); y, z = tool.exported(effect, x, fs); y2, z2 = tool.exported(effect, x, fs); b, m = judge(x, fs, st, y, z, bypass); b["V7"] += int(y.tobytes() != y2.tobytes() or z.tobytes() != z2.tobytes())
            runs += 1; total += b; met += m
            for table, key in ((rows, kind(name)), (cols, label)): e = table.setdefault(key, [0, 0, Counter()]); e[0] += 1; e[1] += bool(+b); e[2] += m
            if +b: print(f"   FAULT {name}, {label} {st}: " + ", ".join(f"{k} {v}" for k, v in sorted((+b).items())), flush=True)
    for head, table in (("by sound", rows), ("by setting", cols)):
        print(f"-- {head}: runs, runs with a fault | " + " | ".join(MET))
        for k, (r, f, m) in table.items(): print(f"{k:28} {r:4} {f:3} | " + " | ".join(str(m[v]) for v in MET))
    for v in ("V1", "V2", "V3", "V4", "V5", "V6", "V7"): print(f"{v} {'PASS' if total[v] == 0 else 'FAIL'}  {total[v]} faults in {runs} runs")
    print(f"at a border within 1e-9: {met['at a border']}"); return sum(total.values()), met

if __name__ == "__main__":
    if sys.argv[1] == "--judge": sys.exit(bool(try_judge()))
    if try_judge(): sys.exit("the judge does not find a fault it must find")
    tool = Tool(sys.argv[1]); F = load("fixtures", "fixtures.py"); G = load("fixtures2", "..", "transient", "fixtures2.py"); drawn = G.settings()
    full = [(f"A {a:+d} S {s:+d} p {p}", (a, s, p), False) for a, s, p in FULL]; neutral = [("neutral 0 0", (0, 0, .3), False), ("neutral -0 -0", (-0.0, -0.0, 1), False), ("bypass", (12, -12, .5), True)]
    one, _ = run(tool, "the separate sounds of addendum 1", {k: (fs, x) for k, (fs, x, *_) in F.make().items()}, lambda name: full, lambda n: n.rstrip("0123456789 "))
    two, met = run(tool, "the fresh set", G.make(), lambda name: full + [("drawn", v, False) for v in drawn[name]] + neutral, G.kind)
    few = [k for k in MET if met[k] < 100]; print("the fresh set holds enough of each case:", "PASS" if not few else "FAIL " + ", ".join(few)); sys.exit(bool(one or two or few))
