#!/usr/bin/env python3
"""tg.eval.slicefit3/1 (RULES.md): /3 beside /2 on the same breaks: B5, the supplementary gate, and G1 to G6 and G9 on breaks. Limits and scores are those of ../slicefit2 (files unchanged).
  judge3.py TOOL WORK_DIR OUT_BASE natural SEED_DENSE SEED_SEPARATED PATTERNS.json|development
  judge3.py TOOL WORK_DIR OUT_BASE stress  SEED_DENSE SEED_SEPARATED TEMPO_OFFSET
  judge3.py TOOL WORK_DIR OUT_BASE real    FOLDER              (../../../docs/research/editor/REAL-BREAKS-PROTOCOL.md; use real_breaks.py, which checks the folder first)
Writes OUT_BASE.txt and OUT_BASE.tsv (every break, every ratio, both versions). Exit code 0: every gate of /3 holds on this set; 1: not; 2: error."""
import hashlib
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "slicefit2"))
import judge
import laws
import slicefit3
from attenuation import render as render2
from baseline import left_over
from onset2 import METHOD, attack, detect, match

GATED, BESIDE = judge.GATED, (0.5,) + judge.BESIDE
RECALL, EXTRA, NEW = judge.RECALL, judge.EXTRA, 1 / 20
JITTER = 0.005
COLUMNS = "set break name rate hits ratio version R1 R2 extra present_before new over_hits_7 new_over_hits_7 weakest_attack_dB tail_p95_dB tail_worst_dB starts_behind_gap G4_share G4_worst first_ms_share shift_median_ms shift_most_ms refused".split()


def render(tool, work, version, x, starts, ratio, rate):
    return render2(tool, work, 2, "gap", ratio, rate, x, starts) if version == 2 else slicefit3.render(x, starts, ratio, rate)


def cuts(hits, rate, kind):
    """The markers of the slices: the file's start and every hit. Of a real break, a hit in the first 25 ms makes no cut (REAL-BREAKS-PROTOCOL.md, section 2)."""
    return [0] + [h for h in hits if h > 0 and (kind != "real" or 1000 * h >= 25 * rate)]


def lies(hits, starts, frames, ratio):
    """The output places of the hits: that of its slice, and what lies before it in that slice. The same as rhe (hit x ratio) where the hit is a marker."""
    o = slicefit3.places(starts, frames, ratio)
    i = np.searchsorted(starts, hits, "right") - 1
    return [int(o[k] + h - starts[k]) for h, k in zip(hits, i)]


def one(tool, work, version, b, starts, ratio, at):
    """Everything about one break at one ratio. at: output places of the hits."""
    x, rate, hits = b["x"], b["rate"], b["hits"]
    frames = x.shape[1]
    s, o = starts + [frames], slicefit3.places(starts, frames, ratio)
    y = render(tool, work, version, x, starts, ratio, rate)
    if y.shape[1] != o[-1]: raise SystemExit("ERROR: the length is not the specification's")
    mono = y.mean(0)
    found = detect(mono, rate)
    pairs, extra = left_over(at, found, rate)
    now = dict(pairs)
    moved = []                                                         # the extra onsets of the unprocessed break, at their places in the output (BASELINE-RULES.md, 2.2)
    for t in b["base"]:
        i = int(np.searchsorted(s, t * rate, "right")) - 1
        if 0 <= i < len(starts) and t * rate - s[i] < min(s[i + 1] - s[i], o[i + 1] - o[i]): moved.append((o[i] + t * rate - s[i]) / rate)
    present = len(match(moved, extra, 0.020))
    loss = [attack(b["mono"], rate, h / rate) - attack(mono, rate, p / rate) for h, p in zip(hits, at)]
    shift = [1000 * ((found[k] - at[a] / rate) - (b["found"][b["before"][a]] - hits[a] / rate)) for a, k in now.items() if a in b["before"]]
    tails, g4, first = [], [], []
    if ratio > 1:
        for a, e, p in zip(hits, hits[1:] + [frames], at):             # as judge.py
            whole = x[:, a:e]
            tails.append(10 * np.log10(((whole * whole).sum() + 1e-9) / ((y[:, p:p + e - a] ** 2).sum() + 1e-9)))
        for i in range(1, len(starts)):
            m, d = s[i] - s[i - 1], o[i] - o[i - 1]
            if d <= m: continue
            q = slicefit3.run_up(m, d, rate) if version == 3 else 0
            p, peak = o[i] - q, np.abs(x[:, s[i]:s[i + 1]]).max()
            g4.append(np.abs(y[:, p] - y[:, p - 1]).max() / peak)      # the step where the sound comes back
            first.append(np.abs(y[:, p:p + laws.rhe(rate, 1)]).max() / peak)
    return {"now": set(now), "extra": len(extra), "present": present, "new": len(extra) - present, "loss": loss, "tails": tails, "g4": g4, "first": first, "shift": shift}


