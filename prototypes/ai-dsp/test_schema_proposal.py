"""schema/proposed/D-ml-registry-and-provenance.sql applies on top of schema 1 + migrations 0002-0007 the way
sv_db applies migrations (foreign keys off, one transaction, then a foreign key check), keeps existing rows
and leaves the user-protection triggers working; and it applies with Stream B's and Stream E's proposals in
every order (TestWithOtherProposals)."""
import glob
import itertools
import os
import sqlite3
import subprocess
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


def seed(db, now):
    """Rows that exist before the change: a (synthetic) sample with a stage row, and a model."""
    db.execute("PRAGMA foreign_keys = ON")
    db.execute("INSERT INTO volumes (id, name) VALUES (1, 'Test volume')")
    db.execute("INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) "
               "VALUES (1, 'lib-uuid', 'Test library', 1, 'lib', ?)", (now,))
    db.execute("INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, 'f', 'f', 0)")
    db.execute("INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, "
               "size_bytes, mtime_ns, first_seen_at, last_seen_at) "
               "VALUES (1, 's-uuid', 1, 1, 'f/tone.wav', 'tone.wav', 'wav', 100, 1, ?, ?)", (now, now))
    db.execute("INSERT INTO ml_models (name, version, role, sha256, licence, installed_at) "
               "VALUES ('m', '1', 'embedding', ?, 'CC0-1.0', ?)", ("a" * 64, now))
    db.execute("INSERT INTO analysis_stages (sample_id, stage, version, state, updated_at) "
               "VALUES (1, 'pitch', 'pitch/1.0', 'complete', ?)", (now,))


class TestSchemaProposal(unittest.TestCase):
    def setUp(self):
        self.db = sqlite3.connect(":memory:", isolation_level=None)
        current_schema(self.db)
        now = "2026-12-01T00:00:00.000Z"
        seed(self.db, now)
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
                         "declared_preprocessing", "manifest_json", "verified_at"} <= self.cols("ml_models"))
        self.assertNotIn("preprocessing_version", self.cols("ml_models"))   # the per-row version is the authority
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

    def test_embeddings_left_to_migration_11(self):
        # The lead's decision (14 December 2026): migration 11 (Stream E) is the single definition of embeddings,
        # including the C2 1.2 identity columns; this proposal does not touch the table.
        ref = sqlite3.connect(":memory:")
        current_schema(ref)
        before = ref.execute("SELECT sql FROM sqlite_master WHERE name = 'embeddings'").fetchone()
        ref.close()
        after = self.db.execute("SELECT sql FROM sqlite_master WHERE name = 'embeddings'").fetchone()
        self.assertEqual(after, before)
        self.assertNotIn("embeddings", "\n".join(s for s in _statements(open(PROPOSAL).read())))

    def test_user_protection_triggers_unchanged(self):
        names = {r[0] for r in self.db.execute("SELECT name FROM sqlite_master WHERE type = 'trigger'")}
        self.assertTrue({"trg_attr_protect_user", "trg_label_protect_user", "trg_recipes_immutable"} <= names)


# Other streams' proposals that are allocated migration numbers next to this one (migration register): Stream B's
# (9) and Stream E's (11), at the commits Stream D reviewed (E re-pinned to 567fd3f on 14 December 2026: C2 1.2 columns). Each is read from this tree when the lead has
# integrated it (schema/proposed/ or schema/migrations/), otherwise from the pinned commit with `git show`.
# A shallow clone without those commits skips these tests with the reason, unless SV_REQUIRE_OTHER_PROPOSALS=1
# makes a missing proposal a failure.
OTHER_PROPOSALS = {"B": ("B-organisation.sql", "1450e9b", 9), "E": ("E-near-duplicates.sql", "567fd3f", 11)}


