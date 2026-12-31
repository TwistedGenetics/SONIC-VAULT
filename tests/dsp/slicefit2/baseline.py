#!/usr/bin/env python3
"""tg.eval.slicefit.baseline/1 (BASELINE-RULES.md): B5's extra onsets, told apart by whether the unprocessed break has them at the same moment of the sound. Changes no B5 verdict.
  baseline.py TOOL EVENTS VERSION WORK_DIR OUT_BASE natural SEED_DENSE SEED_SEPARATED PATTERNS.json|development [RECORD]
  baseline.py TOOL EVENTS VERSION WORK_DIR OUT_BASE stress  SEED_DENSE SEED_SEPARATED TEMPO_OFFSET [RECORD]
  baseline.py TOOL EVENTS VERSION WORK_DIR OUT_BASE real    FOLDER
Writes OUT_BASE.txt (summary) and OUT_BASE.tsv (every break). RECORD: a d70-b/b5-*.txt whose B5 totals must come out the same. Exit code 0: the gate passes; 1: it does not; 2: error or NOT RUN."""
import hashlib
import re
import subprocess
import sys
from pathlib import Path

import numpy as np

import judge      # the one beside this file; it adds ../onset2 to the path, which has a judge.py of its own
from onset2 import METHOD, attack, detect, match

GATED, BESIDE = judge.GATED, (0.5,) + judge.BESIDE
TAILS = ("gap", "repeat")
NEAR, CHANCE, WINDOW = 0.020, 0.060, 0.010
COLUMNS = "set break name hits ratio tail baseline all present new gone chance new_same_part new_changed_part new_at_cut_off R1 R2 weakest_attack_dB tail_p95_dB tail_worst_dB over_hits_7 new_over_hits_7".split()


def ms(rate, n): return round(rate * n / 1000)      # an integer or a half: Python rounds a half to even, as rhe


