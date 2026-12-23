#!/usr/bin/env python3
"""D-57 section 9: does an existing library survive the corrective build? Runs the owner's build and the new one, as they start for a user
(no test switch), on a library that d57_library.cpp made with the owner's build. Reads the database with Python's own SQLite.

  run.py old | new | kill | back | note     (in this order; WORK holds everything; OLD, NEW: d57_library; OLDAPP, NEWAPP: SonicVault)"""
import hashlib, json, os, re, shutil, signal, sqlite3, struct, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
E = os.environ
WORK = Path(E["WORK"]); ROOT, HOME = WORK / "libraries", WORK / "home"
DATA, CACHE = HOME / ".local/share/SONIC-VAULT", HOME / ".cache/SONIC-VAULT"
DB = DATA / "library.sqlite"
ENV = {**{k: v for k, v in E.items() if not k.startswith("XDG_")}, "HOME": str(HOME), "DISPLAY": ":97"}
VERSIONS = {"old": ("filename/1.4", "folder/1.3"), "new": ("filename/1.5", "folder/1.4")}
fails = []

def say(*a): print(time.strftime("%H:%M:%S"), *a, flush=True)
def check(ok, what):
    say("PASS" if ok else "FAIL", what)
    if not ok: fails.append(what)
def con(p=DB): return sqlite3.connect(f"file:{p}?mode=ro", uri=True, timeout=30)
def sh(*c, out=None, ok=(0,)):
    r = subprocess.run([str(x) for x in c], env=ENV, capture_output=True, text=True, timeout=900)
    if out: Path(out).write_text(r.stdout)
    say(Path(str(c[0])).name, " ".join(str(x) for x in c[1:2]), "exit", r.returncode, (r.stderr.strip() or "")[-300:])
    if r.returncode not in ok: raise SystemExit(f"{c}: exit {r.returncode}\n{r.stdout[-800:]}{r.stderr[-800:]}")
    return r
def hashes(): return {str(p.relative_to(ROOT)): hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(ROOT.rglob("*")) if p.is_file()}
def snapshot(to):
    to = Path(to); shutil.rmtree(to, ignore_errors=True); shutil.copytree(HOME, to)
def restore(frm): shutil.rmtree(HOME, ignore_errors=True); shutil.copytree(frm, HOME)
def outdated(which):
    f, d = VERSIONS[which]
    return con().execute("SELECT count(*) FROM sample_files s JOIN libraries l ON l.id=s.library_id WHERE l.enabled=1 AND s.status NOT IN ('missing','trashed')"
        " AND NOT (EXISTS(SELECT 1 FROM analysis_stages a WHERE a.sample_id=s.id AND a.stage='filename' AND a.version=?) AND EXISTS(SELECT 1 FROM analysis_stages a WHERE a.sample_id=s.id AND a.stage='folder' AND a.version=?))", (f, d)).fetchone()[0]
def start(app): return subprocess.Popen([app], env=ENV, stdout=open(WORK / "app.out", "a"), stderr=subprocess.STDOUT)
class Stopped(Exception): pass
def settle(p, which, limit=120):
    """Waits until the names are up to date, no scan is running and the database has not been written for five seconds."""
    t0, last, since = time.time(), None, time.time(); time.sleep(4)
    while time.time() - t0 < limit:
        if p.poll() is not None: raise Stopped(f"the app stopped by itself: {p.returncode}")
        now = [(x.stat().st_size, x.stat().st_mtime_ns) for x in (DB, Path(str(DB) + "-wal")) if x.exists()]
        if now != last: last, since = now, time.time()
        if time.time() - since > 5 and outdated(which) == 0 and not con().execute("SELECT count(*) FROM scan_jobs WHERE state IN ('queued','running')").fetchone()[0]: return round(time.time() - t0, 1)
        time.sleep(0.3)
    log = [l for l in (DATA / "sonic-vault.log").read_text().splitlines() if "[error]" in l][-1:]
    raise Stopped(f"after {limit} s the names of {outdated(which)} files are still to be read; {log}")
