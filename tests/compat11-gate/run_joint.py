#!/usr/bin/env python3
"""A library written by the joint candidate, used by an older build (Review 13, D-74 A). Reuses run_gate.py's comparison of rows and files.
  run_joint.py make NEW_GATE WORK                 the library
  run_joint.py drive OLD_GATE WORK NAME NEW_GATE  every step of joint.cpp by the older build, each on a fresh copy; then the candidate opens and exports the result
UNSAFE: anything run_gate.py calls so; a recipe that is not 1.0.0; a tag, rating, note, user value, rejected label, divider or item that went or changed; a file
of the candidate's render store (disposable or kept) that changed or went; an edit that sounds different without being saved; after the older build's exports, a
render of the candidate that is not found again under its own key, or an exported file with other sound."""
import json
import shutil
import subprocess
import sys
from pathlib import Path

from run_gate import compare, files, heard, rows, state

STEPS = ["open", "versions", "export", "save", "slices", "tags", "groups", "scan", "scan-full"]
BY_HAND = {
    "tags": "SELECT s.sample_id, t.name, s.source FROM sample_tags s JOIN tags t ON t.id = s.tag_id",
    "ratings": "SELECT sample_id, rating FROM sample_user WHERE rating IS NOT NULL",       # one question each: the step "tags" rates a sample that has a note
    "favourites": "SELECT sample_id FROM sample_user WHERE favourite = 1",
    "notes": "SELECT sample_id, notes FROM sample_user WHERE notes IS NOT NULL",
    "values set by hand": "SELECT sample_id, attr_key, value_num, value_text, source, locked FROM sample_attributes WHERE source LIKE 'user%' OR locked = 1",
    "labels set or rejected by hand": "SELECT sample_id, taxon_id, state, source, is_primary, locked FROM sample_labels WHERE source LIKE 'user%' OR locked = 1 OR state = 'rejected'",
    "dividers and folders": "SELECT id, uuid, kind, parent_id, name FROM collection_nodes",
    "items in folders": "SELECT node_id, sample_id, virtual_id FROM collection_items",
    "slice markers": "SELECT virtual_id, start_frame, slice_virtual_id FROM virtual_slices",
}


def by_hand(db: Path) -> dict:
    return {k: set(rows(db, q)) for k, q in BY_HAND.items()}


def drive(gate: Path, step: str, run: Path, out: str) -> subprocess.CompletedProcess:
    return subprocess.run([gate, "drive", step, run / "data" / "library.sqlite", run / "data", run / "cache", run / out], capture_output=True, text=True)


def show(r: subprocess.CompletedProcess) -> None:
    print("".join(f"    {line}\n" for line in (r.stdout + r.stderr).splitlines()), end="")


def wavs(folder: Path) -> dict:
    return {k: v for k, v in files(folder).items() if k.endswith(".wav")}


def chunks(wav: Path) -> dict:
    b, at, out = wav.read_bytes(), 12, {}
    while at + 8 <= len(b):
        n = int.from_bytes(b[at + 4:at + 8], "little")
        out[b[at:at + 4].decode("latin-1")] = b[at + 8:at + 8 + n]
        at += 8 + n + n % 2
    return out