class Slots:
    """Where everything lies, by SLICEFIT-SPEC.md and SLICEFIT2-SPEC.md. Never from the audio or from the C++ plan."""
    def __init__(self, starts, frames, ratio, rate, tail, version):
        self.s = np.array(starts + [frames])
        self.o = np.array([round(float(v) * ratio) for v in self.s])
        self.m, self.d = np.diff(self.s), np.diff(self.o)
        X, F, fifty = ms(rate, 15), ms(rate, 3), ms(rate, 50)
        self.heard = np.minimum(self.m, self.d)
        self.T, self.X = np.minimum(fifty, self.m // 2), X
        self.turned = (tail == "repeat") & (version == 2) & (self.T >= 2 * X) & (self.d - self.m >= X)
        fade = np.where(self.d < self.m, np.minimum(F, self.d // 2), np.where(self.d > self.m, np.minimum(X if version == 2 else F, self.m // 2), 0))
        self.changed = np.where(self.turned, self.m - X, self.heard - fade)      # slot frame from which the sound is no longer the source's

    def place(self, t):
        i = int(np.searchsorted(self.s, t, "right")) - 1
        return self.o[i] + t - self.s[i] if 0 <= i < len(self.m) and t - self.s[i] < self.heard[i] else None

    def places(self, ts): return [p for p in (self.place(t) for t in ts) if p is not None]

    def slot(self, u): return min(max(int(np.searchsorted(self.o, u, "right")) - 1, 0), len(self.m) - 1)

    def in_changed_part(self, u, rate):
        i = self.slot(u)
        return self.d[i] != self.m[i] and u - self.o[i] >= self.changed[i] - WINDOW * rate

    def read_again(self, i, ts):
        """Output frames of slot i where the turned tail plays one of the source frames ts again."""
        if not self.turned[i]: return []
        m, T, X, H, out = self.m[i], self.T[i], self.X, self.m[i] - self.X, []
        for q, at in enumerate(range(H, self.d[i], T - X)):
            for t in ts:
                k = t - self.s[i]
                f = m - 1 - k if q % 2 == 0 else k - m + T
                if m - T <= k < m and at + f < self.d[i]: out.append(self.o[i] + at + f)
        return out

    def turns(self, i): return [self.o[i] + at + self.X / 2 for at in range(self.m[i] - self.X, self.d[i], self.T[i] - self.X)] if self.turned[i] else []


def left_over(hits, found, rate):
    """Pairs with the hits, and the detections without one (seconds)."""
    pairs = match([h / rate for h in hits], found)
    used = {k for _, k in pairs}
    return pairs, [f for k, f in enumerate(found) if k not in used]


def near(u, places, rate): return any(abs(u - p / rate) <= NEAR + 1e-9 for p in places)


def load_real(folder: Path):
    from scipy.io import wavfile
    out, sums = [], {}
    for w in sorted(folder.glob("*.wav")):
        notes = w.with_suffix(".txt")
        if not notes.exists(): print(f"  {w.name}: no {notes.name}: left out"); continue
        sums[w] = hashlib.sha256(w.read_bytes()).hexdigest()
        rate, x = wavfile.read(w)
        x = x.astype(float) / (128 if x.dtype == np.uint8 else 1 if x.dtype.kind == "f" else float(2 ** (8 * x.dtype.itemsize - 1))) - (1 if x.dtype == np.uint8 else 0)
        x = x.T if x.ndim == 2 else x[None, :]
        hits = sorted({round(float(line.split()[0].replace(",", ".")) * rate) for line in notes.read_text().splitlines() if line.strip()})
        if not hits or hits[0] < 0 or hits[-1] >= x.shape[1]: raise SystemExit(f"{notes}: a hit outside the sound")
        out.append({"x": x, "rate": rate, "hits": hits, "name": w.stem})
    return out, sums


def main() -> int:
    tool, events, version, work, base, kind = sys.argv[1], sys.argv[2], int(sys.argv[3]), Path(sys.argv[4]), Path(sys.argv[5]), sys.argv[6]
    args = sys.argv[7:]
    work.mkdir(parents=True, exist_ok=True)
    sums, cuts = {}, {}
    if kind == "real":
        folder = Path(args[0]) if args else None
        breaks, sums = load_real(folder) if folder and folder.is_dir() else ([], {})
        if not breaks: print("Real breaks: NOT RUN. There is no NAME.wav with a NAME.txt in", folder); return 2
        sets = [("real", breaks)]
    elif kind == "natural": sets = judge.load_natural(int(args[0]), int(args[1]), args[2])
    else:
        sets = judge.load_stress(tool, work, *args[:3])
        cuts["dense"] = [[(int(v.split(":")[0]), v[-1]) for v in line.split(",")] for line in subprocess.run([events, args[0], args[2]], check=True, capture_output=True, text=True).stdout.splitlines()]
    record = Path(args[3]).read_text() if kind != "real" and len(args) > 3 else None
    wanted = [int(v) for v in re.findall(r"^  x[\d.]+ +\w+ +(?:PASS|FAIL).*?  extra (\d+)", record, re.M)] if record else []
    order = [int(r) for r in re.findall(r"^dense.*?extra (\d+) |^separated.*?extra (\d+) ", record, re.M) for r in r if r] if record else []
    lines, rows, verdict, seen_all = [], [], {t: [] for t in TAILS}, 0
    say = lambda s="": (lines.append(s), print(s, flush=True))
    say(f"tg.eval.slicefit.baseline/1: tg.slicefit/{version}, {kind} ({' '.join(args[:3])}), {METHOD}. Beside B5, whose verdicts it does not change.\n")
    for number, (name, breaks) in enumerate(sets):
        hits = sum(len(b["hits"]) for b in breaks)
        heard = 0
        for i, b in enumerate(breaks):
            b["file"] = work / f"{name}{i:02d}.f64"
            b["x"].astype("<f8").tofile(b["file"])
            b["starts"] = [0] + [h for h in b["hits"] if h > 0]
            b["mono"] = b["x"].mean(0)
            pairs, b["base"] = left_over(b["hits"], detect(b["mono"], b["rate"]), b["rate"])
            b["before"] = {a for a, _ in pairs}
            heard += len(pairs)
        total = sum(len(b["base"]) for b in breaks)
        if order and order[number] != total: raise SystemExit(f"ERROR: {name}: the unprocessed breaks have {total} extra onsets, the record {order[number]}")
        good = heard >= judge.RECALL * hits and total <= judge.EXTRA * hits
        say(f"{name}: {len(breaks)} breaks, {hits} hits; unprocessed: recall {heard / hits:.4f}, baseline {total} extra onsets (B5 limit {judge.EXTRA * hits:.1f}): the instrument {'QUALIFIES' if good else 'DOES NOT QUALIFY'} here; limit for new ones {hits / 20:.1f}")
        ratios = GATED + BESIDE
        jobs = [f"{version} {tail} {r!r} {b['rate']} {len(b['x'])} {b['x'].shape[1]} {b['file']} {work}/{name}{i:02d}-{r}-{tail}.f64 {','.join(map(str, b['starts']))}" for r in ratios for tail in TAILS for i, b in enumerate(breaks)]
        (work / "jobs.txt").write_text("\n".join(jobs) + "\n")
        subprocess.run([tool, "render", str(work / "jobs.txt")], check=True, stdout=subprocess.DEVNULL)
        others = {}                                                                 # of gap: all its left-over onsets, by break
        for r in ratios:
            for tail in TAILS:
                sums_ = dict.fromkeys("all present new gone chance same changed cut cut_chance n both over alone only again again_chance turn neither K S h o turn1 turn2 turn3".split(), 0)
                weaker, tails = [], []
                for i, b in enumerate(breaks):
                    f = work / f"{name}{i:02d}-{r}-{tail}.f64"
                    y = np.fromfile(f).reshape(len(b["x"]), -1); f.unlink()
                    rate, mono, frames, H = b["rate"], y.mean(0), b["x"].shape[1], len(b["hits"])
                    g = Slots(b["starts"], frames, r, rate, tail, version)
                    if g.o[-1] != y.shape[1]: raise SystemExit("ERROR: the length is not the specification's")
                    places = [round(float(h) * r) for h in b["hits"]]
                    pairs, extra = left_over(places, detect(mono, rate), rate)
                    now = {a for a, _ in pairs}
                    source = [t * rate for t in b["base"]]
                    moved = [p / rate for p in g.places(source)]
                    same = match(moved, extra, NEAR)
                    new = [u for k, u in enumerate(extra) if k not in {q for _, q in same}]
                    chance = len(match([p + CHANCE for p in moved], extra, NEAR))
                    kinds = cuts.get(name, [[]] * len(breaks))[i]
                    cut = [t for t, _ in kinds]
                    at_cut = g.places(cut)
                    for u in new:                                                   # whose cut-off: the nearest
                        there = [(abs(u - g.place(t) / rate), k) for t, k in kinds if g.place(t) is not None]
                        if there and min(there)[0] <= NEAR + 1e-9: sums_[min(there)[1]] += 1
                    sums_["cut_chance"] += sum(near(u, [p + CHANCE * rate for p in at_cut], rate) for u in new)
                    changed = sum(bool(g.in_changed_part(u * rate, rate)) for u in new)
                    n_cut = sum(near(u, at_cut, rate) for u in new)
                    loss = [attack(b["mono"], rate, h / rate) - attack(mono, rate, p / rate) for h, p in zip(b["hits"], places)]
                    own = []
                    if r > 1:
                        for a, e in zip(b["hits"], b["hits"][1:] + [frames]):
                            o, whole = round(a * r), b["x"][:, a:e]
                            own.append(10 * np.log10(((whole * whole).sum() + 1e-9) / ((y[:, o:o + e - a] ** 2).sum() + 1e-9)))
                    weaker += loss; tails += own
                    if tail == "gap": others[r, i] = extra
                    else:
                        for u in extra:                                             # what repeat has and gap does not
                            if any(abs(u - v) <= NEAR + 1e-9 for v in others[r, i]): continue
                            k = g.slot(u * rate)
                            sums_["only"] += 1
                            again = g.read_again(k, source + cut)
                            sums_["again_chance"] += near(u, [p + CHANCE * rate for p in again], rate) or near(u, [p - CHANCE * rate for p in again], rate)
                            if near(u, g.turns(k), rate): sums_[f"turn{min(3, 1 + min(range(len(g.turns(k))), key=lambda q: abs(u * rate - g.turns(k)[q])))}"] += 1
                            if near(u, again, rate): sums_["again"] += 1
                            elif near(u, g.turns(k), rate): sums_["turn"] += 1
                            else: sums_["neither"] += 1
                    row = [name, i, b["name"], H, r, tail, len(source), len(extra), len(same), len(new), len(source) - len(same), chance, len(new) - changed, changed, n_cut, f"{len(now) / H:.4f}",
                           f"{len(now & b['before']) / max(1, len(b['before'])):.4f}", f"{max(loss):.2f}", f"{np.percentile(own, 95):.2f}" if own else "", f"{max(own):.2f}" if own else "", int(7 * len(extra) > H), int(7 * len(new) > H)]
                    rows.append("\t".join(map(str, row)))
                    for key, v in zip("all present new gone chance same changed cut n both over alone".split(),
                                      (len(extra), len(same), len(new), len(source) - len(same), chance, len(new) - changed, changed, n_cut, len(now), len(now & b["before"]), 7 * len(extra) > H, 7 * len(new) > H)): sums_[key] += v
                q, weaker = sums_, np.array(weaker)
                if wanted and r != 0.5:
                    spot = seen_all; seen_all += 1
                    if wanted[spot] != q["all"]: raise SystemExit(f"ERROR: {name} x{r} {tail}: {q['all']} extra onsets, the record of D-70 has {wanted[spot]}")
                old = q["n"] >= judge.RECALL * hits and q["both"] >= judge.RECALL * heard and (weaker >= judge.ATTACK_DB).mean() <= judge.ATTACK_SHARE and weaker.max() < judge.ATTACK_WORST \
                    and (r <= 1 or (np.percentile(tails, 95) <= judge.TAIL_P95 and max(tails) <= judge.TAIL_WORST))
                gate = old and 20 * q["new"] <= hits and q["alone"] == 0
                if r in GATED: verdict[tail].append(gate)
                say(f"  x{r:<4} {tail:6} {'-' if kind == 'real' else ('PASS' if gate else 'FAIL') if r in GATED else 'beside'}  all {q['all']} (B5: {'within' if q['all'] <= judge.EXTRA * hits else 'OVER'}; {q['over']} breaks alone over)  present before {q['present']} (by chance {q['chance']})  NEW {q['new']}"
                    f"{'' if 20 * q['new'] <= hits else ' OVER'}  breaks alone over with new ones {q['alone']}  gone {q['gone']}  | new: in the untouched part {q['same']}, in the changed part {q['changed']}"
                    + (f"; at a cut-off {q['cut']} (by chance {q['cut_chance']}; nearest: kick {q['K']}, snare {q['S']}, hat {q['h']}, open hat {q['o']})" if name in cuts else "") + ("" if old else "  R1, R2, attacks or tails: FAIL"))
                if tail == "repeat" and r > 1: say(f"         repeat only, not in gap: {q['only']}: an event read again {q['again']} (by chance {q['again_chance']}), a turn {q['turn']}, neither {q['neither']}; all of them near the 1st, 2nd, later turns: {q['turn1']}, {q['turn2']}, {q['turn3']}")
        for b in breaks: b["file"].unlink()
        say()
    for f, h in sums.items():
        if hashlib.sha256(f.read_bytes()).hexdigest() != h: raise SystemExit(f"ERROR: {f} has changed")
    if wanted: say("The B5 totals are those of the record.")
    if kind == "real": say("Real breaks: evidence for the review, no verdict.")
    else:
        for t, v in verdict.items(): say(f"Supplementary gate, tail {t}, {kind} set: {'PASS' if all(v) else 'FAIL'} ({sum(v)} of {len(v)} conditions). B5 is judged by judge.py alone.")
    base.parent.mkdir(parents=True, exist_ok=True)
    base.with_suffix(".txt").write_text("\n".join(lines) + "\n")
    base.with_suffix(".tsv").write_text("\t".join(COLUMNS) + "\n" + "\n".join(rows) + "\n")
    return 0 if all(all(v) for v in verdict.values()) else 1


if __name__ == "__main__": sys.exit(main())
