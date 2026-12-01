"""schema/proposed/D-ml-registry-and-provenance.sql applies on top of schema 1 + migrations 0002-0007 the way
sv_db applies migrations (foreign keys off, one transaction, then a foreign key check), keeps existing rows
and leaves the user-protection triggers working."""
import glob
import os
import sqlite3
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PROPOSAL = os.path.join(ROOT, "schema", "proposed", "D-ml-registry-and-provenance.sql")


def current_schema(conn):
    conn.executescript(open(os.path.join(ROOT, "schema", "sonic_vault.sql")).read())
    for f in sorted(glob.glob(os.path.join(ROOT, "schema", "migrations", "*.sql"))):
        conn.executescript(open(f).read())


def apply_like_sv_db(conn, sql):
    conn.execute("PRAGMA foreign_keys = OFF")
    conn.execute("BEGIN")
    try:
        for stmt in _statements(sql):
            conn.execute(stmt)
        bad = conn.execute("SELECT count(*) FROM pragma_foreign_key_check").fetchone()[0]
        if bad:
            raise AssertionError("foreign key check failed")
        conn.execute("COMMIT")
    except Exception:
        conn.execute("ROLLBACK")
        raise
    finally:
        conn.execute("PRAGMA foreign_keys = ON")


def _statements(sql):
    buf = ""
    for line in sql.splitlines(keepends=True):
        if line.lstrip().startswith("--"):
            continue
        buf += line
        if sqlite3.complete_statement(buf):
            if buf.strip():
                yield buf
            buf = ""
    if buf.strip():
        raise AssertionError("trailing incomplete statement")


class TestSchemaProposal(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:", isolation_level=None)
        current_schema(self.db)
        now = "2026-12-01T00:00:00.000Z"
        # Rows that exist before the change: a (synthetic) sample with a stage row, and a model.
        self.db.execute("PRAGMA foreign_keys = ON")
        self.db.execute("INSERT INTO volumes (id, name) VALUES (1, 'Test volume')")
        self.db.execute("INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) "
                        "VALUES (1, 'lib-uuid', 'Test library', 1, 'lib', ?)", (now,))
        self.db.execute("INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, 'f', 'f', 0)")
        self.db.execute("INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, "
                        "size_bytes, mtime_ns, first_seen_at, last_seen_at) "
                        "VALUES (1, 's-uuid', 1, 1, 'f/tone.wav', 'tone.wav', 'wav', 100, 1, ?, ?)", (now, now))
        self.db.execute("INSERT INTO ml_models (name, version, role, sha256, licence, installed_at) "
                        "VALUES ('m', '1', 'embedding', ?, 'CC0-1.0', ?)", ("a" * 64, now))
        self.db.execute("INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at) "
                        "VALUES (1, 'pitch', 'pitch/1.0', 'complete', ?)", (now,))
        apply_like_sv_db(self.db, open(PROPOSAL).read())
        self.now = now

    def tearDown(self):
        self.db.close()

    def cols(self, table):
        return {r[1] for r in self.db.execute(f"PRAGMA table_info({table})")}

    def test_integrity(self):
        self.assertEqual(self.db.execute("PRAGMA integrity_check").fetchone()[0], "ok")
        self.assertEqual(self.db.execute("SELECT count(*) FROM pragma_foreign_key_check").fetchone()[0], 0)

    def test_registry_columns_and_defaults(self):
        self.assertTrue({"state", "origin", "code_licence", "weights_licence", "personal_only",
                         "preprocessing_version", "manifest_json", "verified_at"} <= self.cols("ml_models"))
        row = self.db.execute("SELECT state, origin, personal_only FROM ml_models WHERE name = 'm'").fetchone()
        self.assertEqual(row, ("installed", "user_file", 0))
        with self.assertRaises(sqlite3.IntegrityError):
            self.db.execute("UPDATE ml_models SET state = 'downloaded_automatically' WHERE name = 'm'")
        with self.assertRaises(sqlite3.IntegrityError):
            self.db.execute("UPDATE ml_models SET manifest_json = 'not json' WHERE name = 'm'")

    def test_calibrations(self):
        ins = ("INSERT INTO ml_calibrations (target, method, version, params_json, fitted_on, active, created_at) "
               "VALUES (?, 'temperature', ?, '{\"t\": 1.3}', 'split:abc', ?, ?)")
        self.db.execute(ins, ("head/category/1", "calibration/head/category/1", 1, self.now))
        self.db.execute(ins, ("head/category/1", "calibration/head/category/2", 0, self.now))
        with self.assertRaises(sqlite3.IntegrityError):          # one active calibrator per target
            self.db.execute(ins, ("head/category/1", "calibration/head/category/3", 1, self.now))
        with self.assertRaises(sqlite3.IntegrityError):
            self.db.execute("INSERT INTO ml_calibrations (target, method, version, params_json, fitted_on, created_at) "
                            "VALUES ('x', 'magic', 'v', '{}', 's', ?)", (self.now,))

    def test_training_runs(self):
        self.db.execute("INSERT INTO ml_training_runs (state, started_at) VALUES ('running', ?)", (self.now,))
        with self.assertRaises(sqlite3.IntegrityError):
            self.db.execute("INSERT INTO ml_training_runs (state, started_at) VALUES ('uploaded', ?)", (self.now,))

    def test_stage_table_rebuilt_with_rows_kept(self):
        self.assertEqual(self.db.execute("SELECT stage, version FROM analysis_stages").fetchall(), [("pitch", "pitch/1.0")])
        for stage in ("key", "tempo", "root_note", "octave_check", "polyphony", "embedding", "classify"):
            self.db.execute("INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at) VALUES (1, ?, 'v', 'complete', ?)",
                            (stage, self.now))
        with self.assertRaises(sqlite3.IntegrityError):
            self.db.execute("INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at) VALUES (1, 'bogus', 'v', 'complete', ?)",
                            (self.now,))
        with self.assertRaises(sqlite3.IntegrityError):          # the foreign key survived the rebuild
            self.db.execute("INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at) VALUES (99, 'key', 'v', 'complete', ?)",
                            (self.now,))
        self.db.execute("DELETE FROM sample_files WHERE id = 1")   # and so did ON DELETE CASCADE
        self.assertEqual(self.db.execute("SELECT count(*) FROM analysis_stages").fetchone()[0], 0)
        idx = {r[1] for r in self.db.execute("PRAGMA index_list(analysis_stages)")}
        self.assertIn("idx_stages_stage_version", idx)

    def test_user_protection_triggers_unchanged(self):
        names = {r[0] for r in self.db.execute("SELECT name FROM sqlite_master WHERE type = 'trigger'")}
        self.assertTrue({"trg_attr_protect_user", "trg_label_protect_user", "trg_recipes_immutable"} <= names)


if __name__ == "__main__":
    unittest.main()
