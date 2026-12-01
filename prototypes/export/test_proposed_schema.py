"""Applies Stream F's proposed schema (schema/proposed/F-*.sql) on top of the current schema in a fresh
database and checks its behaviour. Standard library only (sqlite3). Run:
    python3 -I -m unittest discover -s prototypes/export -p "test_*.py" -v
"""
import sqlite3
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def current_schema(con):
    con.executescript((ROOT / 'schema/sonic_vault.sql').read_text(encoding='utf-8'))
    for m in sorted((ROOT / 'schema/migrations').glob('*.sql')):
        con.executescript(m.read_text(encoding='utf-8'))


def objects(con):
    return {(r[0], r[1]): r[2] for r in con.execute("SELECT type, name, sql FROM sqlite_master WHERE sql IS NOT NULL")}


class RenderCacheProposal(unittest.TestCase):
    def setUp(self):
        self.con = sqlite3.connect(':memory:')
        self.con.execute('PRAGMA foreign_keys = ON')
        current_schema(self.con)
        self.before = objects(self.con)
        self.con.executescript((ROOT / 'schema/proposed/F-render-cache.sql').read_text(encoding='utf-8'))

    def tearDown(self):
        self.con.close()

    def entry(self, key, kind='preview_render', pinned=0):
        cur = self.con.execute(
            "INSERT INTO cache_entries (owner_kind, owner_id, kind, cache_key, rel_path, bytes, algo_version, pinned,"
            " created_at, last_used_at) VALUES ('virtual', 1, ?, ?, 'Renders/ab/x.wav', 1000, 'renderer/0', ?,"
            " '2026-12-01T00:00:00.000Z', '2026-12-01T00:00:00.000Z')", (kind, key, pinned))
        return cur.lastrowid

    def pin(self, entry, kind, ref):
        self.con.execute("INSERT INTO cache_pins (cache_entry_id, owner_kind, owner_ref, created_at)"
                         " VALUES (?, ?, ?, '2026-12-01T00:00:00.000Z')", (entry, kind, ref))

    def pinned(self, entry):
        return self.con.execute('SELECT pinned FROM cache_entries WHERE id = ?', (entry,)).fetchone()[0]

    def test_existing_objects_unchanged(self):
        after = objects(self.con)
        for key, sql in self.before.items():
            self.assertEqual(after.get(key), sql, f'{key} changed')
        added = sorted(k for k in after if k not in self.before)
        self.assertEqual(added, [('index', 'idx_cache_pins_owner'), ('table', 'cache_pins'),
                                 ('trigger', 'trg_cache_pins_clear'), ('trigger', 'trg_cache_pins_set')])

    def test_pins_are_independent_per_owner(self):
        e = self.entry(b'\x01')
        self.assertEqual(self.pinned(e), 0)
        self.pin(e, 'export_job', 'job-a')
        self.pin(e, 'pack_project', '42')
        self.assertEqual(self.pinned(e), 1)
        self.con.execute("DELETE FROM cache_pins WHERE owner_ref = 'job-a'")
        self.assertEqual(self.pinned(e), 1, 'the pack project still pins it')
        self.con.execute("DELETE FROM cache_pins WHERE owner_ref = '42'")
        self.assertEqual(self.pinned(e), 0)

    def test_duplicate_pin_and_unknown_owner_are_refused(self):
        e = self.entry(b'\x02')
        self.pin(e, 'export_job', 'job-a')
        with self.assertRaises(sqlite3.IntegrityError):
            self.pin(e, 'export_job', 'job-a')
        with self.assertRaises(sqlite3.IntegrityError):
            self.pin(e, 'somebody', 'x')
        with self.assertRaises(sqlite3.IntegrityError):
            self.pin(9999, 'export_job', 'job-b')

    def test_deleting_an_entry_removes_its_pins(self):
        e = self.entry(b'\x03')
        self.pin(e, 'export_job', 'job-a')
        self.con.execute('DELETE FROM cache_entries WHERE id = ?', (e,))
        self.assertEqual(self.con.execute('SELECT count(*) FROM cache_pins').fetchone()[0], 0)

    def test_dragout_renders_stay_pinned(self):
        e = self.entry(b'\x04', kind='dragout_render', pinned=1)
        self.pin(e, 'export_job', 'job-a')
        self.con.execute('DELETE FROM cache_pins')
        self.assertEqual(self.pinned(e), 1, 'drag-out renders are kept until the user deletes them (D-10)')

    def test_lru_candidates_exclude_pinned(self):
        a, b = self.entry(b'\x05'), self.entry(b'\x06')
        self.pin(a, 'export_job', 'job-a')
        rows = [r[0] for r in self.con.execute('SELECT id FROM cache_entries WHERE pinned = 0 ORDER BY last_used_at')]
        self.assertEqual(rows, [b])


if __name__ == '__main__':
    unittest.main()
