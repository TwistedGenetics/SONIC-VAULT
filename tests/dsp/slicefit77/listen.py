#!/usr/bin/env python3
"""The blind comparison for the owner as ONE offline page: /2, /3 and a plain cut at slower tempos. Research only. Made-up loops (loops77.py), looped, loudness matched.
  listen.py make  TOOL OUT_DIR SEED        OUT_DIR/blind-listening.html for the listener; OUT_DIR/key/key-NAME.json for whoever scores it, not to be given out
  listen.py score KEY.json ANSWERS.txt     the text that the page gives
  listen.py selftest TOOL WORK_DIR
OUT_DIR lies outside every Git repository. The numbers of ../slicefit3/RULES.md are not touched by any answer."""
import base64
import hashlib
import json
import re
import shutil
import sys
from pathlib import Path

import numpy as np
from scipy.signal import lfilter

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE.parent / "slicefit3"), str(HERE.parent / "slicefit2")]
import blind
import faster
import loops77
import slicefit3
from attenuation import render as render2

RATE, METHODS, LETTERS = 44100, ("v2", "v3", "cut"), "ABC"


def loudness(x, rate):
    """ITU-R BS.1770-4, one channel, gated, of a loop played round (LUFS). Filters from the standard's analogue values, for any rate."""
    def biquad(f0, q, high, band, low):
        k = np.tan(np.pi * f0 / rate); a0 = 1 + k / q + k * k
        return [(high + band * k / q + low * k * k) / a0, 2 * (low * k * k - high) / a0, (high - band * k / q + low * k * k) / a0], [1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0]
    vh = 10 ** (3.999843853973347 / 20)
    b1, a1 = biquad(1681.974450955533, 0.7071752369554196, vh, vh ** 0.4996667741545416, 1.0)
    _, a2 = biquad(38.13547087602444, 0.5003270373238773, 1, 0, 0)
    y = lfilter([1, -2, 1], a2, lfilter(b1, a1, np.tile(x, 3)))[len(x):]
    n, h = int(0.4 * rate), int(0.1 * rate)
    z = np.array([np.mean(y[i:i + n] ** 2) for i in range(0, len(y) - n + 1, h)])
    l = lambda v: -0.691 + 10 * np.log10(v + 1e-20)
    z = z[l(z) > -70]
    return float(l(z[l(z) > l(z.mean()) - 10].mean()))


def sounds(seed):
    """Eight loops of two bars. Their own seeds: no held-out sound is spent on listening."""
    p, out = loops77.DEVELOPMENT, []
    for i, (pattern, bpm, length) in enumerate(((0, 165, 1.0), (1, 160, 0.7), (2, 170, 1.4), (0, 145, 1.4), (3, 150, 1.0), (2, 158, 0.7), (1, 172, 1.0), (2, 138, 1.0))):
        out.append(loops77.make(seed + i, p[pattern], bpm, rate=RATE, length=length, humanise_ms=4.0, room=i % 3 == 1, bits12=i == 5, floor_db=-80.0, channels=1))
    return out


