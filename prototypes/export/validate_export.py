#!/usr/bin/env python3
"""Independent validation of a Sonic Vault export (folder or ZIP) with readers that share no code with
sv_export: Python's zipfile, hashlib and wave, a RIFF chunk walker written here, and ffprobe (FFmpeg) when
it is installed. ffprobe is run as a separate program, never linked; its version is printed with the
results. A reader that is not available, or cannot read a file (wave and float WAV), is reported as such
and never counted as a pass.

Usage:
  validate_export.py EXPORT [--manifest FILE] [--source-map FILE] [--require-ffprobe] [--quiet]
    EXPORT        the pack folder, or the .zip
    --manifest    the manifest written beside the pack (default: the one inside it)
    --source-map  JSON {"<item_id>": "/path/to/source"}: copies are compared byte for byte with their
                  sources, and the metadata chunks (smpl, acid, inst, ...) of every copy with its source's
Checks, for every item the manifest lists as done:
  - present; size and SHA-256 as in the manifest;
  - WAV: RIFF/WAVE structure, format tag, rate, channels, bit depth and frame count as the manifest's
    output_format says (copies: the source's own format, unchanged; renders: the target's);
  - the same values through Python's wave (PCM only) and through ffprobe (if present);
  - ZIP: every CRC (testzip), and no entry beyond the manifest's items, programs, folders and manifest.
Exit: 0 all checks passed; 1 a check failed; 77 --require-ffprobe and ffprobe is missing.
"""
import argparse
import hashlib
import io
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
import zipfile
from pathlib import Path

MANIFEST = 'sonic-vault-manifest.json'
MANIFEST_FORMAT = 'export-manifest/1.1'
MANIFEST_SCHEMA = Path(__file__).resolve().parents[2] / 'modules' / 'sv_export' / 'schema' / 'export-manifest.schema.json'
EXTENSIBLE = 0xFFFE
ITEM_KEYS = ('path', 'kind', 'item_id', 'name', 'original_file', 'method', 'state', 'source_format', 'output_format',
             'source_content_hash', 'source_pcm_hash', 'recipe_hash')


def check_manifest(manifest):
    """The manifest against export-manifest/1.1: required structure with the standard library always, and
    the JSON schema when jsonschema is installed. Returns (failures, reader description)."""
    failures = []
    if manifest.get('format') != MANIFEST_FORMAT:
        failures.append(f'manifest format {manifest.get("format")!r}, expected {MANIFEST_FORMAT!r}')
    for key in ('job', 'pack', 'root', 'settings', 'items', 'programs', 'issues', 'summary'):
        if key not in manifest:
            failures.append(f'manifest has no {key!r}')
    for i, item in enumerate(manifest.get('items', [])):
        missing = [k for k in ITEM_KEYS if k not in item]
        if missing:
            failures.append(f'manifest item {i} lacks {missing}')
        if item.get('state') == 'done' and not ('output_bytes' in item and 'output_sha256' in item):
            failures.append(f'manifest item {i} is done but has no output_bytes/output_sha256')
    reader = 'manifest structure (standard library)'
    try:
        import jsonschema
    except ImportError:
        return failures, reader + '; JSON schema not checked: jsonschema is not installed'
    schema = json.loads(MANIFEST_SCHEMA.read_text(encoding='utf-8'))
    cls = getattr(jsonschema, 'Draft202012Validator', None)
    if cls is None:
        return failures, reader + '; JSON schema not checked: this jsonschema has no Draft 2020-12 validator'
    cls.check_schema(schema)
    for e in sorted(cls(schema).iter_errors(manifest), key=lambda e: list(e.absolute_path)):
        failures.append(f'manifest schema: {list(e.absolute_path)}: {e.message}')
    return failures, reader + '; JSON schema (jsonschema)'


