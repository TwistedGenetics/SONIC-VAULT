#!/usr/bin/env python3
"""Real breaks from a private folder (docs/research/editor/REAL-BREAKS-PROTOCOL.md). Reads the sounds where they are. Writes no sound outside that folder, and there only while it runs.
  real_breaks.py template FOLDER
  real_breaks.py check    FOLDER                                 the sounds, breaks.csv and the marks
  real_breaks.py subset   FOLDER                                 which breaks the second annotator marks
  real_breaks.py agree    FOLDER
  real_breaks.py freeze   FOLDER                                 refused before the second pair of ears; PROVISIONAL while marks from the waveform alone are left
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

COLUMNS = "id file source origin bars rate stretched lossy annotator by_ear date second_by settled_by_ear".split()
LATER = ("second_by", "settled_by_ear")                                # filled in for the breaks of the second annotator only
REASONS = ("stretched", "lossy", "status unknown", "uncertain marks", "not whole bars", "rights", "damaged", "duplicate")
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


def excluded(folder):
    """excluded.csv: id,reason. Every break that was offered and left out, before the freeze. Counted, never named."""
    path = folder / "excluded.csv"
    if not path.is_file(): return None
    with open(path, newline="", encoding="utf-8-sig") as f: rows = list(csv.DictReader(f))
    for r in rows:
        if r.get("reason", "").strip() not in REASONS: raise SystemExit("ERROR: excluded.csv: a reason is one of " + ", ".join(REASONS))
    if len({r["id"].strip() for r in rows}) != len(rows): raise SystemExit("ERROR: excluded.csv: an id is there twice")
    if {r["id"].strip() for r in rows} & {r["id"].strip() for r in table(folder)}: raise SystemExit("ERROR: a break is in breaks.csv and in excluded.csv")
    return {k: sum(r["reason"].strip() == k for r in rows) for k in REASONS}


def corpus(good, out):
    """What the numbers rest on; no names."""
    of = lambda key: ", ".join(f"{v}: {n}" for v, n in sorted(((v, sum(g[key] == v for g in good)) for v in {g[key] for g in good}), key=str))
    origins = sorted((sum(g["origin"] == o for g in good) for o in {g["origin"] for g in good}), reverse=True)
    hits, unsure = sum(len(g["hits"]) for g in good), sum(g["unsure"] for g in good)
    waveform = sum(not g["ear"] for g in good)
    lines = [f"Corpus: {len(good)} breaks" + ("" if len(good) >= 12 else " (FEWER THAN 12: examples, not a result)") + f", {hits} hits, {unsure} of them uncertain by more than 10 ms",
             "Offered and left out: " + (f"{sum(out.values())}" + (" (" + ", ".join(f"{k} {n}" for k, n in out.items() if n) + ")" if any(out.values()) else "")),
             f"From {len(origins)} different records or packs; breaks from each: {', '.join(map(str, origins))}",
             f"Rates: {of('rate')}. Bars: {of('bars')}",
             f"Marks by ear and waveform: {len(good) - waveform}; from the waveform alone: {waveform}" + (". PROVISIONAL: nothing definite may be said from them" if waveform else "")]
    print("\n".join(lines))
    return lines


def check(folder, need_marks=True):
    problems, good, seen, one = [], [], set(), 0
    for r in table(folder):
        i, bad = r["id"].strip(), []
        if not re.fullmatch(r"R\d\d", i) or i in seen: problems.append(f"{i or '?'}: an id is R01, R02 ..., each once"); continue
        seen.add(i)
        wav = folder / r["file"].strip()
        if wav.suffix.lower() != ".wav" or not wav.is_file() or wav.resolve().parent != folder: problems.append(f"{i}: no such WAV file in the folder"); continue
        for c in COLUMNS:
            if not r[c].strip() and c not in LATER: bad.append(f"{c} is empty")
        if r["by_ear"].strip().lower() not in ("yes", "no"): bad.append("by_ear must be 'yes' (listened to and looked at) or 'no' (from the waveform alone)")
        for c in ("stretched", "lossy"):
            if r[c].strip().lower() != "no": bad.append(f"{c} must be 'no', said by the owner and not assumed: else leave this break out (excluded.csv)")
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
            if t and sum(u > UNSURE for _, u in hits) > UNSURE_SHARE * len(t): bad.append("more than a quarter of the hits are uncertain by more than 10 ms: leave this break out (excluded.csv: uncertain marks)")
        elif need_marks: bad.append(f"no {i}.txt")
        problems += [f"{i}: {b}" for b in bad]
        if not bad: good.append({"id": i, "wav": wav, "marks": folder / f"{i}.txt", "hits": hits, "rate": rate, "sha": sha(wav), "bpm": bpm, "bars": int(bars), "origin": r["origin"].strip(), "ear": r["by_ear"].strip().lower() == "yes", "annotator": r["annotator"].strip(), "second_by": r["second_by"].strip(), "settled": r["settled_by_ear"].strip().lower() == "yes", "unsure": sum(u > UNSURE for _, u in hits)})
    if one: print(f"{one} of the breaks have one bar: few hits each, so one onset more or less weighs a lot, and the loop's seam is counted by itself (protocol, section 7)")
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
    return {g["id"]: {"sound": g["sha"], "marks": sha(g["marks"]), "hits": len(g["hits"]), "unsure": g["unsure"], "by_ear": g["ear"]} for g in good}


def freeze(folder):
    old = json.loads((folder / "frozen.json").read_text()) if (folder / "frozen.json").exists() else None
    if old and (not old["provisional"] or (folder / "held-out-was-run.txt").exists()): raise SystemExit("ERROR: frozen already")
    good, problems = check(folder)
    stop(problems)
    out = excluded(folder)
    if out is None: raise SystemExit("ERROR: excluded.csv is missing: write down what was offered and left out, or the head line alone if nothing was")
    subset = [g for g in good if g["id"] in drawn(good, (1, 4), 4, "second")]
    for g in subset:
        if not g["second_by"] or g["second_by"].casefold() == g["annotator"].casefold(): raise SystemExit(f"ERROR: {g['id']}: second_by must name another person, who listened and saw neither the first marks nor any output")
    if not agree(folder): raise SystemExit("ERROR: settle the marks first")
    for g in subset:
        if not g["settled"] or not g["ear"]: raise SystemExit(f"ERROR: {g['id']}: its marks must be settled by ear before the freeze (settled_by_ear and by_ear: yes)")
    held = drawn(good, (1, 3), 4, "held-out")
    if len(held) == len(good): raise SystemExit("ERROR: too few breaks for a development part and a held-out part")
    provisional = not all(g["ear"] for g in good)
    data = {"breaks": state(good), "held_out": held, "excluded": out, "provisional": provisional}
    if old:                                                            # marks from the waveform have been made by ear since; the sounds and the draw stay
        if {i: v["sound"] for i, v in old["breaks"].items()} != {i: v["sound"] for i, v in data["breaks"].items()} or old["held_out"] != held: raise SystemExit("ERROR: after a provisional freeze only marks may be improved, no sound changed")
        if any(v != data["breaks"][i] for i, v in old["breaks"].items() if v["by_ear"]): raise SystemExit("ERROR: marks made by ear have changed since the provisional freeze")
        n = 1
        while (folder / f"frozen-provisional-{n}.json").exists(): n += 1
        (folder / "frozen.json").rename(folder / f"frozen-provisional-{n}.json")
    digest = hashlib.sha256(json.dumps(data, sort_keys=True).encode()).hexdigest()
    (folder / "frozen.json").write_text(json.dumps({**data, "digest": digest, "at": datetime.now(timezone.utc).isoformat(timespec="seconds")}, indent=1) + "\n")
    corpus(good, out)
    print(f"Frozen{', PROVISIONAL: the held-out part stays closed until every mark is made by ear' if provisional else ''}: {len(held)} held out\nCommit this before the first run: {digest}")
    return digest


def by_rate(base):
    """judge3.py's table again, by the rate of the sounds."""
    with open(base.with_suffix(".tsv"), newline="") as f: rows = list(csv.DictReader(f, delimiter="\t"))
    for rate in sorted({int(r["rate"]) for r in rows}):
        for ratio in ("0.8", "0.9", "1.1", "1.25"):
            for v in "23":
                q = [r for r in rows if int(r["rate"]) == rate and r["ratio"] == ratio and r["version"] == v]
                hits = sum(int(r["hits"]) for r in q)
                yield f"  {rate} Hz, x{ratio}, /{v}: {len(q)} breaks, {hits} hits; heard {sum(float(r['R1']) * int(r['hits']) for r in q) / hits:.4f}, extra {sum(int(r['extra']) for r in q)}, new {sum(int(r['new']) for r in q)}, weakest attack {max(float(r['weakest_attack_dB']) for r in q):+.2f} dB"


