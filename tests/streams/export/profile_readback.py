#!/usr/bin/env python3
"""Read-back of a written export against the rules documented for its profile, with readers that share no
code with sv_export: Python's json, hashlib, struct, unicodedata and xml.etree, and an SFZ reader and a RIFF
chunk walker written here.

Every rule has an id, the source it comes from, and the status of that knowledge. The table is RULES below
and docs/research/export/FORMAT-RULES.md (the test checks that the document lists every rule this reader
uses, with the same status). Three kinds of rule:

  specified   Sonic Vault's own format or the profile's export block: what the export promises to write.
              A violation is a FAIL.
  unverified  Format or file-system knowledge that has not been checked against the cited document, a
              reference file or a device (profile facts "to-verify", ARCHITECTURE 5.3 "to verify", the
              XPM notes). The export is still held to it: a violation is a FAIL. A pass shows that the
              file follows what is written down, NOT that a player or a device loads it.
  fact        A device fact of the profile, compared with what was written. A difference is a MISMATCH
              (reported, not a failure of the writer): the test decides what it expects, and the person
              sees it as a pack-QA finding. The fact's own status (to-verify, verified) is reported.

Nothing here verifies a device. Every result says so: "device_verified": false.

Usage: profile_readback.py PROFILE.json PACK_DIR RESULT.json [--programs sfz,dspreset,xpm]
       profile_readback.py --list-rules
  PACK_DIR   the written pack folder; a manifest beside it is <PACK_DIR>.sonic-vault-manifest.json
  RESULT     JSON: {"profile", "profile_status", "compatibility", "device_verified": false,
                    "rules": [{"id", "source", "status", "outcome": "pass"|"fail"|"mismatch"|"not-applicable",
                               "checked", "detail"}], "failed": [...ids], "mismatches": [{"id", "fact", "file", ...}]}
Exit: 0 no rule failed (mismatches are allowed); 1 a rule failed; 2 usage or unreadable input.
"""
import hashlib
import json
import struct
import sys
import unicodedata
import xml.etree.ElementTree as ET
from pathlib import Path

MANIFEST = 'sonic-vault-manifest.json'
ARCH = 'docs/research/export/ARCHITECTURE.md'
XPM = 'docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md'
UNVERIFIED_ISSUE = 'hardware-compatibility-unverified'

