"""D-14 reference set: local-only tooling for the plan in docs/research/ai-dsp/D-14-REFERENCE-SET-PLAN.md.

Everything here runs on the owner's Mac, by the owner, against the owner's own Sonic Vault database opened
READ-ONLY. Nothing reads audio, and nothing writes to the library or the database. The only file it writes is the
manifest (or a candidate list), to a folder the owner names, which stays on the Mac.

The manifest (version 2) holds hashes and labels only:
    {"refset_version": 2,
     "created": "2026-12-02",
     "taxonomy_version": "1.0.0",
     "items": [{"id": "r0001",                          opaque, assigned here
                "content_hash": "xxh3-128:<32 hex>",    the file's bytes (C1 hash text)
                "pcm_hash": "xxh3-128:<32 hex>",        the canonical PCM (C1 hash text)
                "labels": {"category": "drums.kick.808", "bpm": 174.0, "key": "F minor", "root_midi": 29},
                "label_source": "owner_confirmed" | "owner_override",
                "group": "g-3f9a2c41d0e7",               opaque: a salted hash of the pack or synthesis family
                "source_kind": "own" | "synthetic" | "permissive" | "commercial",
                "split": "train" | "val" | "test"}, ...],
     "near_duplicates": [["r0001", "r0007"], ...]}      pairs confirmed by the owner (candidates from Stream E)
No path, file name, folder, pack name, manufacturer, tag, comment or any other library metadata may appear; the
validator refuses known metadata keys and values that look like paths or file names. The audio stays where it is;
an evaluation on the Mac finds each file again by its hashes in the local database.
"""
from __future__ import annotations

import hashlib
import hmac
import json
import re
import sqlite3
from collections import Counter, defaultdict

import numpy as np

MANIFEST_VERSION = 2
HASH_TEXT = re.compile(r"^xxh3-128:[0-9a-f]{32}$")
GROUP_ID = re.compile(r"^g-[0-9a-f]{12}$")
ITEM_ID = re.compile(r"^r[0-9]{4,6}$")
SPLITS = ("train", "val", "test")
SOURCE_KINDS = ("own", "synthetic", "permissive", "commercial")
LABEL_SOURCES = ("owner_confirmed", "owner_override")
ITEM_KEYS = {"id", "content_hash", "pcm_hash", "labels", "label_source", "group", "source_kind", "split"}
LABEL_KEYS = {"category", "bpm", "key", "root_midi", "characteristics"}
# Library metadata that must never appear, at any level.
FORBIDDEN_KEYS = {"path", "rel_path", "filename", "file_name", "name", "folder", "pack", "pack_name", "manufacturer",
                  "library", "title", "artist", "comment", "tags", "bookmark", "url", "uuid"}
AUDIO_EXT = re.compile(r"\.(wav|wave|aif|aiff|flac|mp3|m4a|ogg|caf|rx2|rex|als|xpm)\b", re.I)

# Stratification targets (about 500 items; for owner approval, plan section 3). Category prefixes of the
# built-in taxonomy (schema/taxonomy.json); the count is the number of confirmed items wanted.
TARGETS = {
    "drums.kick": 40, "drums.snare": 40, "drums.hihat": 30, "drums.cymbal": 8, "drums.crash": 6, "drums.ride": 6,
    "drums.percussion": 20, "drums.tom": 10,
    "bass.sub": 25, "bass.reese": 30, "bass.808": 25, "bass.other": 30,
    "instrument.pad": 20, "instrument.pluck": 15, "instrument.stab": 15, "instrument.chord": 10, "instrument.lead": 10,
    "instrument.other": 10,
    "vocals": 25,
    "fx": 35,
    "loop.break": 40, "loop.drum": 20, "loop.bass": 15, "loop.melodic": 15,
}
OTHER_OF = {"bass.other": "bass.", "instrument.other": "instrument."}
MAX_PER_GROUP = 5            # at most this many items from one pack or synthesis family
MIN_TEST_PER_STRATUM = 3     # every stratum must have at least this many test items


