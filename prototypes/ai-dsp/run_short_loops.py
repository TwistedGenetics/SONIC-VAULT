"""SV-BETA-007: runs tempo/0.4.0-proto (the app's method) and tempo/0.8.0-proto on dev12 (freely) or fresh12 (once).

fresh12 needs short_loops_freeze.json (the hashes of the method's sources and of the set, committed first) to match, and
refuses to run when its record exists. Classes, never merged:
  right          one tempo, within 1 % of the written one        octave   one tempo, twice or half the written one
  wrong          one tempo, anything else (any tempo for a non-loop)
  both           undetermined, offering a tempo and its half, one of them the written one
  wrong_both     the same, neither of them right (or for a non-loop)      undetermined   no tempo given (any refusal)
Usage: python3 -I run_short_loops.py freeze | dev12 OUT | fresh12 OUT"""
import hashlib, json, os, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import short_loops as L                                  # noqa: E402
from svproto import tempo as T, tempo_short as M         # noqa: E402

FREEZE = os.path.join(HERE, "short_loops_freeze.json")
SOURCES = ("svproto/tempo_short.py", "svproto/tempo.py", "svproto/spectral.py", "svproto/signals.py", "short_loops.py", "run_short_loops.py")
def sources(): return {f: hashlib.sha256(open(os.path.join(HERE, f), "rb").read()).hexdigest() for f in SOURCES}

def classify(r, kind, bpm):
    near = lambda v, w: abs(v - w) <= 0.01 * w
    if r.gate == "ok":
        if kind == "none": return "wrong"
        return "right" if near(r.bpm, bpm) else "octave" if near(r.bpm, 2 * bpm) or near(r.bpm, bpm / 2) else "wrong"
    if r.gate == "undetermined" and r.candidates:
        return "both" if kind != "none" and any(near(c, bpm) for c, _ in r.candidates) else "wrong_both"
    return "undetermined"

def main():
    what = sys.argv[1]
    if what == "freeze":
        json.dump({"sources": sources(), "fresh12": json.load(open(L.MANIFEST))["fresh12"]}, open(FREEZE, "w"), indent=1); return
    out = sys.argv[2]; rec = os.path.join(out, what + ".jsonl")
    if what == "fresh12":
        f = json.load(open(FREEZE))
        if os.path.exists(rec): sys.exit("fresh12 has been run: it runs once")
        if f["sources"] != sources(): sys.exit("the sources are not the frozen ones")
        if f["fresh12"] != L.fingerprint("fresh12"): sys.exit("the material is not the committed one")
    os.makedirs(out, exist_ok=True)
    tally, differ, t0 = {}, 0, time.time()
    with open(rec, "w") as fh:
        for sid, kind, group, bars, bpm, sr, x in L.stimuli(what):
            old, new = T.estimate_tempo(x, sr, version=T.V040), M.estimate_tempo(x, sr)
            row = {"id": sid, "kind": kind, "group": group, "bars": bars, "written": bpm, "seconds": round(len(x) / sr, 4)}
            for name, r in (("0.4.0", old), ("0.8.0", new)):
                c = classify(r, kind, bpm)
                row[name] = {"class": c, "gate": r.gate, "bpm": r.bpm, "candidates": [c0 for c0, _ in r.candidates]}
                key = f"{kind}{f' {bars} bar' if kind == 'loop' else ''}{' under 2 s' if len(x) / sr < 2 else ' 2 s or more'}"
                tally.setdefault(key, {}).setdefault(name, {}).setdefault(c, 0); tally[key][name][c] += 1
            if len(x) / sr >= 2 and (old.bpm, old.gate, old.candidates, old.score) != (new.bpm, new.gate, new.candidates, new.score): differ += 1
            if len(x) / sr < 2: row["evidence"] = {k: (round(float(v), 4) if isinstance(v, (int, float)) or hasattr(v, "dtype") else v) for k, v in M.evidence(x, sr).items()}
            fh.write(json.dumps(row) + "\n")
    s = {"set": what, "tally": tally, "files of 2 s or more whose result differs between the versions": differ, "seconds": round(time.time() - t0, 1), "sources": sources()}
    json.dump(s, open(os.path.join(out, what + "-summary.json"), "w"), indent=1)
    for k, v in tally.items(): print(f"{k:28s}", v)
    print("2 s or more, differing:", differ, f"{s['seconds']} s")
main()