def quit_app(p):
    p.send_signal(signal.SIGINT)
    try: rc = p.wait(60)
    except subprocess.TimeoutExpired: p.kill(); rc = "killed after 60 s"
    say("quit: exit", rc); return rc
def session(app, which):
    """A normal start. In the run of 01:23 an update that never ended was only a printed line; it is a FAIL, and ends the phase."""
    p = start(app)
    try: s = settle(p, which)
    except Stopped as e: check(False, f"the start-up update ended: {e}"); p.kill(); p.wait(); raise
    say(f"started, settled after {s} s"); return quit_app(p)

SHADOW = ("_data", "_idx", "_content", "_docsize", "_config")
def tables(c):
    n = [r[0] for r in c.execute("SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY 1")]
    v = [r[0] for r in c.execute("SELECT name FROM sqlite_master WHERE sql LIKE 'CREATE VIRTUAL%'")]
    return [t for t in n if not any(t == x + s for x in v for s in SHADOW)]
def rows(c, t):
    """{key: {column: value}}: the primary key, or the row id."""
    info = c.execute(f'PRAGMA table_info("{t}")').fetchall(); cols = [i[1] for i in info]; pk = [i[1] for i in sorted(info, key=lambda i: i[5]) if i[5]]
    q = f'SELECT * FROM "{t}"' if pk else f'SELECT rowid, * FROM "{t}"'
    out = {}
    for r in c.execute(q):
        d = dict(zip(cols if pk else ["rowid"] + cols, r)); out[tuple(d[k] for k in pk) if pk else d["rowid"]] = d
    return out
def diff(a, b):
    """Every row of every table that is not the same: {table: {"changed": {key: {column: [before, after]}}, "gone": {...}, "new": {...}}}."""
    ca, cb, out = con(a), con(b), {}
    for t in sorted(set(tables(ca)) | set(tables(cb))):
        x, y = rows(ca, t), rows(cb, t); d = dict(changed={}, gone={}, new={})
        for k in x.keys() | y.keys():
            if k not in y: d["gone"][k] = x[k]
            elif k not in x: d["new"][k] = y[k]
            elif x[k] != y[k]: d["changed"][k] = {c: [x[k][c], y[k][c]] for c in x[k] if x[k][c] != y[k][c]}
        if any(d.values()): out[t] = d
    return out
def summary(d): return {t: {k: len(v) for k, v in x.items() if v} for t, x in d.items()}

# Expectation changed on 23 December 2026, after the first run (its output is kept): 'pitch_class' is left out here and checked by notes() below. A
# person never sets it; the app derives it from the root note, and gives the row the root note's source ('user_override'). The first run
# therefore counted two re-derived rows as changes to the person's own values. Their value was the same.
# What a person set. Everything here must be identical, row for row and column for column.
USER = {
 "sample_user": "SELECT * FROM sample_user ORDER BY 1", "sample_tags": "SELECT * FROM sample_tags ORDER BY 1,2", "tags": "SELECT * FROM tags ORDER BY 1",
 "sample_attributes (yours, cleared or locked)": "SELECT * FROM sample_attributes WHERE (source LIKE 'user_%' OR locked=1) AND attr_key<>'pitch_class' ORDER BY 1,2",
 "sample_labels (yours, rejected or locked)": "SELECT * FROM sample_labels WHERE source LIKE 'user_%' OR state='rejected' OR locked=1 ORDER BY 1,2",
 "assertions (yours)": "SELECT * FROM assertions WHERE source LIKE 'user_%' ORDER BY 1", "label_feedback": "SELECT * FROM label_feedback ORDER BY 1",
 "sample_files.content_type_user": "SELECT id, content_type_user FROM sample_files ORDER BY 1", "libraries (name, purpose, on or off, colour)": "SELECT id, uuid, name, purpose, enabled, colour FROM libraries ORDER BY 1",
 **{t: f"SELECT * FROM {t} ORDER BY 1,2" for t in ("warning_acknowledgements", "near_duplicate_decisions", "collection_nodes", "collection_items", "collection_pending_items", "saved_queries", "icons",
  "pack_projects", "virtual_samples", "virtual_slices", "virtual_recipe_history", "recipes", "virtual_labels", "virtual_tags", "command_journal", "export_jobs", "export_items")}}
