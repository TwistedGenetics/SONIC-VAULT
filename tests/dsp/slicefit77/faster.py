#!/usr/bin/env python3
"""tg.eval.slicefit.faster/1 (FASTER-RULES.md): the start of a slice at a faster tempo.
  faster.py dev      TOOLS WORK_DIR OUT_BASE [METHOD,METHOD...]      known sounds
  faster.py held-out TOOLS WORK_DIR OUT_BASE                         run by run_faster_once.sh
  faster.py mutants                                                  do the numbers notice a wrong method?"""
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "slicefit3"), str(HERE.parent / "slicefit2")]
import attribution
import judge
import loops77
import slicefit3
from baseline import left_over
from onset2 import attack, detect, match
from slicefit3 import raised

RATIOS, FLOOR, LIMIT, SHARE = (0.8, 0.9, 0.95), 0.001, 0.1, 0.95


def rhe(rate, ms): return round(rate * ms / 1000)


# ---- methods: x, markers, ratio, rate, loop -> y. All of them lay the slices on rhe (s x ratio) and touch nothing from a marker on until the slice's own end.

def handover(x, starts, ratio, rate, loop, end, up, fade=3.0):
    """The old slice goes out over `fade` ms and is gone `end` ms before the marker; the source's last `up` ms before the marker come in. Short slots: everything in proportion, 10 ms of attack stay free."""
    if ratio == 1: return x.copy()
    N = x.shape[1]
    s, o = list(starts) + [N], [round(v * ratio) for v in starts] + [round(N * ratio)]
    y = np.zeros((len(x), o[-1]))
    for i in range(len(starts)):
        m, d = s[i + 1] - s[i], o[i + 1] - o[i]
        n = min(m, d)
        y[:, o[i]:o[i] + n] = x[:, s[i]:s[i] + n]
        if d >= m: continue
        room = max(0, d - rhe(rate, 10))
        need = max(rhe(rate, end) + rhe(rate, fade), rhe(rate, up))
        k = min(1.0, room / need) if need else 1.0
        e, f, q = int(rhe(rate, end) * k), int(rhe(rate, fade) * k), int(rhe(rate, up) * k)
        a = o[i + 1]
        if f: y[:, a - e - f:a - e] *= raised(np.arange(f)[::-1] / f)
        if e: y[:, a - e:a] = 0
        last = i + 1 == len(starts)
        if q and (loop or not last): y[:, a - q:a] += x[:, s[i + 1] - q:s[i + 1]] * (1 - raised(np.arange(q)[::-1] / q))
    return y


def two(x, starts, ratio, rate, loop): return slicefit3.render(x, starts, ratio, rate)
def plain(x, starts, ratio, rate, loop): return handover(x, starts, ratio, rate, loop, 0, 0, 0)
def cross(ms): return lambda x, s, r, rate, loop: handover(x, s, r, rate, loop, 0, ms, ms)
def dip(end, up, fade=3.0): return lambda x, s, r, rate, loop: handover(x, s, r, rate, loop, end, up, fade)


def bridge(x, starts, ratio, rate, loop):
    """The handover, and the source's own step at the marker spread over the 5 ms before it. NOT a candidate: it meets T1 by the letter. The step becomes a bump that the source does not have."""
    y = handover(x, starts, ratio, rate, loop, 3, 5)
    if ratio == 1: return y
    N = x.shape[1]; q = rhe(rate, 5)
    for i, (a, b) in enumerate(zip(starts, starts[1:] + [N])):
        o = round(b * ratio)
        if o - round(a * ratio) < b - a and (b < N or loop): y[:, o - q:o] += (x[:, [b % N]] - x[:, [b - 1]]) * (1 - raised(np.arange(q)[::-1] / q))
    return y


METHODS = {"/2": two, "plain splice": plain, **{f"cross-fade {q} ms": cross(q) for q in (1, 2, 3, 5, 8, 10)},
           **{f"handover {e}/{u}": dip(e, u) for e, u in ((2, 3), (3, 3), (3, 5), (5, 5), (4, 6), (8, 5), (10, 5), (8, 8))}, "bridge (no candidate)": bridge}
