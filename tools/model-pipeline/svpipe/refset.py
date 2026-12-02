"""The D-14 reference set: about 500 owner-confirmed samples with labels, grouped by source pack or synthesis
family, split into train, validation and test without duplicate or near-duplicate leakage.

File format (JSON, written by the owner's review tooling; this module only reads it):
    {"refset_version": 1,
     "items": [{"id": "r0001",                 opaque id; reports use only this and the hash
                "content_hash": "<xxh3-128 hex>",
                "path": "relative/path.wav",    relative to an audio root given at run time; never reported
                "labels": {"category": "drums.kick", ...},
                "group": "pack-or-family id",
                "filename_evidence": "drums.kick" or null   what the name parser said (for D-13's filename runs)
               }, ...],
     "near_duplicates": [["r0001", "r0007"], ...]}   pairs the owner or Stream E marked as (near) duplicates
"""
from __future__ import annotations

import hashlib
import json
from dataclasses import dataclass, field

import numpy as np


@dataclass
class Item:
    id: str
    content_hash: str
    path: str
    labels: dict
    group: str
    filename_evidence: str | None = None


@dataclass
class RefSet:
    items: list
    near_duplicates: list = field(default_factory=list)
    file_sha256: str = ""

    def labels(self, key: str) -> list:
        return [it.labels.get(key) for it in self.items]


def load(path: str) -> RefSet:
    with open(path, "rb") as f:
        raw = f.read()
    doc = json.loads(raw)
    if doc.get("refset_version") != 1:
        raise ValueError("refset_version must be 1")
    items, ids = [], set()
    for d in doc.get("items", []):
        it = Item(d["id"], d["content_hash"], d["path"], dict(d.get("labels", {})), str(d["group"]), d.get("filename_evidence"))
        if it.id in ids:
            raise ValueError(f"duplicate id {it.id}")
        if not it.path or it.path.startswith("/") or ".." in it.path.split("/"):
            raise ValueError(f"{it.id}: path must be relative to the audio root")
        ids.add(it.id)
        items.append(it)
    nd = [tuple(p) for p in doc.get("near_duplicates", [])]
    for a, b in nd:
        if a not in ids or b not in ids:
            raise ValueError(f"near-duplicate pair names an unknown id: {a}, {b}")
    return RefSet(items, nd, hashlib.sha256(raw).hexdigest())


def leakage_groups(rs: RefSet) -> list:
    """Group id per item after merging groups linked by near-duplicate pairs or identical content hashes
    (union-find), so a pair can never straddle two splits."""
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

    gid = {it.id: "g:" + it.group for it in rs.items}
    by_hash = {}
    for it in rs.items:
        find(gid[it.id])
        if it.content_hash in by_hash:
            union(gid[it.id], gid[by_hash[it.content_hash]])
        by_hash.setdefault(it.content_hash, it.id)
    for a, b in rs.near_duplicates:
        union(gid[a], gid[b])
    return [find(gid[it.id]) for it in rs.items]


def grouped_split(rs: RefSet, fractions=(0.6, 0.2, 0.2), seed: int = 0) -> list:
    """'train', 'val' or 'test' per item; whole leakage groups go to one split (deterministic for a seed)."""
    groups = leakage_groups(rs)
    uniq = sorted(set(groups))
    rng = np.random.default_rng(seed)
    order = list(rng.permutation(len(uniq)))
    sizes = {g: groups.count(g) for g in uniq}
    total = len(groups)
    assign, acc = {}, 0
    for k in order:
        g = uniq[k]
        share = acc / total
        assign[g] = "train" if share < fractions[0] else ("val" if share < fractions[0] + fractions[1] else "test")
        acc += sizes[g]
    return [assign[g] for g in groups]