FROZEN = {"808_Bass_0006_F.wav": (None, 5), "808_Bass_0010_F.wav": (33, 5), "808_Bass_0014_F.wav": (31, 5), "Riser FX 03.wav": (None, None)}   # root note set by the person now; the right derived note
PC = "SELECT s.filename, a.sample_id, a.value_num, a.source FROM sample_attributes a JOIN sample_files s ON s.id=a.sample_id WHERE a.attr_key='pitch_class'"
def frozen(p): return {r[0]: r[2] for r in con(p).execute(PC) if r[3].startswith("user_")}
def notes_right(p, when):
    """Expectation changed on 23 December 2026 with the correction of SV-ENG-010: before it, the derived note took the person's root note as its source.
    Now it comes only from what the app itself found, worked out here again from the live assertions, and carries that source."""
    c = con(p); left = frozen(p); check(not left, f"{when}: no derived note carries the person's source {left or ''}")
    best = {}
    for i, v, src, conf in c.execute("SELECT sample_id, CASE subject WHEN 'root_note' THEN CAST(round(value_num) AS INTEGER) % 12 ELSE value_num END, source, confidence FROM assertions WHERE subject IN ('pitch_class','root_note')"
                                     " AND value_num IS NOT NULL AND superseded_at IS NULL AND producer<>'user' AND source NOT LIKE 'user_%'"):
        k = (conf, {"embedded": 4, "filename": 3, "dsp": 2, "folder": 1}.get(src, 0))
        if i not in best or k > best[i][0]: best[i] = (k, {v})
        elif k == best[i][0]: best[i][1].add(v)
    on = {r[0] for r in c.execute("SELECT s.id FROM sample_files s JOIN libraries l ON l.id=s.library_id WHERE l.enabled=1")}
    have = {i: v for _, i, v, _ in c.execute(PC)}; bad = [i for i in on if (i in have) != (i in best) or (i in have and have[i] not in best[i][1])]
    check(not bad, f"{when}: all {len(have)} derived notes are what the app's own evidence gives" + (f"; wrong: {bad[:5]}" if bad else ""))
    names = {n: v for n, _, v, _ in c.execute(PC)}; roots = dict(c.execute("SELECT s.filename, a.value_num FROM sample_attributes a JOIN sample_files s ON s.id=a.sample_id WHERE a.attr_key='root_note' AND a.source LIKE 'user_%' AND a.value_num IS NOT NULL"))
    for n, (root, note) in FROZEN.items(): check(roots.get(n) == root and names.get(n) == note, f"{when}: {n}, frozen by the owner's build: root note set by the person {roots.get(n)} (expected {root}), derived note {names.get(n)} (expected {note})")
VOICE = "vocal voc vox voxes voice choir acapella acappella accapella capella cappella shout chant spoken speech dialogue singer singing sung whisper mc ragga".split()
def vocal_fx(p):
    return {r[0]: r[1:] for r in con(p).execute("SELECT b.name||'/'||s.rel_path, l.source, l.state, l.locked FROM sample_labels l JOIN taxonomy t ON t.id=l.taxon_id JOIN sample_files s ON s.id=l.sample_id JOIN libraries b ON b.id=s.library_id WHERE t.slug='vocals.fx'")}
def listed(f):
    out = {}
    for l in Path(f).read_text().splitlines():
        n, k, v = l.split("\t"); out.setdefault(n, [])
        if k == "ROW": out[n].append(v)
        elif k != "COUNT": out[n].append(f"{k} {v}")
    return out
