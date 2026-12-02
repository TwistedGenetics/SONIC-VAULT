"""Applies schema/proposed/E-near-duplicates.sql on top of the current schema (schema 1 + every file in
schema/migrations/, in order) in a fresh in-memory SQLite database, with existing data, and checks the
result. Uses Python's sqlite3; the C++ check through sv_db's migration runner is the lead's at
integration (the proposal has no migration number)."""
import glob
import os
import re
import sqlite3
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PROPOSAL = os.path.join(ROOT, "schema", "proposed", "E-near-duplicates.sql")


def current_schema() -> sqlite3.Connection:
    con = sqlite3.connect(":memory:")
    con.execute("PRAGMA foreign_keys = ON")
    with open(os.path.join(ROOT, "schema", "sonic_vault.sql"), encoding="utf-8") as f:
        con.executescript(f.read())
    for path in sorted(glob.glob(os.path.join(ROOT, "schema", "migrations", "*.sql"))):
        with open(path, encoding="utf-8") as f:
            con.executescript(f.read())
    return con


def h(n: int) -> bytes:
    return bytes([n]) * 16


def add_samples(con, n):
    con.execute("INSERT INTO volumes (id, name) VALUES (1, 'Synthetic')")
    con.execute("INSERT INTO libraries (id, uuid, name, volume_id, root_rel_path, added_at) VALUES (1, 'lib-1', 'Generated', 1, '', '2026-12-01T00:00:00Z')")
    con.execute("INSERT INTO folders (id, library_id, name, rel_path, depth) VALUES (1, 1, '', '', 0)")
    for i in range(1, n + 1):
        con.execute("INSERT INTO sample_files (id, uuid, library_id, folder_id, rel_path, filename, extension, size_bytes, mtime_ns,"
                    " content_hash, audio_hash, first_seen_at, last_seen_at) VALUES (?, ?, 1, 1, ?, ?, 'wav', 100, 1, ?, ?, 't', 't')",
                    (i, f"s-{i}", f"tone-{i}.wav", f"tone-{i}.wav", h(100 + i), h(i)))


