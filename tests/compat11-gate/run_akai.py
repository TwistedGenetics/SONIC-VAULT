#!/usr/bin/env python3
"""The Classic Akai stage of a 1.0 recipe in the fallback builds (Review 09 section 3). Reuses run_gate.py's comparison of rows and files.
  run_akai.py make NEW_GATE WORK               the library, made by this branch with the candidate's own editor commands
  run_akai.py drive OLD_GATE WORK NAME NEW_GATE  every step by the old build, each on a fresh copy; then what the candidate hears in the result
After each step the current recipes are compared member by member, and every edit is rendered by the candidate: a step is a CHANGE OF THE STRETCH when
the "time" member of a current recipe is not what it was."""
import json
import shutil
import sqlite3
import subprocess
import sys
from pathlib import Path

from run_gate import compare, files, state

STEPS = ["open", "play", "save-as-is", "gain", "crop", "fade", "pitch", "controls", "off-undo", "versions", "variation", "slices", "slices-edited", "marker", "make-slices", "copy", "export", "collection",
         "backup", "undo", "trash", "rows"]


def current(db: Path) -> dict:
    con = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
    try:
        return {i: (n, json.loads(j)) for i, n, j in con.execute("SELECT v.id, v.name, r.json FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.trashed_at IS NULL")}
    finally:
        con.close()


def heard(gate: Path, db: Path, out: Path) -> dict:
    subprocess.run([gate, "render", db, out], check=True)
    return {int(i): (n, h, stored, true) for i, n, h, stored, true in (line.split("|") for line in out.read_text().splitlines())}


def main() -> int:
    mode, gate, work = sys.argv[1], Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve()
    samples, made = work / "samples", work / "made"
    if mode == "make":
        shutil.rmtree(work, ignore_errors=True)
        work.mkdir(parents=True)
        (work / "exported by the candidate").mkdir()
        subprocess.run([gate, "make", samples, made / "data", made / "cache"], check=True)
        (work / "samples.json").write_text(json.dumps(files(samples)))
        for i, h in heard(gate, made / "data" / "library.sqlite", work / "heard.txt").items(): print(i, *h)
        return 0
    new = Path(sys.argv[5]).resolve()
    before, was = state(made / "data" / "library.sqlite"), current(made / "data" / "library.sqlite")
    sound, changed = heard(new, made / "data" / "library.sqlite", work / "heard.txt"), 0
    for step in STEPS:
        run = work / f"run-{sys.argv[4]}-{step}"
        shutil.rmtree(run, ignore_errors=True)
        shutil.copytree(made, run)
        db = run / "data" / "library.sqlite"
        r = subprocess.run([gate, "drive", step, db, run / "data", run / "cache", run / "out"], capture_output=True, text=True)
        print(f"=== {step}: exit {r.returncode}")
        print("".join(f"    {line}\n" for line in (r.stdout + r.stderr).splitlines()), end="")
        for f in [f for f in compare(before, state(db)) if f.startswith("UNSAFE")]: print("    " + f)
        if files(samples) != json.loads((work / "samples.json").read_text()): print("    UNSAFE: a file of the library changed")
        now, after = current(db), heard(new, db, run / "heard.txt")
        for i, (name, j) in now.items():
            if i not in was: continue
            old = was[i][1]
            keys = [f"{k}.{m}" if isinstance(j.get(k), dict) else k for k in sorted(set(old) | set(j)) for m in (sorted(set(old.get(k) or {}) | set(j.get(k) or {})) if isinstance(j.get(k), dict) else [""])
                    if (old.get(k, {}).get(m) != j.get(k, {}).get(m) if isinstance(j.get(k), dict) else old.get(k) != j.get(k))]
            if old["time"] != j["time"]:
                changed += 1
                print(f"    CHANGE OF THE STRETCH: \"{name}\"")
            if keys: print(f"    \"{name}\" changed in: " + ", ".join(k + (f" ({(old[k.split('.')[0]].get(k.split('.')[1]) or {}).get('frames')} -> {j['envelope']['fade_out']['frames']} frames)" if k == "envelope.fade_out" else "") for k in keys))
            elif sound[i][1] != after[i][1]: print(f"    UNSAFE: \"{name}\" sounds different with the same recipe")
        for i, (name, h, stored, true) in after.items():
            if stored and abs(int(stored) - int(true)) > 1: print(f"    stored length of \"{name}\" is {stored} ms, it is {true} ms")
        wavs = {k: v[:12] for k, v in files(run / "out").items() if k.endswith(".wav")}
        if step == "export": print("    written:", ", ".join(f"{k} {v}" for k, v in wavs.items()) or "no audio")
    print(f"\n{sys.argv[4]}: {len(STEPS)} steps, {changed} edits whose stretch changed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