def other_proposal(key):
    """(SQL, where it came from), (None, why not) or (None, 'integrated') once the lead has made it a migration
    (current_schema() then applies it already, and the order question no longer arises)."""
    name, commit, number = OTHER_PROPOSALS[key]
    if glob.glob(os.path.join(ROOT, "schema", "migrations", f"{number:04d}_*.sql")):
        return None, "integrated"
    path = os.path.join(ROOT, "schema", "proposed", name)
    if os.path.isfile(path):
        with open(path) as f:
            return f.read(), path
    try:
        out = subprocess.run(["git", "-C", ROOT, "show", f"{commit}:schema/proposed/{name}"], capture_output=True, text=True,
                             check=True, timeout=30)
        return out.stdout, f"{commit}:schema/proposed/{name}"
    except (OSError, subprocess.SubprocessError):
        return None, f"{name} is neither in this tree nor at commit {commit} (shallow clone?)"


class TestWithOtherProposals(unittest.TestCase):
    """Migration 10 with Stream B's 9 and Stream E's 11, applied in every order onto a database with rows."""

    @classmethod
    def setUpClass(cls):
        cls.sql, cls.where = {"D": open(PROPOSAL).read()}, {}
        for k in OTHER_PROPOSALS:
            cls.sql[k], cls.where[k] = other_proposal(k)

    def need(self, *keys):
        integrated = [k for k in keys if self.where[k] == "integrated"]
        if integrated:
            self.skipTest(f"proposals {integrated} are already migrations")
        missing = [self.where[k] for k in keys if self.sql[k] is None]
        if missing:
            if os.environ.get("SV_REQUIRE_OTHER_PROPOSALS") == "1":
                self.fail("; ".join(missing))
            self.skipTest("; ".join(missing))

    def apply(self, order):
        db = sqlite3.connect(":memory:", isolation_level=None)
        current_schema(db)
        seed(db, "2026-12-01T00:00:00.000Z")
        for k in order:
            apply_like_sv_db(db, self.sql[k])
        self.assertEqual(db.execute("PRAGMA integrity_check").fetchone()[0], "ok", order)
        self.assertEqual(db.execute("SELECT count(*) FROM pragma_foreign_key_check").fetchone()[0], 0, order)
        return db

    def test_10_and_11_in_either_order(self):
        self.need("E")
        for order in (("D", "E"), ("E", "D")):
            with self.subTest(order=order):
                db = self.apply(order)
                cols = lambda t: {r[1] for r in db.execute(f"PRAGMA table_info({t})")}
                # The per-row preprocessing version (11) is the authority; the model row only declares one (10).
                self.assertTrue({"audio_hash", "model_id", "preprocessing_version", "segment"} <= cols("embeddings"))
                self.assertIn("preprocessing_version", cols("ann_indexes"))
                self.assertIn("declared_preprocessing", cols("ml_models"))
                self.assertNotIn("preprocessing_version", cols("ml_models"))
                self.assertEqual(db.execute("SELECT count(*) FROM analysis_stages").fetchone()[0], 1)
                db.close()

    def test_9_10_and_11_in_every_order(self):
        # The lead's decision of 14 December 2026: the chain is numbered and applied in order (9 B, 10 D, 11 E), and 11
        # depends on 10 (E's trigger trg_embeddings_verified_model reads ml_models.state, added here). Every permutation
        # is still applied. The assigned order applies with integrity ok and no foreign-key violation; 11 before both 9
        # and 10 fails exactly where B's table rename makes SQLite re-parse that trigger; the other four apply.
        self.need("B", "E")
        for order in itertools.permutations("BDE"):
            with self.subTest(order=order):
                if order == ("E", "B", "D"):
                    with self.assertRaises(sqlite3.OperationalError) as ctx:
                        self.apply(order)
                    self.assertEqual(str(ctx.exception), "error in trigger trg_embeddings_verified_model: no such column: state")
                else:
                    self.apply(order).close()

    def test_the_assigned_order_9_10_11(self):
        self.need("B", "E")
        db = self.apply(("B", "D", "E"))          # apply() checks integrity_check == ok and no foreign-key violation
        cols = lambda t: {r[1] for r in db.execute(f"PRAGMA table_info({t})")}
        self.assertTrue({"region_start", "region_frames", "decoder"} <= cols("embeddings"))   # C2 1.2 storage, in 11 only
        self.assertIn("state", cols("ml_models"))
        db.close()


if __name__ == "__main__":
    unittest.main()