HELD_OUT = ("/2", "plain splice", "cross-fade 3 ms", "cross-fade 5 ms", "handover 3/5", "bridge (no candidate)")      # frozen in FASTER-PREREGISTRATION.md


# ---- measuring

def joins(x, y, starts, ratio, rate, loop):
    """For every join: is it the seam, L, J, D, the hidden step, the first ms after and the last before, louder than both sounds, level before the marker (dB against the source)."""
    N, T = x.shape[1], y.shape[1]
    s, o = list(starts) + [N], [round(v * ratio) for v in starts] + [round(N * ratio)]
    W, one, ten = rhe(rate, 10), rhe(rate, 1), rhe(rate, 10)
    X = lambda k: x[:, np.asarray(k) % N] if loop else np.where((np.asarray(k) >= 0) & (np.asarray(k) < N), x[:, np.clip(k, 0, N - 1)], 0.0)
    Y = lambda k: y[:, np.asarray(k) % T]
    out, whole = [], 0
    for i in range(len(starts)):
        last = i + 1 == len(starts)
        if last and not loop: continue
        m, d, S, O = s[i + 1] - s[i], o[i + 1] - o[i], s[i + 1], o[i + 1]
        if d >= m: whole += 1; continue
        k = np.arange(S - W, S + W)
        L = max(FLOOR, np.abs(X(k)).max())
        J = np.abs(Y([O]) - Y([O - 1])).max() / L
        D = np.abs(X([S]) - X([S - 1])).max() / L
        t = np.arange(d)
        same = (Y(o[i] + t) == X(s[i] + t)).all(0)
        first = int(np.argmin(same)) if not same.all() else d
        z = np.arange(max(1, first), d + one + 1)                      # slot frames; d is the marker behind
        own = lambda base: np.abs(X(base + z) - X(base + z - 1))       # the slice before played on, and the source round the marker
        hidden = (np.abs(Y(o[i] + z) - Y(o[i] + z - 1)) - own(s[i]) - own(S - d)).max() / L
        after = np.abs(Y(O + np.arange(one)) - X(S + np.arange(one))).max() / L
        before = np.abs(Y(O - 1 - np.arange(one)) - X(S - 1 - np.arange(one))).max() / L
        c = np.arange(first, d)
        swell = bool(len(c)) and bool((np.abs(Y(o[i] + c)) > np.maximum(np.abs(X(s[i] + c)), np.abs(X(S - d + c))) + 1e-12).any())
        e = lambda v: 10 * np.log10((v * v).mean() + 1e-12)
        texture = np.abs(X(S - np.arange(1, rhe(rate, 5))) - X(S - 1 - np.arange(1, rhe(rate, 5)))).max() / L      # the source's own largest step in the 5 ms before the marker, without the marker's
        out.append((last, L, J, D, max(0.0, hidden), after, before, swell, e(Y(O - 1 - np.arange(ten))) - e(X(S - 1 - np.arange(ten))), texture))
    return out, whole


MORE = 0.1      # seconds of a third round behind the two of a loop, so that the end of the listening is no edge; what is heard there is not counted


def heard(b, mono, hits):
    """Onsets against hits (frames): pairs, extra onsets (s). A loop is heard for two rounds."""
    rate, T = b["rate"], len(mono)
    if not b.get("loop"): return left_over(hits, detect(mono, rate), rate)
    more = [h + 2 * T for h in hits if h < MORE * rate]
    pairs, extra = left_over(hits + more, detect(np.concatenate([mono, mono, mono[:round(MORE * rate)]]), rate), rate)
    return [(a, k) for a, k in pairs if a < len(hits)], [u for u in extra if u * rate < 2 * T]


def cuts(b): return [0] + [h for h in b["hits"] if h > 0 and (not b.get("loop") or 1000 * h >= 25 * b["rate"])]