def check_lists(a, b):
    """Expectation changed on 23 December 2026: the owner asked for FX without a voice word to leave Vocal effect (SV-BETA-009), so that one smart
    folder must lose exactly those files and no other. Every other list must be the same, as docs/beta/0.2.0-test-1/fixes/SV-BETA-013.md says."""
    x, y = vocal_fx(a), vocal_fx(b); lost = set(x) - set(y); o, m, n = (listed(WORK / f) for f in ("lists-old.txt", "lists-new-code-old-names.txt", "lists-new.txt"))
    check(all(x[k] == ("filename", "active", 0) or x[k] == ("folder", "active", 0) for k in lost) and set(y) <= set(x) and all(y[k] == v for k, v in x.items() if v[0].startswith("user_")), f"{len(lost)} files left Vocal effect; none was set, rejected or locked by the person, and none joined")
    check(not [k for k in lost if any(re.search(rf"(?<![a-z]){w}s?(?![a-z])", k.lower()) for w in VOICE)], "none of them has a voice word in its name or folders")
    # A frozen note hid this file from searches for F: its root note was reset, its name says F. With the note right again it is listed (SV-ENG-010).
    freed = "My samples/ACID LAB/Bass/Bulk/808_Bass_0006_F.wav"
    k = "folder: Vocal effects"; check([i for i in o[k] if i not in lost] == n[k], f"the smart folder Vocal effects lost exactly those: {len(o[k])} to {len(n[k])}, the rest in the same order")
    for k in o:
        if k == "folder: Vocal effects": continue
        if k == "search: Saved: vocal fx":
            # Expectation changed on 23 December 2026: with SV-ENG-009 corrected the text means "under Vocals" again, as in the owner's build, so the list
            # loses exactly the files that left Vocal effect (which is under Vocals), and the new code alone changes nothing on the old names.
            check(m[k] == o[k], f"{k}: the new code lists the same on the old names ({len(m[k])})"); check([i for i in o[k] if i not in lost] == n[k], f"{k}: lost exactly the {len(lost)} files that left Vocal effect: {len(o[k])} to {len(n[k])}, the rest in the same order"); continue
        if k in ("folder: Reese or F", "search: Saved: bass F"):
            check(freed not in o[k] and freed in n[k] and [i for i in n[k] if i != freed] == o[k], f"{k}: {len(o[k])} to {len(n[k])}: the file with the freed note joined, the rest the same in the same order"); continue
        t = "" if o[k] == n[k] else f"; new search code on the old names +{len(set(m[k]) - set(o[k]))} -{len(set(o[k]) - set(m[k]))}; then the new names +{len(set(n[k]) - set(m[k]))} -{len(set(m[k]) - set(n[k]))}"
        check(o[k] == n[k], f"{k}: {len(o[k])} before, {len(n[k])} now, same files in the same order{t}")
def user(p): c = con(p); return {k: c.execute(q).fetchall() for k, q in USER.items()}
def check_user(a, b, when):
    x, y = user(a), user(b)
    for k in x: check(x[k] == y[k], f"{when}: {k}: {len(x[k])} rows identical" + ("" if x[k] == y[k] else f"; {len(set(map(repr, x[k])) ^ set(map(repr, y[k])))} differ"))

def meaning(p):
    """The database without what may differ between two runs of the same work: times, row ids of derived rows, the scan history."""
    c = con(p); c.row_factory = sqlite3.Row; out = {}
    for t in tables(c):
        if t in ("scan_jobs", "scan_errors", "schema_migrations", "app_meta"): continue
        s = []
        for r in c.execute(f'SELECT * FROM "{t}"'):
            d = {k: r[k] for k in r.keys() if not k.endswith("_at") and not (t == "assertions" and k == "id")}
            if t == "assertions" and r["superseded_at"] is not None: d["superseded"] = 1
            s.append(repr(sorted(d.items(), key=lambda i: i[0])))
        out[t] = sorted(s)
    return out

def chunks(p):
    b, i, c = p.read_bytes(), 12, {}
    while i + 8 <= len(b): n = struct.unpack("<I", b[i + 4:i + 8])[0]; c[b[i:i + 4].decode()] = b[i + 8:i + 8 + n]; i += 8 + n + n % 2
    return c
