"""Stream D (D-52, 22 December 2026): every frozen key version on every USED key dataset, one JSON line per record,
with the method's gate, answer, raw score and margin, so right / wrong / deliberately undetermined can be counted
per dataset and version without merging "wrong" and "refused".

All nine key datasets are used (development) material: original, fresh, dnb, fresh3, fresh7, fresh8, fresh9 (declared
used 14 December), fresh10 (run once on set 0.6.0) and fresh11 (run once on set 0.7.0). Nothing is tuned here and no
method changes; run()'s guards for fresh10 and fresh11 protected them before their single runs and are bypassed here by
calling the committed validators directly. Synthetic material: never real-world accuracy.

Usage: python3 -I run_key_matrix.py OUTDIR VERSION DATASET [DATASET ...]      e.g. key/0.3.0-proto fresh11
"""
import json, os, re, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "..", "..", "prototypes", "ai-dsp"))
import run_validation as R           # noqa: E402
from svproto import key as K          # noqa: E402
from svproto import validation as V   # noqa: E402

VALIDATORS = {"original": R.validate_key, "fresh": R.validate_key_fresh, "dnb": R.validate_key_dnb, "fresh3": R.validate_key_fresh3,
              "fresh7": R.validate_key_fresh7, "fresh8": R.validate_key_fresh8, "fresh9": R.validate_key_fresh9,
              "fresh10": R.validate_key_fresh10, "fresh11": R.validate_key_fresh11}
KEYNAME = re.compile(r"^[A-G]#? (major|minor)$")
EITHER = re.compile(r"^([A-G]#? major) or ([A-G]#? minor)$")
out, version, datasets = sys.argv[1], sys.argv[2], sys.argv[3:]
os.makedirs(out, exist_ok=True)
last = {}
_detect = K.detect_key
def detect(x, sr, *a, **k):
    r = _detect(x, sr, *a, **k)
    last["r"] = r
    return r
K.detect_key = detect
_rec = R._rec
rows = []
def rec(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role="self-check", reason=""):
    r = last.get("r")
    if str(method).startswith("key/") and r is not None:
        exp = str(expected)
        pair = [K.PITCH_CLASS_NAMES[a] + " " + b for a, b, *_ in (getattr(r, "relative_pair", None) or [])]
        answer = r.name if r.gate == "ok" else None
        if KEYNAME.match(exp):
            kind = "key"
            cls = ("right" if answer == exp else "wrong") if r.gate == "ok" else \
                  (("pair_with_right" if exp in pair else "wrong_pair") if r.gate == "relative_ambiguous" else "refused")
        elif exp == "no key":
            kind = "no_key"
            cls = "wrong_answered" if r.gate in ("ok", "relative_ambiguous") else "refused_correctly"
        elif EITHER.match(exp):
            kind = "either"
            two = list(EITHER.match(exp).groups())
            cls = ("one_of_two" if answer in two else "wrong") if r.gate == "ok" else \
                  (("pair_with_right" if set(pair) & set(two) else "wrong_pair") if r.gate == "relative_ambiguous" else "refused")
        else:
            kind, cls = "other", "not_a_key_answer"
        rows.append({"test_id": tid, "role": role, "kind": kind, "expected": exp, "gate": r.gate, "answer": answer, "pair": pair,
                     "score": r.score, "margin": r.margin, "class": cls, "harness_verdict": verdict})
    _rec(rep, tid, method, stim, settings, expected, measured, unit, tol, verdict, role=role, reason=reason)
R._rec = rec
for ds in datasets:
    rows.clear(); last.clear()
    R.CFG["key"] = version
    rep = V.Report(title=f"{ds} key records, {version}", command=" ".join(sys.argv), env={})
    t0 = time.time()
    VALIDATORS[ds](rep, False)
    with open(os.path.join(out, f"{ds}--{version.replace('/', '-')}.jsonl"), "w") as f:
        for r in rows: f.write(json.dumps(r) + "\n")
    c = {}
    for r in rows: c[r["class"]] = c.get(r["class"], 0) + 1
    print(ds, version, len(rows), dict(sorted(c.items())), f"{time.time() - t0:.0f} s", flush=True)
