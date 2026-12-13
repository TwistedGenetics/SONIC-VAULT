"""Tests for export_embeddings.py, on generated databases only (schema 1 + migrations + proposal 11, with
the one column of Stream D's migration 10 it reads stubbed, and vectors from the mock C2 provider)."""
import glob
import hashlib
import os
import sqlite3
import sys
import tempfile
import unittest

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import export_embeddings as ee        # noqa: E402
import mock_embedding as me            # noqa: E402

ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
D10_STATE_STUB = ("ALTER TABLE ml_models ADD COLUMN state TEXT NOT NULL DEFAULT 'installed'"
                  " CHECK (state IN ('installed', 'verified', 'failed_checksum', 'refused_licence', 'removed'))")
N, DIM = 300, 64


def hexhash(i: int) -> str:
    return f"{((i + 1) * me.GOLDEN) & me.MASK64:016x}{i:016x}"


def provider():
    """Mock vectors; every tenth item is a planted near neighbour of the one before it."""
    return me.MockEmbeddingProvider(dim=DIM, plants={hexhash(i): me.Plant(base=hexhash(i - 1), t=0.2) for i in range(9, N, 10)})


def make_db(path: str, schema11: bool = True, version: int | None = None, wal: bool = False):
    """A generated database: N distinct audio hashes with mock embeddings for a verified model."""
    con = sqlite3.connect(path)
    if wal:
        con.execute("PRAGMA journal_mode = WAL")
    with open(os.path.join(ROOT, "schema", "sonic_vault.sql"), encoding="utf-8") as f:
        con.executescript(f.read())
    migrations = sorted(glob.glob(os.path.join(ROOT, "schema", "migrations", "*.sql")))
    for p in migrations:
        with open(p, encoding="utf-8") as f:
            con.executescript(f.read())
    last = int(os.path.basename(migrations[-1])[:4])
    if schema11:
        con.execute(D10_STATE_STUB)
        with open(os.path.join(ROOT, "schema", "proposed", "E-near-duplicates.sql"), encoding="utf-8") as f:
            con.executescript(f.read())
        last = 11
    for v in range(2, (version or last) + 1):
        con.execute("INSERT INTO schema_migrations (version, name, checksum, applied_at) VALUES (?, ?, 'x', 't')", (v, f"m{v:04d}"))
    if not schema11:
        con.commit()
        return con
    con.execute("INSERT INTO ml_models (id, name, version, role, sha256, licence, installed_at, state)"
                " VALUES (1, 'mock', '1.0', 'embedding', ?, 'LicenseRef-test', 't', 'verified'),"
                " (2, 'other', '1.0', 'embedding', ?, 'LicenseRef-test', 't', 'installed')", ("0" * 64, "1" * 64))
    p = provider()
    for i in range(N):
        v = p.vector(hexhash(i))
        blob = v.astype("<f2").tobytes() if i % 7 else v.astype("<f4").tobytes()   # some stored as f32
        con.execute("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, dtype, vector, created_at)"
                    " VALUES (?, 1, 'mock-preproc-1', ?, ?, 't')", (bytes.fromhex(hexhash(i)), "f16" if i % 7 else "f32", blob))
    # C2 1.2: an embedding of a region of item 0 (another input of the same audio). The export takes whole
    # sources only, so it must leave this row out (meta n stays N).
    con.execute("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, region_start, region_frames, decoder, dtype,"
                " vector, created_at) VALUES (?, 1, 'mock-preproc-1', 0, 4410, 'dr_wav/0.14.7', 'f16', ?, 't')",
                (bytes.fromhex(hexhash(0)), p.vector(hexhash(1)).astype("<f2").tobytes()))
    con.commit()
    return con


def files_and_hashes(folder: str) -> dict:
    out = {}
    for name in sorted(os.listdir(folder)):
        with open(os.path.join(folder, name), "rb") as f:
            out[name] = hashlib.sha256(f.read()).hexdigest()
    return out


class ExportTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="sv-e-export-test-")
        self.src_dir = os.path.join(self.tmp.name, "library-data")
        self.out = os.path.join(self.tmp.name, "out")
        os.makedirs(self.src_dir)
        self.db = os.path.join(self.src_dir, "library.svdb")

    def tearDown(self):
        self.tmp.cleanup()

    def test_export_matches_an_independent_brute_force_and_leaves_the_source_untouched(self):
        make_db(self.db).close()
        before = files_and_hashes(self.src_dir)
        meta = ee.export(self.db, "mock", "1.0", self.out, queries=50, seed=3)
        self.assertEqual(files_and_hashes(self.src_dir), before)          # same files, same bytes
        self.assertEqual((meta["n"], meta["dim"], meta["queries"], meta["preprocessing_version"]), (N, DIM, 50, "mock-preproc-1"))
        # No path or file name of the source in the output (the digests are keyed by role).
        self.assertEqual(set(meta["source_sha256"]), {"db"})
        self.assertEqual((meta["format"], meta["tool"]), ("sv-e-bench-vectors/1", "export-embeddings/0.1-proto"))
        with open(os.path.join(self.out, "meta.json"), encoding="utf-8") as f:
            text = f.read()
        for part in (self.tmp.name, "library-data", "library.svdb", os.sep + "tmp"):
            self.assertNotIn(part, text)
        # The vectors, in embeddings.id order, as float16 (f32 rows converted).
        p = provider()
        expected = np.stack([p.vector(hexhash(i)) for i in range(N)]).astype("<f2")
        got = np.fromfile(os.path.join(self.out, "vectors.f16"), dtype="<f2").reshape(N, DIM)
        np.testing.assert_array_equal(got, expected)
        np.testing.assert_array_equal(np.fromfile(os.path.join(self.out, "ids.i64"), dtype="<i8"), np.arange(1, N + 1))
        # Ground truth, recomputed here by a full sort.
        qrows = np.fromfile(os.path.join(self.out, "query_ids.i64"), dtype="<i8")
        truth = np.fromfile(os.path.join(self.out, "truth_top10.i64"), dtype="<i8").reshape(-1, 10)
        X = expected.astype(np.float32)
        for k, q in enumerate(qrows):
            s = X @ X[q]
            s[q] = -np.inf
            np.testing.assert_array_equal(truth[k], np.argsort(-s, kind="stable")[:10])
        for k, q in enumerate(qrows):                                     # planted pairs: rows 10k+8 and 10k+9
            if q % 10 == 8:
                self.assertIn(q + 1, truth[k])
            elif q % 10 == 9:
                self.assertIn(q - 1, truth[k])

    def test_wal_source_with_a_live_writer_is_read_from_a_copy(self):
        # The source is in WAL mode, a writer holds it open, and its last committed rows are only in -wal.
        writer = make_db(self.db, wal=True)
        writer.execute("PRAGMA wal_autocheckpoint = 0")
        writer.execute("DELETE FROM embeddings WHERE id > 290")          # committed, not checkpointed
        writer.commit()
        self.assertTrue(os.path.exists(self.db + "-wal"))
        before = files_and_hashes(self.src_dir)
        meta = ee.export(self.db, "mock", "1.0", self.out, queries=20)
        self.assertEqual(meta["n"], 290)                                  # sees the committed state in -wal
        self.assertEqual(files_and_hashes(self.src_dir), before)          # db, -wal, -shm: unchanged
        writer.close()

    def test_refuses_the_wrong_schema(self):
        cases = {"old.svdb": dict(schema11=False), "newer.svdb": dict(version=12)}
        for name, kw in cases.items():
            path = os.path.join(self.src_dir, name)
            make_db(path, **kw).close()
            with self.subTest(name):
                self.assertEqual(ee.main(["--db", path, "--model", "mock", "--model-version", "1.0", "--out", self.out]), 2)
        other = os.path.join(self.src_dir, "other.sqlite")
        sqlite3.connect(other).execute("CREATE TABLE t (x)").connection.close()
        self.assertEqual(ee.main(["--db", other, "--model", "mock", "--model-version", "1.0", "--out", self.out]), 2)
        self.assertFalse(os.path.exists(os.path.join(self.out, "vectors.f16")))

    def test_other_refusals(self):
        con = make_db(self.db)
        with self.assertRaises(ee.Refused):                               # a model that is not verified
            ee.export(self.db, "other", "1.0", self.out)
        with self.assertRaises(ee.Refused):                               # an unknown model
            ee.export(self.db, "mock", "9.9", self.out)
        with self.assertRaises(ee.Refused):                               # output inside the source's directory
            ee.export(self.db, "mock", "1.0", os.path.join(self.src_dir, "export"))
        con.execute("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, dtype, vector, created_at)"
                    " VALUES (?, 1, 'mock-preproc-1', 'i8', x'00', 't')", (bytes(16),))
        con.commit()
        con.close()
        with self.assertRaisesRegex(ee.Refused, "dtype 'i8'"):            # i8 vectors are not exported
            ee.export(self.db, "mock", "1.0", self.out)

    def add_row(self, preprocessing: str, vector: np.ndarray, i: int):
        con = sqlite3.connect(self.db)
        con.execute("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, dtype, vector, created_at)"
                    " VALUES (?, 1, ?, 'f16', ?, 't')", (bytes([0xEE]) + bytes(14) + bytes([i]), preprocessing, vector.astype("<f2").tobytes()))
        con.commit()
        con.close()

    def test_vector_refusals(self):
        unit = np.zeros(DIM, dtype=np.float32)
        unit[0] = 1.0
        make_db(self.db).close()
        self.add_row("mock-preproc-1", unit[:DIM // 2], 1)                # another dimension
        with self.assertRaisesRegex(ee.Refused, "has 32 values, others 64"):
            ee.export(self.db, "mock", "1.0", self.out)
        os.remove(self.db)
        make_db(self.db).close()
        self.add_row("mock-preproc-1", 2 * unit, 2)                       # not a unit vector
        with self.assertRaisesRegex(ee.Refused, "not a unit vector"):
            ee.export(self.db, "mock", "1.0", self.out)
        os.remove(self.db)
        make_db(self.db).close()
        self.add_row("mock-preproc-2", unit, 3)                           # two preprocessing versions
        self.add_row("mock-preproc-2", -unit, 4)
        with self.assertRaisesRegex(ee.Refused, "choose --preprocessing"):
            ee.export(self.db, "mock", "1.0", self.out)
        self.assertEqual(ee.export(self.db, "mock", "1.0", self.out, preprocessing="mock-preproc-1", queries=5)["n"], N)
        self.assertEqual(ee.export(self.db, "mock", "1.0", self.out, preprocessing="mock-preproc-2", queries=2)["n"], 2)
        with self.assertRaisesRegex(ee.Refused, "no embeddings with preprocessing"):
            ee.export(self.db, "mock", "1.0", self.out, preprocessing="mock-preproc-3")

    def test_damaged_or_foreign_files_are_refused_and_left_alone(self):
        make_db(self.db).close()
        con = sqlite3.connect(self.db)
        root = con.execute("SELECT rootpage FROM sqlite_master WHERE name = 'idx_embeddings_model'").fetchone()[0]
        page = con.execute("PRAGMA page_size").fetchone()[0]
        con.close()
        with open(self.db, "r+b") as f:                                   # damage the end of an index page
            f.seek(root * page - 40)
            tail = f.read(40)
            f.seek(root * page - 40)
            f.write(bytes(b ^ 0x55 for b in tail))
        noise = os.path.join(self.src_dir, "noise.bin")                   # not an SQLite file at all
        with open(noise, "wb") as f:
            f.write(np.random.default_rng(1).bytes(8192))
        before = files_and_hashes(self.src_dir)
        for path in (self.db, noise):
            with self.subTest(path=os.path.basename(path)):
                self.assertEqual(ee.main(["--db", path, "--model", "mock", "--model-version", "1.0", "--out", self.out]), 2)
                self.assertFalse(os.path.exists(os.path.join(self.out, "vectors.f16")))
        self.assertEqual(files_and_hashes(self.src_dir), before)

    def test_uses_no_network_module(self):
        with open(os.path.join(HERE, "export_embeddings.py"), encoding="utf-8") as f:
            src = f.read()
        for module in ("socket", "urllib", "http", "requests", "ftplib", "smtplib", "ssl", "subprocess"):
            self.assertNotIn(f"import {module}", src)
            self.assertNotIn(f"from {module}", src)


if __name__ == "__main__":
    unittest.main()
