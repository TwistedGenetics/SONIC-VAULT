#!/usr/bin/env python3
"""Independent read-back of a Decent Sampler preset written by sv_export, using Python's xml.etree (not
the C++ code under test).

Usage: python3 -I program_readback.py PRESET.dspreset SPEC.json
SPEC: {"group": "name", "round_robin": false,
       "samples": [{"path": "...", "rootNote": 36, "loNote": 36, "hiNote": 36, "loVel": 1, "hiVel": 127}, ...]}
Checks: well-formed XML; root <DecentSampler>; one <groups>/<group> with the expected name; the <sample>
elements in order with exactly the expected attribute values; every sample path names an existing file
relative to the preset. Exit 0 when every check passes, 1 with a message otherwise.
"""
import json
import sys
import xml.etree.ElementTree as ET
from pathlib import Path


def fail(msg):
    print('FAIL: ' + msg)
    sys.exit(1)


def main():
    preset, spec_path = Path(sys.argv[1]), Path(sys.argv[2])
    spec = json.loads(spec_path.read_text(encoding='utf-8'))
    try:
        root = ET.parse(preset).getroot()
    except ET.ParseError as e:
        fail(f'not well-formed XML: {e}')
    if root.tag != 'DecentSampler':
        fail('root element is ' + root.tag)
    groups = root.findall('./groups/group')
    if len(groups) != 1:
        fail(f'{len(groups)} groups')
    g = groups[0]
    if g.get('name') != spec['group']:
        fail(f'group name {g.get("name")!r} != {spec["group"]!r}')
    if (g.get('seqMode') == 'round_robin') != spec.get('round_robin', False):
        fail('round-robin mode differs')
    samples = g.findall('sample')
    if len(samples) != len(spec['samples']):
        fail(f'{len(samples)} samples, expected {len(spec["samples"])}')
    for got, want in zip(samples, spec['samples']):
        for key, value in want.items():
            if got.get(key) != str(value):
                fail(f'sample {want["path"]}: {key}={got.get(key)!r}, expected {value!r}')
        if not (preset.parent / got.get('path')).is_file():
            fail(got.get('path') + ' does not exist relative to the preset')
    print(f'OK: {len(samples)} samples read back with xml.etree')


if __name__ == '__main__':
    main()