def make(tool, out, seed):
    blind.outside_git(out)
    if list(out.glob("*.html")) or (out / "key").exists(): raise SystemExit("ERROR: there is a comparison there already")
    (out / "key").mkdir(parents=True); work = out / "work"; work.mkdir()
    rng, breaks = np.random.default_rng(seed), sounds(977700)
    normal = [(i, 1.25 if i % 2 else 1.1) for i in range(8)]
    trials = [(*t, "normal") for t in normal] + [(*normal[k], "again") for k in rng.choice(8, 2, replace=False)] + [(*normal[k], "all the same") for k in rng.choice(8, 2, replace=False)]
    order = rng.permutation(len(trials))
    while any(trials[a][0] == trials[b][0] for a, b in zip(order, order[1:])): order = rng.permutation(len(trials))      # never the same break twice running
    made, key = [], []
    for n, k in enumerate(order, 1):
        i, ratio, what = trials[k]
        b = breaks[i]; x, starts = b["x"], faster.cuts(b)
        bad = slicefit3.refused(starts, x.shape[1], ratio, RATE)
        if bad: raise SystemExit(f"ERROR: break {i} would be refused: {bad}")
        who = [METHODS[j] for j in rng.permutation(3)] if what != "all the same" else ["v3"] * 3
        y = [x[0]] + [(render2(tool, work, 2, "gap", ratio, RATE, x, starts) if m == "v2" else slicefit3.render(x, starts, ratio, RATE) if m == "v3" else blind.plain_cut(x, starts, ratio, RATE))[0] for m in who]
        made.append(y)
        key.append({"trial": n, "break": i, "ratio": ratio, "kind": what, "order": who, "lufs_before": [round(loudness(v, RATE), 2) for v in y]})
    target = min(l - 20 * np.log10(np.abs(v).max()) - 1.0 for y, t in zip(made, key) for v, l in zip(y, t["lufs_before"]))      # the loudest level at which nothing goes over -1 dBFS
    data = []
    for y, t in zip(made, key):
        t["gain_dB"] = [round(target - loudness(v, RATE), 3) for v in y]
        y = [v * 10 ** ((target - loudness(v, RATE)) / 20) for v in y]
        t["lufs_after"] = [round(loudness(v, RATE), 2) for v in y]
        data.append([base64.b64encode(np.clip(np.rint(v * 32767), -32768, 32767).astype("<i2").tobytes()).decode() for v in y])
    shutil.rmtree(work)
    name = hashlib.sha256(json.dumps(data).encode()).hexdigest()[:6].upper()
    (out / "key" / f"key-{name}.json").write_text(json.dumps({"set": name, "seed": seed, "target_lufs": round(float(target), 2), "trials": key}, indent=1) + "\n")
    page = (HERE / "listen.html").read_text().replace("/*SET*/", name).replace("/*RATE*/0", str(RATE)).replace("/*DATA*/", ",\n".join(json.dumps(d) for d in data))
    (out / "blind-listening.html").write_text(page)
    spread = max(max(t["gain_dB"][1:]) - min(t["gain_dB"][1:]) for t in key)
    print(f"set {name}: {len(key)} trials, {len(page) / 1e6:.1f} MB; all at {target:.1f} LUFS; the greatest correction between A, B and C of a trial: {spread:.2f} dB")
    return name


def read(text):
    head = re.search(r"SONIC-VAULT blind listening, set (\w+)", text)
    if not head: raise SystemExit("ERROR: not the text of the page")
    given = {}
    for m in re.finditer(r"^\s*(\d+):\s*A ([0-4-])\s+B ([0-4-])\s+C ([0-4-])\s+best (A|B|C|none|-)(.*)$", text, re.M): given[int(m[1])] = ([m[2], m[3], m[4]], m[5], m[6].strip(" |"))
    return head[1], given


