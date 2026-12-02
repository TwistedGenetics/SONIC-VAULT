"""Tests of validate_export.py on exports made here with Python's own wave and zipfile (standard library),
so the validator is checked against files sv_export did not write. Each failure the validator should
catch is planted once."""
import contextlib
import hashlib
import io
import json
import shutil
import struct
import tempfile
import unittest
import wave
import zipfile
from pathlib import Path

import validate_export as ve


def pcm_wav(rate, channels, width, frames, extra_chunks=b''):
    buf = io.BytesIO()
    with wave.open(buf, 'wb') as w:
        w.setnchannels(channels)
        w.setsampwidth(width)
        w.setframerate(rate)
        w.writeframes(bytes((i * 7) % 251 for i in range(frames * channels * width)))
    data = buf.getvalue()
    if extra_chunks:   # insert metadata chunks before 'data' and fix the RIFF size
        i = data.index(b'data')
        data = data[:i] + extra_chunks + data[i:]
        data = data[:4] + struct.pack('<I', len(data) - 8) + data[8:]
    return data


def float_wav(rate, channels, frames):
    fmt = struct.pack('<HHIIHH', 3, channels, rate, rate * channels * 4, channels * 4, 32)
    body = struct.pack('<%df' % (frames * channels), *[0.25] * (frames * channels))
    chunks = b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(body)) + body
    return b'RIFF' + struct.pack('<I', 4 + len(chunks)) + b'WAVE' + chunks


SMPL = b'smpl' + struct.pack('<I', 36) + struct.pack('<9I', 0, 0, 22675, 60, 0, 0, 0, 0, 0)


def item(i, path, data, rate, channels, bits, is_float=False, frames=0, method='copy'):
    fmt = {'container': 'wav', 'sample_rate': rate, 'bit_depth': bits, 'float': is_float, 'channels': channels}
    return {'path': path, 'kind': 'original', 'item_id': i, 'name': Path(path).stem, 'original_file': Path(path).name,
            'state': 'done', 'method': method, 'output_bytes': len(data), 'output_sha256': hashlib.sha256(data).hexdigest(),
            'source_format': {**fmt, 'frames': frames}, 'output_format': {**fmt, 'dither': 'none'},
            'source_content_hash': '0' * 32, 'source_pcm_hash': '1' * 32, 'recipe_hash': ''}


def manifest(items):
    """A complete export-manifest/1.1, as sv_export writes it."""
    return {
        'format': 'export-manifest/1.1',
        'job': {'id': '0190c2a1-7e00-7000-8000-000000000001', 'created_at': '2026-12-02T12:00:00.000Z', 'app_version': 'test', 'target': 'folder'},
        'pack': {'name': 'Pack', 'short_name': '', 'manufacturer': '', 'version': '', 'description': '', 'genre': ''},
        'root': 'Pack',
        'settings': {'naming': 'naming-template/1.0', 'template': '{name}', 'file_system': 'apfs', 'charset': 'unicode',
                     'hierarchy': 'tree', 'collisions': 'suffix', 'note_naming': 'C3', 'manifest': 'inside',
                     'audio': {'mode': 'keep', 'container': 'wav', 'sample_rate': 0, 'bit_depth': 0, 'float': False, 'channels': 0, 'dither': 'tpdf'},
                     'profile': {'id': '', 'version': ''}},
        'items': items, 'programs': [], 'issues': [],
        'summary': {'items': len(items), 'done': len(items), 'failed': 0, 'skipped': 0},
    }


