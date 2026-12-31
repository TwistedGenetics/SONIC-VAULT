#!/usr/bin/env python3
"""Compatibility gate for recipe 1.1 (Review 08 section 4): what a fallback build does with a library that holds 1.1 edits.
  run_gate.py make  NEW_GATE WORK             the library, made by this branch
  run_gate.py drive OLD_GATE WORK NAME NEW_GATE  every step of gate.cpp, compiled against the old build, each on a fresh copy; NEW_GATE renders the result
  run_gate.py compare BEFORE_DB AFTER_DB      what changed between two databases
A step is UNSAFE when a stored recipe changed or went, when an edit whose current recipe is 1.1 has another one afterwards, when a 1.1 edit
went, when a marker lost or changed its slice, when a marker points to an edit that is not 1.0, when an edit that the step is not about sounds
different, or when a file of the library changed. Reads the databases with Python's own SQLite, read only."""
import hashlib
import json
import shutil
import sqlite3
import subprocess
import sys
from pathlib import Path

STEPS = ["open", "original", "versions", "copy", "export", "collection", "backup", "undo", "rows", "trash", "slices", "slices-edited", "marker", "make-slices", "slice-save", "break-trash"]
# edits that a step changes on purpose
MEANT = {"slices-edited": {"Funky chopped"}, "marker": {"Funky chopped S01", "Funky chopped S02"}, "slice-save": {"Funky chopped S02"}, "versions": {"Think 11 then 10"}}


def rows(db: Path, sql: str):
    con = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
    try:
        return con.execute(sql).fetchall()
    finally:
        con.close()


def state(db: Path) -> dict:
    return {"recipes": {h: (v, j) for h, v, j in rows(db, "SELECT hex(hash), schema_version, json FROM recipes")},
            "edits": {i: (n, h, v, t) for i, n, h, v, t in rows(db, "SELECT v.id, v.name, hex(r.hash), r.schema_version, v.trashed_at FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id")},
            "history": set(rows(db, "SELECT h.virtual_id, h.seq, hex(r.hash) FROM virtual_recipe_history h JOIN recipes r ON r.id = h.recipe_id")),
            "links": {(v, s) for v, s in rows(db, "SELECT virtual_id, slice_virtual_id FROM virtual_slices WHERE slice_virtual_id IS NOT NULL")},
            "bad links": rows(db, "SELECT count(*) FROM virtual_slices s JOIN virtual_samples v ON v.id = s.slice_virtual_id JOIN recipes r ON r.id = v.recipe_id WHERE r.schema_version <> '1.0.0'")[0][0],
            "sources": set(rows(db, "SELECT id, uuid, rel_path, hex(audio_hash) FROM sample_files")),
            "ok": rows(db, "PRAGMA integrity_check")[0][0] + ", " + str(len(rows(db, "PRAGMA foreign_key_check"))) + " broken references"}


def compare(a: dict, b: dict) -> list[str]:
    bad, notes = [], []
    for h, r in a["recipes"].items():
        if b["recipes"].get(h) != r: bad.append(f"UNSAFE: recipe {h[:8]} ({r[0]}) changed or went")
    for i, (name, h, v, t) in a["edits"].items():
        now = b["edits"].get(i)
        if now is None: (bad if v == "1.1.0" else notes).append(f"{'UNSAFE: ' if v == '1.1.0' else ''}edit \"{name}\" ({v}) went")
        elif now[1] != h: (bad if v == "1.1.0" else notes).append(f"{'UNSAFE: ' if v == '1.1.0' else ''}edit \"{name}\" had {v} {h[:8]}, now {now[2]} {now[1][:8]}")
        elif bool(now[3]) != bool(t): notes.append(f"edit \"{name}\" " + ("is in Recently deleted" if now[3] else "is back from Recently deleted"))
    if not a["history"] <= b["history"]: bad.append(f"UNSAFE: {len(a['history'] - b['history'])} saved versions went")
    if not a["links"] <= b["links"]: bad.append(f"UNSAFE: {len(a['links'] - b['links'])} slice links went")
    if b["bad links"]: bad.append(f"UNSAFE: {b['bad links']} markers point to an edit that is not 1.0")
    if a["sources"] != b["sources"]: bad.append("UNSAFE: the rows of the originals changed")
    new = [f"\"{e[0]}\" ({e[2]})" for i, e in b["edits"].items() if i not in a["edits"]]
    if new: notes.append("new edits: " + ", ".join(new))
    if b["ok"] != "ok, 0 broken references": bad.append("UNSAFE: " + b["ok"])
    return bad + notes


def files(folder: Path) -> dict:
    return {str(p.relative_to(folder)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(folder.rglob("*")) if p.is_file()}


def heard(gate: Path, db: Path, out: Path) -> dict:
    """What every edit sounds like: the audio hash by the new build, by edit."""
    subprocess.run([gate, "render", db, out], check=True)
    return {int(i): (n, h) for i, n, h, *_ in (line.split("|") for line in out.read_text().splitlines())}


def main() -> int:
    mode = sys.argv[1]
    if mode == "compare":
        print("\n".join(compare(state(Path(sys.argv[2])), state(Path(sys.argv[3])))) or "no difference")
        return 0
    gate, work = Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve()
    samples, made = work / "samples", work / "made"
    if mode == "make":
        shutil.rmtree(work, ignore_errors=True)
        work.mkdir(parents=True)
        subprocess.run([gate, "make", samples, made / "data", made / "cache"], check=True)
        (work / "samples.json").write_text(json.dumps(files(samples)))
        return 0
    before, unsafe = state(made / "data" / "library.sqlite"), 0
    new = Path(sys.argv[5]).resolve()
    shutil.copytree(made, work / "listen", dirs_exist_ok=True)
    sound = heard(new, work / "listen" / "data" / "library.sqlite", work / "heard.txt")
    for step in STEPS:
        run = work / f"run-{sys.argv[4]}-{step}"
        shutil.rmtree(run, ignore_errors=True)
        shutil.copytree(made, run)
        r = subprocess.run([gate, "drive", step, run / "data" / "library.sqlite", run / "data", run / "cache", run / "out"], capture_output=True, text=True)
        print(f"=== {step}: exit {r.returncode}")
        print("".join(f"    {line}\n" for line in (r.stdout + r.stderr).splitlines()), end="")
        found = compare(before, state(run / "data" / "library.sqlite"))
        if files(samples) != json.loads((work / "samples.json").read_text()): found.insert(0, "UNSAFE: a file of the library changed")
        after = heard(new, run / "data" / "library.sqlite", run / "heard.txt")
        found = [f"UNSAFE: \"{n}\" sounds different" for i, (n, h) in sound.items() if i in after and after[i][1] != h and n not in MEANT.get(step, set())] + found
        if r.returncode != 0: found.insert(0, "UNSAFE: the step did not end")
        unsafe += any(f.startswith("UNSAFE") for f in found)
        print("    rows:", "; ".join(found) or "no difference")
        if step == "export":
            print("    written:", ", ".join(f"{k} {v[:12]}" for k, v in files(run / "out").items() if k.endswith(".wav")) or "no audio")
    print(f"\n{sys.argv[4]}: {len(STEPS)} steps, {unsafe} unsafe")
    return 1 if unsafe else 0


if __name__ == "__main__":
    sys.exit(main())
