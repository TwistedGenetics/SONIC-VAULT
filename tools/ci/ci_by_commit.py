#!/usr/bin/env python3
"""CI results by exact commit, for the dashboard and review packages.

For each branch given (default: develop, the stream branches and the stable beta), takes the branch's
head commit on origin and lists every check run GitHub has for that exact SHA: workflow job name, status
and conclusion. Prints a Markdown table. Nothing is inferred: a job that has not run is "not run", one
still running is "running", and a re-run attempt is shown by GitHub's latest conclusion for that job.

Needs: git (with origin fetched) and the gh CLI (REST API only). Usage:
    python3 tools/ci/ci_by_commit.py [branch ...]
"""
import json
import subprocess
import sys

DEFAULT = [
    "develop",
    "phase-1/final-closeout",
    "phase-2/library-organisation",
    "phase-3/sample-editor",
    "phase-4/ai-dsp",
    "phase-5/similarity",
    "phase-6/export",
    "beta/0.1.0-phase1",
]

def run(*args):
    return subprocess.run(args, check=True, capture_output=True, text=True).stdout.strip()

def repo():
    url = run("git", "remote", "get-url", "origin")
    path = url.split("github.com")[-1].lstrip(":/")
    return path[:-4] if path.endswith(".git") else path

def checks(r, sha):
    out = run("gh", "api", f"repos/{r}/commits/{sha}/check-runs?per_page=100")
    runs = json.loads(out).get("check_runs", [])
    latest = {}
    for c in runs:   # several runs of one job name: keep the most recently started
        name = c["name"]
        if name not in latest or (c.get("started_at") or "") > (latest[name].get("started_at") or ""):
            latest[name] = c
    return latest

def cell(c):
    if c["status"] != "completed":
        return "running" if c["status"] == "in_progress" else c["status"]
    return {"success": "pass", "failure": "**FAIL**", "cancelled": "cancelled", "skipped": "skipped"}.get(c["conclusion"], c["conclusion"] or "?")

def main():
    branches = sys.argv[1:] or DEFAULT
    r = repo()
    rows, names = [], set()
    for b in branches:
        try:
            sha = run("git", "rev-parse", f"origin/{b}")
        except subprocess.CalledProcessError:
            continue
        cs = checks(r, sha)
        names |= set(cs)
        rows.append((b, sha[:7], cs))
    cols = sorted(names)
    print("| Branch | Commit | " + " | ".join(cols) + " |")
    print("|---|---|" + "---|" * len(cols))
    for b, sha, cs in rows:
        print(f"| `{b}` | `{sha}` | " + " | ".join(cell(cs[n]) if n in cs else "not run" for n in cols) + " |")

if __name__ == "__main__":
    main()
