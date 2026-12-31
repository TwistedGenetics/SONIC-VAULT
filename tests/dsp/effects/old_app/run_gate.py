#!/usr/bin/env python3
"""What a fallback build does with edits that hold the filter or the transient shaper (Review 10, decision 7). See gate.cpp, gate.sh.
  run_gate.py make NEW_GATE WORK                 the library, by this tree
  run_gate.py drive GATE WORK NAME NEW_GATE      every step by that build, each on a fresh copy; NEW_GATE renders the result
Three things are compared after each step: the recipes (each member of each current recipe, and every stored one), the meaning (what each edit sounds like in
this tree when its recipe is as before) and the bytes of the originals. LOST: a filter or shaper that is not what it was in a current recipe, in its settings,
its place or whether it is on. Only the step "on" may change that, and there it must not (fallback builds refuse to switch on what they cannot render)."""
import hashlib, json, shutil, sqlite3, subprocess, sys
from pathlib import Path

STEPS = ["open", "play", "save-as-is", "gain", "crop", "pitch", "add-eq", "off-undo", "on", "versions", "variation", "make-slices", "copy", "export", "collection", "undo"]
files = lambda d: {str(p.relative_to(d)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(d.rglob("*")) if p.is_file()}
gated = lambda j: [e for e in j["effects"] if e["type"] in ("filter", "transient_shaper")]


def read(db):
    con = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
    try:
        return ({i: (n, json.loads(j), v) for i, n, j, v in con.execute("SELECT v.id, v.name, r.json, v.variation_of_id FROM virtual_samples v JOIN recipes r ON r.id = v.recipe_id WHERE v.trashed_at IS NULL")},
                {h: (s, j) for h, s, j in con.execute("SELECT hex(hash), schema_version, json FROM recipes")}, set(con.execute("SELECT virtual_id, seq, recipe_id FROM virtual_recipe_history")),
                set(con.execute("SELECT id, uuid, rel_path, hex(audio_hash) FROM sample_files")), con.execute("PRAGMA integrity_check").fetchone()[0])
    finally:
        con.close()


def heard(gate, db, out):
    subprocess.run([gate, "render", db, out], check=True); return {int(i): h for i, _, h, _ in (line.split("|") for line in out.read_text().splitlines())}


def main():
    mode, gate, work = sys.argv[1], Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve(); samples, made = work / "samples", work / "made"
    if mode == "make":
        shutil.rmtree(work, ignore_errors=True); work.mkdir(parents=True); subprocess.run([gate, "make", samples, made / "data", made / "cache"], check=True)
        (work / "samples.json").write_text(json.dumps(files(samples))); return 0
    new = Path(sys.argv[5]).resolve(); was, stored, history, rows, _ = read(made / "data/library.sqlite"); sound = heard(new, made / "data/library.sqlite", work / "heard.txt"); bad = 0
    for step in STEPS:
        run = work / f"run-{sys.argv[4]}"; shutil.rmtree(run, ignore_errors=True); shutil.copytree(made, run); db = run / "data/library.sqlite"
        r = subprocess.run([gate, "drive", step, db, run / "data", run / "cache", run / "out"], capture_output=True, text=True)
        print(f"=== {step}: exit {r.returncode}"); print("".join(f"    {line}\n" for line in (r.stdout + r.stderr).splitlines()), end="")
        now, kept, versions, origin, check = read(db); after = heard(new, db, run / "heard.txt"); wrong = [] if r.returncode == 0 else ["the step did not end"]
        wrong += [] if files(samples) == json.loads((work / "samples.json").read_text()) and origin == rows else ["LOST: an original changed"]
        wrong += [f"LOST: stored recipe {h[:8]} changed or went" for h, v in stored.items() if kept.get(h) != v] + ([] if history <= versions else ["LOST: a saved version went"]) + ([] if check == "ok" else [check])
        wrong += [f"another recipe version: {s}" for s, _ in kept.values() if s != "1.0.0"]; changed = []
        for i, (name, j, _) in was.items():
            if i not in now: wrong.append(f"LOST: \"{name}\" went"); continue
            n = now[i][1]; diff = [k for k in sorted(set(j) | set(n)) if j.get(k) != n.get(k)]
            if gated(j) != gated(n): wrong.append(f"LOST: \"{name}\" has other stages: {gated(j)} -> {gated(n)}")
            if diff: changed.append(f"\"{name}\" ({', '.join(diff)})")
            elif sound[i] != after[i]: wrong.append(f"LOST: \"{name}\" sounds different with the same recipe")
        fresh = [(name, j) for i, (name, j, _) in now.items() if i not in was]
        if changed: print("    changed on purpose:", "; ".join(changed))
        if fresh: print("    new:", "; ".join(f"\"{name}\": " + (", ".join(e["type"] + (" off" if e["bypass"] else "") for e in gated(j)) or "no filter or shaper") for name, j in fresh))
        if step == "export":
            mine = files(work / "exported by this tree"); theirs = {k: v for k, v in files(run / "out").items() if k.endswith(".wav")}
            print("    written:", ", ".join(f"{k} {'as this tree' if v in mine.values() else 'DIFFERENT AUDIO'}" for k, v in theirs.items()) or "no audio"); wrong += [f"{k}: other audio than this tree's" for k, v in theirs.items() if v not in mine.values()]
        for w in wrong: print("    " + w)
        bad += bool(wrong)
    print(f"\n{sys.argv[4]}: {len(STEPS)} steps, {bad} with a fault"); return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
