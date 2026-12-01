"""Checks the device and format export profiles (schema/export-profiles). Standard library only, so the
checks below are written out; when the optional `jsonschema` package is importable the profiles are also
validated against export-profile.schema.json (otherwise that test is reported as skipped, not passed).
Run: python3 -I -m unittest discover -s prototypes/export -p "test_*.py" -v
"""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROFILES = ROOT / 'schema' / 'export-profiles'
SCHEMA = PROFILES / 'export-profile.schema.json'

FILE_SYSTEMS = {'apfs', 'hfs+', 'exfat', 'fat32', 'ntfs', 'ext4'}
FACT_STATUS = {'to-verify', 'verified', 'contradicted'}
REQUIRED = {'format', 'id', 'version', 'name', 'kind', 'devices', 'status', 'compatibility', 'sources', 'facts',
            'export', 'verification_plan'}
# The tokens of naming-template/1.0 (modules/sv_export/src/NamingTemplate.cpp).
TOKENS = {'name', 'original', 'category', 'section', 'folder', 'key', 'type', 'pack', 'pack_short', 'manufacturer',
          'version', 'channels', 'n', 'global', 'count', 'root_midi', 'tempo', 'root'}


def load_profiles():
    return {p.stem: json.loads(p.read_text(encoding='utf-8'))
            for p in sorted(PROFILES.glob('*.json')) if p.name != SCHEMA.name}


class ExportProfiles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.profiles = load_profiles()

    def test_expected_profiles_present(self):
        expected = {'akai-mpc-standalone', 'polyend-tracker', 'dirtywave-m8', 'ableton-push-3', 'roland-p-6',
                    'roland-mc-707-mc-101', 'sfz', 'decent-sampler', 'generic-folder'}
        self.assertEqual(set(self.profiles), expected)

    def test_structure(self):
        for stem, p in self.profiles.items():
            with self.subTest(profile=stem):
                self.assertEqual(set(p) - {'notes'}, REQUIRED)
                self.assertEqual(p['format'], 'export-profile/1.0')
                self.assertEqual(p['id'], stem, 'file name and id agree')
                self.assertRegex(p['version'], r'^[0-9]+\.[0-9]+$')
                self.assertIn(p['kind'], {'device', 'format', 'generic'})
                self.assertTrue(p['verification_plan'])

    def test_nothing_is_claimed_compatible_or_verified(self):
        # This increment had no vendor documents and no device tests.
        for stem, p in self.profiles.items():
            with self.subTest(profile=stem):
                self.assertEqual(p['compatibility'], {'status': 'untested'})
                self.assertEqual(p['status'], 'draft')
                for s in p['sources']:
                    self.assertIsNone(s['consulted'], 'no document was consulted in this increment')
                for key, f in p['facts'].items():
                    self.assertEqual(f['status'], 'to-verify', key)
                    self.assertEqual(f['source'], 'author-knowledge', key)

    def test_every_fact_is_well_formed_and_checkable(self):
        for stem, p in self.profiles.items():
            ids = {s['id'] for s in p['sources']}
            self.assertEqual(len(ids), len(p['sources']), 'source ids unique')
            for key, f in p['facts'].items():
                with self.subTest(profile=stem, fact=key):
                    self.assertRegex(key, r'^[a-z0-9_]+(\.[a-z0-9_]+)*$')
                    self.assertTrue({'value', 'status', 'source'} <= set(f))
                    self.assertTrue(set(f) <= {'value', 'status', 'source', 'check_against', 'verified_against', 'verified_on', 'note'})
                    self.assertIn(f['status'], FACT_STATUS)
                    self.assertTrue(f['source'] == 'author-knowledge' or f['source'] in ids)
                    if f['status'] == 'verified':
                        self.assertNotEqual(f['source'], 'author-knowledge')
                        self.assertIn('verified_against', f)
                        self.assertRegex(f.get('verified_on', ''), r'^\d{4}-\d{2}-\d{2}$')
                    if f['source'] == 'author-knowledge' and p['kind'] != 'generic':
                        self.assertIn(f.get('check_against'), ids, 'an unchecked fact names the document to check it against')
            if p['kind'] in {'device', 'format'}:
                self.assertTrue(p['facts'], stem + ': a device or format profile documents its constraints')
                self.assertTrue(p['sources'], stem + ': a device or format profile names its documents')

    def test_export_block_is_usable_by_sv_export(self):
        for stem, p in self.profiles.items():
            e = p['export']
            with self.subTest(profile=stem):
                self.assertIn(e['file_system'], FILE_SYSTEMS)
                self.assertIn(e['charset'], {'unicode', 'ascii'})
                self.assertIn(e['hierarchy'], {'tree', 'flat', 'sections'})
                self.assertEqual(e['manifest'], 'inside', 'only inside is implemented')
                tokens = set(re.findall(r'\{([a-z_]+)', e['file_template'].replace('{{', '')))
                self.assertTrue(tokens <= TOKENS, tokens - TOKENS)
                a = e['audio']
                self.assertIn(a['mode'], {'keep', 'convert'})
                self.assertIn(a['bit_depth'], {0, 16, 24, 32})
                self.assertIn(a['channels'], {0, 1, 2})
                facts = p['facts']
                # The proposed output must not contradict the profile's own facts.
                containers = facts.get('audio.containers', {}).get('value')
                if isinstance(containers, list):
                    self.assertIn(a['container'], containers)
                rates = facts.get('audio.sample_rates', {}).get('value')
                if isinstance(rates, list) and a['sample_rate']:
                    self.assertIn(a['sample_rate'], rates)
                depths = facts.get('audio.bit_depths', {}).get('value')
                if isinstance(depths, list) and a['bit_depth']:
                    self.assertIn(a['bit_depth'], depths)
                limit = facts.get('names.max_length', {}).get('value')
                if isinstance(limit, int) and limit > 0:
                    self.assertEqual(e.get('max_name_chars'), limit)
                if facts.get('names.charset', {}).get('value') == 'ascii':
                    self.assertEqual(e['charset'], 'ascii')
                fss = facts.get('storage.file_systems', {}).get('value')
                if isinstance(fss, list):
                    self.assertIn(e['file_system'], fss)

    def test_against_json_schema(self):
        try:
            import jsonschema  # optional; not a dependency of the repository
        except ImportError:
            self.skipTest('jsonschema is not installed; the structural checks above still ran')
        schema = json.loads(SCHEMA.read_text(encoding='utf-8'))
        jsonschema.Draft202012Validator.check_schema(schema)
        validator = jsonschema.Draft202012Validator(schema)
        for stem, p in self.profiles.items():
            with self.subTest(profile=stem):
                errors = sorted(validator.iter_errors(p), key=lambda e: list(e.path))
                self.assertEqual([f'{list(e.path)}: {e.message}' for e in errors], [])

    def test_schema_rejects_a_verified_fact_without_evidence(self):
        try:
            import jsonschema
        except ImportError:
            self.skipTest('jsonschema is not installed')
        schema = json.loads(SCHEMA.read_text(encoding='utf-8'))
        p = json.loads(json.dumps(self.profiles['sfz']))
        key = next(iter(p['facts']))
        p['facts'][key]['status'] = 'verified'
        self.assertTrue(list(jsonschema.Draft202012Validator(schema).iter_errors(p)))
        p = json.loads(json.dumps(self.profiles['sfz']))
        p['compatibility'] = {'status': 'tested-loads'}
        self.assertTrue(list(jsonschema.Draft202012Validator(schema).iter_errors(p)))


if __name__ == '__main__':
    unittest.main()