def score(key_file, text):
    key = json.loads(Path(key_file).read_text())
    name, given = read(text)
    if name != key["set"]: raise SystemExit(f"ERROR: the answers are for set {name}, the key for {key['set']}")
    trials = {t["trial"]: t for t in key["trials"]}
    whole = {n: ([int(v) for v in marks], best, note) for n, (marks, best, note) in given.items() if n in trials and "-" not in marks}
    print(f"Set {name}: {len(whole)} of {len(trials)} trials answered" + ("" if len(whole) == len(trials) else ". INCOMPLETE: a look, no result"))
    marks, best, first = {m: {} for m in METHODS}, dict.fromkeys((*METHODS, "none"), 0), {}
    for n, (v, b, _) in whole.items():
        t = trials[n]
        if t["kind"] != "normal": continue
        first[t["break"]] = dict(zip(t["order"], v))
        for m, k in zip(t["order"], v): marks[m][n] = k
        best[t["order"][LETTERS.index(b)] if b in LETTERS else "none"] += 1
    for m in METHODS: print(f"  {m:4} mean {np.mean(list(marks[m].values())) if marks[m] else float('nan'):.2f} (0 nothing disturbs, 4 unusable); 3 or 4 in {sum(k >= 3 for k in marks[m].values())}; best in {best[m]}")
    for a, b in (("v3", "v2"), ("v3", "cut"), ("v2", "cut")):
        d = [marks[a][n] - marks[b][n] for n in marks[a]]; better, worse = sum(k < 0 for k in d), sum(k > 0 for k in d)
        print(f"  {a} against {b}: better {better}, worse {worse}, equal {len(d) - better - worse}; sign test p = {blind.sign_test(better, worse):.3f}")
    again = [abs(first[trials[n]["break"]][m] - k) for n, (v, _, _) in whole.items() if trials[n]["kind"] == "again" and trials[n]["break"] in first for m, k in zip(trials[n]["order"], v)]
    same = [max(v) - min(v) for n, (v, _, _) in whole.items() if trials[n]["kind"] == "all the same"]
    print(f"  heard twice: {sum(k <= 1 for k in again)} of {len(again)} marks within 1; A = B = C: marked apart by more than 1 in {sum(k > 1 for k in same)} of {len(same)}")
    for n, (_, _, note) in sorted(whole.items()):
        if note: print(f"  note on {n} ({', '.join(f'{c}={m}' for c, m in zip(LETTERS, trials[n]['order']))}, x{trials[n]['ratio']}): {note}")
    print("One listener, eight made-up breaks: with 8 trials the sign test needs 8 to 0 for p < 0.01. No gate is passed or failed by it.")
    return marks


def selftest(tool, work):
    for rate in (44100, 48000):
        t = np.arange(4 * rate) / rate
        assert abs(loudness(np.sin(2 * np.pi * 997 * t), rate) + 3.01) < 0.05, loudness(np.sin(2 * np.pi * 997 * t), rate)      # BS.1770: 0 dBFS, 997 Hz, one channel
    out = work / "listen-selftest"
    shutil.rmtree(out, ignore_errors=True)
    name = make(tool, out, 5)
    key = json.loads((out / "key" / f"key-{name}.json").read_text())
    page = (out / "blind-listening.html").read_text()
    assert not re.search(r"\bv2\b|\bv3\b|plain|slicefit|https?://", re.sub(r'"[A-Za-z0-9+/=]{1000,}"', '""', page)), "the page gives something away or reaches out"
    data = [json.loads(line.rstrip(",")) for line in page.splitlines() if line.startswith('["')]
    assert len(data) == 12
    for t, d in zip(key["trials"], data):
        assert (len(set(d[1:])) == 1) == (t["kind"] == "all the same") and max(t["lufs_after"]) - min(t["lufs_after"]) < 0.02
        assert max(np.abs(np.frombuffer(base64.b64decode(v), "<i2")).max() for v in d) <= 29210      # -1 dBFS
    truth = {"v3": 1, "v2": 2, "cut": 4}
    text = f"SONIC-VAULT blind listening, set {name}\nheard on: headphones\n" + "\n".join(f"{t['trial']}: " + "  ".join(f"{c} {truth[m]}" for c, m in zip(LETTERS, t["order"])) + f"  best {LETTERS[t['order'].index('v3')]} | a note" for t in key["trials"])
    marks = score(out / "key" / f"key-{name}.json", text)
    assert all(set(marks[m].values()) == {v} and len(marks[m]) == 8 for m, v in truth.items())
    shutil.rmtree(out)
    print("selftest ok")


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["make"] and len(a) == 4: make(a[1], Path(a[2]), int(a[3]))
    elif a[:1] == ["score"] and len(a) == 3: score(a[1], Path(a[2]).read_text())
    elif a[:1] == ["selftest"] and len(a) == 3: selftest(a[1], Path(a[2]))
    else: raise SystemExit(__doc__)