def parse_riff(data):
    """Returns {'format_tag', 'channels', 'rate', 'bits', 'frames', 'chunks'} or raises ValueError."""
    if len(data) < 12 or data[0:4] != b'RIFF' or data[8:12] != b'WAVE':
        raise ValueError('not a RIFF/WAVE file')
    riff_size = struct.unpack('<I', data[4:8])[0]
    if riff_size + 8 != len(data):
        raise ValueError(f'RIFF size {riff_size + 8} != file size {len(data)}')
    pos, chunks, fmt, data_size = 12, [], None, None
    while pos + 8 <= len(data):
        cid = data[pos:pos + 4].decode('latin-1')
        size = struct.unpack('<I', data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if len(body) != size:
            raise ValueError(f'chunk {cid!r} runs past the end of the file')
        chunks.append(cid)
        if cid == 'fmt ':
            tag, channels, rate, _, align, bits = struct.unpack('<HHIIHH', body[:16])
            if tag == EXTENSIBLE and size >= 40:
                tag = struct.unpack('<H', body[24:26])[0]   # the sub-format GUID starts with the format tag
            fmt = {'format_tag': tag, 'channels': channels, 'rate': rate, 'bits': bits, 'align': align}
        elif cid == 'data':
            data_size = size
        pos += 8 + size + (size & 1)
    if fmt is None or data_size is None:
        raise ValueError('missing fmt or data chunk')
    if fmt['align'] == 0 or data_size % fmt['align']:
        raise ValueError('data size is not a whole number of frames')
    fmt['frames'] = data_size // fmt['align']
    fmt['chunks'] = chunks
    return fmt


def ffprobe_path():
    return shutil.which('ffprobe')


def ffprobe_version(exe):
    out = subprocess.run([exe, '-version'], capture_output=True, text=True, check=False).stdout
    return out.splitlines()[0] if out else 'unknown version'


def ffprobe_stream(exe, path):
    out = subprocess.run([exe, '-v', 'error', '-print_format', 'json', '-show_streams', path],
                         capture_output=True, text=True, check=False)
    streams = json.loads(out.stdout or '{}').get('streams', [])
    return streams[0] if streams else None


class Export:
    """Reads files from a pack folder or a ZIP by their path inside the pack."""

    def __init__(self, path, manifest_path):
        self.zip = None
        if zipfile.is_zipfile(path):
            self.zip = zipfile.ZipFile(path)
            if manifest_path:
                self.manifest = json.loads(Path(manifest_path).read_text(encoding='utf-8'))
            else:
                inside = [n for n in self.zip.namelist() if n.count('/') == 1 and n.endswith('/' + MANIFEST)]
                if len(inside) != 1:
                    raise SystemExit('FAIL: no manifest inside the archive (use --manifest for one written beside it)')
                self.manifest = json.loads(self.zip.read(inside[0]).decode('utf-8'))
            self.root = self.manifest['root']
        else:
            self.folder = path
            self.manifest = json.loads(Path(manifest_path or os.path.join(path, MANIFEST)).read_text(encoding='utf-8'))
            self.root = self.manifest['root']

    def read(self, rel):
        if self.zip:
            return self.zip.read(self.root + '/' + rel)
        with open(os.path.join(self.folder, *rel.split('/')), 'rb') as f:
            return f.read()

    def path_for_tools(self, rel, tmpdir):
        if self.zip:
            p = os.path.join(tmpdir, 'probe' + os.path.splitext(rel)[1])
            with open(p, 'wb') as f:
                f.write(self.read(rel))
            return p
        return os.path.join(self.folder, *rel.split('/'))


def validate(export_path, manifest_path=None, source_map=None, require_ffprobe=False, quiet=False):
    failures, notes = [], []
    counts = {'items': 0, 'riff': 0, 'wave': 0, 'wave_not_applicable': 0, 'ffprobe': 0, 'source_bytes': 0, 'metadata': 0, 'programs': 0}
    exe = ffprobe_path()
    if require_ffprobe and not exe:
        print('SKIP: ffprobe is not installed (--require-ffprobe)')
        return 77
    ex = Export(export_path, manifest_path)
    sources = json.loads(Path(source_map).read_text(encoding='utf-8')) if source_map else {}

    def fail(msg):
        failures.append(msg)

    manifest_failures, manifest_reader = check_manifest(ex.manifest)
    for m in manifest_failures:
        fail(m)

    with tempfile.TemporaryDirectory() as tmp:
        for item in ex.manifest['items']:
            if item.get('state') != 'done':
                continue
            counts['items'] += 1
            rel = item['path']
            try:
                data = ex.read(rel)
            except (KeyError, FileNotFoundError):
                fail(f'{rel}: missing')
                continue
            if len(data) != item['output_bytes']:
                fail(f'{rel}: {len(data)} bytes, manifest says {item["output_bytes"]}')
            if hashlib.sha256(data).hexdigest() != item['output_sha256']:
                fail(f'{rel}: SHA-256 differs from the manifest')
            want = item['output_format']
            if want['container'] != 'wav':
                notes.append(f'{rel}: container {want["container"]} not checked (WAV only)')
                continue
            try:
                riff = parse_riff(data)
                counts['riff'] += 1
            except ValueError as e:
                fail(f'{rel}: {e}')
                continue
            if riff['format_tag'] not in (1, 3) and item['method'] == 'copy':
                # A copy in a format this script does not read (ADPCM and others): its bytes against the source, when given.
                src_path = sources.get(str(item['item_id']))
                if src_path:
                    counts['source_bytes'] += 1
                    if Path(src_path).read_bytes() != data:
                        fail(f'{rel}: differs from its source {src_path}')
                notes.append(f'{rel}: a copy in WAV format {riff["format_tag"]}, which is not checked (size and SHA-256 as the manifest says'
                             + (', and the same bytes as its source)' if src_path else '; no source was given to compare)'))
                continue
            is_float = riff['format_tag'] == 3
            expect = {'rate': int(round(want['sample_rate'])), 'channels': want['channels'], 'bits': want['bit_depth'], 'float': want['float']}
            got = {'rate': riff['rate'], 'channels': riff['channels'], 'bits': riff['bits'], 'float': is_float}
            if got != expect:
                fail(f'{rel}: RIFF says {got}, manifest output_format says {expect}')
            if item['method'] == 'copy':
                src = item['source_format']
                if src['frames'] and riff['frames'] != src['frames']:
                    fail(f'{rel}: {riff["frames"]} frames, source had {src["frames"]}')
            if is_float:
                counts['wave_not_applicable'] += 1
            else:
                try:
                    with wave.open(io.BytesIO(data)) as w:
                        wv = {'rate': w.getframerate(), 'channels': w.getnchannels(), 'bits': w.getsampwidth() * 8, 'frames': w.getnframes()}
                    counts['wave'] += 1
                    if (wv['rate'], wv['channels'], wv['bits'], wv['frames']) != (riff['rate'], riff['channels'], riff['bits'], riff['frames']):
                        fail(f'{rel}: wave reads {wv}, RIFF walker reads {riff}')
                except wave.Error as e:
                    fail(f'{rel}: Python wave cannot read it: {e}')
            if exe:
                st = ffprobe_stream(exe, ex.path_for_tools(rel, tmp))
                if not st:
                    fail(f'{rel}: ffprobe found no audio stream')
                else:
                    counts['ffprobe'] += 1
                    bits = int(st.get('bits_per_sample') or st.get('bits_per_raw_sample') or 0)
                    fp = {'rate': int(st.get('sample_rate', 0)), 'channels': int(st.get('channels', 0)), 'bits': bits,
                          'float': st.get('codec_name', '').startswith('pcm_f'), 'frames': int(st.get('duration_ts', -1))}
                    if fp != {**got, 'frames': riff['frames']}:
                        fail(f'{rel}: ffprobe reads {fp}, RIFF walker reads {got} with {riff["frames"]} frames')
            src_path = sources.get(str(item['item_id']))
            if src_path and item['method'] == 'copy':
                with open(src_path, 'rb') as f:
                    src = f.read()
                counts['source_bytes'] += 1
                if src != data:
                    fail(f'{rel}: differs from its source {src_path}')
                src_chunks = [c for c in parse_riff(src)['chunks'] if c not in ('fmt ', 'data')]
                out_chunks = [c for c in riff['chunks'] if c not in ('fmt ', 'data')]
                counts['metadata'] += 1
                if src_chunks != out_chunks:
                    fail(f'{rel}: metadata chunks {out_chunks}, source had {src_chunks}')
        for prog in ex.manifest.get('programs', []):
            counts['programs'] += 1
            try:
                data = ex.read(prog['path'])
            except (KeyError, FileNotFoundError):
                fail(prog['path'] + ': program missing')
                continue
            if hashlib.sha256(data).hexdigest() != prog['output_sha256']:
                fail(prog['path'] + ': program SHA-256 differs from the manifest')
        if ex.zip:
            bad = ex.zip.testzip()
            if bad is not None:
                fail(f'zip: CRC error in {bad}')
            allowed = {ex.root + '/', ex.root + '/' + MANIFEST}
            allowed |= {ex.root + '/' + i['path'] for i in ex.manifest['items'] if i.get('state') == 'done'}
            allowed |= {ex.root + '/' + p['path'] for p in ex.manifest.get('programs', [])}
            for name in ex.zip.namelist():
                if name.endswith('/') and name.startswith(ex.root + '/'):
                    continue
                if name not in allowed:
                    fail(f'zip: unexpected entry {name}')

    if ex.zip:
        ex.zip.close()
    readers = [manifest_reader, 'RIFF walker (this script)', f'Python wave ({counts["wave"]} files; {counts["wave_not_applicable"]} float files it cannot read)']
    readers.append(f'ffprobe: {ffprobe_version(exe)} ({counts["ffprobe"]} files)' if exe else 'ffprobe: not installed, not run')
    if ex.zip is not None:
        readers.append('Python zipfile (testzip)')
    if not quiet:
        for n in notes:
            print('NOTE: ' + n)
        for f in failures:
            print('FAIL: ' + f)
    print(f'{"OK" if not failures else "FAILED"}: {counts["items"]} items, {counts["programs"]} programs; '
          f'{counts["source_bytes"]} compared with sources, {counts["metadata"]} metadata chunk lists compared; readers: '
          + '; '.join(readers))
    return 1 if failures else 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('export')
    ap.add_argument('--manifest')
    ap.add_argument('--source-map')
    ap.add_argument('--require-ffprobe', action='store_true')
    ap.add_argument('--quiet', action='store_true')
    a = ap.parse_args(argv)
    return validate(a.export, a.manifest, a.source_map, a.require_ffprobe, a.quiet)


if __name__ == '__main__':
    sys.exit(main())
