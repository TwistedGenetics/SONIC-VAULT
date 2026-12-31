#!/usr/bin/env python3
"""Reads a Break Out folder back and plays it: own MIDI, SFZ and WAV readers, written from the public format
descriptions and docs/research/editor/BREAK-WORKFLOW-SPEC.md, sharing nothing with the C++ writers (criteria M1, K1, K2).

Usage: python3 -I check_breakout.py FOLDER SOURCE.wav SPEC.json
SPEC: name, rate, start, end, frames_per_beat "n/d", starts [source frames], base_note, fade_in, fade_out,
      audio (false: only MIDI and SFZ), whole (true: the whole playback must be the source)."""
import json
import struct
import sys
from array import array
from fractions import Fraction as F
from pathlib import Path


class Bad(Exception):
    pass


def need(ok, why):
    if not ok:
        raise Bad(why)


# ---- MIDI ------------------------------------------------------------------------------------------------
def read_midi(data):
    need(data[:4] == b'MThd', 'no MThd')
    size, fmt, tracks, division = struct.unpack('>IHHH', data[4:14])
    need(size == 6 and fmt in (0, 1), f'header {size} {fmt}')
    need(not division & 0x8000, 'SMPTE division')
    at, out = 14, []
    for _ in range(tracks):
        need(data[at:at + 4] == b'MTrk', 'no MTrk')
        n = struct.unpack('>I', data[at + 4:at + 8])[0]
        need(at + 8 + n <= len(data), 'track cut off')
        out.append(read_track(data[at + 8:at + 8 + n]))
        at += 8 + n
    need(at == len(data), 'bytes after the last track')
    return fmt, division, out


def read_track(t):
    at, tick, running, events = 0, 0, None, []

    def number():
        nonlocal at
        v = 0
        for _ in range(4):
            need(at < len(t), 'number cut off')
            b = t[at]
            at += 1
            v = v << 7 | b & 0x7F
            if not b & 0x80:
                return v
        raise Bad('number longer than four bytes')

    while True:
        need(at < len(t), 'no end of track')
        tick += number()
        status = t[at]
        if status & 0x80:
            at += 1
        else:
            need(running is not None, 'data without status')
            status = running
        if status == 0xFF:
            kind = t[at]
            at += 1
            n = number()
            need(at + n <= len(t), 'meta event cut off')
            events.append((tick, 'meta', kind, t[at:at + n]))
            at += n
            if kind == 0x2F:
                need(n == 0 and at == len(t), 'data after the end of track')
                return events
        elif status in (0xF0, 0xF7):
            at += number()
            running = None
        else:
            running = status
            n = 1 if status >> 4 in (0xC, 0xD) else 2
            d = t[at:at + n]
            need(len(d) == n and all(b < 0x80 for b in d), 'bad data bytes')
            at += n
            events.append((tick, 'voice', status, d))


# ---- SFZ -------------------------------------------------------------------------------------------------
def read_sfz(text):
    regions = []
    for line in text.split('\n'):
        line = line.split('//')[0] if not line.startswith('<region>') else line
        if not line.startswith('<region>'):
            continue
        head, sample = line.split(' sample=', 1)
        r = dict(w.split('=') for w in head.split()[1:])
        r['sample'] = sample
        regions.append(r)
    return regions


# ---- WAV -------------------------------------------------------------------------------------------------
def read_wav(path):
    """Rate, channels, samples as float32 in one array (16-bit whole numbers / 32768, exact)."""
    d = path.read_bytes()
    need(d[:4] == b'RIFF' and d[8:12] == b'WAVE' and struct.unpack('<I', d[4:8])[0] + 8 == len(d), f'{path.name}: not a WAV')
    at, fmt, pcm = 12, None, None
    while at + 8 <= len(d):
        kind, n = d[at:at + 4], struct.unpack('<I', d[at + 4:at + 8])[0]
        if kind == b'fmt ':
            fmt = struct.unpack('<HHIIHH', d[at + 8:at + 24])
        elif kind == b'data':
            pcm = d[at + 8:at + 8 + n]
        at += 8 + n + n % 2
    need(fmt and pcm is not None, f'{path.name}: no fmt or data')
    a = array('f' if fmt[0] == 3 and fmt[5] == 32 else 'h')
    need(a.typecode == 'f' or (fmt[0] == 1 and fmt[5] == 16), f'{path.name}: format {fmt}')
    a.frombytes(pcm)
    if a.typecode == 'h':
        a = array('f', [v / 32768 for v in a])
    return fmt[2], fmt[1], a


def half_up(x):
    return (2 * x.numerator + x.denominator) // (2 * x.denominator)