def health(p, when):
    c = con(p)
    check(c.execute("SELECT max(version) FROM schema_migrations").fetchone()[0] == 14, f"{when}: schema 14")
    check(c.execute("PRAGMA integrity_check").fetchall() == [("ok",)] and not c.execute("PRAGMA foreign_key_check").fetchall(), f"{when}: integrity and foreign keys ok")
def export(which, exe, out):
    shutil.rmtree(out, ignore_errors=True); r = sh(exe, "export", DB, DATA, CACHE, out, out=str(out) + ".txt"); say(f"export, {which}:\n" + r.stdout)

def old():
    shutil.rmtree(WORK, ignore_errors=True); WORK.mkdir(parents=True)
    say(subprocess.run([sys.executable, HERE / "make_audio.py", ROOT, E.get("BULK", "3000")], capture_output=True, text=True, check=True).stdout.strip())
    before = hashes(); (WORK / "sources.json").write_text(json.dumps(before))
    sh(E["OLD"], "make", ROOT, DATA, CACHE); f = frozen(DB); check(f == {n: 7.0 for n in FROZEN}, f"the owner's build left four frozen derived notes, all G: {f}"); session(E["OLDAPP"], "old")
    export("owner's build", E["OLD"], WORK / "exports-old"); export("owner's build, again (from its cache)", E["OLD"], WORK / "exports-old-again")
    (ROOT / "Drive").rename(ROOT / "Drive.away"); session(E["OLDAPP"], "old")
    say("libraries:", con().execute("SELECT name, state, enabled FROM libraries").fetchall()); health(DB, "owner's build")
    sh(E["OLD"], "lists", DB, out=WORK / "lists-old.txt"); snapshot(WORK / "base")
def new():
    restore(WORK / "base"); r = sh(E["NEWAPP"], "--check-database", DB, ok=(0, 3)); say(r.stdout.strip()); check("schema 14 -> 14" in r.stdout and "backup" not in r.stdout, "the new build opens the library as schema 14, no migration, no backup needed")
    d = diff(WORK / "base/.local/share/SONIC-VAULT/library.sqlite", DB); say("rows changed by opening:", {t: x for t, x in d.items()})
    # Since SV-ENG-005 opening records the highest row ids once, in app_meta; nothing else may be written.
    check(set(d) <= {"app_meta"} and not any(d.get("app_meta", {}).get(k) for k in ("changed", "gone")) and all("id_floor" in k[0] for k in d.get("app_meta", {}).get("new", {})), "opening alone changes no row, but for the id floors of SV-ENG-005")
    shutil.copy(WORK / "base/.local/share/SONIC-VAULT/library.sqlite", WORK / "probe.sqlite"); sh(E["NEW"], "lists", WORK / "probe.sqlite", out=WORK / "lists-new-code-old-names.txt")
    say("names to update:", outdated("new")); b = WORK / "base/.local/share/SONIC-VAULT/library.sqlite"
    check(frozen(DB) == {n: 7.0 for n in FROZEN}, "frozen notes are there at the first start of the new build"); session(E["NEWAPP"], "new"); snapshot(WORK / "after1"); a1 = WORK / "after1/.local/share/SONIC-VAULT/library.sqlite"; notes_right(a1, "after the first start")
    health(a1, "after the first start"); check_user(b, a1, "after the first start")
    d = diff(b, a1); say("rows changed by the first start:", json.dumps(summary(d))); (WORK / "diff-first-start.json").write_text(json.dumps({t: {k: {str(i): repr(v) for i, v in x.items()} for k, x in y.items()} for t, y in d.items()}, indent=1))
    sh(E["NEW"], "lists", DB, out=WORK / "lists-new.txt"); check_lists(b, a1)
    session(E["NEWAPP"], "new"); d = diff(a1, DB); say("rows changed by the second start:", json.dumps(summary(d)), {t: list(x["changed"].items())[:3] for t, x in d.items()}); 
    # Expectation changed on 23 December 2026: the similarity service makes its duplicate groups again at each start, so their time moves (the owner's build does the same).
    check(set(d) <= {"duplicate_groups"} and all(set(c) == {"created_at"} for c in d.get("duplicate_groups", {}).get("changed", {}).values()) and not any(d.get("duplicate_groups", {}).get(k) for k in ("new", "gone")), "a second start changes nothing but the time of the duplicate groups")
    export("new build", E["NEW"], WORK / "exports-new")
    def files(x): return {p.relative_to(x): p for p in Path(x).rglob("*.wav")}
    o, n = files(WORK / "exports-old"), files(WORK / "exports-new"); check(o.keys() == n.keys() and len(o) > 5, f"the same {len(o)} files exported")
    for k in sorted(o):
        x, y = chunks(o[k]), chunks(n[k]); extra = {c: y[c] for c in y if c not in x}; s = y.get("smpl")
        check(all(x[c] == y.get(c) for c in x) and set(extra) <= {"smpl"}, f"{k}: every chunk of the owner's build's file is bit for bit the same" + (f"; added smpl: loop {struct.unpack('<2I', s[44:52]) if len(s) >= 52 else None}, root {struct.unpack('<I', s[12:16])[0]}" if "smpl" in extra else ""))
    check(hashes() == {k.replace("Drive/", "Drive.away/", 1) if k.startswith("Drive/") else k: v for k, v in json.loads((WORK / "sources.json").read_text()).items()}, "every source file: same path, same SHA-256")
