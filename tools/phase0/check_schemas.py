#!/usr/bin/env python3
"""Phase 0 schema checks for Sonic Vault.

Proves that:
  1. schema/sonic_vault.sql loads into SQLite (FTS5, JSON1, triggers) with no foreign-key errors;
  2. the taxonomy seed loads; the integrity triggers fire (immutable recipes, protected user values);
  3. the spec §9 example searches run and use indexes (EXPLAIN QUERY PLAN), optionally at scale;
  4. every recipe in schema/examples/ validates (JSON Schema 2020-12 + semantic rules) and every
     recipe in schema/examples/invalid/ is rejected;
  5. canonical recipe hashing is stable and distinguishes the examples.

Exit status: 0 = all checks passed, 1 = a check failed, 2 = the checker itself could not run.
Usage: python3 tools/phase0/check_schemas.py [--scale N]
"""
from __future__ import annotations

import argparse
import hashlib
import json
import random
import sqlite3
import sys
import time
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SCHEMA_SQL = ROOT / "schema" / "sonic_vault.sql"
TAXONOMY = ROOT / "schema" / "taxonomy.json"
RECIPE_SCHEMA = ROOT / "schema" / "recipe.schema.json"
EXAMPLES = ROOT / "schema" / "examples"

NOW = "2026-11-30T14:00:00.000Z"
results: list[tuple[str, bool, str]] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    results.append((name, ok, detail))
    print(f"{'PASS' if ok else 'FAIL'}  {name}{('  — ' + detail) if detail else ''}")


# ----------------------------------------------------------------------------- database
def load_db() -> sqlite3.Connection:
    con = sqlite3.connect(":memory:")
    con.execute("PRAGMA foreign_keys = ON")
    con.executescript(SCHEMA_SQL.read_text(encoding="utf-8"))
    return con


def seed_taxonomy(con: sqlite3.Connection) -> dict[str, int]:
    tax = json.loads(TAXONOMY.read_text(encoding="utf-8"))
    ids: dict[str, int] = {}

    def add(kind: str, slug: str, name: str, parent: int | None, syn: list[str] | None, order: int) -> int:
        cur = con.execute(
            "INSERT INTO taxonomy(kind, parent_id, slug, name, synonyms, sort_order) VALUES (?,?,?,?,?,?)",
            (kind, parent, slug, name, json.dumps(syn) if syn else None, order))
        ids[f"{kind}:{slug}"] = cur.lastrowid
        return cur.lastrowid

    def walk(nodes, parent_id, prefix):
        for i, n in enumerate(nodes):
            slug = f"{prefix}.{n['slug']}" if prefix else n["slug"]
            nid = add("category", slug, n["name"], parent_id, n.get("syn"), i)
            walk(n.get("children", []), nid, slug)

    walk(tax["categories"], None, "")
    for i, c in enumerate(tax["characteristics"]):
        add("characteristic", c, c, None, None, i)
    for i, g in enumerate(tax["genres"]):
        add("genre", g, g, None, None, i)
    return ids


