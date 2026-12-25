"""Right / wrong / refused per stored key validation record (Stream D, D-52). Reads the committed validation.json files and
the key060-review JSONL; runs no method. Classes are never merged: for a record that expects a key: right, wrong (another
key), pair_with_right / wrong_pair (relative pair reported), refused (any other gate); for a record that expects no key:
refused_correctly or wrong_answered. Records that are not key answers (tuning, either-key characterisation) are counted apart."""
import glob, json, os, re, sys, collections
HERE = os.path.dirname(os.path.abspath(__file__)); VAL = os.path.join(HERE, "..", "validation")
KEY = re.compile(r"^[A-G]#? (major|minor)$")
def cls(exp, meas):
    exp, meas = str(exp), str(meas)
    if KEY.match(exp):
        if KEY.match(meas): return "right" if meas == exp else "wrong"
        if meas.startswith("relative pair"): return "pair_with_right" if f"'{exp}'" in meas else "wrong_pair"
        return "refused"
    if exp == "no key":
        return "wrong_answered" if KEY.match(meas) or meas.startswith("relative pair") else "refused_correctly"
    return "not_a_key_answer"
rows = []
for f in sorted(glob.glob(os.path.join(VAL, "**", "validation.json"), recursive=True)):
    d = json.load(open(f)); c = collections.Counter(); m = None
    for r in d["records"]:
        if r["method"].startswith("key/"):
            m = r["method"]; c[cls(r["expected"], r["measured"])] += 1
    if m: rows.append((os.path.relpath(f, VAL).replace("/validation.json", ""), m, c))
for name in ("key-0.3.0-proto", "key-0.6.0-proto"):
    c = collections.Counter()
    for l in open(os.path.join(HERE, "..", "key060-review", name + ".jsonl")):
        r = json.loads(l); c[cls(r["expected"], r["measured"])] += 1
    rows.append(("key060-review/" + name + " (fresh11, 15 Dec)", name.replace("key-", "key/"), c))
cols = ["right", "wrong", "wrong_pair", "pair_with_right", "refused", "refused_correctly", "wrong_answered", "not_a_key_answer"]
print("| Stored record | Version | " + " | ".join(cols) + " |"); print("|---|---|" + "---|" * len(cols))
for n, m, c in rows: print(f"| `{n}` | {m} | " + " | ".join(str(c[k]) for k in cols) + " |")