def prepare(b):
    rate, N, rounds = b["rate"], b["x"].shape[1], 2 if b.get("loop") else 1
    b["mono"], b["starts"], b["rounds"] = b["x"].mean(0), cuts(b), rounds
    b["all"] = [h + k * N for k in range(rounds) for h in b["hits"]]
    pairs, b["base"] = heard(b, b["mono"], b["all"])
    b["before"] = dict(pairs)


def one(b, ratio, method):
    x, rate, N, starts, loop = b["x"], b["rate"], b["x"].shape[1], b["starts"], bool(b.get("loop"))
    y = method(x, starts, ratio, rate, loop)
    s, o = starts + [N], [round(v * ratio) for v in starts] + [round(N * ratio)]
    if y.shape[1] != o[-1]: raise SystemExit("ERROR: T4, the length")
    T, mono = o[-1], y.mean(0)
    def lies(t, need=False):
        k, t = divmod(t, N); i = int(np.searchsorted(s, t, "right")) - 1
        return k * T + o[i] + t - s[i] if not need or t - s[i] < min(s[i + 1] - s[i], o[i + 1] - o[i]) else None
    at = [lies(h) for h in b["all"]]
    exact = all(np.array_equal(y[:, o[i]:o[i] + min(rhe(rate, 5), d)], x[:, s[i]:s[i] + min(rhe(rate, 5), d)]) for i, d in enumerate(np.diff(o)))      # T4: the slices lie on their places
    pairs, extra = heard(b, mono, at)
    now = {a for a, _ in pairs}
    moved = sorted(p / rate for p in (lies(t * rate, True) for t in b["base"]) if p is not None)
    new = len(extra) - len(match(moved, extra, 0.020))
    loss = [attack(b["mono"], rate, h / rate) - attack(mono, rate, lies(h) / rate) for h in b["hits"]]
    j, whole = joins(x, y, starts, ratio, rate, loop)
    return {"now": now, "extra": len(extra), "new": new, "loss": loss, "exact": exact, "joins": j, "whole": whole}


def show(rows, ok):
    """The line of T1, T2, T3, T7 for a list of joins."""
    a = np.array([r for r in rows if r[1] > FLOOR], float)
    if not len(a): return "no applicable join", False
    J, D, H, after, before = a[:, 2], a[:, 3], a[:, 4], a[:, 5], a[:, 6]
    g = {"T1": (J <= LIMIT).mean() >= SHARE, "T2": (H <= LIMIT).mean() >= SHARE, "T3": (after <= LIMIT).mean() >= SHARE, "T7": not a[:, 7].any()}
    ok.update(g)
    return (f"{len(a)} joins (+ {len(rows) - len(a)} silent); T1 {mark(g['T1'])} {100 * (J <= LIMIT).mean():.1f} % (median {np.median(J):.3f}, worst {J.max():.2f}); source's own step over the limit in {100 * (D > LIMIT).mean():.1f} %" + (f" (in {100 * (a[D > LIMIT, 9] >= D[D > LIMIT]).mean():.0f} % of them it steps as far in the 5 ms before, too)" if (D > LIMIT).any() else "") + f"; step beyond the source's own: {100 * (J - D <= LIMIT).mean():.1f} % within the limit; "
            f"T2 {mark(g['T2'])} {100 * (H <= LIMIT).mean():.1f} % (worst {H.max():.2f}); T3 {mark(g['T3'])} {100 * (after <= LIMIT).mean():.1f} %; last ms before: {100 * (before <= LIMIT).mean():.1f} % (median {np.median(before):.3f}); T7 {mark(g['T7'])}; level of the 10 ms before: median {np.median(a[:, 8]):+.1f} dB"), all(g.values())


def mark(v): return "PASS" if v else "FAIL"


