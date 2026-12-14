"""Applies schema/proposed/E-near-duplicates.sql (migration 11) on top of the current schema (schema 1 +
every file in schema/migrations/, in order) in a fresh in-memory SQLite database, with existing data, and
checks the result. Uses Python's sqlite3; the C++ check through sv_db's migration runner is the lead's at
integration.

Stream D's migration 10 adds ml_models.state, which migration 11's verified-model trigger reads, so 11
requires 10 and the chain is applied in the order 9, 10, 11, 12 (the lead's decision, 14 December 2026). The
unit tests below add only that column first (a stub, marked as such). MigrationOrderTests applies D's real
proposal, then 11, when D's file is available: schema/proposed/D-*.sql in this tree, or the path in
SV_D_PROPOSAL; extra schema roots (for example develop's, with migration 0008) in SV_SCHEMA_ROOTS
(os.pathsep-separated directories that contain sonic_vault.sql and migrations/). Without D's file those
tests are reported as skipped, never passed."""
import glob
import os
import re
import sqlite3
import sys
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PROPOSAL = os.path.join(ROOT, "schema", "proposed", "E-near-duplicates.sql")


def current_schema(schema_dir: str = os.path.join(ROOT, "schema")) -> sqlite3.Connection:
    con = sqlite3.connect(":memory:")
    con.execute("PRAGMA foreign_keys = ON")
    with open(os.path.join(schema_dir, "sonic_vault.sql"), encoding="utf-8") as f:
        con.executescript(f.read())
    for path in sorted(glob.glob(os.path.join(schema_dir, "migrations", "*.sql"))):
        with open(path, encoding="utf-8") as f:
            con.executescript(f.read())
    return con


# Stub of the one column of Stream D's migration 10 that migration 11 reads (ml_models.state). Used only
# where D's file is not applied; MigrationOrderTests applies the real one.
D10_STATE_STUB = ("ALTER TABLE ml_models ADD COLUMN state TEXT NOT NULL DEFAULT 'installed'"
                  " CHECK (state IN ('installed', 'verified', 'failed_checksum', 'refused_licence', 'removed'))")


