#!/usr/bin/env python3
"""Independent read-back of an archive written by sv_export's ZIP writer, using Python's zipfile and
hashlib (not the C++ code under test).

Usage: python3 -I zip_readback.py ARCHIVE SPEC.json
SPEC: {"entries": [{"name": "...", "source": "/path/or/null"}], "manifest": "Root/sonic-vault-manifest.json"}
Checks: the archive opens; every CRC verifies (testzip); entry names and order are exactly as expected;
every entry is STORED; UTF-8 flag on non-ASCII names; Unix modes; contents equal the source files;
the manifest's SHA-256 and sizes match the archived bytes; nothing follows the end record.
Exit 0 when every check passes; 1 with a message otherwise.
"""
import hashlib
import json
import struct
import sys
import zipfile


def fail(msg):
    print('FAIL: ' + msg)
    sys.exit(1)


def main():
    archive, spec_path = sys.argv[1], sys.argv[2]
    with open(spec_path, encoding='utf-8') as f:
        spec = json.load(f)
    if not zipfile.is_zipfile(archive):
        fail('not a zip file')
    with open(archive, 'rb') as f:
        raw = f.read()
    if raw[-22:-18] != b'PK\x05\x06':
        fail('the end-of-central-directory record is not the last 22 bytes (trailing data or a comment)')
    entries_total = struct.unpack('<H', raw[-12:-10])[0]

    with zipfile.ZipFile(archive) as z:
        bad = z.testzip()
        if bad is not None:
            fail('CRC or header error in ' + bad)
        names = z.namelist()
        expected = [e['name'] for e in spec['entries']]
        if names != expected:
            fail(f'entries differ:\n  got      {names}\n  expected {expected}')
        if entries_total != len(names):
            fail('entry count in the end record differs')
        for info in z.infolist():
            if info.compress_type != zipfile.ZIP_STORED:
                fail(info.filename + ' is not STORED')
            if any(ord(c) > 127 for c in info.filename) and not (info.flag_bits & 0x800):
                fail(info.filename + ' has non-ASCII characters but no UTF-8 flag')
            if info.create_system != 3:
                fail(info.filename + ' not made by Unix')
            mode = info.external_attr >> 16
            want = 0o40755 if info.filename.endswith('/') else 0o100644
            if mode != want:
                fail(f'{info.filename} mode {oct(mode)} != {oct(want)}')
        for e in spec['entries']:
            if e.get('source'):
                data = z.read(e['name'])
                with open(e['source'], 'rb') as f:
                    src = f.read()
                if data != src:
                    fail(e['name'] + ' differs from its source')
        manifest = json.loads(z.read(spec['manifest']).decode('utf-8'))
        root = manifest['root']
        done = 0
        for item in manifest['items']:
            if item['state'] != 'done':
                if (root + '/' + item['path']) in names:
                    fail(item['path'] + ' is not done but is in the archive')
                continue
            done += 1
            data = z.read(root + '/' + item['path'])
            if hashlib.sha256(data).hexdigest() != item['output_sha256']:
                fail(item['path'] + ': SHA-256 in the manifest does not match')
            if len(data) != item['output_bytes']:
                fail(item['path'] + ': size in the manifest does not match')
        sources = sum(1 for e in spec['entries'] if e.get('source'))
        if done != sources:
            fail(f'{done} done items in the manifest, {sources} expected')
    print(f'OK: {len(names)} entries, {done} files verified with zipfile and hashlib')


if __name__ == '__main__':
    main()
