#!/usr/bin/env python3
"""Real breaks from a private folder (docs/research/editor/REAL-BREAKS-PROTOCOL.md). Reads the sounds where they are. Writes no sound outside that folder, and there only while it runs.
  real_breaks.py template FOLDER
  real_breaks.py check    FOLDER                                 the sounds, breaks.csv and the marks
  real_breaks.py subset   FOLDER                                 which breaks the second annotator marks
  real_breaks.py agree    FOLDER
  real_breaks.py freeze   FOLDER
  real_breaks.py run      TOOL FOLDER development|held-out OUT_BASE
  real_breaks.py selftest TOOL WORK_DIR                          with generated sounds"""
import csv
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
from datetime import datetime, timezone
from pathlib import Path

import numpy as np
from scipy.io import wavfile

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "slicefit2"))
import judge      # noqa: F401  (puts ../onset2 on the path)
from onset2 import match

COLUMNS = "id file source bars rate stretched lossy annotator date".split()
FLAM, UNSURE, UNSURE_SHARE, TOLERANCE, AGREE = 0.030, 0.010, 0.25, 0.010, 0.95


def private(path):
    path = Path(path).resolve()
    for p in (path, *path.parents):
        if (p / ".git").exists(): raise SystemExit(f"ERROR: {path} lies in a Git repository. Real breaks and what is made of them stay outside.")
    return path


def sha(path): return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def marks(path):
    """Seconds and uncertainty (half the region) of every label. Audacity label track, or one time a line."""
    out = []
    for n, line in enumerate(Path(path).read_text(encoding="utf-8-sig").splitlines(), 1):
        if not line.strip() or line.startswith("\\"): continue             # a backslash line holds frequencies, no label
        cell = line.replace(",", ".").split()
        try: a = float(cell[0])
        except ValueError: raise SystemExit(f"ERROR: {Path(path).name}, line {n}: no time")
        try: b = float(cell[1]) if len(cell) > 1 else a
        except ValueError: b = a                                          # the text of a label
        if b < a: raise SystemExit(f"ERROR: {Path(path).name}, line {n}: the region ends before it starts")
        out.append(((a + b) / 2, (b - a) / 2))
    return sorted(out)


def table(folder):
    with open(folder / "breaks.csv", newline="", encoding="utf-8-sig") as f: rows = list(csv.DictReader(f))
    if not rows or set(COLUMNS) - set(rows[0]): raise SystemExit("ERROR: breaks.csv needs the columns " + ", ".join(COLUMNS))
    return rows


def check(folder, need_marks=True):
    problems, good, seen, one = [], [], set(), 0
    for r in table(folder):
        i, bad = r["id"].strip(), []
        if not re.fullmatch(r"R\d\d", i) or i in seen: problems.append(f"{i or '?'}: an id is R01, R02 ..., each once"); continue
        seen.add(i)
        wav = folder / r["file"].strip()
        if wav.suffix.lower() != ".wav" or not wav.is_file() or wav.resolve().parent != folder: problems.append(f"{i}: no such WAV file in the folder"); continue
        for c in COLUMNS:
            if not r[c].strip(): bad.append(f"{c} is empty")
        for c in ("stretched", "lossy"):
            if r[c].strip().lower() != "no": bad.append(f"{c} must be 'no': leave this break out")
        rate, x = wavfile.read(wav)
        seconds = len(x) / rate
        if str(rate) != r["rate"].strip(): bad.append(f"the file has {rate} Hz")
        bars = float(r["bars"]) if re.fullmatch(r"\d+(\.\d+)?", r["bars"].strip()) else 0
        bpm = 240 * bars / seconds
        if not (1 <= bars <= 8 and bars == int(bars)): bad.append("1 to 8 whole bars are wanted")
        if not 95 <= bpm <= 190: bad.append(f"{bpm:.1f} BPM by its bars: are the bars right, and is the file cut to them?")
        one += bars == 1
        hits = []
        if (folder / f"{i}.txt").is_file():
            hits = marks(folder / f"{i}.txt")
            t = [h for h, _ in hits]
            if not t or t[0] < 0 or t[-1] >= seconds: bad.append("no marks, or one outside the sound")
            for a, b in zip(t, t[1:]):
                if b - a < FLAM: bad.append(f"marks at {a:.3f} and {b:.3f} s are closer than 30 ms: one hit")
            if t and sum(u > UNSURE for _, u in hits) > UNSURE_SHARE * len(t): bad.append("more than a quarter of the hits are uncertain by more than 10 ms: leave this break out")
        elif need_marks: bad.append(f"no {i}.txt")
        problems += [f"{i}: {b}" for b in bad]
        if not bad: good.append({"id": i, "wav": wav, "marks": folder / f"{i}.txt", "hits": hits, "rate": rate, "sha": sha(wav), "bpm": bpm, "unsure": sum(u > UNSURE for _, u in hits)})
    if one: print(f"{one} of the breaks have one bar: few hits each, so one onset more or less weighs a lot, and the loop's end is not judged (protocol, section 7)")
    if len({g["sha"] for g in good}) != len(good): problems.append("the same sound is there twice")
    return good, problems