def d_proposal_path():
    path = os.environ.get("SV_D_PROPOSAL")
    if path:
        return path
    found = sorted(glob.glob(os.path.join(ROOT, "schema", "proposed", "D-*.sql")))
    return found[0] if found else None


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
        self.con.execute(D10_STATE_STUB)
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

    def test_decoder_provenance_columns(self):
        # C1/C2 1.2 (E-116): the decoder of each side is recorded with a decision and is never edited.
        self.con.execute("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by, decided_at,"
                         " decoder_lo, decoder_hi) VALUES (?, ?, 'not_duplicate', 'near-duplicate/0.1-proto', 't', 'dr_wav/0.14.7', 'dr_mp3/0.6.40')",
                         (h(1), h(3)))
        with self.assertRaises(sqlite3.IntegrityError):
            self.con.execute("UPDATE near_duplicate_decisions SET decoder_lo = 'dr_wav/0.14.8'")
        self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't2', end_reason = 'undone'")   # D-46 undo
        self._model()
        eid = self._embed(h(3))
        self.assertEqual(self.con.execute("SELECT decoder, region_start, region_frames FROM embeddings WHERE id = ?", (eid,)).fetchone(),
                         ("", -1, 0))
        # A region of the same audio is another input (sameInput); the same region twice is refused.
        ins = ("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, region_start, region_frames, decoder, dtype, vector,"
               " created_at) VALUES (?, 1, 'mock-preproc-1', ?, ?, 'dr_wav/0.14.7', 'f16', x'0000', 't')")
        self.con.execute(ins, (h(3), 0, 4410))
        with self.assertRaises(sqlite3.IntegrityError):
            self.con.execute(ins, (h(3), 0, 4410))
        with self.assertRaises(sqlite3.IntegrityError):                  # the decoder is not part of the identity
            self.con.execute(ins.replace("'dr_wav/0.14.7'", "'dr_wav/0.14.8'"), (h(3), 0, 4410))
        for start, frames in ((-1, 10), (5, 0), (-2, 0)):                # a region needs start >= 0 and frames > 0
            with self.assertRaises(sqlite3.IntegrityError):
                self.con.execute(ins, (h(3), start, frames))
        self.assertEqual(sorted(self.con.execute("SELECT region_start, region_frames, decoder FROM embedding_samples WHERE sample_id = 3")),
                         [(-1, 0, ""), (0, 4410, "dr_wav/0.14.7")])

    def test_keep_decisions_audit_trail(self):
        # D-46: a confirmed action with preview, undo and an audit trail that is never deleted or edited.
        self._decide(h(1), h(3))
        old = self.con.execute("SELECT id FROM near_duplicate_decisions").fetchone()[0]
        self.con.execute("INSERT INTO decision_keep_runs (id, rule_version, input_digest, previewed_at, kept, to_review)"
                         " VALUES (1, 'keep-decisions/0.1-proto', ?, 't1', 1, 0)", (h(9),))
        item = ("INSERT INTO decision_keep_items (run_id, decision_id, outcome, reason, new_hash_lo, new_hash_hi, evidence)"
                " VALUES (1, ?, ?, ?, ?, ?, '{}')")
        with self.assertRaises(sqlite3.IntegrityError):                  # keep only with frames_identical evidence
            self.con.execute(item, (old, "keep", "earlier_decoding", h(5), h(6)))
        with self.assertRaises(sqlite3.IntegrityError):                  # a kept item names its new pair
            self.con.execute(item, (old, "keep", "frames_identical", None, None))
        with self.assertRaises(sqlite3.IntegrityError):                  # a review item records no new pair
            self.con.execute(item, (old, "review", "decoder_split", h(5), h(6)))
        self.con.execute(item, (old, "keep", "frames_identical", h(5), h(6)))
        with self.assertRaises(sqlite3.IntegrityError):                  # a run moves only forward
            self.con.execute("UPDATE decision_keep_runs SET state = 'undone', undone_at = 't3', confirmed_at = 't2'")
        with self.assertRaises(sqlite3.IntegrityError):                  # applied needs the confirmation time
            self.con.execute("UPDATE decision_keep_runs SET state = 'applied'")
        self.con.execute("UPDATE decision_keep_runs SET state = 'applied', confirmed_at = 't2'")
        self.con.execute("INSERT INTO near_duplicate_decisions (audio_hash_lo, audio_hash_hi, decision, suggested_by, score, decided_at,"
                         " carried_from) VALUES (?, ?, 'not_duplicate', 'near-duplicate/0.1-proto', 0.99, '2026-12-01T10:00:00Z', ?)", (h(5), h(6), old))
        new = self.con.execute("SELECT max(id) FROM near_duplicate_decisions").fetchone()[0]
        self.con.execute("UPDATE decision_keep_items SET new_decision_id = ?", (new,))
        with self.assertRaises(sqlite3.IntegrityError):                  # linked once
            self.con.execute("UPDATE decision_keep_items SET new_decision_id = ?", (old,))
        with self.assertRaises(sqlite3.IntegrityError):                  # evidence is never edited
            self.con.execute("UPDATE decision_keep_items SET evidence = '{\"x\": 1}'")
        # Undo: the recorded decision ends with 'undone'; the old one was never ended.
        self.con.execute("UPDATE near_duplicate_decisions SET ended_at = 't3', end_reason = 'undone' WHERE id = ?", (new,))
        self.con.execute("UPDATE decision_keep_runs SET state = 'undone', undone_at = 't3'")
        with self.assertRaises(sqlite3.IntegrityError):                  # and never back
            self.con.execute("UPDATE decision_keep_runs SET state = 'applied', undone_at = NULL")
        for table in ("decision_keep_items", "decision_keep_runs"):
            with self.assertRaises(sqlite3.IntegrityError):              # the audit trail is never deleted
                self.con.execute(f"DELETE FROM {table}")
        self.assertEqual(self.con.execute("SELECT end_reason FROM near_duplicate_decisions WHERE id = ?", (old,)).fetchone()[0], None)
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
        self.assertEqual(set(re.findall(r"DROP TABLE (\w+)", sql)),
                         {"E_EMBEDDINGS_GUARD", "EMBEDDINGS", "E_FEATURE_VECTORS_GUARD", "FEATURE_VECTORS"})

    def _model(self, mid=1, version="1", state="verified"):
        self.con.execute("INSERT INTO ml_models (id, name, version, role, sha256, licence, installed_at, state)"
                         " VALUES (?, 'mock', ?, 'embedding', ?, 'LicenseRef-test', 't', ?)", (mid, version, "0" * 64, state))

    def _embed(self, audio, model=1, prep="mock-preproc-1"):
        self.con.execute("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, dtype, vector, created_at)"
                         " VALUES (?, ?, ?, 'f16', x'0000', 't')", (audio, model, prep))
        return self.con.execute("SELECT max(id) FROM embeddings").fetchone()[0]

    def test_input_hash_is_c1_hash_text(self):
        # E-106 b: "xxh3-128:" + lower-case hex (SQLite's hex() is upper case) + "/" + preprocessing.
        self.con.execute("UPDATE sample_files SET audio_hash = ? WHERE id = 3", (bytes([0xAB]) * 16,))
        self._model()
        eid = self._embed(bytes([0xAB]) * 16, prep="clap-48k/1+fp16")
        self.assertEqual(self.con.execute("SELECT input_hash FROM embedding_samples WHERE embedding_id = ?", (eid,)).fetchall(),
                         [("xxh3-128:" + "ab" * 16 + "/clap-48k/1+fp16",)])

    def test_embedding_ids_are_never_reused(self):
        # E-106 c: an index file on disk never sees an id reused for other audio.
        self._model()
        ids = [self._embed(h(i)) for i in (1, 2, 3)]
        self.con.execute("DELETE FROM embeddings WHERE id = ?", (ids[-1],))   # the highest row (derived data)
        new = self._embed(h(9))
        self.assertGreater(new, ids[-1])
        self.assertNotIn(new, ids)

    def test_embeddings_only_for_verified_models(self):
        # E-106 d: the trigger refuses a model that is not verified, on insert and on a change of model.
        self._model(1, "1", "verified")
        self._model(2, "2", "installed")
        self._model(3, "3", "failed_checksum")
        eid = self._embed(h(1), model=1)
        for model in (2, 3, 99):
            with self.assertRaises(sqlite3.IntegrityError):
                self._embed(h(2), model=model)
        with self.assertRaises(sqlite3.IntegrityError):
            self.con.execute("UPDATE embeddings SET model_id = 2 WHERE id = ?", (eid,))

    def _feature(self, audio, mode="spectral", sample=None, algo="spectral/0.1", segment=-1):
        self.con.execute("INSERT INTO feature_vectors (audio_hash, sample_id, mode, algo_version, segment, vector, created_at)"
                         " VALUES (?, ?, ?, ?, ?, x'0000', 't')", (audio, sample, mode, algo, segment))
        return self.con.execute("SELECT max(id) FROM feature_vectors").fetchone()[0]

    def test_feature_vectors_per_audio_and_per_sample(self):
        self.con.execute("UPDATE sample_files SET audio_hash = ? WHERE id = 2", (h(1),))   # 1 and 2: same audio
        fid = self._feature(h(1))
        self.assertEqual(self.con.execute("SELECT sample_id FROM feature_vector_samples WHERE feature_vector_id = ? ORDER BY sample_id",
                                          (fid,)).fetchall(), [(1,), (2,)])
        with self.assertRaises(sqlite3.IntegrityError):                  # one per (audio, mode, algo, segment)
            self._feature(h(1))
        self._feature(h(1), segment=0)                                   # another segment: its own row
        # rhythmic depends on the sample's confirmed tempo: it stays per sample, and only per sample.
        with self.assertRaises(sqlite3.IntegrityError):
            self._feature(h(1), mode="rhythmic", algo="rhythmic/0.1")
        with self.assertRaises(sqlite3.IntegrityError):
            self._feature(h(3), mode="spectral", sample=3, algo="spectral/0.2")
        rid = self._feature(h(1), mode="rhythmic", sample=1, algo="rhythmic/0.1")
        self._feature(h(1), mode="rhythmic", sample=2, algo="rhythmic/0.1")   # same audio, other sample: allowed
        self.assertEqual(self.con.execute("SELECT sample_id FROM feature_vector_samples WHERE feature_vector_id = ?", (rid,)).fetchall(), [(1,)])
        self.con.execute("UPDATE sample_files SET audio_hash = ? WHERE id = 1", (h(40),))  # new audio: stale, left out
        self.assertEqual(self.con.execute("SELECT * FROM feature_vector_samples WHERE feature_vector_id = ?", (rid,)).fetchall(), [])
        top = self._feature(h(7))                                        # ids never reused
        self.con.execute("DELETE FROM feature_vectors WHERE id = ?", (top,))
        self.assertGreater(self._feature(h(8)), top)
        self.assertEqual(self.con.execute("PRAGMA foreign_key_check").fetchall(), [])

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

    def test_migration_refuses_to_drop_a_feature_vector(self):
        con = current_schema()
        add_samples(con, 1)
        con.execute("INSERT INTO feature_vectors (sample_id, mode, algo_version, vector) VALUES (1, 'spectral', 'x', x'00')")
        con.commit()
        with open(PROPOSAL, encoding="utf-8") as f:
            sql = f.read()
        with self.assertRaises(sqlite3.IntegrityError):
            con.executescript("BEGIN;\n" + sql + "\nCOMMIT;")
        con.execute("ROLLBACK")
        self.assertEqual(con.execute("SELECT count(*) FROM feature_vectors").fetchone()[0], 1)
        self.assertIn("sample_id", [r[1] for r in con.execute("PRAGMA table_info(embeddings)")])   # all of 11 rolled back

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