class ProposalTests(unittest.TestCase):
    def setUp(self):
        self.con = current_schema()
        add_samples(self.con, 4)
        # existing hash groups made before the proposal
        self.con.execute("INSERT INTO duplicate_groups (id, kind, created_at) VALUES (1, 'exact', 't')")
        self.con.executemany("INSERT INTO duplicate_members (group_id, sample_id, relation) VALUES (1, ?, 'identical')", [(1,), (2,)])
        self.con.commit()
        with open(PROPOSAL, encoding="utf-8") as f:
            self.con.executescript(f.read())

    def test_existing_data_is_kept_and_integrity_holds(self):
        self.assertEqual(self.con.execute("SELECT kind, method_version, threshold, representative_id FROM duplicate_groups").fetchall(),
                         [("exact", None, None, None)])
        self.assertEqual(self.con.execute("SELECT count(*) FROM duplicate_members").fetchone()[0], 2)
        self.assertEqual(self.con.execute("PRAGMA integrity_check").fetchone()[0], "ok")
        self.assertEqual(self.con.execute("PRAGMA foreign_key_check").fetchall(), [])

    def test_near_group_with_provenance(self):
        self.con.execute("INSERT INTO duplicate_groups (id, kind, created_at, method_version, threshold, representative_id)"
                         " VALUES (2, 'near', 't', 'near-duplicate/0.1-proto', 0.875, 3)")
        self.con.execute("INSERT INTO duplicate_members (group_id, sample_id, score, relation) VALUES (2, 3, 1.0, NULL), (2, 4, 0.93, 'encoding')")
        with self.assertRaises(sqlite3.IntegrityError):
            self.con.execute("INSERT INTO duplicate_groups (kind, created_at, representative_id) VALUES ('near', 't', 999)")

    def _decide(self, lo, hi, decision="not_duplicate", at="2026-12-01T10:00:00Z"):
        self.con.execute("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at)"
                         " VALUES (?, ?, ?, 'near-duplicate/0.1-proto', 0.99, ?)", (lo, hi, decision, at))

    def test_decision_applies_to_the_samples_with_that_audio(self):
        self._decide(h(3), h(4))
        self.assertEqual(self.con.execute("SELECT sample_a, sample_b, decision FROM near_duplicate_decision_state").fetchall(),
                         [(3, 4, "not_duplicate")])
        # the file is moved and renamed: same audio, the decision still applies
        self.con.execute("UPDATE sample_files SET rel_path = 'moved/x.wav', filename = 'x.wav' WHERE id = 4")
        self.assertEqual(len(self.con.execute("SELECT * FROM near_duplicate_decision_state").fetchall()), 1)
        # the audio changes: the decision no longer applies to it (it is kept as history)
        self.con.execute("UPDATE sample_files SET audio_hash = ? WHERE id = 4", (h(40),))
        self.assertEqual(self.con.execute("SELECT * FROM near_duplicate_decision_state").fetchall(), [])
        self.assertEqual(self.con.execute("SELECT count(*) FROM near_duplicate_decisions").fetchone()[0], 1)

    def test_history_rules(self):
        self._decide(h(1), h(3))
        with self.assertRaises(sqlite3.IntegrityError):                  # one active decision per pair
            self._decide(h(1), h(3), "confirmed_duplicate", "2026-12-02T00:00:00Z")
        with self.assertRaises(sqlite3.IntegrityError):                  # pairs are stored in order
            self._decide(h(3), h(1))
        with self.assertRaises(sqlite3.IntegrityError):
            self.con.execute("DELETE FROM near_duplicate_decisions")
        with self.assertRaises(sqlite3.IntegrityError):
            self.con.execute("UPDATE near_duplicate_decisions SET decision = 'confirmed_duplicate'")
        with self.assertRaises(sqlite3.IntegrityError):                  # ended_at and end_reason go together
            self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't2'")
        self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't2', end_reason = 'replaced'")
        self._decide(h(1), h(3), "confirmed_duplicate", "2026-12-02T00:00:00Z")
        self.assertEqual(self.con.execute("SELECT decision FROM near_duplicate_decision_state").fetchall(), [("confirmed_duplicate",)])
        with self.assertRaises(sqlite3.IntegrityError):                  # a decision ends once
            self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't3', end_reason = 'withdrawn' WHERE end_reason = 'replaced'")
        self.assertEqual(self.con.execute("SELECT count(*) FROM near_duplicate_decisions").fetchone()[0], 2)

    def test_carry_over_columns(self):
        # Carry-over (proposal, not yet reviewed): only its columns exist. carried_from must name a
        # decision, cannot be edited; the two new end reasons are accepted, nothing else is.
        self._decide(h(1), h(3))
        old = self.con.execute("SELECT id FROM near_duplicate_decisions").fetchone()[0]
        self.con.execute("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by, score,"
                         " decided_at, carried_from) VALUES (?, ?, 'not_duplicate', 'near-duplicate/0.1-proto', 0.99, ?, ?)",
                         (h(5), h(6), "2026-12-01T10:00:00Z", old))
        new = self.con.execute("SELECT id FROM near_duplicate_decisions WHERE carried_from = ?", (old,)).fetchone()[0]
        with self.assertRaises(sqlite3.IntegrityError):                  # carried from a decision that does not exist
            self.con.execute("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by,"
                             " decided_at, carried_from) VALUES (?, ?, 'not_duplicate', 'x', 't', 999)", (h(7), h(8)))
        with self.assertRaises(sqlite3.IntegrityError):                  # carried_from is not edited
            self.con.execute("UPDATE near_duplicate_decisions SET carried_from = NULL WHERE id = ?", (new,))
        with self.assertRaises(sqlite3.IntegrityError):                  # an unknown end reason
            self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't2', end_reason = 'merged' WHERE id = ?", (old,))
        self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't2', end_reason = 'carried_over' WHERE id = ?", (old,))
        self._decide(h(2), h(4))
        third = self.con.execute("SELECT max(id) FROM near_duplicate_decisions").fetchone()[0]
        self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't3', end_reason = 'now_audio_identical' WHERE id = ?", (third,))
        with self.assertRaises(sqlite3.IntegrityError):                  # history is still never deleted
            self.con.execute("DELETE FROM near_duplicate_decisions WHERE id = ?", (old,))
        with self.assertRaises(sqlite3.IntegrityError):                  # and a decision still ends once
            self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't4', end_reason = 'withdrawn' WHERE id = ?", (old,))
        self.assertEqual(self.con.execute("SELECT end_reason FROM near_duplicate_decisions ORDER BY id").fetchall(),
                         [("carried_over",), (None,), ("now_audio_identical",)])
        self.assertIn("carried_from", [r[1] for r in self.con.execute("PRAGMA table_info(near_duplicate_decision_state)")])
        self.assertEqual(self.con.execute("PRAGMA integrity_check").fetchone()[0], "ok")
        self.assertEqual(self.con.execute("PRAGMA foreign_key_check").fetchall(), [])

    def test_musically_similar_is_never_a_duplicate_kind(self):
        # Four kinds, three of them duplicates: "musically similar" has no duplicate_groups kind.
        for kind in ("similar", "musically_similar", "near_duplicate"):
            with self.assertRaises(sqlite3.IntegrityError):
                self.con.execute("INSERT INTO duplicate_groups (kind, created_at) VALUES (?, 't')", (kind,))
        for kind in ("exact", "audio", "near"):
            self.con.execute("INSERT INTO duplicate_groups (kind, created_at) VALUES (?, 't')", (kind,))

    def test_nothing_deletes_or_changes_samples(self):
        # Invariant (Review 01): groups and decisions never delete, move or merge samples.
        def samples():
            return self.con.execute("SELECT * FROM sample_files ORDER BY id").fetchall()
        before = samples()
        self.con.execute("INSERT INTO duplicate_groups (id, kind, created_at, method_version, threshold, representative_id)"
                         " VALUES (5, 'near', 't', 'near-duplicate/0.1-proto', 0.875, 3)")
        self.con.execute("INSERT INTO duplicate_members (group_id, sample_id, score, relation) VALUES (5, 3, 1.0, NULL), (5, 4, 0.9, 'gain')")
        self._decide(h(3), h(4), "confirmed_duplicate")
        self.con.execute("DELETE FROM duplicate_groups WHERE id = 5")          # a recomputation drops a group
        self.assertEqual(samples(), before)
        self.assertEqual(self.con.execute("SELECT count(*) FROM near_duplicate_decisions").fetchone()[0], 1)
        with open(PROPOSAL, encoding="utf-8") as f:
            sql = " ".join(f.read().upper().split())
        for statement in ("DELETE FROM SAMPLE_FILES", "UPDATE SAMPLE_FILES"):
            self.assertNotIn(statement, sql)
        # The only tables dropped: the temporary guard and the never-written per-sample embeddings table.
        self.assertEqual(set(re.findall(r"DROP TABLE (\w+)", sql)), {"E_EMBEDDINGS_GUARD", "EMBEDDINGS"})

    def _model(self, mid=1, version="1"):
        self.con.execute("INSERT INTO ml_models (id, name, version, role, sha256, licence, installed_at)"
                         " VALUES (?, 'mock', ?, 'embedding', ?, 'LicenseRef-test', 't')", (mid, version, "0" * 64))

    def test_embeddings_are_stored_per_distinct_audio(self):
        # Lead decision: one embedding per distinct audio (C1 pcmHash = audio_hash) and model and
        # preprocessing; results expand to every sample with that audio.
        self.con.execute("UPDATE sample_files SET audio_hash = ? WHERE id = 2", (h(1),))   # 1 and 2: same audio
        self._model()
        ins = ("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, dtype, vector, created_at)"
               " VALUES (?, 1, ?, 'f16', x'0000', 't')")
        self.con.execute(ins, (h(1), "mock-preproc-1"))
        eid = self.con.execute("SELECT id FROM embeddings").fetchone()[0]
        self.assertEqual(self.con.execute("SELECT sample_id FROM embedding_samples WHERE embedding_id = ? ORDER BY sample_id",
                                          (eid,)).fetchall(), [(1,), (2,)])
        with self.assertRaises(sqlite3.IntegrityError):                  # one vector per audio, model, preprocessing
            self.con.execute(ins, (h(1), "mock-preproc-1"))
        self.con.execute(ins, (h(1), "clap-48k/1+fp16"))                 # another preprocessing: its own row
        for bad in ((h(3)[:8], "p"), (h(3), "")):                        # 16-byte hash, non-empty preprocessing
            with self.assertRaises(sqlite3.IntegrityError):
                self.con.execute(ins, bad)
        self.assertIn("preprocessing_version", [r[1] for r in self.con.execute("PRAGMA table_info(ann_indexes)")])

    def test_migration_refuses_to_drop_an_embedding(self):
        # If the old per-sample table ever holds a row, the migration fails and nothing changes.
        con = current_schema()
        add_samples(con, 1)
        con.execute("INSERT INTO ml_models (id, name, version, role, sha256, licence, installed_at)"
                    " VALUES (1, 'm', '1', 'embedding', ?, 'x', 't')", ("0" * 64,))
        con.execute("INSERT INTO embeddings (sample_id, model_id, dtype, vector, created_at) VALUES (1, 1, 'f16', x'00', 't')")
        con.commit()
        with open(PROPOSAL, encoding="utf-8") as f:
            sql = f.read()
        with self.assertRaises(sqlite3.IntegrityError):
            con.executescript("BEGIN;\n" + sql + "\nCOMMIT;")
        con.execute("ROLLBACK")
        self.assertEqual(con.execute("SELECT count(*) FROM embeddings").fetchone()[0], 1)
        self.assertIn("sample_id", [r[1] for r in con.execute("PRAGMA table_info(embeddings)")])
        self.assertNotIn("method_version", [r[1] for r in con.execute("PRAGMA table_info(duplicate_groups)")])
        self.assertEqual(con.execute("SELECT count(*) FROM sqlite_master WHERE name = 'near_duplicate_decisions'").fetchone()[0], 0)

    def test_samples_can_still_be_removed_with_their_library(self):
        # Phase 1 removes sample rows only when a library is removed; decisions are keyed by audio, so
        # they do not block that and stay as history.
        self._decide(h(1), h(2))
        self.con.execute("DELETE FROM duplicate_members")
        self.con.execute("DELETE FROM sample_files WHERE id = 2")
        self.assertEqual(self.con.execute("SELECT count(*) FROM near_duplicate_decisions").fetchone()[0], 1)


if __name__ == "__main__":
    unittest.main()