# id: (what is checked, source, status)
RULES = {
    'MAN-PLACE': ('the manifest is where the profile puts it (inside the pack, or beside it), and nowhere else',
                  'profile export.manifest; ' + ARCH + ' section 7', 'specified'),
    'MAN-FORMAT': ('the manifest is JSON, export-manifest/1.1, and names this profile and its version',
                   'modules/sv_export/schema/export-manifest.schema.json', 'specified'),
    'MAN-FILES': ('every item the manifest lists as done is in the pack with the recorded size and SHA-256; so is every program; '
                  'the pack holds no other file',
                  'modules/sv_export/schema/export-manifest.schema.json', 'specified'),
    'MAN-UNVERIFIED': ('a device profile, and an MPC program, are marked hardware-compatibility-unverified in the manifest',
                       'owner decision D-51; ' + XPM + ' "Where it says so"', 'specified'),
    'NAME-NFC': ('every file and folder name is Unicode NFC', ARCH + ' section 5.4', 'specified'),
    'NAME-CHARSET': ('with charset ascii, every name is ASCII', 'profile export.charset; ' + ARCH + ' section 5.2 step 3', 'specified'),
    'NAME-LENGTH-DEVICE': ('with max_name_chars, no name is longer (the extension counted or not, as the profile says)',
                           'profile export.max_name_chars, export.char_limit_includes_extension', 'specified'),
    'NAME-FORBIDDEN': ('no name holds a character the target file system forbids, a control character, or (FAT family) a '
                       'trailing dot or space', ARCH + ' section 5.3 (table: to verify)', 'unverified'),
    'NAME-LENGTH-FS': ('no name is over the file system\'s limit (255 UTF-16 units; APFS and ext4: 255 UTF-8 bytes)',
                       ARCH + ' section 5.3 (table: to verify)', 'unverified'),
    'NAME-CASE': ('on a case-insensitive target, no two names in one folder are equal after case folding and NFD',
                  ARCH + ' section 5.3 (table: to verify)', 'unverified'),
    'LAYOUT': ('the folder depth follows the profile: flat (no folder), sections (one level), tree (any)',
               'profile export.hierarchy; ' + ARCH + ' section 3', 'specified'),
    'AUDIO-RIFF': ('every audio file is a well-formed RIFF/WAVE file: sizes consistent, one fmt and one data chunk, '
                   'the data a whole number of frames', 'profile export.audio.container; RIFF/WAVE (Microsoft/IBM Multimedia '
                   'Programming Interface and Data Specifications 1.0)', 'specified'),
    'AUDIO-CONVERT': ('with audio mode convert, every file has the profile\'s sample rate and word length (0: kept), is PCM '
                      'unless float is asked for, and keeps its source\'s channels unless the profile sets them',
                      'profile export.audio', 'specified'),
    'AUDIO-KEEP': ('with audio mode keep, every copied file has its source\'s rate, word length and channels',
                   'profile export.audio.mode', 'specified'),
    'FACT-CONTAINERS': ('each file\'s container is one the profile\'s fact lists', 'profile facts["audio.containers"]', 'fact'),
    'FACT-RATES': ('each file\'s sample rate is one the profile\'s fact lists', 'profile facts["audio.sample_rates"]', 'fact'),
    'FACT-DEPTHS': ('each file\'s word length is one the profile\'s fact lists', 'profile facts["audio.bit_depths"]', 'fact'),
    'FACT-CHANNELS': ('each file\'s channel count is one the profile\'s fact lists', 'profile facts["audio.channels"]', 'fact'),
    'FACT-NAME-LENGTH': ('each name is within the profile\'s fact', 'profile facts["names.max_length"]', 'fact'),
    'FACT-NAME-CHARSET': ('with the fact "ascii", each name is ASCII', 'profile facts["names.charset"]', 'fact'),
    'SFZ-TEXT': ('an .sfz program is UTF-8 text', 'profile sfz facts["file.encoding"] (to verify against sfzformat.com)', 'unverified'),
    'SFZ-HEADERS': ('it uses only the headers the profile lists', 'profile sfz facts["file.headers"] (to verify against sfzformat.com)',
                    'unverified'),
    'SFZ-OPCODES': ('it uses only the opcodes the profile lists', 'profile sfz facts["file.opcodes_used"] (to verify against '
                    'sfzformat.com)', 'unverified'),
    'SFZ-RANGES': ('keys and velocities are in range and ordered (0..127, lokey <= hikey, 1 <= lovel <= hivel <= 127); '
                   'seq_position is within seq_length', 'profile sfz facts["file.opcodes_used"] (to verify against sfzformat.com)',
                   'unverified'),
    'SFZ-SAMPLES': ('every region has a sample, relative to the program, with forward slashes, and the file is in the pack',
                    'profile sfz facts["file.sample_paths"] (to verify against sfzformat.com)', 'unverified'),
    'DS-STRUCTURE': ('a .dspreset program is well-formed XML: <DecentSampler> root, <groups>, <group>, <sample>',
                     'profile decent-sampler facts["file.structure"] (to verify against the Decent Sampler documentation)',
                     'unverified'),
    'DS-ATTRIBUTES': ('every <sample> has path, rootNote, loNote, hiNote, loVel and hiVel, in range and ordered',
                      'profile decent-sampler facts["file.structure"] (to verify against the Decent Sampler documentation)',
                      'unverified'),
    'DS-SAMPLES': ('every sample path is relative to the preset and the file is in the pack',
                   'profile decent-sampler facts["file.sample_paths"] (to verify against the Decent Sampler documentation)',
                   'unverified'),
    'XPM-NOTICE': ('an .xpm program says in the file that its hardware compatibility is unverified',
                   XPM + ' "Where it says so"', 'specified'),
    'XPM-ROOT': ('root <MPCVObject> with <Version>/<File_Version> and <Application>', XPM + ' source 2 (to verify)', 'unverified'),
    'XPM-PROGRAM': ('one <Program> of type Drum or Keygroup with a <ProgramName>; a keygroup program\'s '
                    '<KeygroupNumKeygroups> is its number of instruments', XPM + ' sources 1 and 2 (to verify)', 'unverified'),
    'XPM-INSTRUMENTS': ('instruments are numbered 1..n in order; a keygroup has LowNote <= HighNote in 0..127; a drum '
                        'program maps every pad to a note', XPM + ' sources 1 and 2 (to verify)', 'unverified'),
    'XPM-LAYERS': ('layers are numbered 1..m, at most 4 per instrument, with VelStart <= VelEnd in 0..127',
                   XPM + ' sources 1 and 3 (the limit of 4: to verify)', 'unverified'),
    'XPM-SAMPLES': ('SampleName is the stem of SampleFile, and SampleFile is beside the program',
                    XPM + ' source 1; profile akai-mpc-standalone facts["programs.reference_by"] (to verify)', 'unverified'),
}