def stratum(category: str) -> str | None:
    """The TARGETS key a taxonomy slug falls under (the most specific prefix; '.other' for the rest of a parent)."""
    best = None
    for k in TARGETS:
        if k in OTHER_OF:
            continue
        if category == k or category.startswith(k + "."):
            if best is None or len(k) > len(best):
                best = k
    if best is not None:
        return best
    for k, parent in OTHER_OF.items():
        if category.startswith(parent):
            return k
    return None


def group_id(secret: bytes, pack_key: str) -> str:
    """Opaque group id: HMAC-SHA256 of the pack or family key with a secret that never leaves the Mac."""
    return "g-" + hmac.new(secret, pack_key.encode("utf-8"), hashlib.sha256).hexdigest()[:12]


def _walk_keys(obj, path=""):
    if isinstance(obj, dict):
        for k, v in obj.items():
            yield path + "/" + str(k), k, v
            yield from _walk_keys(v, path + "/" + str(k))
    elif isinstance(obj, list):
        for i, v in enumerate(obj):
            yield from _walk_keys(v, f"{path}[{i}]")


def validate_manifest(doc: dict) -> list:
    """Violations of the manifest format (an empty list when valid). Checks the shape, the hash formats, the opaque
    ids, and that no library metadata, path or file name appears anywhere."""
    errs = []
    if doc.get("refset_version") != MANIFEST_VERSION:
        errs.append(f"refset_version must be {MANIFEST_VERSION}")
    for where, k, v in _walk_keys(doc):
        if str(k).lower() in FORBIDDEN_KEYS:
            errs.append(f"{where}: library metadata key '{k}' is not allowed")
        if isinstance(v, str) and (("/" in v and k not in ("category",)) or "\\" in v or AUDIO_EXT.search(v)):
            errs.append(f"{where}: value looks like a path or a file name")
    ids = set()
    for i, it in enumerate(doc.get("items", [])):
        tag = f"items[{i}]"
        extra = set(it) - ITEM_KEYS
        if extra:
            errs.append(f"{tag}: unexpected keys {sorted(extra)}")
        if not ITEM_ID.match(str(it.get("id", ""))):
            errs.append(f"{tag}: id must be r followed by 4-6 digits")
        if it.get("id") in ids:
            errs.append(f"{tag}: duplicate id {it.get('id')}")
        ids.add(it.get("id"))
        for h in ("content_hash", "pcm_hash"):
            if not HASH_TEXT.match(str(it.get(h, ""))):
                errs.append(f"{tag}: {h} must be a C1 hash text (xxh3-128:<32 lower-case hex>)")
        if not GROUP_ID.match(str(it.get("group", ""))):
            errs.append(f"{tag}: group must be an opaque id g-<12 hex>")
        if it.get("source_kind") not in SOURCE_KINDS:
            errs.append(f"{tag}: source_kind must be one of {SOURCE_KINDS}")
        if it.get("label_source") not in LABEL_SOURCES:
            errs.append(f"{tag}: label_source must be one of {LABEL_SOURCES} (owner-confirmed labels only)")
        if it.get("split") not in SPLITS:
            errs.append(f"{tag}: split must be one of {SPLITS}")
        labels = it.get("labels", {})
        if not isinstance(labels, dict) or "category" not in labels:
            errs.append(f"{tag}: labels.category is required")
        elif set(labels) - LABEL_KEYS:
            errs.append(f"{tag}: unexpected label keys {sorted(set(labels) - LABEL_KEYS)}")
    for pair in doc.get("near_duplicates", []):
        if len(pair) != 2 or any(p not in ids for p in pair):
            errs.append(f"near_duplicates: {pair} names an unknown id")
    return errs