def main() -> int:
    tool, work, base, kind, args = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4], sys.argv[5:]
    work.mkdir(parents=True, exist_ok=True)
    if kind == "natural": sets = list(judge.load_natural(int(args[0]), int(args[1]), args[2]))
    elif kind == "stress": sets = list(judge.load_stress(tool, work, *args[:3]))
    else:
        from baseline import load_real
        breaks, sums = load_real(Path(args[0]))
        if not breaks: print("Real breaks: NOT RUN. No sound with a file of hits there."); return 2
        sets = [("real", breaks)]
    lines, rows = [], []
    say = lambda t="": (lines.append(t), print(t, flush=True))
    # of a real break the summary names neither folder nor seed; it has no verdict
    say(f"tg.eval.slicefit3/1: tg.slicefit/3 beside /2, tail gap, {kind}{'' if kind == 'real' else ' (' + ' '.join(Path(a).name for a in args) + ')'}, {METHOD}\n")
    verdict = {v: {k: True for k in "B5 supplementary G4 first_ms".split()} for v in (2, 3)}
    seen, qualified, refused = laws.Seen(), True, {2: 0, 3: 0}
    g6 = {2: [], 3: []}
    for name, breaks in sets:
        hits = sum(len(b["hits"]) for b in breaks)
        heard = extra = 0
        digest = hashlib.sha256()
        for b in breaks:
            digest.update(np.ascontiguousarray(b["x"], "<f8").tobytes())
            b["mono"], b["starts"] = b["x"].mean(0), cuts(b["hits"], b["rate"], kind)
            b["found"] = detect(b["mono"], b["rate"])
            pairs, b["base"] = left_over(b["hits"], b["found"], b["rate"])
            b["before"] = dict(pairs)
            heard += len(pairs); extra += len(b["base"])
        good = heard >= RECALL * hits and extra <= EXTRA * hits
        qualified &= good
        say(f"{name}: {len(breaks)} breaks, {hits} hits, audio {digest.hexdigest()[:16]}; UNPROCESSED: recall {heard / hits:.4f}, extra {extra} (limit {EXTRA * hits:.1f}): the instrument {'QUALIFIES' if good else 'DOES NOT QUALIFY'} here. Limit for new onsets {NEW * hits:.1f}")
        for ratio in GATED + BESIDE:
            for version in (2, 3):
                every = []
                for i, b in enumerate(breaks):
                    at = lies(b["hits"], b["starts"], b["x"].shape[1], ratio)
                    r = one(tool, work, version, b, b["starts"], ratio, at)
                    every.append(r)
                    H, frames = len(b["hits"]), b["x"].shape[1]
                    bad = slicefit3.refused(b["starts"], frames, ratio, b["rate"])       # the same rule of use for both; for /2 the longer fade reaches 10 ms only under 20 ms, so 25 ms decide
                    if ratio in GATED: refused[version] += bool(bad)
                    if version == 3 and ratio in GATED: laws.look(seen, b["x"], b["starts"], ratio, b["rate"])
                    rows.append("\t".join(map(str, [name, i, b["name"], b["rate"], H, ratio, version, f"{len(r['now']) / H:.4f}", f"{len(r['now'] & set(b['before'])) / max(1, len(b['before'])):.4f}", r["extra"], r["present"], r["new"],
                        int(7 * r["extra"] > H), int(7 * r["new"] > H), f"{max(r['loss']):.2f}", f"{np.percentile(r['tails'], 95):.2f}" if r["tails"] else "", f"{max(r['tails']):.2f}" if r["tails"] else "", len(r["g4"]),
                        f"{(np.array(r['g4']) <= 0.1).mean():.4f}" if r["g4"] else "", f"{max(r['g4']):.4f}" if r["g4"] else "", f"{(np.array(r['first']) <= 0.1).mean():.4f}" if r["g4"] else "",
                        f"{np.median(r['shift']):.2f}" if r["shift"] else "", f"{max(map(abs, r['shift'])):.2f}" if r["shift"] else "", " ".join(map(str, bad))])))
                put = lambda k: np.array([v for r in every for v in r[k]])
                n, both = sum(len(r["now"]) for r in every), sum(len(r["now"] & set(b["before"])) for r, b in zip(every, breaks))
                ex, new, loss, tails, g4, first, shift = sum(r["extra"] for r in every), sum(r["new"] for r in every), put("loss"), put("tails"), put("g4"), put("first"), put("shift")
                alone = sum(7 * r["new"] > len(b["hits"]) for r, b in zip(every, breaks))
                gates = {"R1": n >= RECALL * hits, "R2": both >= RECALL * heard, "attacks": (loss >= judge.ATTACK_DB).mean() <= judge.ATTACK_SHARE and loss.max() < judge.ATTACK_WORST}
                if len(tails): gates["tails"] = np.percentile(tails, 95) <= judge.TAIL_P95 and tails.max() <= judge.TAIL_WORST
                b5 = all(gates.values()) and ex <= EXTRA * hits
                more = all(gates.values()) and new <= NEW * hits and alone == 0
                if ratio in GATED:
                    verdict[version]["B5"] &= b5; verdict[version]["supplementary"] &= more
                    if len(g4) and kind != "stress":                   # G4 is about held-out natural breaks; stress is printed
                        verdict[version]["G4"] &= (g4 <= 0.1).mean() >= 0.95; verdict[version]["first_ms"] &= (first <= 0.1).mean() >= 0.95
                    g6[version] += list(tails)
                mark = (lambda ok: "PASS" if ok else "FAIL") if ratio in GATED else (lambda ok: "beside")
                say(f"  x{ratio:<4} /{version}  B5 {mark(b5)}: R1 {n / hits:.4f}, R2 {both / max(1, heard):.4f}, extra {ex}; attacks 1 dB weaker {(loss >= judge.ATTACK_DB).sum()}, worst {loss.max():+.2f} dB"
                    + (f"; slices lose 95 % {np.percentile(tails, 95):.2f}, worst {tails.max():.2f} dB" if len(tails) else "") + ("" if all(gates.values()) else "; broken: " + ", ".join(k for k, v in gates.items() if not v))
                    + f" | supplementary {mark(more)}: new {new}, breaks alone over {alone}"
                    + (f" | G4: {100 * (g4 <= 0.1).mean():.1f} % of {len(g4)} (median {np.median(g4):.3f}, worst {g4.max():.3f}); first ms {'also its own attack' if version == 2 else f'{100 * (first <= 0.1).mean():.1f} % (worst {first.max():.3f})'}" if len(g4) else "")
                    + (f" | heard later than in the source: median {np.median(shift):+.1f}, most {shift[np.argmax(np.abs(shift))]:+.1f} ms" if len(shift) else ""))
        # beside: markers that are not exact, as a person's are
        rng = np.random.default_rng(74)
        for ratio in (0.8, 1.25):
            for version in (2, 3):
                n = ex = 0; g4, loss = [], []
                rng = np.random.default_rng(74)
                for b in breaks:
                    rate, frames, last = b["rate"], b["x"].shape[1], 0
                    starts = [0]
                    for h in b["hits"]:
                        v = int(round(h + rng.uniform(-JITTER, JITTER) * rate))
                        if v - starts[-1] >= (25 * rate + 999) // 1000 and frames - v > 25 * rate // 1000: starts.append(v)
                    s, o = np.array(starts + [frames]), slicefit3.places(starts, frames, ratio)
                    at = []
                    for h in b["hits"]:
                        i = max(0, int(np.searchsorted(s, h + round(JITTER * rate), "right")) - 1)      # the slice that the marker of this hit opens
                        at.append(max(0, o[min(i, len(starts) - 1)] + h - starts[min(i, len(starts) - 1)]))
                    r = one(tool, work, version, b, starts, ratio, at)
                    n += len(r["now"]); ex += r["extra"]; g4 += r["g4"]; loss += r["loss"]
                loss = np.array(loss)
                say(f"  markers up to 5 ms wrong, x{ratio} /{version} (beside): R1 {n / hits:.4f}, extra {ex}; first 10 ms of a hit 1 dB weaker {(loss >= 1).sum()}, 3 dB {(loss >= 3).sum()}, worst {loss.max():.1f} dB" + (f"; G4 {100 * (np.array(g4) <= 0.1).mean():.1f} %" if g4 else ""))
        say()
    if kind == "real":
        for f, h in sums.items():
            if hashlib.sha256(f.read_bytes()).hexdigest() != h: raise SystemExit("ERROR: a source has changed")
        say("Real breaks: evidence for the review, no verdict of these gates.")
    say("The instrument: " + ("qualified" if qualified else "NOT QUALIFIED, B5 stays unresolved"))
    p = lambda ok: "PASS" if ok else "FAIL"
    say(f"/3 on these breaks, laws: " + ", ".join(f"{k} {p(not n)}" for k, n in seen.bad.items() if k in ("G1", "G2", "G3", "G5")) + f" ({seen.accepted} renders, {seen.steps} steps, {seen.used:.4f} of G1's limit)")
    for v in (2, 3):
        t = np.array(g6[v])
        tail_ok = np.percentile(t, 95) <= 1.0 and t.max() <= 3.0
        verdict[v]["B5"] &= qualified; verdict[v]["supplementary"] &= qualified
        say(f"/{v}, {kind}: B5 {p(verdict[v]['B5'])}; supplementary {p(verdict[v]['supplementary'])}; " + (f"G4 {p(verdict[v]['G4'])}; " if kind != "stress" else "G4 is asked of natural breaks only (printed above); ")
            + (f"first millisecond {p(verdict[v]['first_ms'])}; " if v == 3 and kind != "stress" else "") + f"G6 on breaks {p(tail_ok)} (95 % {np.percentile(t, 95):.2f}, worst {t.max():.2f} dB); G9 {p(refused[v] == 0)} ({refused[v]} refused)")
    base.parent.mkdir(parents=True, exist_ok=True)
    base.with_suffix(".txt").write_text("\n".join(lines) + "\n")
    base.with_suffix(".tsv").write_text("\t".join(COLUMNS) + "\n" + "\n".join(rows) + "\n")
    return 0 if all(verdict[3].values()) and refused[3] == 0 and tail_ok and not any(seen.bad.values()) else 1


if __name__ == "__main__": sys.exit(main())
