"""Checks Stream F's render-cache schema (schema/proposed/F-render-cache.sql) in a fresh database, in
whichever of two states the repository is in:
- proposed: no migration in schema/migrations/ creates cache_pins. The proposal is applied on top of
  schema/sonic_vault.sql and every migration, as a stream branch has it.
- built in: the lead has made it a migration (0012_render_cache at integration). That migration must be
  the proposal byte for byte, and the same checks run on the database built by the migrations alone.
Export renders are cached as 'preview_render' and held by pins (ADR-0028). Standard library only
(sqlite3). Run:
    python3 -I -m unittest discover -s prototypes/export -p "test_*.py" -v
"""
import re
import sqlite3
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROPOSAL = ROOT / 'schema/proposed/F-render-cache.sql'
EXPORT_RENDER_KIND = 'preview_render'   # ADR-0028: no kind of its own; pins hold it while it is needed


def migration_files():
    return sorted((ROOT / 'schema/migrations').glob('*.sql'))


def built_in_render_cache():
    """The migration in schema/migrations/ that creates cache_pins, or None while it is only proposed."""
    found = [m for m in migration_files()
             if re.search(r'\bCREATE\s+TABLE\s+cache_pins\b', m.read_text(encoding='utf-8'), re.IGNORECASE)]
    if len(found) > 1:
        raise AssertionError(f'more than one migration creates cache_pins: {[m.name for m in found]}')
    return found[0] if found else None


def build_database():
    """A fresh database with the render-cache schema, and the objects just before and just after F's SQL
    ran (so later migrations do not count as F's)."""
    built_in = built_in_render_cache()
    con = sqlite3.connect(':memory:')
    con.execute('PRAGMA foreign_keys = ON')
    con.executescript((ROOT / 'schema/sonic_vault.sql').read_text(encoding='utf-8'))
    before = after = None
    for m in migration_files():
        if m == built_in:
            before = objects(con)
        con.executescript(m.read_text(encoding='utf-8'))
        if m == built_in:
            after = objects(con)
    if built_in is None:
        before = objects(con)
        con.executescript(PROPOSAL.read_text(encoding='utf-8'))
        after = objects(con)
    return con, built_in, before, after


def objects(con):
    return {(r[0], r[1]): r[2] for r in con.execute("SELECT type, name, sql FROM sqlite_master WHERE sql IS NOT NULL")}


class RenderCacheProposal(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built_in = built_in_render_cache()
        print(f'\nrender-cache schema: {"built in as " + built_in.name if built_in else "proposed, applied on top of " + migration_files()[-1].name}',
              file=sys.stderr)

    def setUp(self):
        self.con, self.built_in, self.before, self.after = build_database()

    def test_the_built_in_migration_is_the_proposal_byte_for_byte(self):
        if self.built_in is None:
            # Proposed: the proposal itself was applied (setUp), and no migration carries any part of it.
            for m in migration_files():
                self.assertNotIn('cache_pins', m.read_text(encoding='utf-8'), f'{m.name} mentions cache_pins')
        else:
            self.assertEqual(self.built_in.read_bytes(), PROPOSAL.read_bytes(),
                             f'{self.built_in.name} differs from {PROPOSAL.name}: the lead integrates the proposal unchanged')

    def tearDown(self):
        self.con.close()

    def entry(self, key, kind=EXPORT_RENDER_KIND, pinned=0):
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
        # ADR-0028: migration 12 adds objects only; cache_entries is not rebuilt. Compared just before and
        # just after F's SQL, so a later migration's objects are not counted as F's.
        for key, sql in self.before.items():
            self.assertEqual(self.after.get(key), sql, f'{key} changed')
        added = sorted(k for k in self.after if k not in self.before)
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
        candidates = lambda: [r[0] for r in self.con.execute('SELECT id FROM cache_entries WHERE pinned = 0 ORDER BY last_used_at, id')]
        self.assertEqual(candidates(), [b])
        # ADR-0028: when the last pin goes, an export render is evictable like any preview render.
        self.con.execute("DELETE FROM cache_pins WHERE owner_ref = 'job-a'")
        self.assertEqual(candidates(), [a, b])


if __name__ == '__main__':
    unittest.main()