def leakage_groups(items: list, near_duplicates: list) -> list:
    """The leakage group of each item: its group, merged (union-find) with every group it shares a content hash, a PCM
    hash or a confirmed near-duplicate pair with. Whole leakage groups go to one split."""
    parent = {}

    def find(x):
        parent.setdefault(x, x)
        while parent[x] != x:
            parent[x] = parent[parent[x]]
            x = parent[x]
        return x

    def union(a, b):
        ra, rb = find(a), find(b)
        if ra != rb:
            parent[max(ra, rb)] = min(ra, rb)

    by_id = {it["id"]: it for it in items}
    for it in items:
        find(it["group"])
    for key in ("content_hash", "pcm_hash"):
        seen = {}
        for it in items:
            if it[key] in seen:
                union(it["group"], seen[it[key]])
            seen.setdefault(it[key], it["group"])
    for a, b in near_duplicates:
        union(by_id[a]["group"], by_id[b]["group"])
    return [find(it["group"]) for it in items]


def assign_splits(items: list, near_duplicates: list, fractions=(0.6, 0.2, 0.2), seed: int = 0) -> list:
    """'train', 'val' or 'test' per item. Whole leakage groups go to one split. Groups are dealt in a seeded order to
    the split that is furthest below its target share, measured per stratum the group contributes most to, so that
    each stratum is spread over the three splits. Deterministic for a seed."""
    lg = leakage_groups(items, near_duplicates)
    members = defaultdict(list)
    for i, g in enumerate(lg):
        members[g].append(i)
    rng = np.random.default_rng(seed)
    order = sorted(members)
    order = [order[k] for k in rng.permutation(len(order))]
    strata = [stratum(it["labels"]["category"]) or "unstratified" for it in items]
    per_stratum = defaultdict(lambda: Counter())
    assign = {}
    for g in order:
        main = Counter(strata[i] for i in members[g]).most_common(1)[0][0]
        have = per_stratum[main]
        n = sum(have.values()) + len(members[g])
        deficits = [(fractions[k] * n - have[SPLITS[k]], -k) for k in range(3)]
        best = SPLITS[-max(deficits)[1]]
        assign[g] = best
        for i in members[g]:
            per_stratum[strata[i]][best] += 1
    return [assign[g] for g in lg]


def audit(doc: dict) -> dict:
    """Split audit: counts per stratum and split, and every leakage across splits (must all be empty)."""
    items = doc["items"]
    nd = doc.get("near_duplicates", [])
    split_of = {it["id"]: it["split"] for it in items}
    report = {"items": len(items), "counts": {}, "leaks": [], "short_strata": [], "group_cap": []}
    by_group, by_content, by_pcm = defaultdict(set), defaultdict(set), defaultdict(set)
    per_group = Counter()
    for it in items:
        by_group[it["group"]].add(it["split"])
        by_content[it["content_hash"]].add(it["split"])
        by_pcm[it["pcm_hash"]].add(it["split"])
        per_group[it["group"]] += 1
        s = stratum(it["labels"]["category"]) or "unstratified"
        report["counts"].setdefault(s, Counter())[it["split"]] += 1
    for name, table in (("group", by_group), ("content_hash", by_content), ("pcm_hash", by_pcm)):
        for k, v in table.items():
            if len(v) > 1:
                report["leaks"].append(f"{name} {k} in {sorted(v)}")
    for a, b in nd:
        if split_of[a] != split_of[b]:
            report["leaks"].append(f"near-duplicate pair {a}/{b} in {split_of[a]} and {split_of[b]}")
    for s, c in report["counts"].items():
        if s in TARGETS and c["test"] < MIN_TEST_PER_STRATUM:
            report["short_strata"].append(f"{s}: {c['test']} test items (< {MIN_TEST_PER_STRATUM})")
    report["group_cap"] = [g for g, n in per_group.items() if n > MAX_PER_GROUP]
    report["counts"] = {s: dict(c) for s, c in report["counts"].items()}
    report["ok"] = not report["leaks"] and not report["group_cap"]
    return report


# ---- candidate proposal from the owner's own database (read-only) ------------------------------------------------