FAT_FORBIDDEN = set('"*/:<>?\\|')
FS_RULES = {   # forbidden characters, name limit unit, trailing dot/space refused, case-insensitive (ARCHITECTURE 5.3)
    'apfs': (set('/:'), 'utf8', False, True),
    'hfs+': (set('/:'), 'utf16', False, True),
    'exfat': (FAT_FORBIDDEN, 'utf16', True, True),
    'fat32': (FAT_FORBIDDEN, 'utf16', True, True),
    'ntfs': (FAT_FORBIDDEN, 'utf16', True, True),
    'ext4': (set('/'), 'utf8', False, False),
}


class Report:
    def __init__(self):
        self.rows = {}
        self.mismatches = []

    def _row(self, rule, fact_status=None):
        if rule not in self.rows:
            what, source, status = RULES[rule]
            self.rows[rule] = {'id': rule, 'what': what, 'source': source, 'status': status, 'outcome': 'not-applicable',
                               'checked': 0, 'detail': ''}
            if fact_status is not None:
                self.rows[rule]['fact_status'] = fact_status
        return self.rows[rule]

    def not_applicable(self, rule, why):
        row = self._row(rule)
        if row['checked'] == 0:
            row['detail'] = why

    def check(self, rule, ok, detail=''):
        row = self._row(rule)
        row['checked'] += 1
        if ok:
            if row['outcome'] == 'not-applicable':
                row['outcome'] = 'pass'
                row['detail'] = ''
        elif row['outcome'] != 'fail':
            row['outcome'] = 'fail'
            row['detail'] = detail
        return ok

    def fact(self, rule, fact_key, fact_status, ok, file, detail):
        row = self._row(rule, fact_status)
        row['checked'] += 1
        if ok:
            if row['outcome'] == 'not-applicable':
                row['outcome'] = 'pass'
                row['detail'] = ''
        else:
            if row['outcome'] != 'mismatch':
                row['outcome'] = 'mismatch'
                row['detail'] = detail
            self.mismatches.append({'id': rule, 'fact': fact_key, 'fact_status': fact_status, 'file': file, 'detail': detail})


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def read_wav(path):
    """(None, error) or ({'format', 'channels', 'rate', 'bits', 'float', 'frames'}, None), from the file's own chunks."""
    data = path.read_bytes()
    if len(data) < 12 or data[:4] != b'RIFF' or data[8:12] != b'WAVE':
        return None, 'not RIFF/WAVE'
    if struct.unpack('<I', data[4:8])[0] + 8 != len(data):
        return None, 'RIFF size differs from the file size'
    pos, fmt, payload, fmts, datas = 12, None, None, 0, 0
    while pos + 8 <= len(data):
        cid, size = data[pos:pos + 4], struct.unpack('<I', data[pos + 4:pos + 8])[0]
        if pos + 8 + size > len(data):
            return None, 'chunk ' + cid.decode('latin-1') + ' runs past the end of the file'
        if cid == b'fmt ':
            fmts += 1
            fmt = data[pos + 8:pos + 8 + size]
        elif cid == b'data':
            datas += 1
            payload = size
        pos += 8 + size + (size & 1)
    if pos != len(data):
        return None, 'bytes after the last chunk'
    if fmts != 1 or datas != 1 or fmt is None or len(fmt) < 16:
        return None, f'{fmts} fmt and {datas} data chunks'
    tag, channels, rate, _, align, bits = struct.unpack('<HHIIHH', fmt[:16])
    if tag == 0xFFFE:
        if len(fmt) < 40:
            return None, 'extensible fmt chunk too short'
        tag = struct.unpack('<H', fmt[24:26])[0]
    if tag not in (1, 3):
        return None, f'format tag {tag}'
    if channels < 1 or align != channels * ((bits + 7) // 8) or payload % align != 0:
        return None, 'block align or data size is not a whole number of frames'
    return {'channels': channels, 'rate': rate, 'bits': bits, 'float': tag == 3, 'frames': payload // align}, None


def parse_sfz(text):
    """[(header, {opcode: value})], and the list of headers in order. sample= reads to the end of its line."""
    sections, headers, current = [], [], None
    for line in text.splitlines():
        cut = line.find('//')
        if cut >= 0:
            line = line[:cut]
        i = 0
        while i < len(line):
            if line[i] in ' \t':
                i += 1
                continue
            if line[i] == '<':
                close = line.index('>', i)
                current = (line[i:close + 1], {})
                sections.append(current)
                headers.append(current[0])
                i = close + 1
                continue
            eq = line.index('=', i)
            key = line[i:eq]
            if key == 'sample':
                value, i = line[eq + 1:].strip(), len(line)
            else:
                end = eq + 1
                while end < len(line) and line[end] not in ' \t':
                    end += 1
                value, i = line[eq + 1:end], end
            if current is None:
                raise ValueError('an opcode before any header')
            current[1][key] = value
    return sections, headers


def as_int(s):
    try:
        return int(s)
    except (TypeError, ValueError):
        return None


def check_sfz(rep, program, pack, sfz_facts):
    raw = program.read_bytes()
    try:
        text = raw.decode('utf-8')
    except UnicodeDecodeError:
        rep.check('SFZ-TEXT', False, program.name + ' is not UTF-8')
        return
    rep.check('SFZ-TEXT', True)
    try:
        sections, headers = parse_sfz(text)
    except ValueError as e:
        rep.check('SFZ-HEADERS', False, f'{program.name}: {e}')
        return
    allowed_headers = set(sfz_facts['file.headers']['value'])
    allowed_opcodes = set(sfz_facts['file.opcodes_used']['value'])
    for h in headers:
        rep.check('SFZ-HEADERS', h in allowed_headers, f'{program.name}: header {h} is not in the profile\'s list')
    regions = [ops for h, ops in sections if h == '<region>']
    rep.check('SFZ-SAMPLES', len(regions) > 0, program.name + ' has no region')
    inherited = {}
    for h, ops in sections:
        for key in ops:
            rep.check('SFZ-OPCODES', key in allowed_opcodes, f'{program.name}: opcode {key} is not in the profile\'s list')
        if h != '<region>':
            inherited.update(ops)
            continue
        r = dict(inherited)
        r.update(ops)
        lo, hi, root = as_int(r.get('lokey')), as_int(r.get('hikey')), as_int(r.get('pitch_keycenter'))
        lv, hv = as_int(r.get('lovel', '1')), as_int(r.get('hivel', '127'))
        ok = None not in (lo, hi, root, lv, hv) and 0 <= lo <= hi <= 127 and 0 <= root <= 127 and 1 <= lv <= hv <= 127
        if 'seq_length' in r or 'seq_position' in r:
            n, p = as_int(r.get('seq_length')), as_int(r.get('seq_position', '1'))
            ok = ok and n is not None and p is not None and 1 <= p <= n
        rep.check('SFZ-RANGES', ok, f'{program.name}: region {r}')
        sample = r.get('sample', '')
        target = program.parent / r.get('default_path', '') / sample
        rep.check('SFZ-SAMPLES', bool(sample) and '\\' not in sample and not sample.startswith('/') and target.is_file()
                  and pack in target.resolve().parents, f'{program.name}: sample {sample!r} is not a file of the pack')


def check_dspreset(rep, program, pack):
    try:
        root = ET.fromstring(program.read_bytes())
    except ET.ParseError as e:
        rep.check('DS-STRUCTURE', False, f'{program.name}: not well-formed XML: {e}')
        return
    groups = root.findall('./groups/group')
    samples = root.findall('./groups/group/sample')
    rep.check('DS-STRUCTURE', root.tag == 'DecentSampler' and len(root.findall('groups')) == 1 and groups and samples,
              program.name + ': <DecentSampler>/<groups>/<group>/<sample> not found')
    for s in samples:
        vals = [as_int(s.get(k)) for k in ('rootNote', 'loNote', 'hiNote', 'loVel', 'hiVel')]
        ok = s.get('path') is not None and None not in vals
        if ok:
            rootn, lo, hi, lv, hv = vals
            ok = 0 <= lo <= hi <= 127 and 0 <= rootn <= 127 and 1 <= lv <= hv <= 127
        rep.check('DS-ATTRIBUTES', ok, f'{program.name}: <sample {s.attrib}>')
        path = s.get('path') or ''
        target = program.parent / path
        rep.check('DS-SAMPLES', bool(path) and not path.startswith('/') and '\\' not in path and target.is_file()
                  and pack in target.resolve().parents, f'{program.name}: sample path {path!r} is not a file of the pack')


def check_xpm(rep, program):
    raw = program.read_text(encoding='utf-8')
    rep.check('XPM-NOTICE', 'HARDWARE COMPATIBILITY UNVERIFIED' in raw, program.name + ' does not say it is unverified')
    try:
        root = ET.fromstring(raw)
    except ET.ParseError as e:
        rep.check('XPM-ROOT', False, f'{program.name}: not well-formed XML: {e}')
        return

    def text(el, tag):
        found = el.find(tag) if el is not None else None
        return (found.text or '').strip() if found is not None else None

    version = root.find('Version')
    rep.check('XPM-ROOT', root.tag == 'MPCVObject' and bool(text(version, 'File_Version')) and bool(text(version, 'Application')),
              program.name + ': <MPCVObject>/<Version>/<File_Version>, <Application>')
    programs = root.findall('Program')
    if not rep.check('XPM-PROGRAM', len(programs) == 1, f'{program.name}: {len(programs)} <Program> elements'):
        return
    p = programs[0]
    kind = p.get('type')
    instruments = p.findall('./Instruments/Instrument')
    ok = kind in ('Drum', 'Keygroup') and bool(text(p, 'ProgramName')) and len(instruments) > 0
    if kind == 'Keygroup':
        ok = ok and text(p, 'KeygroupNumKeygroups') == str(len(instruments))
    rep.check('XPM-PROGRAM', ok, f'{program.name}: type {kind!r}, name {text(p, "ProgramName")!r}, {len(instruments)} instruments')
    pads = {pn.get('number'): as_int(text(pn, 'Note')) for pn in p.findall('./PadNoteMap/PadNote')}
    for i, inst in enumerate(instruments, start=1):
        ok = inst.get('number') == str(i)
        if kind == 'Keygroup':
            lo, hi = as_int(text(inst, 'LowNote')), as_int(text(inst, 'HighNote'))
            ok = ok and lo is not None and hi is not None and 0 <= lo <= hi <= 127
        else:
            note = pads.get(str(i))
            ok = ok and note is not None and 0 <= note <= 127
        rep.check('XPM-INSTRUMENTS', ok, f'{program.name}: instrument {i} (numbered {inst.get("number")!r})')
        layers = inst.findall('./Layers/Layer')
        ok = 1 <= len(layers) <= 4
        for j, layer in enumerate(layers, start=1):
            a, b = as_int(text(layer, 'VelStart')), as_int(text(layer, 'VelEnd'))
            ok = ok and layer.get('number') == str(j) and a is not None and b is not None and 0 <= a <= b <= 127
            name, file = text(layer, 'SampleName'), text(layer, 'SampleFile')
            rep.check('XPM-SAMPLES', bool(file) and '/' not in file and '\\' not in file and name == Path(file).stem
                      and (program.parent / file).is_file(), f'{program.name}: instrument {i} layer {j}: {file!r}')
        rep.check('XPM-LAYERS', ok, f'{program.name}: instrument {i} has {len(layers)} layers')


def utf16_units(s):
    return len(s.encode('utf-16-le')) // 2


def main():
    if len(sys.argv) == 2 and sys.argv[1] == '--list-rules':
        for rid, (what, source, status) in RULES.items():
            print(f'{rid}\t{status}\t{source}\t{what}')
        return 0
    if len(sys.argv) < 4:
        print(__doc__)
        return 2
    profile = json.loads(Path(sys.argv[1]).read_text(encoding='utf-8'))
    pack = Path(sys.argv[2]).resolve()
    result_path = Path(sys.argv[3])
    want_programs = []
    if '--programs' in sys.argv:
        want_programs = [p for p in sys.argv[sys.argv.index('--programs') + 1].split(',') if p]
    here = Path(sys.argv[1]).resolve().parent
    sfz_facts = json.loads((here / 'sfz.json').read_text(encoding='utf-8'))['facts']
    export, facts = profile['export'], profile.get('facts', {})
    rep = Report()
    if not pack.is_dir():
        print(f'FAIL: {pack} is not a folder')
        return 2

    # ---- the manifest
    inside, beside = pack / MANIFEST, pack.parent / (pack.name + '.' + MANIFEST)
    placement = export.get('manifest', 'inside')
    manifest_path = inside if placement == 'inside' else beside
    other = beside if placement == 'inside' else inside
    rep.check('MAN-PLACE', manifest_path.is_file() and not other.exists(),
              f'manifest placement is {placement!r}: {manifest_path.name} present {manifest_path.is_file()}, {other.name} present {other.exists()}')
    if not manifest_path.is_file():
        manifest_path = other if other.is_file() else None
    manifest = json.loads(manifest_path.read_text(encoding='utf-8')) if manifest_path else {}
    settings = manifest.get('settings', {})
    rep.check('MAN-FORMAT', manifest.get('format') == 'export-manifest/1.1'
              and settings.get('profile', {}).get('id') == profile['id'] and settings.get('profile', {}).get('version') == profile['version'],
              f'format {manifest.get("format")!r}, profile {settings.get("profile")!r}')
    items = [i for i in manifest.get('items', []) if i.get('state') == 'done']
    programs = manifest.get('programs', [])
    listed = set()
    for entry in items + programs:
        f = pack / entry['path']
        listed.add(entry['path'])
        rep.check('MAN-FILES', f.is_file() and f.stat().st_size == entry.get('output_bytes') and sha256(f) == entry.get('output_sha256'),
                  f'{entry["path"]}: missing, or its size or SHA-256 differs from the manifest')
    rep.check('MAN-FILES', len(items) > 0, 'the manifest lists no written item')
    on_disk = sorted(p.relative_to(pack).as_posix() for p in pack.rglob('*') if p.is_file())
    for rel in on_disk:
        rep.check('MAN-FILES', rel in listed or rel == MANIFEST, f'{rel} is in the pack but not in the manifest')
    kinds = sorted({p.get('kind') for p in programs})
    for want in want_programs:
        rep.check('MAN-FILES', want in kinds, f'no {want} program was written (programs: {kinds})')
    issue_codes = [i.get('code') for i in manifest.get('issues', [])]
    needs_mark = profile.get('kind') == 'device' or 'xpm' in kinds
    if needs_mark:
        ok = UNVERIFIED_ISSUE in issue_codes
        for prog in programs:
            if prog.get('kind') == 'xpm':
                ok = ok and any('hardware compatibility unverified' in n for n in prog.get('notes', []))
        rep.check('MAN-UNVERIFIED', ok, f'issues {issue_codes}')
    else:
        rep.not_applicable('MAN-UNVERIFIED', 'not a device profile, and no MPC program')

    # ---- names and layout
    fs = export.get('file_system', 'apfs')
    forbidden, unit, no_trailing, insensitive = FS_RULES[fs]
    ascii_only = export.get('charset') == 'ascii'
    max_chars = export.get('max_name_chars')
    counts_ext = export.get('char_limit_includes_extension', True)
    hierarchy = export.get('hierarchy', 'tree')
    max_depth = {'flat': 0, 'sections': 1}.get(hierarchy)
    fact = lambda key: (facts.get(key, {}).get('value'), facts.get(key, {}).get('status'))
    name_limit, name_limit_status = fact('names.max_length')
    name_charset, name_charset_status = fact('names.charset')
    siblings = {}
    paths = [pack] + [p for p in pack.rglob('*')]                  # the pack folder's own name is checked too
    for p in paths:
        rel = p.relative_to(pack.parent) if p == pack else p.relative_to(pack)
        name = p.name
        is_audio = p != pack and p.is_file() and rel.as_posix() in {i['path'] for i in items}
        rep.check('NAME-NFC', unicodedata.normalize('NFC', name) == name, f'{rel.as_posix()} is not NFC')
        if ascii_only:
            rep.check('NAME-CHARSET', name.isascii(), f'{rel.as_posix()} is not ASCII')
        rep.check('NAME-FORBIDDEN', not any(c in forbidden or ord(c) < 0x20 for c in name) and not (no_trailing and name[-1] in '. '),
                  f'{rel.as_posix()}: a character {fs} forbids')
        size = len(name.encode('utf-8')) if unit == 'utf8' else utf16_units(name)
        rep.check('NAME-LENGTH-FS', size <= 255, f'{rel.as_posix()}: {size} {unit} units')
        if max_chars and is_audio:
            counted = name if counts_ext else Path(name).stem
            rep.check('NAME-LENGTH-DEVICE', len(counted) <= max_chars, f'{rel.as_posix()}: {len(counted)} characters, limit {max_chars}')
        if insensitive:
            key = ('' if p == pack else '/' + rel.parent.as_posix(), unicodedata.normalize('NFD', name.casefold()))
            rep.check('NAME-CASE', key not in siblings, f'{rel.as_posix()} and {siblings.get(key)} are one name on {fs}')
            siblings[key] = rel.as_posix()
        if is_audio:
            if isinstance(name_limit, (int, float)):
                rep.fact('FACT-NAME-LENGTH', 'names.max_length', name_limit_status, len(Path(name).stem) <= name_limit, rel.as_posix(),
                         f'{len(Path(name).stem)} characters, the fact says {name_limit}')
            if name_charset == 'ascii':
                rep.fact('FACT-NAME-CHARSET', 'names.charset', name_charset_status, name.isascii(), rel.as_posix(), 'not ASCII')
            if max_depth is not None:
                rep.check('LAYOUT', len(rel.parts) - 1 <= max_depth, f'{rel.as_posix()} is {len(rel.parts) - 1} folders deep; {hierarchy}')
            else:
                rep.check('LAYOUT', True)
    if not ascii_only:
        rep.not_applicable('NAME-CHARSET', 'the profile\'s charset is unicode')
    if not max_chars:
        rep.not_applicable('NAME-LENGTH-DEVICE', 'the profile sets no max_name_chars')
    if not insensitive:
        rep.not_applicable('NAME-CASE', fs + ' is case-sensitive')
    if not isinstance(name_limit, (int, float)):
        rep.not_applicable('FACT-NAME-LENGTH', 'the profile has no value for names.max_length')
    if name_charset != 'ascii':
        rep.not_applicable('FACT-NAME-CHARSET', f'the profile\'s names.charset is {name_charset!r}')

    # ---- audio
    audio = export['audio']
    convert = audio.get('mode') == 'convert'
    fact_lists = {'FACT-CONTAINERS': 'audio.containers', 'FACT-RATES': 'audio.sample_rates', 'FACT-DEPTHS': 'audio.bit_depths',
                  'FACT-CHANNELS': 'audio.channels'}
    for item in items:
        f = pack / item['path']
        if not f.is_file():
            continue
        container = f.suffix.lower().lstrip('.')
        wav, err = read_wav(f) if container == 'wav' else (None, 'not a .wav file')
        accepted = audio.get('accepted_containers') or [audio.get('container', 'wav')]
        ok_container = wav is not None and (not convert or container in accepted)
        rep.check('AUDIO-RIFF', ok_container, f'{item["path"]}: {err or "container " + container + " not in " + str(accepted)}')
        if wav is None:
            continue
        src = item.get('source_format', {})
        if convert:
            ok = (not audio.get('sample_rate') or wav['rate'] == audio['sample_rate']) \
                and (not audio.get('bit_depth') or wav['bits'] == audio['bit_depth']) \
                and (item.get('method') == 'copy' or wav['float'] == bool(audio.get('float'))) \
                and wav['channels'] == (audio.get('channels') or src.get('channels'))
            rep.check('AUDIO-CONVERT', ok, f'{item["path"]}: written {wav}, the profile asks {audio}, source {src}')
        elif item.get('method') == 'copy':
            rep.check('AUDIO-KEEP', (wav['rate'], wav['bits'], wav['channels']) == (src.get('sample_rate'), src.get('bit_depth'), src.get('channels')),
                      f'{item["path"]}: written {wav}, source {src}')
        written = {'FACT-CONTAINERS': container, 'FACT-RATES': wav['rate'], 'FACT-DEPTHS': wav['bits'], 'FACT-CHANNELS': wav['channels']}
        for rule, key in fact_lists.items():
            value, status = fact(key)
            if isinstance(value, list) and value:
                rep.fact(rule, key, status, written[rule] in value, item['path'], f'written {written[rule]}, the fact lists {value}')
    rep.not_applicable('AUDIO-KEEP' if convert else 'AUDIO-CONVERT', 'the profile\'s audio mode is ' + str(audio.get('mode')))
    rep.not_applicable('AUDIO-CONVERT' if convert else 'AUDIO-KEEP', 'no item of that kind was written')
    for rule, key in fact_lists.items():
        value, _ = fact(key)
        if not (isinstance(value, list) and value):
            rep.not_applicable(rule, f'the profile has no list for {key}')

    # ---- programs
    by_kind = {'sfz': [], 'dspreset': [], 'xpm': []}
    for prog in programs:
        if prog.get('kind') in by_kind and (pack / prog['path']).is_file():
            by_kind[prog['kind']].append(pack / prog['path'])
    for f in by_kind['sfz']:
        check_sfz(rep, f, pack, sfz_facts)
    for f in by_kind['dspreset']:
        check_dspreset(rep, f, pack)
    for f in by_kind['xpm']:
        check_xpm(rep, f)
    prefixes = {'SFZ-': 'sfz', 'DS-': 'dspreset', 'XPM-': 'xpm'}
    for rule in RULES:
        for prefix, kind in prefixes.items():
            if rule.startswith(prefix) and not by_kind[kind]:
                rep.not_applicable(rule, f'no {kind} program in this export')

    for rule in RULES:
        rep._row(rule)
    rows = [rep.rows[r] for r in RULES]
    failed = [r['id'] for r in rows if r['outcome'] == 'fail']
    result = {'profile': profile['id'], 'profile_version': profile['version'], 'profile_status': profile.get('status'),
              'compatibility': profile.get('compatibility', {}).get('status'), 'device_verified': False,
              'facts_to_verify': sorted(k for k, v in facts.items() if v.get('status') != 'verified'),
              'facts_verified': sorted(k for k, v in facts.items() if v.get('status') == 'verified'),
              'files': len(on_disk), 'programs': kinds, 'rules': rows, 'failed': failed, 'mismatches': rep.mismatches}
    result_path.write_text(json.dumps(result, indent=1), encoding='utf-8')
    for r in rows:
        print(f'{r["outcome"].upper():15} {r["id"]:20} [{r["status"]}] {r["checked"]} checked  {r["detail"]}')
        print(f'{"":15} source: {r["source"]}')
    print(f'{profile["id"]}: {len(failed)} rules failed, {len(rep.mismatches)} fact mismatches; device verified: NO '
          f'(profile {profile.get("status")}, compatibility {result["compatibility"]})')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
