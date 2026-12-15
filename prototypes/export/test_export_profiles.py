"""Checks the device and format export profiles (schema/export-profiles). The structural checks use the
standard library only. When the optional `jsonschema` package is importable the profiles are also
validated against export-profile.schema.json through profile_schema_check.py (every resolution mechanism
the installed version has); otherwise those tests are reported as skipped with the reason, never passed.
Run: python3 -I -m unittest discover -s prototypes/export -p "test_*.py" -v
"""
import copy
import json
import re
import sys
import types
import unittest
from pathlib import Path
from unittest import mock
from urllib.parse import urlsplit

import profile_schema_check as check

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

    def test_review_02_defaults(self):
        """Review 02 (D-35, E-115): channels are kept unless a verified fact requires otherwise; a device
        profile writes its manifest outside the device's sample folder; no profile claims compatibility."""
        for stem, p in self.profiles.items():
            e = p['export']
            with self.subTest(profile=stem):
                channels_fact = p['facts'].get('audio.channels', {})
                if e['audio']['channels'] != 0:
                    self.assertEqual(channels_fact.get('status'), 'verified',
                                     'channels are converted only when a verified fact requires it')
                if p['kind'] == 'device':
                    self.assertIn(e['manifest'], {'beside', 'none'}, 'a device profile keeps the manifest out of the pack folder')
                self.assertEqual(p['compatibility']['status'], 'untested',
                                 'no compatibility is claimed until an owner test records it (then update this test with the evidence)')

    def test_export_block_is_usable_by_sv_export(self):
        for stem, p in self.profiles.items():
            e = p['export']
            with self.subTest(profile=stem):
                self.assertIn(e['file_system'], FILE_SYSTEMS)
                self.assertIn(e['charset'], {'unicode', 'ascii'})
                self.assertIn(e['hierarchy'], {'tree', 'flat', 'sections'})
                self.assertIn(e['manifest'], {'inside', 'beside', 'none'})
                self.assertTrue(set(e.get('program_formats', [])) <= {'sfz', 'dspreset', 'xpm'}, 'only SFZ, Decent Sampler and MPC XPM (D-51, unverified) are implemented')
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

    def test_schema_id_is_absolute_and_references_are_local(self):
        # A relative $id is joined with itself by older RefResolvers (jsonschema 4.10:
        # "unknown url type: 'sonic-vault/export-profile/sonic-vault/export-profile/1.0'").
        schema = json.loads(SCHEMA.read_text(encoding='utf-8'))
        parts = urlsplit(schema['$id'])
        self.assertEqual(parts.scheme, 'https')
        self.assertTrue(parts.netloc.endswith('.invalid'), 'an identifier that can never be fetched (RFC 2606)')
        refs = re.findall(r'"\$ref"\s*:\s*"([^"]*)"', SCHEMA.read_text(encoding='utf-8'))
        self.assertTrue(refs)
        for ref in refs:
            self.assertTrue(ref.startswith('#/'), ref + ' must be a local fragment')


class ProfilesAgainstJsonSchema(unittest.TestCase):
    """Runs with the installed jsonschema through every resolution mechanism it has (legacy RefResolver,
    referencing registry); skipped with the reason when jsonschema is absent or too old."""

    @classmethod
    def setUpClass(cls):
        cls.schema = check.load_schema()
        cls.profiles = check.load_profiles()
        cls.found, cls.reason = check.validators(cls.schema)

    def setUp(self):
        if not self.found:
            self.skipTest(self.reason)

    def test_profiles_are_valid(self):
        for label, v in self.found:
            for stem, p in self.profiles.items():
                with self.subTest(validator=label, profile=stem):
                    self.assertEqual(check.errors(v, p), [])

    def test_schema_rules_are_enforced(self):
        # Each of these is only an error if the $ref into $defs/fact (or the top level) is really applied.
        def broken(change):
            p = copy.deepcopy(self.profiles['sfz'])
            change(p)
            return p
        first = next(iter(self.profiles['sfz']['facts']))
        cases = {
            'verified fact without evidence': broken(lambda p: p['facts'][first].update(status='verified')),
            'unknown key inside a fact': broken(lambda p: p['facts'][first].update(colour='red')),
            'tested without tester, date, firmware': broken(lambda p: p.update(compatibility={'status': 'tested-loads'})),
            'unknown top-level key': broken(lambda p: p.update(compatible=True)),
        }
        for label, v in self.found:
            for name, instance in cases.items():
                with self.subTest(validator=label, case=name):
                    self.assertTrue(check.errors(v, instance))


class SkipReasons(unittest.TestCase):
    """The skip path is taken, with its reason, when jsonschema cannot validate (simulated in-process)."""

    def test_absent(self):
        with mock.patch.dict(sys.modules, {'jsonschema': None, 'referencing': None}):
            found, reason = check.validators(check.load_schema())
        self.assertEqual(found, [])
        self.assertEqual(reason, 'jsonschema is not installed')

    def test_without_draft_2020_12(self):
        with mock.patch.dict(sys.modules, {'jsonschema': types.ModuleType('jsonschema')}):
            found, reason = check.validators(check.load_schema())
        self.assertEqual(found, [])
        self.assertIn('no Draft 2020-12 validator', reason)

    def test_script_exit_code_when_absent(self):
        with mock.patch.dict(sys.modules, {'jsonschema': None, 'referencing': None}), \
             mock.patch('builtins.print'):
            self.assertEqual(check.main(), check.SKIP)

if __name__ == '__main__':
    unittest.main()
