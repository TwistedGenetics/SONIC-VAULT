"""Reproduce every committed Stream D validation record with its frozen method versions (Review 02, D-35).

    python prototypes/ai-dsp/reproduce_baselines.py --out DIR [--only NAME ...]

Each committed validation.json under docs/research/ai-dsp/validation is run again with the version set and
matrix it was recorded with (BASELINES below, checked against the record's own environment where the record
holds one), and compared field by field with run_validation.reproduce (rel_tol 0: the measured values, the
verdicts, the stimuli and the free-text reasons must be identical). A record that cannot be run, or that
differs, is reported as such: missing data is ERROR, never PASS. Writes DIR/reproduction.md and
DIR/reproduction.json, and one directory per record with the new run. Exit 1 if any record differs or fails.

Reproduction shows that the frozen methods and their synthetic matrices still give the recorded results on this
machine and with these package versions. It is not evidence of accuracy on real music.
"""
from __future__ import annotations

import argparse
import json
import os
import platform
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import run_validation as RV               # noqa: E402

REPO = os.path.abspath(os.path.join(HERE, "..", ".."))
VAL = os.path.join(REPO, "docs", "research", "ai-dsp", "validation")

# (name, committed record relative to VAL, version set, matrix, quick). The first two were recorded before the
# --version and --matrix options existed; their defaults then were the 0.1.0 methods and the original matrix.
BASELINES = (
    ("original-0.1.0", "validation.json", "0.1.0", "original", False),
    ("quick-0.1.0", "quick/validation.json", "0.1.0", "original", True),
    ("fresh-0.2.0", "increment-2/fresh-0.2.0/validation.json", "0.2.0", "fresh", False),
    ("dnb-0.2.0", "increment-2/review-01/dnb-0.2.0/validation.json", "0.2.0", "dnb", False),
    ("dnb-0.3.0", "increment-3/dnb-0.3.0/validation.json", "0.3.0", "dnb", False),
    ("fresh3-0.2.0", "increment-3/fresh3-0.2.0/validation.json", "0.2.0", "fresh3", False),
    ("fresh3-0.3.0", "increment-3/fresh3-0.3.0/validation.json", "0.3.0", "fresh3", False),
    ("dnb-tempo0.3.0", "increment-4/dnb-tempo0.3.0/validation.json", "0.3.0+tempo0.3.0", "dnb", False),
    ("fresh4-0.3.0", "increment-4/fresh4-0.3.0/validation.json", "0.3.0", "fresh4", False),
    ("fresh4-tempo0.3.0", "increment-4/fresh4-tempo0.3.0/validation.json", "0.3.0+tempo0.3.0", "fresh4", False),
    ("fresh4-tempo0.3.1", "increment-5/fresh4-tempo0.3.1/validation.json", "0.3.0+tempo0.3.1", "fresh4", False),
    ("fresh5-tempo0.3.0", "increment-5/fresh5-tempo0.3.0/validation.json", "0.3.0+tempo0.3.0", "fresh5", False),
    ("fresh5-tempo0.3.1", "increment-5/fresh5-tempo0.3.1/validation.json", "0.3.0+tempo0.3.1", "fresh5", False),
    ("fresh5-tempo0.4.0", "increment-6/fresh5-tempo0.4.0/validation.json", "0.3.0+tempo0.4.0", "fresh5", False),
    ("fresh6-tempo0.3.1", "increment-6/fresh6-tempo0.3.1/validation.json", "0.3.0+tempo0.3.1", "fresh6", False),
    ("fresh6-tempo0.4.0", "increment-6/fresh6-tempo0.4.0/validation.json", "0.3.0+tempo0.4.0", "fresh6", False),
)


def _git(*args):
    try:
        return subprocess.run(["git", "-C", REPO, *args], capture_output=True, text=True, check=True).stdout.strip()
    except Exception:
        return "not available"