def main():
    folder, spec = Path(sys.argv[1]), json.loads(Path(sys.argv[3]).read_text(encoding='utf-8'))
    beat, starts, first, end = F(spec['frames_per_beat']), spec['starts'], spec['start'], spec['end']
    midis, sfzs = sorted(folder.glob('*.mid')), sorted(folder.glob('*.sfz'))
    need(len(midis) == 1 and len(sfzs) == 1, f'{len(midis)} MIDI, {len(sfzs)} SFZ files')

    fmt, division, tracks = read_midi(midis[0].read_bytes())
    need(fmt == 0 and division == 960 and len(tracks) == 1, f'format {fmt}, {division} ticks, {len(tracks)} tracks')
    events = tracks[0]
    meta = [(t, k, d) for t, what, k, d in events if what == 'meta']
    need([k for _, k, _ in meta] == [0x03, 0x51, 0x58, 0x2F], f'meta events {[hex(k) for _, k, _ in meta]}')
    need(all(t == 0 for t, _, _ in meta[:3]), 'name, tempo or time signature is not at the start')
    need(meta[0][2].decode('utf-8') == spec['name'], f'track name {meta[0][2]!r}')
    per_beat = int.from_bytes(meta[1][2], 'big')
    exact = beat * 1000000 / spec['rate']
    need(per_beat == half_up(exact), f'tempo {per_beat}, exact {float(exact)}')
    need(meta[2][2][:2] == b'\x04\x02', 'not 4/4')
    last = meta[3][0]

    on, notes = {}, []
    for tick, what, status, d in events:
        if what != 'voice':
            continue
        need(status in (0x90, 0x80), f'event {status:#x}')
        if status == 0x90 and d[1]:
            need(d[0] not in on, 'a note starts twice')
            need(d[1] == 127, f'velocity {d[1]}')
            on[d[0]] = tick
        else:
            need(d[0] in on, 'a note ends that did not start')
            notes.append((on.pop(d[0]), tick, d[0]))
    need(not on, 'a note never ends')
    notes.sort()
    need([n for _, _, n in notes] == [spec['base_note'] + i for i in range(len(starts))], 'notes are not one per slice, upwards')
    worst = F(0)
    for i, (a, b, _) in enumerate(notes):
        place = (starts[i] - first) * 960 / beat
        by_time = a * F(per_beat, 960) * spec['rate'] / 1000000        # frames, by the file's own tempo
        worst = max(worst, abs(a - place), abs(by_time - (starts[i] - first)) * 960 / beat)
        need(b > a, 'a note without length')
        after = notes[i + 1][0] if i + 1 < len(notes) else half_up((end - first) * 960 / beat)
        need(b == max(a + 1, after), f'note {i + 1} ends at {b}, the next place is {after}')
    need(worst < 1, f'a note is {float(worst)} ticks off')
    need(last == max(half_up((end - first) * 960 / beat), notes[-1][1]), f'end of track at {last}')

    regions = {}
    for r in read_sfz(sfzs[0].read_text(encoding='utf-8')):
        need(r['lokey'] == r['hikey'] == r['pitch_keycenter'] and r['loop_mode'] == 'one_shot', f'region {r}')
        need(int(r['lovel']) <= 127 <= int(r['hivel']) and int(r['lokey']) not in regions, f'region {r}')
        regions[int(r['lokey'])] = r['sample']
    need(sorted(regions) == [n for _, _, n in notes], 'SFZ keys and MIDI notes differ')
    need(len({s.lower() for s in regions.values()}) == len(regions), 'two keys play one file')
    on_disk = {p.name for p in folder.iterdir()}
    need(on_disk == set(regions.values()) | {midis[0].name, sfzs[0].name, 'sonic-vault-manifest.json'}, f'files {sorted(on_disk)}')

    manifest = json.loads((folder / 'sonic-vault-manifest.json').read_text(encoding='utf-8'))
    entry = [p for p in manifest['programs'] if p['kind'] == 'mid']
    need(len(entry) == 1 and entry[0]['path'] == midis[0].name and entry[0]['zones'] == len(notes), 'manifest: MIDI entry')
    for i, (a, _, n) in enumerate(notes):
        stop = starts[i + 1] if i + 1 < len(starts) else end
        want = f'slice {i + 1}: note {n}, tick {a}, source frames {starts[i]}-{stop}, file {regions[n]}'
        need(entry[0]['notes'][i + 1] == want, f'manifest says {entry[0]["notes"][i + 1]!r}, not {want!r}')

    said = 'not played'
    if spec['audio']:
        rate, channels, source = read_wav(Path(sys.argv[2]))
        need(rate == spec['rate'], 'source rate')
        mix, sounding = array('f', bytes(4 * channels * (end - first))), 0
        fin, fout = spec['fade_in'], spec['fade_out']
        for i, (a, _, n) in enumerate(notes):
            r, c, x = read_wav(folder / regions[n])
            stop = starts[i + 1] if i + 1 < len(starts) else end
            size = stop - starts[i]
            need(r == rate and c == channels and len(x) == size * c, f'{regions[n]}: {r} Hz, {c} channels, {len(x)} samples')
            keep = slice(fin * c, (size - fout) * c)
            need(x[keep].tobytes() == source[starts[i] * c:stop * c][keep].tobytes(), f'{regions[n]} is not the source')
            at = half_up(a * beat / 960)
            need(abs(at - (starts[i] - first)) < beat / 960 or at == starts[i] - first, f'slice {i + 1} plays {at - (starts[i] - first)} frames off')
            if spec['whole']:
                need(at == starts[i] - first, f'slice {i + 1} is not on a whole tick')
                mix[at * c:(at + size) * c] = x                         # no gap and no overlap: checked by at and size
                sounding += size
        if spec['whole']:
            need(sounding == end - first, 'gaps in the playback')
            want = source[first * channels:end * channels]
            differ = [k // channels + first for k in range(len(want)) if want[k] != mix[k]] if want.tobytes() != mix.tobytes() else []
            for f in differ:
                i = max(k for k, s in enumerate(starts) if s <= f)
                stop = starts[i + 1] if i + 1 < len(starts) else end
                need(f < starts[i] + fin or f >= stop - fout, f'frame {f} differs outside a fade')
            need(bool(differ) == bool(fin or fout), f'{len(differ)} samples differ')
            said = f'whole playback, {len(differ)} samples differ'
        else:
            said = 'every slice is the source'
    print(f'OK: {len(notes)} notes, worst {float(worst):.3f} tick, {said}')


if __name__ == '__main__':
    try:
        main()
    except Bad as e:
        print(f'FAILED: {e}')
        sys.exit(1)