def run(sets, methods, base):
    lines, rows, verdict = [], [], {}
    say = lambda t="": (lines.append(t), print(t, flush=True))
    say(f"tg.eval.slicefit.faster/1; limits: step 0.1 of the local peak for 95 % of the joins; onsets and attacks as ever. Methods: {', '.join(methods)}\n")
    for name, breaks in sets:
        for b in breaks: prepare(b)
        hits, before, was = sum(len(b["all"]) for b in breaks), sum(len(b["before"]) for b in breaks), sum(len(b["base"]) for b in breaks)
        good = before >= 0.95 * hits and was <= hits / 7
        say(f"{name}: {len(breaks)} breaks, {hits} hits{' (two rounds)' if breaks[0].get('loop') else ''}; unprocessed: recall {before / hits:.4f}, extra {was} (limit {hits / 7:.1f}): the instrument {'QUALIFIES' if good else 'DOES NOT QUALIFY'}")
        for m in methods:
            if not all(np.array_equal(METHODS[m](b["x"], b["starts"], 1.0, b["rate"], bool(b.get("loop"))), b["x"]) for b in breaks): raise SystemExit("ERROR: T8, identity")
        for ratio in RATIOS:
            for m in methods:
                every = [one(b, ratio, METHODS[m]) for b in breaks]
                n, both = sum(len(r["now"]) for r in every), sum(len(r["now"] & set(b["before"])) for r, b in zip(every, breaks))
                extra, new, loss = sum(r["extra"] for r in every), sum(r["new"] for r in every), np.array([v for r in every for v in r["loss"]])
                alone = sum(7 * r["new"] > len(b["all"]) for r, b in zip(every, breaks))
                g = {"T4": all(r["exact"] for r in every), "T5": (loss >= 1).mean() <= 0.01 and loss.max() < 3,
                     "T6": good and n >= 0.95 * hits and both >= 0.95 * before and extra <= hits / 7 and new <= hits / 20 and alone == 0}
                inner, at_seam = [j for r in every for j in r["joins"] if not j[0]], [j for r in every for j in r["joins"] if j[0]]
                text, _ = show(inner, g)
                each = [np.mean([j[2] <= LIMIT for j in r["joins"] if not j[0] and j[1] > FLOOR]) for r in every if any(not j[0] and j[1] > FLOOR for j in r["joins"])]
                recall = [len(r["now"]) / len(b["all"]) for r, b in zip(every, breaks)]
                say(f"  x{ratio:<4} {m:16} {'ALL PASS' if all(g.values()) else 'FAIL ' + ' '.join(k for k in sorted(g) if not g[k])} | T6: R1 {n / hits:.4f}, R2 {both / before:.4f}, extra {extra}, new {new}, breaks alone over {alone}; worst break R1 {min(recall):.3f} | T5 weaker by 1 dB {(loss >= 1).sum()}, worst {loss.max():+.2f} dB | {text}; breaks alone under 95 %: {sum(v < SHARE for v in each)}, worst {100 * min(each):.0f} % | not spliced {sum(r['whole'] for r in every)}")
                verdict.setdefault(m, []).append((name, ratio, [k for k in sorted(g) if not g[k]]))
                if at_seam:
                    q = {}; text, ok = show(at_seam, q)
                    say(f"        the loop's seam: {'PASS' if ok else 'FAIL'} | {text}")
                    verdict[m].append((name + ", seam", ratio, [k for k in sorted(q) if not q[k]]))
                for i, (r, b) in enumerate(zip(every, breaks)):
                    a = np.array([j for j in r["joins"] if not j[0] and j[1] > FLOOR], float)
                    rows.append("\t".join(map(str, [name, i, ratio, m, len(b["all"]), len(r["now"]), len(r["now"] & set(b["before"])), r["extra"], r["new"], len(a), *( [f"{(a[:, 2] <= LIMIT).mean():.3f}", f"{a[:, 2].max():.3f}", f"{(a[:, 3] > LIMIT).mean():.3f}", f"{(a[:, 4] <= LIMIT).mean():.3f}"] if len(a) else [""] * 4)])))
        say()
    for m, v in verdict.items():
        bad = [f"{n} x{r}: {' '.join(k)}" for n, r, k in v if k]
        say(f"{m}: {len(v) - len(bad)} of {len(v)} lines pass everything" + ("" if not bad else "; not: " + "; ".join(bad)))
    base.parent.mkdir(parents=True, exist_ok=True)
    base.with_suffix(".txt").write_text("\n".join(lines) + "\n")
    base.with_suffix(".tsv").write_text("set\tbreak\tratio\tmethod\thits\theard\theard_in_both\textra\tnew\tjoins\tstep_ok_share\tstep_worst\tsource_step_over_share\thidden_ok_share\n" + "\n".join(rows) + "\n")