class MigrationOrderTests(unittest.TestCase):
    """Stream D's migration 10, then this migration 11, on each schema root. 11 requires 10 (its trigger reads
    ml_models.state): the order 11 then 10 is not supported (the lead's decision, 14 December 2026)."""

    def test_10_then_11(self):
        d_path = d_proposal_path()
        if not d_path:
            self.skipTest("Stream D's proposal 10 is not in this tree and SV_D_PROPOSAL is not set: not run (not a pass)")
        with open(d_path, encoding="utf-8") as f:
            d_sql = f.read()
        with open(PROPOSAL, encoding="utf-8") as f:
            e_sql = f.read()
        roots = [os.path.join(ROOT, "schema")] + [r for r in os.environ.get("SV_SCHEMA_ROOTS", "").split(os.pathsep) if r]
        for root in roots:
            last = sorted(glob.glob(os.path.join(root, "migrations", "*.sql")))[-1]
            for order in ("10 then 11",):
                with self.subTest(schema=os.path.basename(last), order=order):
                    con = current_schema(root)
                    add_samples(con, 2)
                    con.commit()
                    body = d_sql + "\n" + e_sql
                    con.executescript("BEGIN;\n" + body + "\nCOMMIT;")
                    self.assertEqual(con.execute("PRAGMA integrity_check").fetchone()[0], "ok")
                    self.assertEqual(con.execute("PRAGMA foreign_key_check").fetchall(), [])
                    con.execute("INSERT INTO ml_models (id, name, version, role, sha256, licence, installed_at, state)"
                                " VALUES (1, 'm', '1', 'embedding', ?, 'x', 't', 'verified'), (2, 'm', '2', 'embedding', ?, 'x', 't', 'installed')",
                                ("0" * 64, "0" * 64))
                    ins = ("INSERT INTO embeddings (audio_hash, model_id, preprocessing_version, dtype, vector, created_at)"
                           " VALUES (?, ?, 'p', 'f16', x'00', 't')")
                    con.execute(ins, (h(1), 1))
                    with self.assertRaises(sqlite3.IntegrityError):
                        con.execute(ins, (h(2), 2))
                    self.assertEqual(con.execute("SELECT sample_id FROM embedding_samples").fetchall(), [(1,)])
                    print(f"migration order: {os.path.basename(last)} + {order}: ok", file=sys.stderr)


if __name__ == "__main__":
    unittest.main()
