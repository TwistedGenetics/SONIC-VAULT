#!/usr/bin/env python3
"""Blind listening comparison: tg.slicefit/2, tg.slicefit/3 and a plain cut (no fade at all). Research only, for later; nothing here is reached from the app.
  blind.py make  TOOL OUT_DIR SEED [natural | real PREPARED_FOLDER]     makes the trials; the key lies in OUT_DIR/key.json and is not to be opened
  blind.py score OUT_DIR ANSWERS.csv
  blind.py selftest TOOL WORK_DIR
OUT_DIR must lie outside every Git repository. Listen with OUT_DIR/listen.html (no network), or put the WAV files into Ableton and fill in answers.csv.

Each trial: the untouched break as the reference, and A, B, C in an order drawn by chance. Asked: how disturbing are clicks, holes and swells before the hits (0 none, 1 just heard, 2 clear, 3 disturbing, 4 unusable), and which one is best.
Two kinds of trial are hidden among the others: some come twice (is the listener steady?), and in some A, B and C are the same file (does the listener hear what is not there?).
The numerical gates (RULES.md) are not touched by any answer."""
import csv
import html
import json
import subprocess
import sys
import wave
from math import comb
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "slicefit2"))
import judge
import judge3
import slicefit3
from attenuation import render as render2

METHODS, RATIOS, LETTERS = ("v2", "v3", "cut"), (1.1, 1.25), "ABC"      # at a faster tempo /2 and /3 are the same


def plain_cut(x, starts, ratio, rate):
    o, s = slicefit3.places(starts, x.shape[1], ratio), starts + [x.shape[1]]
    y = np.zeros((len(x), o[-1]))
    for i in range(len(starts)):
        n = min(s[i + 1] - s[i], o[i + 1] - o[i])
        y[:, o[i]:o[i] + n] = x[:, s[i]:s[i] + n]
    return y


def write(path, y, rate):
    v = np.clip(np.rint(y.T * 8388607), -8388608, 8388607).astype("<i4")
    with wave.open(str(path), "wb") as f:
        f.setnchannels(y.shape[0]); f.setsampwidth(3); f.setframerate(rate)
        f.writeframes(v.reshape(-1, 1).view(np.uint8).reshape(-1, 4)[:, :3].tobytes())


def outside_git(folder):
    folder = folder.resolve()
    for p in (folder, *folder.parents):
        if (p / ".git").exists(): raise SystemExit(f"ERROR: {folder} lies in a Git repository. Choose a private folder.")