def sets_of(tools, work, natural, stress, loops):
    for name, breaks, _ in attribution.load(tools, work, "natural", *natural): yield "natural " + name, breaks
    yield "jungle loops", loops
    yield "stress dense", next(attribution.load(tools, work, "stress", *stress))[1]
    yield "clean stress", next(attribution.load(tools, work, "clean", *stress))[1]


def mutants():
    b = loops77.series(977000)[0]
    prepare(b)
    def click(x, s, r, rate, loop): y = cross(5)(x, s, r, rate, loop); y[:, [round(v * r) - rhe(rate, 0.7) for v in s[1:]]] += 0.4; return y
    def zero(x, s, r, rate, loop):                                     # the marker's frame made quiet, the sound itself back at once
        y = plain(x, s, r, rate, loop)
        for v in s[1:]: y[:, round(v * r) - 1:round(v * r) + 1] = 0
        return y
    def soft(x, s, r, rate, loop):
        y = two(x, s, r, rate, loop); q = rhe(rate, 5)
        for v in s[1:]: y[:, round(v * r):round(v * r) + q] *= raised(np.arange(q) / q)
        return y
    def loud(x, s, r, rate, loop):
        y = cross(5)(x, s, r, rate, loop); q = rhe(rate, 3)
        for v in s[1:]: y[:, round(v * r) - q:round(v * r)] *= 1.4
        return y
    def late(x, s, r, rate, loop): y = two(x, s, r, rate, loop); return np.roll(y, 40, 1)
    missed = 0
    for name, f, want in (("cross-fade 5 ms, the right one", cross(5), ()), ("a click 0.7 ms before the marker", click, ("T2", "T7")), ("one quiet frame at a hard cut", zero, ("T2",)), ("the attack faded in", soft, ("T3", "T4", "T5")), ("a swell", loud, ("T7",)), ("everything 40 frames late", late, ("T3", "T4"))):
        r, g = one(b, 0.8, f), {}
        show([j for j in r["joins"] if not j[0]], g)
        loss = np.array(r["loss"]); g["T4"], g["T5"] = r["exact"], (loss >= 1).mean() <= 0.01 and loss.max() < 3
        bad = {k for k, v in g.items() if not v and k != "T1"}
        ok = set(want) <= bad if want else not bad
        missed += not ok
        print(f"{'ok' if ok else 'MISSED'}  {name}: {' '.join(sorted(bad)) or 'no objection'}")
    return missed > 0


if __name__ == "__main__":
    a = sys.argv[1:]
    if a == ["mutants"]: sys.exit(mutants())
    if len(a) not in (4, 5) or a[0] not in ("dev", "held-out"): raise SystemExit(__doc__)
    tools, work = Path(a[1]), Path(a[2])
    if a[0] == "dev": run(sets_of(tools, work, ("960000", "960100", "development"), ("910000", "920000", "0.0"), loops77.series(977000)), a[4].split(",") if len(a) == 5 else list(METHODS), Path(a[3]))
    else:
        d = json.loads((HERE / "heldout-d77-faster.json").read_text())
        run(sets_of(tools, work, ("877300001", "877300101", "heldout-d77-faster.json"), ("877500001", "877500101", "1.45"), loops77.series(877400001, d["loop_patterns"], d["loop_tempos"])), list(HELD_OUT), Path(a[3]))