def seed_samples(con: sqlite3.Connection, ids: dict[str, int], n: int) -> None:
    """Synthetic library: n samples with features, resolved attributes and labels."""
    rnd = random.Random(1234)
    con.execute("INSERT INTO volumes(volume_uuid, name, state) VALUES (?, 'SAMPLES SSD', 'online')", (str(uuid.uuid4()),))
    con.execute("INSERT INTO libraries(uuid, name, volume_id, root_rel_path, added_at) VALUES (?, 'Main', 1, 'Samples', ?)",
                (str(uuid.uuid4()), NOW))
    con.execute("INSERT INTO folders(library_id, parent_id, name, rel_path, depth) VALUES (1, NULL, '', '', 0)")
    kinds = [
        ("category:drums.kick.909", "909_Kick", False), ("category:drums.snare.jungle", "Jungle_Snare", False),
        ("category:drums.hihat.closed", "Closed_Hat", False), ("category:bass.reese", "Reese_Bass", True),
        ("category:bass.sub", "Sub_Bass", True), ("category:instrument.pad", "Atmos_Pad", True),
        ("category:loop.drum", "Drum_Loop", False), ("category:loop.break", "Break", False),
    ]
    dark, punchy, atmos = ids["characteristic:dark"], ids["characteristic:punchy"], ids["characteristic:atmospheric"]
    rows_s, rows_f, rows_a, rows_l = [], [], [], []
    for i in range(1, n + 1):
        cat, stem, pitched = kinds[i % len(kinds)]
        is_loop = cat.startswith("category:loop")
        dur = rnd.randint(4000, 16000) if is_loop else rnd.randint(60, 4000)
        depth = rnd.choice([16, 24, 24, 32])
        ext = rnd.choice(["wav", "wav", "wav", "aiff", "flac"])
        rows_s.append((i, str(uuid.uuid4()), f"{stem}_{i:06d}.{ext}", f"{stem}_{i:06d}.{ext}", ext,
                       rnd.randint(10_000, 5_000_000), 1_700_000_000_000_000_000 + i, 44100, depth,
                       rnd.choice([1, 2]), dur, NOW, NOW))
        clipped = rnd.randint(1, 50) if rnd.random() < 0.02 else 0
        midi = rnd.randint(24, 60) if pitched else None
        bpm = rnd.uniform(120, 180) if is_loop else None
        rows_f.append((i, "features/1.0.0", NOW, rnd.uniform(-12, 0), clipped, rnd.uniform(0.5, 40),
                       rnd.uniform(200, 8000), midi, "ok" if pitched else "atonal", bpm,
                       "ok" if is_loop else "not_loop", rnd.uniform(0, 1.5)))
        if midi is not None:
            rows_a.append((i, "root_note", None, midi, "fused", 0.8, NOW))
        if bpm is not None:
            rows_a.append((i, "bpm", None, round(bpm, 1), "dsp", 0.9, NOW))
        rows_l.append((i, ids[cat], "fused", rnd.uniform(0.3, 0.99), 1, NOW))
        if rnd.random() < 0.3:
            rows_l.append((i, dark, "ai", rnd.uniform(0.5, 0.95), 0, NOW))
        if rnd.random() < 0.3:
            rows_l.append((i, punchy if not pitched else atmos, "ai", rnd.uniform(0.5, 0.95), 0, NOW))
    con.executemany("""INSERT INTO sample_files(id, uuid, library_id, folder_id, rel_path, filename, extension,
                         size_bytes, mtime_ns, sample_rate, bit_depth, channels, duration_ms, status, scan_stage,
                         first_seen_at, last_seen_at)
                       VALUES (?,?,1,1,?,?,?,?,?,?,?,?,?,'analysed',4,?,?)""", rows_s)
    con.executemany("""INSERT INTO sample_features(sample_id, algo_version, analysed_at, peak_dbfs, clipped_samples,
                         attack_ms, spectral_centroid_hz, detected_midi, pitch_gate, bpm, bpm_gate, stereo_width)
                       VALUES (?,?,?,?,?,?,?,?,?,?,?,?)""", rows_f)
    con.executemany("""INSERT INTO sample_attributes(sample_id, attr_key, value_text, value_num, source, confidence, updated_at)
                       VALUES (?,?,?,?,?,?,?)""", rows_a)
    con.executemany("""INSERT INTO sample_labels(sample_id, taxon_id, source, confidence, is_primary, updated_at)
                       VALUES (?,?,?,?,?,?)""", rows_l)
    con.commit()


EXAMPLE_QUERIES = {
    # spec §9 examples, written the way the query builder will generate them
    "drum loops 165-180 BPM": """
        SELECT s.id FROM sample_labels l
          JOIN sample_attributes a ON a.sample_id = l.sample_id AND a.attr_key = 'bpm'
          JOIN sample_files s ON s.id = l.sample_id
         WHERE l.taxon_id = :loop_drum AND l.state = 'active'
           AND a.value_num BETWEEN 165 AND 180""",
    "dark Reese bass in F#": """
        SELECT s.id FROM sample_labels l
          JOIN sample_labels c ON c.sample_id = l.sample_id AND c.taxon_id = :dark AND c.state = 'active'
          JOIN sample_attributes a ON a.sample_id = l.sample_id AND a.attr_key = 'root_note'
          JOIN sample_files s ON s.id = l.sample_id
         WHERE l.taxon_id = :reese AND l.state = 'active'
           AND CAST(a.value_num AS INTEGER) % 12 = 6""",
    "short punchy kicks under 300 ms": """
        SELECT s.id FROM sample_labels l
          JOIN sample_labels c ON c.sample_id = l.sample_id AND c.taxon_id = :punchy AND c.state = 'active'
          JOIN sample_files s ON s.id = l.sample_id
         WHERE l.taxon_id = :kick909 AND l.state = 'active' AND s.duration_ms < 300""",
    "all 24-bit WAV files": "SELECT id FROM sample_files WHERE extension = 'wav' AND bit_depth = 24",
    "samples containing clipping": "SELECT sample_id FROM sample_features WHERE clipped_samples > 0",
    "low-confidence review queue": """
        SELECT sample_id FROM sample_labels
         WHERE state = 'active' AND source IN ('ai','fused','filename','folder') AND confidence < 0.5
         ORDER BY confidence LIMIT 200""",
}