def check_one(name, rel, version, matrix, quick, out):
    path = os.path.join(VAL, rel)
    row = {"name": name, "record": rel, "version_set": version, "matrix": matrix, "quick": quick}
    if not os.path.exists(path):
        return {**row, "result": "ERROR", "detail": "committed record missing"}
    with open(path) as f:
        committed = json.load(f)
    env = committed.get("environment", {})
    row["recorded_commit"] = env.get("commit")
    if env.get("method_versions") is not None and env["method_versions"] != RV.VERSION_SETS[version]:
        return {**row, "result": "ERROR", "detail": f"record's method versions {env['method_versions']} are not "
                                                    f"the set {version} {RV.VERSION_SETS[version]}"}
    if env.get("matrix") is not None and env["matrix"] != matrix:
        return {**row, "result": "ERROR", "detail": f"record's matrix {env['matrix']} is not {matrix}"}
    t0 = time.time()
    cmd = (f"python prototypes/ai-dsp/run_validation.py --version {version} --matrix {matrix}"
           + (" --quick" if quick else "") + f" --reproduce docs/research/ai-dsp/validation/{rel}")
    try:
        rep = RV.run(quick, os.path.join(out, name), cmd, version, matrix)
        diffs = RV.reproduce(rep, path)
    except Exception as exc:  # a crash is an ERROR, never a silent pass
        return {**row, "result": "ERROR", "detail": f"{type(exc).__name__}: {exc}"}
    row.update(records=len(rep.records), seconds=round(time.time() - t0, 1),
               gating=rep.counts("self-check"), differences=len(diffs), first_differences=diffs[:20])
    row["result"] = "IDENTICAL" if not diffs else "DIFFERENT"
    return row


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--out", required=True)
    ap.add_argument("--only", nargs="*", help="names from BASELINES")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    import numpy, scipy, sklearn
    env = {"commit": _git("rev-parse", "HEAD"), "dirty": bool(_git("status", "--porcelain")),
           "python": platform.python_version(), "numpy": numpy.__version__, "scipy": scipy.__version__,
           "sklearn": sklearn.__version__, "platform": platform.platform()}
    rows = []
    for b in BASELINES:
        if a.only and b[0] not in a.only:
            continue
        r = check_one(*b, a.out)
        print(r["name"], r["result"], r.get("records"), r.get("differences"), r.get("detail", ""), flush=True)
        rows.append(r)
    with open(os.path.join(a.out, "reproduction.json"), "w") as f:
        json.dump({"environment": env, "rows": rows}, f, indent=1)
    lines = ["# Reproduction of the committed Stream D validation records", "",
             f"Commit `{env['commit']}`{' (dirty tree)' if env['dirty'] else ''}; Python {env['python']}, NumPy "
             f"{env['numpy']}, SciPy {env['scipy']}, scikit-learn {env['sklearn']}; {env['platform']}.", "",
             "Command: `python prototypes/ai-dsp/reproduce_baselines.py --out DIR`. Each record is run again with its "
             "frozen method versions and compared field by field (measured values, verdicts, stimuli and reasons must "
             "be identical). This shows the frozen methods still give their recorded results on synthetic material; "
             "it is not evidence of accuracy on real music.", "",
             "| Record | Version set | Matrix | Recorded at | Records | Gating (this run) | Result | Differences |",
             "|---|---|---|---|---|---|---|---|"]
    for r in rows:
        g = r.get("gating") or {}
        gs = ", ".join(f"{k} {v}" for k, v in g.items() if v) if g else "-"
        lines.append(f"| `{r['record']}` | {r['version_set']}{' (quick)' if r['quick'] else ''} | {r['matrix']} | "
                     f"`{(r.get('recorded_commit') or '-')[:7]}` | {r.get('records', '-')} | {gs} | **{r['result']}** | "
                     f"{r.get('differences', r.get('detail', '-'))} |")
    bad = [r for r in rows if r["result"] != "IDENTICAL"]
    lines += ["", f"**{len(rows) - len(bad)} of {len(rows)} records identical.**"]
    for r in bad:
        lines += ["", f"## {r['name']}: {r['result']}", ""] + [f"- {d}" for d in r.get("first_differences", [])] + \
                 ([f"- {r['detail']}"] if r.get("detail") else [])
    with open(os.path.join(a.out, "reproduction.md"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines[-3:]))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