def main() -> int:
    mode, gate, work = sys.argv[1], Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve()
    samples, made = work / "samples", work / "made"
    if mode == "make":
        shutil.rmtree(work, ignore_errors=True)
        work.mkdir(parents=True)
        (work / "exported by the candidate").mkdir()
        r = subprocess.run([gate, "make", samples, made / "data", made / "cache"], capture_output=True, text=True)
        show(r)
        (work / "samples.json").write_text(json.dumps(files(samples)))
        bad = rows(made / "data" / "library.sqlite", "SELECT count(*) FROM recipes WHERE schema_version <> '1.0.0'")[0][0]
        print(f"by hand: " + ", ".join(f"{len(v)} {k}" for k, v in by_hand(made / "data" / "library.sqlite").items()))
        return r.returncode or bad
    new, name = Path(sys.argv[5]).resolve(), sys.argv[4]
    db0 = made / "data" / "library.sqlite"
    before, hand, unsafe = state(db0), by_hand(db0), 0
    shutil.copytree(made, work / "listen", dirs_exist_ok=True)
    sound = heard(new, work / "listen" / "data" / "library.sqlite", work / "heard.txt")
    exported = wavs(work / "exported by the candidate")
    stores = {k: files(made / k) for k in ("cache/Renders", "data/Rendered")}
    assert all(stores.values()), stores
    for step in STEPS:
        run = work / f"run-{name}-{step}"
        shutil.rmtree(run, ignore_errors=True)
        shutil.copytree(made, run)
        db = run / "data" / "library.sqlite"
        r = drive(gate, step, run, "out")
        print(f"=== {step}: exit {r.returncode}")
        show(r)
        found = compare(before, state(db))
        if r.returncode: found.insert(0, "UNSAFE: the step did not end")
        if files(samples) != json.loads((work / "samples.json").read_text()): found.insert(0, "UNSAFE: a file of the library changed")
        other = rows(db, "SELECT count(*) FROM recipes WHERE schema_version <> '1.0.0'")[0][0]
        if other: found.insert(0, f"UNSAFE: {other} recipes that are not 1.0.0")
        now = by_hand(db)
        for k in hand:
            if hand[k] - now[k]: found.insert(0, f"UNSAFE: {k}: went or changed: {sorted(hand[k] - now[k], key=str)[:3]}")
            if now[k] - hand[k]: found.append(f"{k}: new {sorted(now[k] - hand[k], key=str)}")
        for k, was in stores.items():
            is_ = files(run / k)
            if any(is_.get(f) != h for f, h in was.items()): found.insert(0, f"UNSAFE: a file in {k} changed or went")
            if len(is_) > len(was): found.append(f"{len(is_) - len(was)} more in {k}")
        after = heard(new, db, run / "heard.txt")
        if step != "save": found = [f'UNSAFE: "{n}" sounds different' for i, (n, h) in sound.items() if after.get(i, (n, None))[1] != h] + found
        if step == "export":
            its = wavs(run / "out")
            said = {line[4:].strip().removeprefix("export ").split("  ")[0] for line in ("    " + x for x in r.stdout.splitlines()) if "REFUSED" in line}
            silent = [f for f in exported if f not in its and f.split("/")[0] not in said]
            diff, other = [], []
            for f in (f for f in its if its[f] != exported.get(f)):
                a, c = chunks(run / "out" / f), chunks(work / "exported by the candidate" / f)
                (other if a["data"] == c["data"] and a["fmt "] == c["fmt "] else diff).append(f)
                if f in other: print(f"    {f}: the same sound; other chunks: " + ", ".join(f"{k}: {a[k].hex() if k in a else 'none'}, the candidate's {c[k].hex() if k in c else 'none'}" for k in sorted(set(a) | set(c)) if a.get(k) != c.get(k)))
            found.append(f"exported files: {len(its)}, equal to the candidate's: {len(its) - len(diff) - len(other)}; the same sound with another chunk: {len(other)}; refused with the reason: {len(said)}")
            if diff: found.insert(0, f"UNSAFE: other bytes than the candidate exported (Linux): {diff}")
            if silent: found.insert(0, f"UNSAFE: neither written nor refused: {silent}")
            if len(its) + len(said) != len(exported): found.insert(0, "UNSAFE: files and refusals do not add up")
        # Back to the candidate: it opens the library, finds its own renders under its own keys, and exports the same sound as before.
        b = drive(new, "export", run, "back")
        renders = sum(int(line.rsplit(" ", 1)[1]) for line in b.stdout.splitlines() if "renders " in line)
        back = wavs(run / "back")
        same = sum(back.get(f) == h for f, h in exported.items())
        found.append(f"back in the candidate: {len(back)} files, {same} of {len(exported)} as before, {renders} renders made")
        if b.returncode or "REFUSED" in b.stdout or (step != "save" and (same != len(exported) or renders)): found.insert(0, "UNSAFE: the candidate afterwards"); show(b)
        unsafe += any(f.startswith("UNSAFE") for f in found)
        for f in found: print("    " + f)
        shutil.rmtree(run)
    print(f"\n{name}: {len(STEPS)} steps, {unsafe} unsafe")
    return 1 if unsafe else 0


if __name__ == "__main__":
    sys.exit(main())