def splices(chosen):
    """The loop's seam by itself, and the joins inside at a faster tempo (../slicefit77/FASTER-RULES.md)."""
    sys.path.insert(0, str(HERE.parent / "slicefit77"))
    import faster
    import slicefit3
    from baseline import load_real
    breaks, _ = load_real(chosen)
    yield "Steps against the local peak (10 ms on both sides). A bar is played round; the seam is counted by itself."
    for ratio in (0.8, 0.9, 0.95, 1.0, 1.1, 1.25):
        for name in (("/2", "plain splice", "cross-fade 5 ms", "handover 3/5") if ratio < 1 else ("/2 and /3",)):
            seam, own, inside, each = [], [], [], []
            for b in breaks:
                b["loop"] = True
                starts, rate, x = [0] + [h for h in b["hits"] if 1000 * h >= 25 * b["rate"]], b["rate"], b["x"]
                y = faster.METHODS[name](x, starts, ratio, rate, True) if ratio < 1 else slicefit3.render(x, starts, ratio, rate)
                w = round(rate / 100)
                L = max(faster.FLOOR, np.abs(np.concatenate([x[:, -w:], x[:, :w]], 1)).max())
                seam.append(np.abs(y[:, 0] - y[:, -1]).max() / L); own.append(np.abs(x[:, 0] - x[:, -1]).max() / L)
                if ratio < 1:
                    j = [v[2] for v in faster.joins(x, y, starts, ratio, rate, True)[0] if not v[0] and v[1] > faster.FLOOR]
                    inside += j; each.append(f"{b['name']} {sum(v <= 0.1 for v in j)}/{len(j)}")
            yield f"  x{ratio}, {name}: SEAM at most 0.1 in {sum(v <= 0.1 for v in seam)} of {len(seam)}, worst {max(seam):.2f} (the source's own: {sum(v <= 0.1 for v in own)}, worst {max(own):.2f})" + (f"; joins inside {100 * np.mean([v <= 0.1 for v in inside]):.1f} % of {len(inside)}, worst {max(inside):.2f}; by break: {', '.join(each)}" if inside else "")