def drawn(good, share, least, salt):
    """Not by hand: in the order of a hash of the sound."""
    order = sorted(good, key=lambda g: hashlib.sha256((salt + g["sha"]).encode()).hexdigest())
    return sorted(g["id"] for g in order[:max(least, -(-len(good) * share[0] // share[1]))])


def stop(problems):
    for p in problems: print("  " + p)
    if problems: raise SystemExit(f"ERROR: {len(problems)} to put right first")


def agree(folder):
    good, problems = check(folder)
    stop(problems)
    wanted, total, partners = drawn(good, (1, 4), 4, "second"), 0, 0
    for g in good:
        if g["id"] not in wanted: continue
        second = folder / f"{g['id']}.second.txt"
        if not second.is_file(): raise SystemExit(f"ERROR: {second.name} is missing")
        a, b = [h for h, _ in g["hits"]], [h for h, _ in marks(second)]
        pairs = match(a, b, TOLERANCE)
        total += len(a) + len(b); partners += 2 * len(pairs)
        alone = [f"{a[k]:.3f} (first only)" for k in range(len(a)) if k not in {p for p, _ in pairs}] + [f"{b[k]:.3f} (second only)" for k in range(len(b)) if k not in {q for _, q in pairs}]
        d = [1000 * (b[q] - a[p]) for p, q in pairs]
        print(f"{g['id']}: {len(a)} and {len(b)} hits, {len(pairs)} pairs, second later by {np.median(d) if d else float('nan'):+.1f} ms (median)" + (f"; to settle: {', '.join(alone)}" if alone else ""))
    share = partners / total
    print(f"Agreement {100 * share:.1f} % within 10 ms, wanted 95 %: {'enough' if share >= AGREE else 'NOT ENOUGH'}")
    return share >= AGREE


def state(good):
    return {g["id"]: {"sound": g["sha"], "marks": sha(g["marks"]), "hits": len(g["hits"]), "unsure": g["unsure"]} for g in good}


def freeze(folder):
    if (folder / "frozen.json").exists(): raise SystemExit("ERROR: frozen already")
    good, problems = check(folder)
    stop(problems)
    if not agree(folder): raise SystemExit("ERROR: settle the marks first")
    held = drawn(good, (1, 3), 4, "held-out")
    if len(held) == len(good): raise SystemExit("ERROR: too few breaks for a development part and a held-out part")
    data = {"breaks": state(good), "held_out": held}
    digest = hashlib.sha256(json.dumps(data, sort_keys=True).encode()).hexdigest()
    (folder / "frozen.json").write_text(json.dumps({**data, "digest": digest, "at": datetime.now(timezone.utc).isoformat(timespec="seconds")}, indent=1) + "\n")
    print(f"Frozen: {len(good)} breaks, {sum(len(g['hits']) for g in good)} hits, {len(held)} held out" + ("" if len(good) >= 12 else ". FEWER THAN 12: examples, not a result") + f"\nCommit this before the first run: {digest}")
    return digest


def run(tool, folder, part, base):
    if part not in ("development", "held-out"): raise SystemExit(__doc__)
    base = private(base)
    frozen = json.loads((folder / "frozen.json").read_text()) if (folder / "frozen.json").is_file() else None
    if not frozen: raise SystemExit("ERROR: freeze first")
    good, problems = check(folder)
    stop(problems)
    if state(good) != frozen["breaks"]: raise SystemExit("ERROR: a sound or its marks have changed since the freeze")
    if hashlib.sha256(json.dumps({"breaks": frozen["breaks"], "held_out": frozen["held_out"]}, sort_keys=True).encode()).hexdigest() != frozen["digest"]: raise SystemExit("ERROR: frozen.json has been changed")
    used = folder / "held-out-was-run.txt"
    if part == "held-out":
        if used.exists(): raise SystemExit("ERROR: the held-out part was run already: " + used.read_text().strip())
        used.write_text(datetime.now(timezone.utc).isoformat(timespec="seconds") + "\n")
    print(f"real breaks, {part} part, digest {frozen['digest']}", flush=True)
    work = Path(tempfile.mkdtemp(prefix="run-", dir=folder))              # inside the private folder; gone afterwards, whatever happens
    try:
        (work / "in").mkdir()
        chosen = [g for g in good if (g["id"] in frozen["held_out"]) == (part == "held-out")]
        for g in chosen:
            (work / "in" / f"{g['id']}.wav").symlink_to(g["wav"])
            (work / "in" / f"{g['id']}.txt").write_text("".join(f"{h!r}\n" for h, _ in g["hits"]))
        code = subprocess.run([sys.executable, str(HERE / "judge3.py"), tool, str(work / "work"), str(base), "real", str(work / "in")]).returncode
        print(f"hits uncertain by more than 10 ms: {sum(g['unsure'] for g in chosen)} of {sum(len(g['hits']) for g in chosen)}")
    finally: shutil.rmtree(work)
    if {g["id"]: sha(g["wav"]) for g in good} != {g["id"]: g["sha"] for g in good}: raise SystemExit("ERROR: a source has changed")
    return code


def selftest(tool, work):
    """The whole way with generated breaks in the place of real ones. Says nothing about real breaks."""
    folder = private(work) / "real-selftest"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    rows = []
    breaks = [b for name, bs in judge.load_natural(960000, 960100, "development") if name == "dense" for b in bs[:12]]
    for n, b in enumerate(breaks, 1):
        i, seconds = f"R{n:02d}", b["x"].shape[1] / b["rate"]
        wavfile.write(folder / f"a private name {n}.wav", b["rate"], (b["x"].T * 32767).astype(np.int16))
        t = [h / b["rate"] for h in b["hits"]]
        (folder / f"{i}.txt").write_text("".join(f"{h:.6f}\t{h + (0.024 if k == 3 else 0):.6f}\tK\n" for k, h in enumerate(t)))
        (folder / f"{i}.second.txt").write_text("".join(f"{h + 0.003:.6f}\n" for h in t))
        rows.append([i, f"a private name {n}.wav", "generated", 2, b["rate"], "no", "no", "script", "2026-12-31"])
    def table_of(rows):
        with open(folder / "breaks.csv", "w", newline="") as f: csv.writer(f).writerows([COLUMNS, *rows])
    def refuses(words, call):
        try: call()
        except SystemExit as e:
            assert words in str(e), e
            return
        raise SystemExit(f"MISSED: {words}")
    before = {p.name: sha(p) for p in folder.glob("*.wav")}
    table_of(rows)
    out = work / "real-selftest-out"
    for old in work.glob("real-selftest-out*"): old.unlink()
    refuses("freeze first", lambda: run(tool, folder, "development", out))
    for column, value in ((5, "yes"), (6, "unknown"), (4, 12345), (3, 7), (3, 0), (3, 1.5), (1, "missing.wav"), (0, "R02"), (2, "")):
        table_of([[*rows[0][:column], value, *rows[0][column + 1:]], *rows[1:]])
        assert check(folder)[1], (column, value)
    rate, x = wavfile.read(folder / rows[0][1])                            # one bar is accepted, with a hit that starts 4 ms into the file
    keep, marked = (folder / rows[0][1]).read_bytes(), (folder / "R01.txt").read_text()
    wavfile.write(folder / rows[0][1], rate, x[round(0.046 * rate):round(0.046 * rate) + round(240 / 150 * rate)])
    (folder / "R01.txt").write_text("0.004\n0.4\n0.8\n")
    table_of([[*rows[0][:3], 1, *rows[0][4:]], *rows[1:]])
    assert not check(folder)[1], check(folder)[1]
    (folder / rows[0][1]).write_bytes(keep); (folder / "R01.txt").write_text(marked)
    table_of(rows)
    refuses("Git repository", lambda: private(HERE))
    refuses("Git repository", lambda: run(tool, folder, "development", HERE / "x"))
    (second := folder / f"{drawn(check(folder)[0], (1, 4), 4, 'second')[0]}.second.txt").rename(folder / "kept")
    refuses("is missing", lambda: agree(folder))
    second.write_text("0.5\n")
    assert not agree(folder); refuses("settle", lambda: freeze(folder))
    (folder / "kept").replace(second)
    assert agree(folder)
    freeze(folder)
    refuses("frozen already", lambda: freeze(folder))
    text = (folder / "R05.txt").read_text()
    (folder / "R05.txt").write_text(text + "\n" + "1.0\n"); refuses("", lambda: run(tool, folder, "development", out)); (folder / "R05.txt").write_text(text)
    run(tool, folder, "held-out", out)
    refuses("run already", lambda: run(tool, folder, "held-out", out))
    said = out.with_suffix(".txt").read_text() + out.with_suffix(".tsv").read_text()
    assert "private" not in said and str(folder) not in said and "R0" in said
    assert {p.name: sha(p) for p in folder.glob("*.wav")} == before and not list(folder.glob("run-*"))
    shutil.rmtree(folder)
    for old in work.glob("real-selftest-out*"): old.unlink()
    print("selftest ok")


def main() -> int:
    a = sys.argv[1:]
    if a[:1] == ["selftest"] and len(a) == 3: selftest(a[1], Path(a[2]).resolve()); return 0
    if a[:1] == ["run"] and len(a) == 5: return run(a[1], private(a[2]), a[3], Path(a[4]))
    if len(a) != 2 or a[0] not in ("template", "check", "subset", "agree", "freeze"): raise SystemExit(__doc__)
    folder = private(a[1])
    if not folder.is_dir(): print("Real breaks: NOT RUN. There is no such folder."); return 2
    if a[0] == "template":
        if (folder / "breaks.csv").exists(): raise SystemExit("ERROR: breaks.csv is there already")
        (folder / "breaks.csv").write_text(",".join(COLUMNS) + "\n"); return 0
    if not (folder / "breaks.csv").is_file(): print("Real breaks: NOT RUN. There is no breaks.csv in that folder."); return 2
    if a[0] in ("check", "subset"):
        good, problems = check(folder, need_marks=a[0] == "check")
        stop(problems)
        print("To be marked by the second annotator: " + ", ".join(drawn(good, (1, 4), 4, "second")) if a[0] == "subset" else f"{len(good)} breaks in order, {sum(len(g['hits']) for g in good)} hits")
        return 0
    if a[0] == "agree": return 0 if agree(folder) else 1
    freeze(folder)
    return 0


if __name__ == "__main__": sys.exit(main())
