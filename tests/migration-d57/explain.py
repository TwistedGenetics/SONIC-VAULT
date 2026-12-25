#!/usr/bin/env python3
"""D-57 section 9: explains the rows that a finished run of run.py only counts. Reads that run's saved databases (WORK), changes nothing.
Usage: WORK=... explain.py TIME, where TIME is when the app was last started in phase "back" (UTC, as in the log: 2026-12-23T02:06:53)."""
import ast, json, os, sqlite3, sys
from collections import Counter as C
W, cut = os.environ["WORK"], sys.argv[1]; P = "/.local/share/SONIC-VAULT/library.sqlite"
op = lambda p: sqlite3.connect(f"file:{p}?mode=ro", uri=True)
b, t, f = op(f"{W}/base{P}"), op(f"{W}/with-v3.sqlite"), op(f"{W}/home{P}")          # before the new build; before going back; after going forward again
name = dict(b.execute("SELECT id, filename FROM sample_files"))
d = json.load(open(f"{W}/diff-first-start.json"))
R = lambda t_, k: {ast.literal_eval(i): ast.literal_eval(v) if isinstance(v, str) else v for i, v in d.get(t_, {}).get(k, {}).items()}
print("FIRST START OF THE NEW BUILD")
for x in ("analysis_stages", "sample_labels", "sample_attributes"): print(f"{x}, columns changed:", dict(C(", ".join(sorted(v)) for v in R(x, "changed").values())))
for k, v in R("sample_attributes", "changed").items():
    if set(v) != {"updated_at"}: print("  changed:", name[k[0]], k[1], {c: x for c, x in v.items() if c != "updated_at"})
for k, v in R("sample_attributes", "gone").items(): print("  gone:", name[k[0]], k[1], v["value_num"], v["source"])
print("scan_jobs, new (library, state, ended by):", [(v["library_id"], v["state"], v.get("ended_by")) for v in R("scan_jobs", "new").values()])
print("AFTER GOING BACK TO THE OWNER'S BUILD, against the library before the new build")
q = "SELECT id, sample_id, subject, taxon_id, value_text, value_num, source, confidence, producer, evidence_json, created_at FROM assertions"
B = {r[0]: r for r in b.execute(q)}; F = {r[0]: r for r in f.execute(q)}; new = [r for r in F.values() if r[0] not in B and r[10] < cut]
print(f"assertions: {len(B)} rows before, all still there with the same content: {all(F.get(k) == v for k, v in B.items())}; {len(new)} rows added, by source: {dict(C(r[6] for r in new))}")
print("command_journal, added:", [r[0] for r in t.execute("SELECT command FROM command_journal ORDER BY id DESC LIMIT ?", (t.execute("SELECT count(*) FROM command_journal").fetchone()[0] - b.execute("SELECT count(*) FROM command_journal").fetchone()[0],))])
print("saved_queries, added:", sorted({r[0] for r in t.execute("SELECT name FROM saved_queries")} - {r[0] for r in b.execute("SELECT name FROM saved_queries")}))
L = [ast.literal_eval(x) for x in open(f"{W}/labels-after-going-back.txt")]
rej = {r[0] for r in b.execute("SELECT s.rel_path FROM sample_labels l JOIN sample_files s ON s.id=l.sample_id JOIN taxonomy t ON t.id=l.taxon_id WHERE t.slug='vocals.fx' AND l.state='rejected' AND l.source LIKE 'user_%'")}
print("sample_labels, (category, before, after):", dict(C((x[0].split(" ")[-1], x[1], x[2]) for x in L)), "; all on files whose Vocal effect the person had rejected:", all(x[0].rsplit(" ", 1)[0] in rej for x in L))
print("sample_attributes: derived notes before the new build, with the person's root note:")
for r in b.execute("SELECT s.filename, a.value_num, a.source, (SELECT value_num FROM sample_attributes r WHERE r.sample_id=a.sample_id AND attr_key='root_note' AND source LIKE 'user_%') g, (SELECT group_concat(value_num) FROM assertions x WHERE x.sample_id=a.sample_id AND x.subject='root_note' AND x.source LIKE 'user_%' AND x.superseded_at IS NULL)"
                   " FROM sample_attributes a JOIN sample_files s ON s.id=a.sample_id WHERE a.attr_key='pitch_class' AND (g IS NOT NULL OR a.source LIKE 'user_%') ORDER BY 1"): print("  ", r)