def query_params(ids: dict[str, int]) -> dict[str, int]:
    return {"loop_drum": ids["category:loop.drum"], "dark": ids["characteristic:dark"],
            "reese": ids["category:bass.reese"], "punchy": ids["characteristic:punchy"],
            "kick909": ids["category:drums.kick.909"]}


def check_database(scale: int) -> None:
    try:
        con = load_db()
    except sqlite3.Error as e:
        check("schema loads into SQLite", False, str(e))
        return
    check("schema loads into SQLite", True, f"SQLite {sqlite3.sqlite_version}")
    tables = [r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sample_fts%' AND name NOT LIKE 'sqlite_%'")]
    check("tables created", len(tables) >= 35, f"{len(tables)} tables")
    ids = seed_taxonomy(con)
    n_cat = sum(1 for k in ids if k.startswith("category:"))
    check("taxonomy seed loads", n_cat >= 80, f"{n_cat} categories, {sum(1 for k in ids if k.startswith('characteristic:'))} characteristics, {sum(1 for k in ids if k.startswith('genre:'))} genres")

    # --- trigger: recipes are immutable
    con.execute("INSERT INTO recipes(hash, schema_version, render_version, json, created_at) VALUES (?, '1.0.0', '0.1.0', '{}', ?)",
                (b"\x00" * 32, NOW))
    try:
        con.execute("UPDATE recipes SET json = '{\"x\":1}' WHERE id = 1")
        check("trigger: recipes are immutable", False, "UPDATE was allowed")
    except sqlite3.IntegrityError as e:
        check("trigger: recipes are immutable", "immutable" in str(e), str(e))

    # --- trigger: automatic source cannot overwrite user value
    seed_samples(con, ids, 8)
    con.execute("INSERT INTO sample_attributes(sample_id, attr_key, value_num, source, updated_at) VALUES (1, 'bpm', 174, 'user_override', ?)", (NOW,))
    try:
        con.execute("UPDATE sample_attributes SET value_num = 87, source = 'dsp' WHERE sample_id = 1 AND attr_key = 'bpm'")
        check("trigger: user values survive automatic rescans", False, "automatic overwrite was allowed")
    except sqlite3.IntegrityError as e:
        check("trigger: user values survive automatic rescans", True, str(e))
    con.execute("UPDATE sample_attributes SET value_num = 173, source = 'user_override' WHERE sample_id = 1 AND attr_key = 'bpm'")
    check("user can still edit their own value", con.execute("SELECT value_num FROM sample_attributes WHERE sample_id=1 AND attr_key='bpm'").fetchone()[0] == 173)

    # --- trigger: a label the user rejected is not re-added by automation
    taxon = con.execute("SELECT taxon_id FROM sample_labels WHERE sample_id = 2 AND is_primary = 1").fetchone()[0]
    con.execute("UPDATE sample_labels SET state = 'rejected', source = 'user_override' WHERE sample_id = 2 AND taxon_id = ?", (taxon,))
    try:
        con.execute("UPDATE sample_labels SET state = 'active', source = 'ai' WHERE sample_id = 2 AND taxon_id = ?", (taxon,))
        check("trigger: rejected labels stay rejected", False, "re-activation by AI was allowed")
    except sqlite3.IntegrityError as e:
        check("trigger: rejected labels stay rejected", True, str(e))

    # --- collections: deleting a folder never deletes samples or virtual samples
    con.execute("INSERT INTO recipes(hash, schema_version, render_version, json, created_at) VALUES (?, '1.0.0', '0.1.0', '{}', ?)", (b"\x01" * 32, NOW))
    con.execute("INSERT INTO virtual_samples(uuid, source_sample_id, recipe_id, name, created_at, updated_at) VALUES (?, 1, 2, 'Reese_F', ?, ?)", (str(uuid.uuid4()), NOW, NOW))
    con.execute("INSERT INTO collection_nodes(uuid, parent_id, kind, name, sort_key, created_at, updated_at) VALUES (?, NULL, 'song_project', 'Dark Jungle Track 001', 'a0', ?, ?)", (str(uuid.uuid4()), NOW, NOW))
    con.execute("INSERT INTO collection_nodes(uuid, parent_id, kind, name, sort_key, created_at, updated_at) VALUES (?, 1, 'folder', 'Bass', 'a0', ?, ?)", (str(uuid.uuid4()), NOW, NOW))
    con.execute("INSERT INTO collection_items(node_id, item_kind, sample_id, sort_key, added_at) VALUES (2, 'original', 1, 'a0', ?)", (NOW,))
    con.execute("INSERT INTO collection_items(node_id, item_kind, virtual_id, sort_key, added_at) VALUES (2, 'virtual', 1, 'a1', ?)", (NOW,))
    before = con.execute("SELECT (SELECT count(*) FROM sample_files), (SELECT count(*) FROM virtual_samples)").fetchone()
    con.execute("DELETE FROM collection_nodes WHERE id = 1")
    after = con.execute("SELECT (SELECT count(*) FROM sample_files), (SELECT count(*) FROM virtual_samples), (SELECT count(*) FROM collection_items)").fetchone()
    check("deleting a virtual folder keeps samples and virtual samples", before == after[:2] and after[2] == 0,
          f"samples/virtual before {before}, after {after[:2]}, items left {after[2]}")
    try:
        con.execute("INSERT INTO collection_items(node_id, item_kind, sample_id, virtual_id, sort_key, added_at) VALUES (1, 'original', 1, 1, 'z', ?)", (NOW,))
        check("collection item must reference exactly one thing", False)
    except sqlite3.IntegrityError:
        check("collection item must reference exactly one thing", True)

    fk = con.execute("PRAGMA foreign_key_check").fetchall()
    check("foreign_key_check clean", not fk, str(fk[:3]))
    ic = con.execute("PRAGMA integrity_check").fetchone()[0]
    check("integrity_check", ic == "ok", ic)

    # --- FTS5 contentless table accepts pre-tokenised names
    con.execute("INSERT INTO sample_fts(rowid, name, folders, pack, labels, tags, notes) VALUES (1, 'dark jungle reese bass f# fsharp 174 bpm_174', 'bass reese', 'tg jungle vol 1', 'bass reese dark', '', '')")
    hit = con.execute("SELECT rowid FROM sample_fts WHERE sample_fts MATCH 'reese AND fsharp'").fetchall()
    check("FTS5 search over sample names", hit == [(1,)], str(hit))
    con.close()

    # --- example searches on a synthetic library (index use + indicative timing)
    con = load_db()
    ids = seed_taxonomy(con)
    t0 = time.perf_counter()
    seed_samples(con, ids, scale)
    t_seed = time.perf_counter() - t0
    con.execute("ANALYZE")
    params = query_params(ids)
    print(f"      synthetic library: {scale:,} samples seeded in {t_seed:.1f} s")
    for name, sql in EXAMPLE_QUERIES.items():
        plan = " | ".join(r[3] for r in con.execute("EXPLAIN QUERY PLAN " + sql, params))
        uses_index = "USING INDEX" in plan or "USING COVERING INDEX" in plan or "USING INTEGER PRIMARY KEY" in plan or "USING PRIMARY KEY" in plan
        full_scan = any(p.startswith("SCAN s") or p == "SCAN sample_files" for p in plan.split(" | "))
        t0 = time.perf_counter()
        rows = con.execute(sql, params).fetchall()
        ms = (time.perf_counter() - t0) * 1000
        check(f"search: {name}", uses_index and not full_scan, f"{len(rows):,} rows in {ms:.1f} ms; plan: {plan}")
    con.close()


# ----------------------------------------------------------------------------- recipes
def canonical_json(obj) -> bytes:
    """Canonical form for hashing: sorted keys, no whitespace, UTF-8, shortest round-trip floats.
    (The C++ implementation must produce byte-identical output; cross-checked in Phase 3 tests.)"""
    return json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=False, allow_nan=False).encode("utf-8")


