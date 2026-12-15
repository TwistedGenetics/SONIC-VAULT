#!/usr/bin/env python3
"""Independent read-back of an MPC program (.xpm) written by sv_export (program-xpm/0.1), using Python's
xml.etree (not the C++ code under test). It checks the file against what the test expects and against the
structure docs/research/export/XPM-PUBLIC-FORMAT-NOTES.md describes. It does not, and cannot, show that an
MPC loads the file: hardware compatibility stays unverified (D-51).

Usage: python3 -I xpm_readback.py PROGRAM.xpm SPEC.json
SPEC: {"type": "Drum" | "Keygroup", "name": "...",
       "instruments": [{"low": 0, "high": 127, "pad_note": 36,          # low/high: keygroups; pad_note: drums
                        "layers": [{"file": "a.wav", "vel": [1, 127], "root": 37}]}]}   # root: keygroups (MIDI + 1)
Checks: well-formed XML; the unverified notice in the file's comment; root <MPCVObject> with <Version>
<File_Version> and <Application>; one <Program> of the expected type and name; instruments numbered 1..n in
order with exactly the expected layers (SampleName = file stem, SampleFile, VelStart, VelEnd, RootNote);
for keygroups <KeygroupNumKeygroups> = n and LowNote/HighNote; for drums a <PadNoteMap> giving each pad's
note; every SampleFile exists beside the program. Exit 0 when every check passes, 1 with a message otherwise.
"""
import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def fail(msg):
    print('FAIL: ' + msg)
    sys.exit(1)


def text(el, tag):
    found = el.find(tag)
    if found is None:
        fail(f'<{tag}> missing under <{el.tag}>')
    return (found.text or '').strip()


def main():
    program, spec_path = Path(sys.argv[1]), Path(sys.argv[2])
    spec = json.loads(spec_path.read_text(encoding='utf-8'))
    raw = program.read_text(encoding='utf-8')
    if 'HARDWARE COMPATIBILITY UNVERIFIED' not in raw:
        fail('the file does not say that its hardware compatibility is unverified')
    try:
        root = ET.fromstring(raw)
    except ET.ParseError as e:
        fail(f'not well-formed XML: {e}')
    if root.tag != 'MPCVObject':
        fail('root element is ' + root.tag)
    version = root.find('Version')
    if version is None or not text(version, 'File_Version') or not text(version, 'Application'):
        fail('<Version> with <File_Version> and <Application> missing')
    programs = root.findall('Program')
    if len(programs) != 1:
        fail(f'{len(programs)} <Program> elements')
    p = programs[0]
    if p.get('type') != spec['type']:
        fail(f'program type {p.get("type")!r} != {spec["type"]!r}')
    if text(p, 'ProgramName') != spec['name']:
        fail(f'program name {text(p, "ProgramName")!r} != {spec["name"]!r}')
    instruments = p.findall('./Instruments/Instrument')
    if len(instruments) != len(spec['instruments']):
        fail(f'{len(instruments)} instruments, expected {len(spec["instruments"])}')
    keygroup = spec['type'] == 'Keygroup'
    if keygroup and text(p, 'KeygroupNumKeygroups') != str(len(instruments)):
        fail('KeygroupNumKeygroups differs from the number of instruments')
    pads = {}
    if not keygroup:
        for pn in p.findall('./PadNoteMap/PadNote'):
            pads[pn.get('number')] = text(pn, 'Note')
    for i, (inst, want) in enumerate(zip(instruments, spec['instruments']), start=1):
        if inst.get('number') != str(i):
            fail(f'instrument {i} is numbered {inst.get("number")!r}')
        if keygroup:
            if text(inst, 'LowNote') != str(want['low']) or text(inst, 'HighNote') != str(want['high']):
                fail(f'instrument {i}: key range {text(inst, "LowNote")}..{text(inst, "HighNote")} != {want["low"]}..{want["high"]}')
        elif pads.get(str(i)) != str(want['pad_note']):
            fail(f'pad {i}: note {pads.get(str(i))!r} != {want["pad_note"]}')
        layers = inst.findall('./Layers/Layer')
        if len(layers) != len(want['layers']):
            fail(f'instrument {i}: {len(layers)} layers, expected {len(want["layers"])}')
        for j, (layer, wl) in enumerate(zip(layers, want['layers']), start=1):
            if layer.get('number') != str(j):
                fail(f'instrument {i}: layer {j} is numbered {layer.get("number")!r}')
            if text(layer, 'SampleFile') != wl['file']:
                fail(f'instrument {i} layer {j}: SampleFile {text(layer, "SampleFile")!r} != {wl["file"]!r}')
            if text(layer, 'SampleName') != Path(wl['file']).stem:
                fail(f'instrument {i} layer {j}: SampleName is not the file stem')
            if [text(layer, 'VelStart'), text(layer, 'VelEnd')] != [str(v) for v in wl['vel']]:
                fail(f'instrument {i} layer {j}: velocity differs')
            if keygroup and text(layer, 'RootNote') != str(wl['root']):
                fail(f'instrument {i} layer {j}: RootNote {text(layer, "RootNote")!r} != {wl["root"]}')
            if not (program.parent / wl['file']).is_file():
                fail(wl['file'] + ' does not exist beside the program')
    print(f'OK: {len(instruments)} instruments read back with xml.etree (hardware compatibility unverified)')


if __name__ == '__main__':
    main()