def make(tool, out, seed, kind="natural", folder=None):
    outside_git(out)
    if (out / "key.json").exists(): raise SystemExit("ERROR: there is a comparison there already")
    (out / "work").mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(seed)
    if kind == "natural": breaks = [b for name, bs in judge.load_natural(960000, 960100, "development") if name == "dense" for b in bs[::3]]      # known sounds: held-out ones are not spent on this
    else:
        from baseline import load_real
        breaks = load_real(Path(folder))[0]
    if not breaks: raise SystemExit("ERROR: no breaks")
    trials = [(i, r, "normal") for i in range(len(breaks)) for r in RATIOS]
    pick = lambda n: [trials[k] for k in rng.choice(len(trials), min(n, len(trials)), replace=False)]
    trials = trials + [(i, r, "again") for i, r, _ in pick(max(2, len(trials) // 5))] + [(i, r, "all the same") for i, r, _ in pick(max(2, len(trials) // 8))]
    key, rows = [], []
    for n, k in enumerate(rng.permutation(len(trials)), 1):
        i, ratio, what = trials[k]
        b = breaks[i]
        x, rate, starts = b["x"], b["rate"], judge3.cuts(b["hits"], b["rate"], kind)
        order = [METHODS[j] for j in rng.permutation(3)] if what != "all the same" else ["v3"] * 3
        write(out / f"{n:02d}-reference.wav", x, rate)
        for letter, m in zip(LETTERS, order):
            y = render2(tool, out / "work", 2, "gap", ratio, rate, x, starts) if m == "v2" else slicefit3.render(x, starts, ratio, rate) if m == "v3" else plain_cut(x, starts, ratio, rate)
            write(out / f"{n:02d}-{letter}.wav", y, rate)      # no level is changed: the three differ only around the gaps
        key.append({"trial": n, "break": i, "ratio": ratio, "kind": what, "order": order})
        rows.append(n)
    for f in (out / "work").iterdir(): f.unlink()
    (out / "work").rmdir()
    (out / "key.json").write_text(json.dumps({"seed": seed, "sounds": kind, "trials": key}, indent=1) + "\n")
    with open(out / "answers.csv", "w", newline="") as f: csv.writer(f).writerows([["trial", "A", "B", "C", "best", "note"]] + [[n, "", "", "", "", ""] for n in rows])
    (out / "listen.html").write_text(PAGE.replace("TRIALS", html.escape(json.dumps(rows))))
    print(len(rows), "trials in", out)


PAGE = """<!doctype html><meta charset="utf-8"><title>Blind comparison</title>
<style>body{font:20px/1.5 sans-serif;color:#111;background:#fff;max-width:900px;margin:2em auto;padding:0 1em}section{border-top:2px solid #111;padding:1em 0}div{display:flex;gap:1em;align-items:center;margin:.4em 0}b{width:6.5em}select,button,input{font-size:20px;padding:.3em}</style>
<h1>Blind comparison</h1><p>Listen to the untouched break, then A, B and C. For each: how disturbing are clicks, holes, or swells before the hits? Then choose the best one. There is no right answer. Do not open key.json before you are done.</p>
<main data-trials="TRIALS"></main><button id="save">Save the answers</button>
<script>
const main=document.querySelector('main'),trials=JSON.parse(main.dataset.trials),two=n=>String(n).padStart(2,'0'),scale=['','0 none','1 just heard','2 clear','3 disturbing','4 unusable'];
const choose=(id,list)=>'<select id="'+id+'" aria-label="'+id+'">'+list.map(v=>'<option value="'+v.split(' ')[0]+'">'+(v||'choose')+'</option>').join('')+'</select>';
for(const n of trials){const s=document.createElement('section');s.innerHTML='<h2>Trial '+n+'</h2>'+['reference','A','B','C'].map(k=>'<div><b>'+k+'</b><audio controls preload="none" src="'+two(n)+'-'+k+'.wav"></audio>'+(k=='reference'?'':choose(n+k,scale))+'</div>').join('')+'<div><b>Best</b>'+choose(n+'best',['','A','B','C','none'])+'<input id="'+n+'note" placeholder="Note" aria-label="Note"></div>';main.append(s)}
document.addEventListener('play',e=>document.querySelectorAll('audio').forEach(a=>{if(a!==e.target)a.pause()}),true);
document.getElementById('save').onclick=()=>{const v=id=>document.getElementById(id).value,rows=[['trial','A','B','C','best','note'],...trials.map(n=>[n,v(n+'A'),v(n+'B'),v(n+'C'),v(n+'best'),'"'+v(n+'note').replaceAll('"','""')+'"'])];const a=document.createElement('a');a.href=URL.createObjectURL(new Blob([rows.map(r=>r.join(',')).join('\\n')+'\\n']));a.download='answers.csv';a.click()};
</script>
"""


def sign_test(better, worse):
    n = better + worse
    return 1.0 if n == 0 else min(1.0, 2 * sum(comb(n, k) for k in range(min(better, worse) + 1)) / 2 ** n)


def score(out, answers):
    key = {t["trial"]: t for t in json.loads((out / "key.json").read_text())["trials"]}
    given = {}
    for row in csv.DictReader(open(answers, newline="")):
        if all(row[c].strip() in "01234" and row[c].strip() for c in LETTERS): given[int(row["trial"])] = ([int(row[c]) for c in LETTERS], row["best"].strip().upper())
    print(f"{len(given)} of {len(key)} trials answered" + ("" if len(given) == len(key) else ". INCOMPLETE: no result, only a look"))
    marks, best, first = {m: {} for m in METHODS}, dict.fromkeys((*METHODS, "none"), 0), {}
    for n, (v, b) in given.items():
        t = key[n]
        if t["kind"] == "normal":
            first[t["break"], t["ratio"]] = dict(zip(t["order"], v))
            for m, k in zip(t["order"], v): marks[m][n] = k
            best[t["order"][LETTERS.index(b)] if b and b in LETTERS else "none"] += 1
    for m in METHODS: print(f"  {m:4} mean {np.mean(list(marks[m].values())) if marks[m] else float('nan'):.2f}, disturbing or worse in {sum(k >= 3 for k in marks[m].values())}, best in {best[m]}")
    for a, b in (("v3", "v2"), ("v3", "cut"), ("v2", "cut")):
        d = [marks[a][n] - marks[b][n] for n in marks[a]]
        x, y = sum(k < 0 for k in d), sum(k > 0 for k in d)
        print(f"  {a} against {b}: better {x}, worse {y}, equal {len(d) - x - y}; sign test p = {sign_test(x, y):.4f}")
    again = [abs(first[key[n]["break"], key[n]["ratio"]][m] - k) for n, (v, _) in given.items() if key[n]["kind"] == "again" and (key[n]["break"], key[n]["ratio"]) in first for m, k in zip(key[n]["order"], v)]
    same = [max(v) - min(v) for n, (v, _) in given.items() if key[n]["kind"] == "all the same"]
    print(f"  the same trial heard twice: {sum(k <= 1 for k in again)} of {len(again)} marks within 1;  A = B = C: marked apart by more than 1 in {sum(k > 1 for k in same)} of {len(same)}")
    print("One listener's marks on these breaks. No gate of RULES.md is passed or failed by them.")
    return marks


def selftest(tool, work):
    import shutil
    out = work / "blind-selftest"
    shutil.rmtree(out, ignore_errors=True)
    make(tool, out, 7)
    key = json.loads((out / "key.json").read_text())["trials"]
    for t in key:                                                          # the files are what the key says: 24 bits read back
        data = [(out / f"{t['trial']:02d}-{c}.wav").read_bytes() for c in LETTERS]
        assert (len(set(data)) == 1) == (t["kind"] == "all the same"), t
    assert {tuple(t["order"]) for t in key if t["kind"] != "all the same"} >= {("v2", "v3", "cut"), ("cut", "v3", "v2")} or len({tuple(t["order"]) for t in key}) > 3
    assert not any(m in f.name for f in out.iterdir() for m in ("v2", "v3", "cut"))
    truth = {"v3": 1, "v2": 2, "cut": 4}
    with open(out / "a.csv", "w", newline="") as f:
        csv.writer(f).writerows([["trial", *LETTERS, "best", "note"]] + [[t["trial"], *(truth[m] for m in t["order"]), LETTERS[t["order"].index("v3")], ""] for t in key])
    marks = score(out, out / "a.csv")
    assert all(set(marks[m].values()) == {v} for m, v in truth.items())
    try: make(tool, Path(__file__).parent / "never", 1); raise SystemExit("MISSED: it wrote into the repository")
    except SystemExit as e: assert "Git repository" in str(e), e
    shutil.rmtree(out)
    print("selftest ok")


if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["make"] and len(a) >= 4: make(a[1], Path(a[2]), int(a[3]), *a[4:6])
    elif a[:1] == ["score"] and len(a) == 3: score(Path(a[1]), a[2])
    elif a[:1] == ["selftest"] and len(a) == 3: selftest(a[1], Path(a[2]))
    else: raise SystemExit(__doc__)