CANDIDATE_SQL = """
SELECT s.id, hex(s.content_hash), hex(s.audio_hash), COALESCE(s.pack_id, -s.folder_id), t.slug, l.source, l.confidence
FROM sample_files s
JOIN sample_labels l ON l.sample_id = s.id AND l.is_primary = 1 AND l.state = 'active'
JOIN taxonomy t ON t.id = l.taxon_id AND t.kind = 'category'
WHERE s.status = 'analysed' AND s.content_hash IS NOT NULL AND s.audio_hash IS NOT NULL
"""


def read_candidates(db_path: str) -> list:
    """Candidate rows from a Sonic Vault database opened read-only (SQLite URI mode=ro): (sample id, content hash,
    PCM hash, pack key, suggested category, label source, confidence). Reads no path, file name or pack name: the pack
    key is the pack's row id (or the folder's, negated, for samples outside a pack), turned into an opaque group id by
    group_id() with the owner's local secret before anything is written."""
    con = sqlite3.connect(f"file:{db_path}?mode=ro", uri=True)
    try:
        rows = con.execute(CANDIDATE_SQL).fetchall()
    finally:
        con.close()
    return [{"sample_id": r[0], "content_hash": "xxh3-128:" + r[1].lower(), "pcm_hash": "xxh3-128:" + r[2].lower(),
             "pack_key": str(r[3]), "category": r[4], "label_source": r[5], "confidence": r[6]} for r in rows]


def propose(rows: list, secret: bytes, targets: dict = TARGETS, oversample: float = 1.5, seed: int = 0) -> list:
    """A review queue (sample ids for the rapid review interface, F-01): per stratum about oversample x its target,
    at most MAX_PER_GROUP per group, least certain suggestions first (labels the owner already confirmed count as
    certain and are included first), and one copy per PCM hash. The queue stays on the Mac."""
    rng = np.random.default_rng(seed)
    seen_pcm, per_group = set(), Counter()
    by_stratum = defaultdict(list)
    for r in rows:
        s = stratum(r["category"] or "")
        if s is None:
            continue
        r = dict(r, group=group_id(secret, r["pack_key"]), stratum=s)
        r["priority"] = (0 if r["label_source"] in ("user_confirmed", "user_override") else 1,
                         -(1.0 - (r["confidence"] if r["confidence"] is not None else 0.0)), float(rng.random()))
        by_stratum[s].append(r)
    queue = []
    for s, want in targets.items():
        need = int(np.ceil(want * oversample))
        for r in sorted(by_stratum.get(s, []), key=lambda r: r["priority"]):
            if need <= 0:
                break
            if r["pcm_hash"] in seen_pcm or per_group[r["group"]] >= MAX_PER_GROUP:
                continue
            seen_pcm.add(r["pcm_hash"])
            per_group[r["group"]] += 1
            queue.append({"sample_id": r["sample_id"], "stratum": s, "group": r["group"]})
            need -= 1
    return queue


def build_manifest(confirmed: list, near_duplicates: list, created: str, taxonomy_version: str, seed: int = 0) -> dict:
    """The manifest from owner-confirmed rows ({content_hash, pcm_hash, labels, label_source, group, source_kind}),
    with opaque ids and leakage-free splits. Validated before it is returned."""
    items = []
    for k, r in enumerate(confirmed, start=1):
        items.append({"id": f"r{k:04d}", "content_hash": r["content_hash"], "pcm_hash": r["pcm_hash"], "labels": dict(r["labels"]),
                      "label_source": r["label_source"], "group": r["group"], "source_kind": r["source_kind"], "split": "train"})
    id_of = {r["content_hash"]: it["id"] for r, it in zip(confirmed, items)}
    pairs = [[id_of[a], id_of[b]] for a, b in near_duplicates if a in id_of and b in id_of]
    for it, s in zip(items, assign_splits(items, pairs, seed=seed)):
        it["split"] = s
    doc = {"refset_version": MANIFEST_VERSION, "created": created, "taxonomy_version": taxonomy_version, "items": items,
           "near_duplicates": pairs}
    errs = validate_manifest(doc)
    if errs:
        raise ValueError("; ".join(errs[:5]))
    return doc


def dumps(doc: dict) -> str:
    return json.dumps(doc, indent=1, sort_keys=True)