class ValidateExport(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.pack = self.tmp / 'Pack'
        (self.pack / 'Drums').mkdir(parents=True)
        self.files = {
            'Drums/kick.wav': pcm_wav(44100, 1, 2, 400, SMPL),
            'Drums/snare.wav': pcm_wav(48000, 2, 3, 300),
            'pad.wav': float_wav(96000, 2, 200),
        }
        self.items = [
            item(1, 'Drums/kick.wav', self.files['Drums/kick.wav'], 44100, 1, 16, frames=400),
            item(2, 'Drums/snare.wav', self.files['Drums/snare.wav'], 48000, 2, 24, frames=300),
            item(3, 'pad.wav', self.files['pad.wav'], 96000, 2, 32, is_float=True, frames=200),
        ]
        self.sources = self.tmp / 'sources'
        self.sources.mkdir()
        smap = {}
        for i, (rel, data) in zip(self.items, self.files.items()):
            (self.pack / rel).write_bytes(data)
            (self.sources / Path(rel).name).write_bytes(data)
            smap[str(i['item_id'])] = str(self.sources / Path(rel).name)
        self.smap = self.tmp / 'map.json'
        self.smap.write_text(json.dumps(smap))
        self.write_manifest()

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def write_manifest(self):
        (self.pack / ve.MANIFEST).write_text(json.dumps(manifest(self.items)))

    def run_validator(self, target=None, **kw):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            rc = ve.validate(str(target or self.pack), source_map=str(self.smap), **kw)
        return rc, out.getvalue()

    def zip_pack(self, extra=None):
        z = self.tmp / 'Pack.zip'
        with zipfile.ZipFile(z, 'w') as zf:
            zf.writestr('Pack/', b'')
            zf.writestr('Pack/Drums/', b'')
            for rel, data in self.files.items():
                zf.writestr('Pack/' + rel, data)
            zf.writestr('Pack/' + ve.MANIFEST, (self.pack / ve.MANIFEST).read_text())
            if extra:
                zf.writestr(extra, b'x')
        return z

    def test_a_good_folder_passes_and_names_its_readers(self):
        rc, out = self.run_validator()
        self.assertEqual(rc, 0, out)
        self.assertIn('Python wave (2 files; 1 float files it cannot read)', out)
        self.assertIn('3 compared with sources, 3 metadata chunk lists compared', out)
        self.assertIn('ffprobe', out)

    def test_a_good_zip_passes(self):
        rc, out = self.run_validator(self.zip_pack())
        self.assertEqual(rc, 0, out)
        self.assertIn('Python zipfile', out)

    def test_a_changed_byte_fails(self):
        p = self.pack / 'Drums/kick.wav'
        b = bytearray(p.read_bytes())
        b[-1] ^= 1
        p.write_bytes(bytes(b))
        rc, out = self.run_validator()
        self.assertEqual(rc, 1)
        self.assertIn('SHA-256 differs', out)
        self.assertIn('differs from its source', out)

    def test_a_format_other_than_promised_fails(self):
        self.items[1]['output_format']['sample_rate'] = 44100
        self.write_manifest()
        rc, out = self.run_validator()
        self.assertEqual(rc, 1)
        self.assertIn('Drums/snare.wav: RIFF says', out)

    def test_lost_metadata_fails(self):
        (self.sources / 'snare.wav').write_bytes(pcm_wav(48000, 2, 3, 300, SMPL))
        rc, out = self.run_validator()
        self.assertEqual(rc, 1)
        self.assertIn('metadata chunks', out)

    def test_a_broken_riff_size_fails(self):
        p = self.pack / 'pad.wav'
        b = bytearray(p.read_bytes())
        b[4:8] = struct.pack('<I', 12)
        p.write_bytes(bytes(b))
        self.items[2] = item(3, 'pad.wav', bytes(b), 96000, 2, 32, is_float=True, frames=200)
        self.write_manifest()
        rc, out = self.run_validator()
        self.assertEqual(rc, 1)
        self.assertIn('RIFF size', out)

    def test_an_unexpected_zip_entry_fails(self):
        rc, out = self.run_validator(self.zip_pack(extra='Pack/.DS_Store'))
        self.assertEqual(rc, 1)
        self.assertIn('unexpected entry Pack/.DS_Store', out)

    def test_a_manifest_of_another_format_fails(self):
        m = manifest(self.items)
        m['format'] = 'export-manifest/1.0'
        (self.pack / ve.MANIFEST).write_text(json.dumps(m))
        rc, out = self.run_validator()
        self.assertEqual(rc, 1)
        self.assertIn("manifest format 'export-manifest/1.0'", out)

    def test_a_manifest_item_without_1_1_fields_fails(self):
        del self.items[0]['source_pcm_hash']
        self.write_manifest()
        rc, out = self.run_validator()
        self.assertEqual(rc, 1)
        self.assertIn("lacks ['source_pcm_hash']", out)

    def test_the_manifest_schema_is_applied_when_jsonschema_is_installed(self):
        try:
            import jsonschema  # noqa: F401  (optional)
        except ImportError:
            self.skipTest('jsonschema is not installed; the standard-library structure checks still ran')
        self.items[0]['source_content_hash'] = 'not hex'
        self.write_manifest()
        rc, out = self.run_validator()
        self.assertEqual(rc, 1)
        self.assertIn("manifest schema: ['items', 0, 'source_content_hash']", out)
        self.assertIn('JSON schema (jsonschema)', out)

    def test_missing_ffprobe_is_a_skip_when_required(self):
        orig = ve.ffprobe_path
        ve.ffprobe_path = lambda: None
        try:
            rc, out = self.run_validator(require_ffprobe=True)
            self.assertEqual(rc, 77)
            rc, out = self.run_validator()
            self.assertEqual(rc, 0)
            self.assertIn('ffprobe: not installed, not run', out)
        finally:
            ve.ffprobe_path = orig


if __name__ == '__main__':
    unittest.main()