def recipe_hash(obj) -> str:
    return hashlib.sha256(canonical_json(obj)).hexdigest()


def semantic_errors(r: dict) -> list[str]:
    """Rules JSON Schema cannot express (docs/phase-0/09 §4)."""
    errs: list[str] = []
    src, reg = r["source"], r["region"]
    if not (0 <= reg["start_frame"] < reg["end_frame"] <= src["frames"]):
        errs.append(f"region {reg['start_frame']}..{reg['end_frame']} outside source 0..{src['frames']}")
    p = r["pitch"]
    if p.get("root_note") and p.get("target_note") is not None:
        if p["target_note"] - p["root_note"]["midi"] != p["transpose_semitones"]:
            errs.append("pitch: target_note - root_note.midi != transpose_semitones")
    if p.get("target_note") is not None and not p.get("root_note"):
        errs.append("pitch: target_note needs a root_note")
    t = r["time"]
    need = {"ratio": ["ratio"], "bpm_sync": ["source_bpm", "target_bpm"], "fit_frames": ["target_frames"]}.get(t["mode"], [])
    for k in need:
        if k not in t:
            errs.append(f"time: mode {t['mode']} needs {k}")
    pts = t.get("slice_points")   # schema 1.1 (ADR-0041)
    if pts is not None:
        if pts[0] != reg["start_frame"]:
            errs.append("time: the first slice point must be the region start")
        if any(b <= a for a, b in zip(pts, pts[1:])) or pts[-1] >= reg["end_frame"]:
            errs.append("time: slice points must be strictly ascending and inside the region")
    ids = [e["id"] for e in r["effects"]]
    if len(ids) != len(set(ids)):
        errs.append("effects: duplicate stage id")
    lp = r["loop"]
    if lp["enabled"]:
        if "start_frame" not in lp or "end_frame" not in lp:
            errs.append("loop: enabled loop needs start_frame and end_frame")
        elif not (reg["start_frame"] <= lp["start_frame"] < lp["end_frame"] <= reg["end_frame"]):
            errs.append("loop: points must satisfy region.start <= start < end <= region.end")
        elif lp.get("crossfade_frames", 0) > min(lp["start_frame"] - reg["start_frame"], (lp["end_frame"] - lp["start_frame"]) // 2) and lp.get("crossfade_frames", 0) > 0:
            errs.append("loop: crossfade longer than available pre-loop audio or half the loop")
    return errs


def check_recipes() -> None:
    try:
        from jsonschema import Draft202012Validator
    except ImportError:
        check("jsonschema available", False, "pip install jsonschema (see tools/phase0/requirements.txt)")
        return
    schema = json.loads(RECIPE_SCHEMA.read_text(encoding="utf-8"))
    Draft202012Validator.check_schema(schema)
    check("recipe schema is valid JSON Schema 2020-12", True)
    v = Draft202012Validator(schema)
    hashes = {}
    for f in sorted(EXAMPLES.glob("*.json")):
        r = json.loads(f.read_text(encoding="utf-8"))
        schema_errs = [e.message for e in v.iter_errors(r)]
        errs = schema_errs or semantic_errors(r)
        check(f"valid recipe accepted: {f.name}", not errs, "; ".join(errs[:3]))
        h = recipe_hash(r)
        again = recipe_hash(json.loads(canonical_json(r)))
        check(f"canonical hash stable: {f.name}", h == again, h[:16])
        hashes[f.name] = h
    check("each example recipe has a distinct hash", len(set(hashes.values())) == len(hashes))
    for f in sorted((EXAMPLES / "v1_1").glob("*.json")):   # schema 1.1: accepted now, and refused by the 1.0 schema
        r = json.loads(f.read_text(encoding="utf-8"))
        errs = [e.message for e in v.iter_errors(r)] or semantic_errors(r)
        check(f"valid 1.1 recipe accepted: {f.name}", not errs, "; ".join(errs[:3]))
        old = Draft202012Validator(json.loads((EXAMPLES / "v1_1" / "schema-1.0" / "recipe.schema.json").read_text(encoding="utf-8")))
        check(f"and refused by the 1.0 schema: {f.name}", any(old.iter_errors(r)))
    for f in sorted((EXAMPLES / "invalid").glob("*.json")):
        r = json.loads(f.read_text(encoding="utf-8"))
        schema_errs = [e.message for e in v.iter_errors(r)]
        errs = schema_errs or semantic_errors(r)
        check(f"invalid recipe rejected: {f.name}", bool(errs), ("schema: " if schema_errs else "semantic: ") + (errs[0][:110] if errs else "ACCEPTED"))


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--scale", type=int, default=20_000, help="synthetic library size for the search checks")
    args = ap.parse_args()
    try:
        check_database(args.scale)
        check_recipes()
    except Exception as e:  # the checker itself failed: ERROR, never PASS
        print(f"ERROR  checker crashed: {e!r}")
        return 2
    failed = [r for r in results if not r[1]]
    print(f"\n{len(results) - len(failed)} passed, {len(failed)} failed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
