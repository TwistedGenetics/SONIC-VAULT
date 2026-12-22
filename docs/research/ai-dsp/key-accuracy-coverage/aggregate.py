"""Tables from run_key_matrix.py's JSONL (Stream D, D-52): right / wrong / undetermined per dataset and key version, never
merged, and the descriptive curve when a refusal threshold on the raw margin or score is added after the fact.
Usage: python3 -I aggregate.py RESULTS_DIR > results.md"""
import glob, json, os, sys, collections
d = sys.argv[1]
DS = ["original", "fresh", "dnb", "fresh3", "fresh7", "fresh8", "fresh9", "fresh10", "fresh11"]
VS = ["key/0.1.0-proto", "key/0.2.0-proto", "key/0.3.0-proto", "key/0.4.0-proto", "key/0.5.0-proto", "key/0.6.0-proto"]
data = {}
for f in glob.glob(os.path.join(d, "*.jsonl")):
    ds, v = os.path.basename(f)[:-6].split("--"); v = v.replace("key-", "key/")
    data[(ds, v)] = [json.loads(l) for l in open(f)]
COLS = ["right", "wrong", "wrong_pair", "pair_with_right", "refused", "refused_correctly", "wrong_answered"]
HEAD = ["right key", "wrong key", "wrong pair", "pair holding the right key", "refused (a key existed)", "refused correctly (no key exists)", "a key for material with none"]
def counts(rows): return collections.Counter(r["class"] for r in rows)
print("## Per dataset and version (records that expect a key, then records that expect no key)\n")
print("| Dataset | Version | Records | " + " | ".join(HEAD) + " | Other records (either-key, tuning) |"); print("|---|---|---|" + "---|" * (len(HEAD) + 1))
tot = {v: collections.Counter() for v in VS}
for ds in DS:
    for v in VS:
        rows = data.get((ds, v))
        if rows is None: print(f"| {ds} | {v} | ERROR: not run | " + " | " * len(HEAD) + " |"); continue
        c = counts(rows); tot[v].update(c); tot[v]["n"] += len(rows)
        other = sum(n for k, n in c.items() if k not in COLS)
        print(f"| {ds} | {v} | {len(rows)} | " + " | ".join(str(c[k]) for k in COLS) + f" | {other} |")
print("\n## All nine datasets pooled (they overlap in purpose and are all development material; a pooled figure is a count, not an accuracy)\n")
print("| Version | Records | " + " | ".join(HEAD) + " | All wrong | All undetermined |"); print("|---|---|" + "---|" * (len(HEAD) + 2))
for v in VS:
    c = tot[v]
    if not c["n"]: continue
    print(f"| {v} | {c['n']} | " + " | ".join(str(c[k]) for k in COLS) + f" | {c['wrong'] + c['wrong_pair'] + c['wrong_answered']} | {c['pair_with_right'] + c['refused'] + c['refused_correctly']} |")
print("\n## The curve: a refusal threshold added after the fact (descriptive; no threshold here is proposed or validated)\n")
print("An answer (gate ok) is kept only when its raw margin (or raw score) is at least the threshold; otherwise it counts as refused. "
      "Records that expect a key, pooled over the nine datasets. Relative pairs are left as the method reported them.\n")
for field, ths in (("margin", [0, 0.02, 0.05, 0.1, 0.15, 0.2, 0.3, 0.5]), ("score", [0, 0.5, 0.6, 0.7, 0.8, 0.9])):
    print(f"| Version | {field} >= | right | wrong | refused or pair | wrong share of answers |"); print("|---|---|---|---|---|---|")
    for v in VS:
        rows = [r for (ds, vv), rs in data.items() if vv == v for r in rs if r["kind"] == "key"]
        if not rows: continue
        for t in ths:
            right = sum(1 for r in rows if r["class"] == "right" and (r[field] or 0) >= t)
            wrong = sum(1 for r in rows if r["class"] == "wrong" and (r[field] or 0) >= t) + sum(1 for r in rows if r["class"] == "wrong_pair")
            und = len(rows) - right - wrong
            print(f"| {v} | {t:g} | {right} | {wrong} | {und} | {wrong / (right + wrong):.3f} |" if right + wrong else f"| {v} | {t:g} | 0 | 0 | {und} | n/a |")
    print()