def kill():
    want = meaning(WORK / "after1/.local/share/SONIC-VAULT/library.sqlite"); b = WORK / "base/.local/share/SONIC-VAULT/library.sqlite"
    for share in (0.0, 0.05, 0.3, 0.6, 0.9, 0.99):
        restore(WORK / "base"); total = outdated("new"); p = start(E["NEWAPP"]); t0 = time.time()
        while time.time() - t0 < 200 and outdated("new") > total * (1 - share) - (share == 0): time.sleep(0.01)
        p.kill(); p.wait(); left = outdated("new"); say(f"kill -9 with {total - left} of {total} names updated"); check(0 < left < total, "stopped in the middle")
        health(DB, "after kill"); session(E["NEWAPP"], "new"); notes_right(DB, "after the interruption"); got = meaning(DB); bad = [t for t in want if want[t] != got.get(t)]
        check(not bad, f"killed at {total - left} of {total}, started again: the same state as an uninterrupted run" + (f"; differs: {[(t, len(set(want[t]) - set(got[t])), len(set(got[t]) - set(want[t]))) for t in bad]}" if bad else "")); x, y = user(b), user(DB); check(x == y, "every value a person set is identical" + ("" if x == y else f"; not: {[k for k in x if x[k] != y[k]]}"))
        for t in bad: (WORK / f"kill-{share}-{t}.txt").write_text("\n".join(["- " + x for x in sorted(set(want[t]) - set(got[t]))] + ["+ " + x for x in sorted(set(got[t]) - set(want[t]))]))
        say("scan jobs:", con().execute("SELECT state, count(*) FROM scan_jobs GROUP BY 1").fetchall())