def run(tool, folder, part, base):
    if part not in ("development", "held-out"): raise SystemExit(__doc__)
    base = private(base)
    frozen = json.loads((folder / "frozen.json").read_text()) if (folder / "frozen.json").is_file() else None
    if not frozen: raise SystemExit("ERROR: freeze first")
    good, problems = check(folder)
    stop(problems)
    if part == "held-out" and frozen["provisional"]: raise SystemExit("ERROR: the freeze is PROVISIONAL: marks from the waveform alone are left. The held-out part is run once, with marks made by ear")
    if state(good) != frozen["breaks"]: raise SystemExit("ERROR: a sound or its marks have changed since the freeze")
    if hashlib.sha256(json.dumps({k: frozen[k] for k in ("breaks", "held_out", "excluded", "provisional")}, sort_keys=True).encode()).hexdigest() != frozen["digest"]: raise SystemExit("ERROR: frozen.json has been changed")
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
        head = [f"Real breaks, {part} part, digest {frozen['digest']}" + (". PROVISIONAL" if frozen["provisional"] else "")] + corpus(chosen, frozen["excluded"])
        more = head + ["Breaks with uncertain hits: " + (", ".join(f"{g['id']} {g['unsure']} of {len(g['hits'])}" for g in chosen if g["unsure"]) or "none"), "By rate:", *by_rate(base), *splices(work / "in")]
        print("\n".join(more[len(head):]))
        with open(base.with_suffix(".txt"), "a") as f: f.write("\n" + "\n".join(more) + "\n")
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
        rows.append([i, f"a private name {n}.wav", "generated", "ABC"[n % 3], 2, b["rate"], "no", "no", "script", "yes", "2026-12-31", "somebody else", "yes"])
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
    for column, value in ((6, "yes"), (7, "unknown"), (5, 12345), (4, 7), (4, 0), (4, 1.5), (1, "missing.wav"), (0, "R02"), (2, ""), (3, ""), (9, "perhaps")):
        table_of([[*rows[0][:column], value, *rows[0][column + 1:]], *rows[1:]])
        assert check(folder)[1], (column, value)
    rate, x = wavfile.read(folder / rows[0][1])                            # one bar is accepted, with a hit that starts 4 ms into the file
    keep, marked = (folder / rows[0][1]).read_bytes(), (folder / "R01.txt").read_text()
    wavfile.write(folder / rows[0][1], rate, x[round(0.046 * rate):round(0.046 * rate) + round(240 / 150 * rate)])
    (folder / "R01.txt").write_text("0.004\n0.4\n0.8\n")
    table_of([[*rows[0][:4], 1, *rows[0][5:]], *rows[1:]])
    assert not check(folder)[1], check(folder)[1]
    (folder / rows[0][1]).write_bytes(keep); (folder / "R01.txt").write_text(marked)
    table_of(rows)
    refuses("Git repository", lambda: private(HERE))
    refuses("Git repository", lambda: run(tool, folder, "development", HERE / "x"))
    (second := folder / f"{drawn(check(folder)[0], (1, 4), 4, 'second')[0]}.second.txt").rename(folder / "kept")
    refuses("is missing", lambda: agree(folder))
    second.write_text("0.5\n")
    refuses("excluded.csv is missing", lambda: freeze(folder)); (folder / "excluded.csv").write_text("id,reason\n")
    assert not agree(folder); refuses("settle the marks", lambda: freeze(folder))
    (folder / "kept").replace(second)
    assert agree(folder)
    (folder / "excluded.csv").write_text("id,reason\nX1,because\n"); refuses("a reason is one of", lambda: freeze(folder))
    (folder / "excluded.csv").write_text("id,reason\nR01,lossy\n"); refuses("in breaks.csv and in excluded.csv", lambda: freeze(folder))
    (folder / "excluded.csv").write_text("id,reason\nX1,lossy\nX2,uncertain marks\nX3,lossy\n")
    k = int(drawn(check(folder)[0], (1, 4), 4, "second")[0][1:]) - 1       # one of the breaks of the second annotator
    for column, value, words in ((11, "", "another person"), (11, "Script", "another person"), (12, "", "settled by ear"), (9, "no", "settled by ear")):
        table_of([[*r[:column], value, *r[column + 1:]] if n == k else r for n, r in enumerate(rows)]); refuses(words, lambda: freeze(folder))
    other = next(n for n in range(12) if f"R{n + 1:02d}" not in drawn(check(folder)[0], (1, 4), 4, "second"))
    table_of([[*r[:9], "no", *r[10:]] if n == other else r for n, r in enumerate(rows)])      # one break marked from the waveform alone
    first = freeze(folder)
    assert json.loads((folder / "frozen.json").read_text())["provisional"]
    refuses("PROVISIONAL", lambda: run(tool, folder, "held-out", out)); assert not (folder / "held-out-was-run.txt").exists()
    table_of(rows)
    assert freeze(folder) != first and (folder / "frozen-provisional-1.json").exists()
    refuses("frozen already", lambda: freeze(folder))
    text = (folder / "R05.txt").read_text()
    (folder / "R05.txt").write_text(text + "\n" + "1.0\n"); refuses("", lambda: run(tool, folder, "development", out)); (folder / "R05.txt").write_text(text)
    run(tool, folder, "held-out", out)
    refuses("run already", lambda: run(tool, folder, "held-out", out))
    said = out.with_suffix(".txt").read_text() + out.with_suffix(".tsv").read_text()
    assert "private" not in said and "somebody" not in said and str(folder) not in said and "R0" in said
    assert "Offered and left out: 3 (lossy 2, uncertain marks 1)" in said and "different records or packs" in said and "By rate:" in said and "SEAM" in said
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
        (folder / "breaks.csv").write_text(",".join(COLUMNS) + "\n"); (folder / "excluded.csv").write_text("id,reason\n"); return 0
    if not (folder / "breaks.csv").is_file(): print("Real breaks: NOT RUN. There is no breaks.csv in that folder."); return 2
    if a[0] in ("check", "subset"):
        good, problems = check(folder, need_marks=a[0] == "check")
        stop(problems)
        if a[0] == "subset": print("To be marked by the second annotator: " + ", ".join(drawn(good, (1, 4), 4, "second")))
        else: corpus(good, excluded(folder) or dict.fromkeys(REASONS, 0))
        return 0
    if a[0] == "agree": return 0 if agree(folder) else 1
    freeze(folder)
    return 0


if __name__ == "__main__": sys.exit(main())
