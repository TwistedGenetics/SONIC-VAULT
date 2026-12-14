"""Exports stored embeddings from a COPY of a Sonic Vault database for the reference-Mac benchmark (part B).

    python3 prototypes/similarity/export_embeddings.py --db PATH --model NAME --model-version V --out DIR
        [--preprocessing P] [--queries 1000] [--seed 7]

Writes, in --out, the files sv_similarity_bench index reads (the same format as export_vectors.py):
vectors.f16 (one row per stored embedding, ordered by embeddings.id), ids.i64 (the embeddings.id of each
row), query_ids.i64 (row numbers), query_vectors.f32, truth_top10.i64 (exact float32 top 10 over the
stored float16 vectors, each query excluding itself), and meta.json.

Safety rules (tested in test_export_embeddings.py on generated databases only):
* Read-only. The source database is never opened by SQLite: its bytes (and its -wal file, if any) are
  copied into a private temporary directory, and only the copy is opened. The temporary copy is removed
  afterwards. The source files are hashed before and after; if they changed while being copied (the
  application was writing), the export stops with an error. Run it with Sonic Vault closed.
* Nothing is sent anywhere: the script uses only local files (no network module is imported).
* Nothing from the library is read: only the embeddings and model tables; no file names, paths or tags.
  meta.json holds no path or file name (the source's SHA-256 digests are keyed by role: db, wal, shm).
* It refuses: a database at another schema than SCHEMA_VERSION (migration 11, embeddings per distinct
  audio), a file SQLite cannot read, one that fails PRAGMA integrity_check, a model that is not 'verified', i8 vectors, mixed
  dimensions or non-unit vectors, and an output directory inside the source database's directory.
* It is run on the owner's library only later, on his Mac, with his permission (REFERENCE-MAC-BENCHMARK-
  PLAN.md part B). Until then it runs on generated databases only.

Exit status: 0 done; 2 refused (the reason is printed); 3 the source changed while it was being read.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import sqlite3
import sys
import tempfile
import time

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

from vectors import BENCH_FORMAT, TopK   # noqa: E402

TOOL_VERSION = "export-embeddings/0.1-proto"
SCHEMA_VERSION = 11
REQUIRED_COLUMNS = {"id", "audio_hash", "model_id", "preprocessing_version", "segment", "dtype", "vector"}
CHUNK = 10_000


class Refused(Exception):
    pass


class SourceChanged(Exception):
    pass


def _sha256(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def source_files(db: str) -> dict[str, str]:
    """The database and its WAL files, keyed by role, so that no file name ends up in meta.json."""
    return {role: p for role, p in (("db", db), ("wal", db + "-wal"), ("shm", db + "-shm")) if os.path.exists(p)}


def fingerprint(db: str) -> dict:
    return {role: _sha256(p) for role, p in source_files(db).items()}


def _inside(path: str, folder: str) -> bool:
    path, folder = os.path.realpath(path), os.path.realpath(folder)
    return path == folder or path.startswith(folder + os.sep)


def check_schema(con: sqlite3.Connection) -> int:
    tables = {r[0] for r in con.execute("SELECT name FROM sqlite_master WHERE type = 'table'")}
    if "schema_migrations" not in tables or "embeddings" not in tables or "ml_models" not in tables:
        raise Refused("not a Sonic Vault database (schema_migrations, embeddings or ml_models missing)")
    version = con.execute("SELECT max(version) FROM schema_migrations").fetchone()[0]
    if version != SCHEMA_VERSION:
        raise Refused(f"schema version {version}; this tool reads schema {SCHEMA_VERSION} (embeddings per distinct audio) only")
    cols = {r[1] for r in con.execute("PRAGMA table_info(embeddings)")}
    if not REQUIRED_COLUMNS <= cols:
        raise Refused(f"embeddings table lacks {sorted(REQUIRED_COLUMNS - cols)} (not the schema {SCHEMA_VERSION} layout)")
    if "state" not in {r[1] for r in con.execute("PRAGMA table_info(ml_models)")}:
        raise Refused("ml_models has no state column (migration 10 missing)")
    return version


def export(db: str, model: str, model_version: str, out: str, preprocessing: str | None = None,
           queries: int = 1000, seed: int = 7) -> dict:
    if not os.path.isfile(db):
        raise Refused("the database is not a file")
    if _inside(out, os.path.dirname(os.path.abspath(db))):
        raise Refused("the output directory is inside the source database's directory; choose another")
    before = fingerprint(db)
    tmp = tempfile.mkdtemp(prefix="sv-e-export-")
    try:
        copy = os.path.join(tmp, "copy.sqlite")
        shutil.copyfile(db, copy)
        if os.path.exists(db + "-wal"):
            shutil.copyfile(db + "-wal", copy + "-wal")
        if fingerprint(db) != before:
            raise SourceChanged("the source database changed while it was being copied; close Sonic Vault and run again")
        con = sqlite3.connect(copy)
        try:
            if con.execute("PRAGMA integrity_check").fetchone()[0] != "ok":
                raise Refused("the copy fails PRAGMA integrity_check")
            version = check_schema(con)
            row = con.execute("SELECT id, state, sha256 FROM ml_models WHERE name = ? AND version = ?", (model, model_version)).fetchone()
            if row is None:
                raise Refused(f"no model {model} {model_version}")
            model_id, state, weights = row
            if state != "verified":
                raise Refused(f"model {model} {model_version} is in state {state!r}, not 'verified'")
            # Whole-source embeddings only: no segment and, with C2 1.2's region columns (migration 11 proposal),
            # no region. A schema without the region columns has whole-file rows only.
            cols = {r[1] for r in con.execute("PRAGMA table_info(embeddings)")}
            whole = "segment = -1" + (" AND region_start = -1" if "region_start" in cols else "")
            preps = [r[0] for r in con.execute(f"SELECT DISTINCT preprocessing_version FROM embeddings WHERE model_id = ? AND {whole}"
                                               " ORDER BY 1", (model_id,))]
            if preprocessing is None:
                if len(preps) != 1:
                    raise Refused(f"choose --preprocessing among {preps}" if preps else "no whole-file embeddings for this model")
                preprocessing = preps[0]
            elif preprocessing not in preps:
                raise Refused(f"no embeddings with preprocessing {preprocessing!r} (present: {preps})")
            n = con.execute(f"SELECT count(*) FROM embeddings WHERE model_id = ? AND preprocessing_version = ? AND {whole}",
                            (model_id, preprocessing)).fetchone()[0]
            if n < 2:
                raise Refused("fewer than two embeddings")
            os.makedirs(out, exist_ok=True)
            dim = None
            ids = np.empty(n, dtype="<i8")
            cur = con.execute(f"SELECT id, dtype, vector FROM embeddings WHERE model_id = ? AND preprocessing_version = ? AND {whole}"
                              " ORDER BY id", (model_id, preprocessing))
            with open(os.path.join(out, "vectors.f16"), "wb") as vf:
                for i, (eid, dtype, blob) in enumerate(cur):
                    if dtype == "f16":
                        v = np.frombuffer(blob, dtype="<f2")
                    elif dtype == "f32":
                        v = np.frombuffer(blob, dtype="<f4").astype("<f2")
                    else:
                        raise Refused(f"embedding {eid} has dtype {dtype!r}; only f16 and f32 are exported")
                    if dim is None:
                        dim = v.size
                    if v.size != dim or dim == 0:
                        raise Refused(f"embedding {eid} has {v.size} values, others {dim}")
                    norm = float(np.linalg.norm(v.astype(np.float64)))
                    if not np.isfinite(norm) or abs(norm - 1.0) > 1e-2:
                        raise Refused(f"embedding {eid} is not a unit vector (norm {norm:.4f})")
                    ids[i] = eid
                    vf.write(v.tobytes())
        except sqlite3.DatabaseError as e:                # a damaged or foreign file: the copy cannot be read
            raise Refused(f"the copy cannot be read as an SQLite database ({e})") from None
        finally:
            con.close()
        if fingerprint(db) != before:
            raise SourceChanged("the source database changed while it was being read; close Sonic Vault and run again")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    ids.tofile(os.path.join(out, "ids.i64"))
    X16 = np.memmap(os.path.join(out, "vectors.f16"), dtype="<f2", mode="r", shape=(n, dim))
    q = min(queries, n)
    qrows = np.sort(np.random.default_rng(seed).choice(n, q, replace=False)).astype("<i8")
    Q = np.asarray(X16[qrows], dtype=np.float32)
    top = TopK(qrows, 10)
    for first in range(0, n, CHUNK):
        top.update(Q, first, np.asarray(X16[first:first + CHUNK], dtype=np.float32))
    truth = top.result()[0].astype("<i8")
    del X16
    qrows.tofile(os.path.join(out, "query_ids.i64"))
    Q.astype("<f4").tofile(os.path.join(out, "query_vectors.f32"))
    truth.tofile(os.path.join(out, "truth_top10.i64"))
    meta = {"format": BENCH_FORMAT, "tool": TOOL_VERSION, "schema_version": version, "model": {"name": model, "version": model_version, "weights_sha256": weights},
            "preprocessing_version": preprocessing, "n": int(n), "dim": int(dim), "queries": int(q), "seed": seed,
            "source_sha256": before, "created_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            "note": "ids.i64 maps row numbers to embeddings.id; the bench's item ids are row numbers"}
    with open(os.path.join(out, "meta.json"), "w", encoding="utf-8") as f:
        json.dump(meta, f, indent=1)
    return meta


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--db", required=True)
    ap.add_argument("--model", required=True)
    ap.add_argument("--model-version", required=True)
    ap.add_argument("--preprocessing")
    ap.add_argument("--queries", type=int, default=1000)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--out", required=True)
    a = ap.parse_args(argv)
    try:
        meta = export(a.db, a.model, a.model_version, a.out, a.preprocessing, a.queries, a.seed)
    except Refused as e:
        print(f"REFUSED: {e}", file=sys.stderr)
        return 2
    except SourceChanged as e:
        print(f"ERROR: {e}", file=sys.stderr)
        return 3
    print(json.dumps({k: meta[k] for k in ("n", "dim", "queries", "preprocessing_version")}))
    return 0


if __name__ == "__main__":
    sys.exit(main())
