"""D-14 reference set, local-only command line (docs/research/ai-dsp/D-14-REFERENCE-SET-PLAN.md). For the owner to run
on the owner's Mac, never in CI or anywhere else; it is written and tested here on synthetic databases only.

    python d14_refset.py propose  --db <Sonic Vault database> --secret <local secret file> --out <local folder>
    python d14_refset.py manifest --db <Sonic Vault database> --secret <local secret file> --queue <queue.json>
                                  --source-kinds <kinds.json> --created YYYY-MM-DD --out <local folder>
    python d14_refset.py audit    --manifest <manifest.json>

The database is opened read-only. Nothing reads or copies audio. propose writes a review queue (sample ids,
strata and opaque groups); manifest writes the version-2 manifest (hashes and labels only) from the labels the owner
confirmed in the review; audit prints the split audit. All outputs stay on the Mac; none belongs in the repository.
"""
from __future__ import annotations

import argparse
import json
import os
import sqlite3
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from svpipe import d14  # noqa: E402

CONFIRMED_SQL = """
SELECT s.id, hex(s.content_hash), hex(s.audio_hash), COALESCE(s.pack_id, -s.folder_id), t.slug, l.source
FROM sample_files s
JOIN sample_labels l ON l.sample_id = s.id AND l.is_primary = 1 AND l.state = 'active' AND l.source IN ('user_confirmed', 'user_override')
JOIN taxonomy t ON t.id = l.taxon_id AND t.kind = 'category'
WHERE s.id = ?
"""


def _secret(path):
    with open(path, "rb") as f:
        s = f.read().strip()
    if len(s) < 16:
        raise SystemExit("the secret file must hold at least 16 bytes (it never leaves the Mac)")
    return s


def cmd_propose(a):
    rows = d14.read_candidates(a.db)
    queue = d14.propose(rows, _secret(a.secret), seed=a.seed)
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, "d14-queue.json"), "w") as f:
        json.dump({"queue": queue}, f, indent=1)
    print(f"{len(queue)} candidates queued for review")


def cmd_manifest(a):
    secret = _secret(a.secret)
    with open(a.queue) as f:
        queue = json.load(f)["queue"]
    with open(a.source_kinds) as f:
        kinds = json.load(f)            # {"<content hash text>": "own" | "synthetic" | "permissive" | "commercial"}
    con = sqlite3.connect(f"file:{a.db}?mode=ro", uri=True)
    confirmed = []
    try:
        for q in queue:
            r = con.execute(CONFIRMED_SQL, (q["sample_id"],)).fetchone()
            if r is None:
                continue                # not confirmed by the owner: not in the reference set
            ch = "xxh3-128:" + r[1].lower()
            if ch not in kinds:
                continue                # source kind not recorded: not in the reference set
            confirmed.append({"content_hash": ch, "pcm_hash": "xxh3-128:" + r[2].lower(), "labels": {"category": r[4]},
                              "label_source": "owner_confirmed" if r[5] == "user_confirmed" else "owner_override",
                              "group": d14.group_id(secret, str(r[3])), "source_kind": kinds[ch]})
    finally:
        con.close()
    near = []
    if a.near_duplicates:
        with open(a.near_duplicates) as f:
            near = json.load(f)         # [["<content hash text>", "<content hash text>"], ...] confirmed by the owner
    doc = d14.build_manifest(confirmed, near, a.created, a.taxonomy_version, seed=a.seed)
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, "d14-manifest.json"), "w") as f:
        f.write(d14.dumps(doc))
    rep = d14.audit(doc)
    print(json.dumps(rep, indent=1))
    sys.exit(0 if rep["ok"] else 1)


def cmd_audit(a):
    with open(a.manifest) as f:
        doc = json.load(f)
    errs = d14.validate_manifest(doc)
    rep = d14.audit(doc) if not errs else {"ok": False}
    print(json.dumps({"format_errors": errs, "audit": rep}, indent=1))
    sys.exit(0 if not errs and rep["ok"] else 1)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("propose")
    p.add_argument("--db", required=True)
    p.add_argument("--secret", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--seed", type=int, default=0)
    p.set_defaults(fn=cmd_propose)
    m = sub.add_parser("manifest")
    for k in ("--db", "--secret", "--queue", "--source-kinds", "--created", "--out"):
        m.add_argument(k, required=True)
    m.add_argument("--near-duplicates")
    m.add_argument("--taxonomy-version", default="1.0.0")
    m.add_argument("--seed", type=int, default=0)
    m.set_defaults(fn=cmd_manifest)
    u = sub.add_parser("audit")
    u.add_argument("--manifest", required=True)
    u.set_defaults(fn=cmd_audit)
    a = ap.parse_args()
    a.fn(a)


if __name__ == "__main__":
    main()