def back():
    restore(WORK / "after1"); a1 = WORK / "after1/.local/share/SONIC-VAULT/library.sqlite"
    r = sh(E["NEW"], "newer", DB); say("version 3 search stored:", r.stdout.strip()); three = WORK / "with-v3.sqlite"; con().backup(sqlite3.connect(three))
    r = sh(E["OLDAPP"], "--check-database", DB, ok=(0, 3)); say(r.stdout.strip(), r.stderr.strip()); check(r.returncode == 0, "the owner's build opens the library after the new one")
    r = sh(E["OLD"], "lists", DB, out=WORK / "lists-back.txt"); say("the owner's build on the version 3 search:", [l for l in r.stdout.splitlines() if "REFUSED" in l]); check(any(l.startswith("search: Exact Test123\tREFUSED") for l in r.stdout.splitlines()), "the owner's build refuses the version 3 search with a reason, and does not misread it")
    session(E["OLDAPP"], "old"); health(DB, "after going back"); check_user(three, DB, "after going back")
    base = WORK / "base/.local/share/SONIC-VAULT/library.sqlite"; w, g = meaning(base), meaning(DB); say("after going back, tables that differ from before the new build:", [(t, len(set(w[t]) - set(g[t])), len(set(g[t]) - set(w[t]))) for t in w if w[t] != g[t]])
    r = sh(E["OLD"], "lists", DB); (WORK / "lists-back2.txt").write_text(r.stdout)
    o, n = listed(WORK / "lists-old.txt"), listed(WORK / "lists-back2.txt"); freed = "My samples/ACID LAB/Bass/Bulk/808_Bass_0006_F.wav"
    check(all([i for i in n[k] if i != freed or k not in ("folder: Reese or F", "search: Saved: bass F")] == o[k] for k in o), "after going back, smart folders and saved searches list as they did before the new build, with the freed note still right")
    say("frozen again by the owner's build:", frozen(DB))
    q = "SELECT s.rel_path||' '||t.slug, l.source, l.state, l.is_primary FROM sample_labels l JOIN sample_files s ON s.id=l.sample_id JOIN taxonomy t ON t.id=l.taxon_id"
    x, y = ({r[0]: r[1:] for r in con(p).execute(q)} for p in (base, DB)); moved = [(k, x.get(k), y.get(k)) for k in sorted(x.keys() | y.keys()) if x.get(k) != y.get(k)]
    say(f"labels that differ from before the new build: {len(moved)}, e.g.", moved[:3]); (WORK / "labels-after-going-back.txt").write_text("\n".join(map(str, moved)))
    session(E["NEWAPP"], "new"); w, g = meaning(three), meaning(DB); bad = [t for t in w if t != "assertions" and w[t] != g[t]]
    # Expectation changed on 23 December 2026: each change of build derives the names again and keeps the earlier answers as superseded history,
    # so the history grows (first run: 9,105 rows). What counts now, the live assertions, must be the same.
    live = "SELECT sample_id, subject, taxon_id, value_text, value_num, source, confidence, producer, evidence_json FROM assertions WHERE superseded_at IS NULL ORDER BY 1,2,3,4,5,6,8"
    notes_right(DB, "and forward again")
    size = [con(p).execute("SELECT count(*), sum(superseded_at IS NOT NULL) FROM assertions").fetchone() for p in (three, DB)]
    check(not bad and con(three).execute(live).fetchall() == con(DB).execute(live).fetchall(), f"and forward again: the same state as before going back, {size[1][0] - size[0][0]} more rows of superseded history {bad or ''}")
def note():
    # Expectation changed on 23 December 2026: the owner's build is known to have SV-ENG-010 and cannot be corrected; it must show it here, or this check no longer tests it.
    for which, exe, src in (("owner's build", E["OLD"], "base"), ("new build", E["NEW"], "after1")):
        shutil.copy(WORK / src / ".local/share/SONIC-VAULT/library.sqlite", WORK / "note.sqlite"); r = sh(exe, "note", WORK / "note.sqlite", out=WORK / f"note-{src}.txt"); say(which + ":\n" + r.stdout)
        l = r.stdout.splitlines(); right = "note F: yes; found under note G: no" in l[-1]
        check(right if exe == E["NEW"] else not right, f"{which}: after a reset the file {'has the note its name gives' if exe == E['NEW'] else 'keeps the wrong note (SV-ENG-010, as known)'}")

if __name__ == "__main__":
    x = subprocess.Popen(["Xvfb", ":97", "-screen", "0", "1600x1000x24"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
    try: {"old": old, "new": new, "kill": kill, "back": back, "note": note}[sys.argv[1]]()
    except Stopped: say("the phase ends here")
    finally: x.terminate()
    say(f"{sys.argv[1]}: {len(fails)} failed"); [print("  FAILED", f) for f in fails]; sys.exit(1 if fails else 0)
