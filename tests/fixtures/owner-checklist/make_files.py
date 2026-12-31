#!/usr/bin/env python3
"""Makes the small test files for the owner's Mac checklist (D-77). All sounds are calculated here: nobody else's sound is in them. Standard library only.

Usage: python3 -I make_files.py FOLDER        writes the five files (never over one that exists), reads them back and prints what was measured"""
import hashlib
import math
import random
import struct
import sys
from pathlib import Path

RATE = 44100
BARS2 = 124518                                                      # two bars at 170 BPM: 240 x 2 x 44100 / 170 = 124,517.6
STEP = BARS2 / 32                                                   # 1/16


def db(x):
    return 20 * math.log10(x) if x > 0 else -math.inf


def level(d):
    return 10 ** (d / 20)


def save(path, channels, floats):
    n, c = len(channels[0]), len(channels)
    if floats:
        data, size, kind = b''.join(struct.pack('<%df' % c, *(ch[i] for ch in channels)) for i in range(n)), 4, 3
    else:
        data, size, kind = b''.join(struct.pack('<%dh' % c, *(round(ch[i] * 32767) for ch in channels)) for i in range(n)), 2, 1
    head = struct.pack('<4sI4s4sIHHIIHH', b'RIFF', 36 + len(data) + (12 if floats else 0), b'WAVE', b'fmt ', 16, kind, c, RATE, RATE * c * size, c * size, 8 * size)
    fact = struct.pack('<4sII', b'fact', 4, n) if floats else b''
    with open(path, 'xb') as f:
        f.write(head + fact + struct.pack('<4sI', b'data', len(data)) + data)


def read(path):
    b, at, fmt, data = path.read_bytes(), 12, None, None
    while at < len(b):
        name, n = struct.unpack_from('<4sI', b, at)
        if name == b'fmt ':
            fmt = struct.unpack_from('<HHIIHH', b, at + 8)
        if name == b'data':
            data = b[at + 8:at + 8 + n]
        at += 8 + n + n % 2
    kind, c, rate, _, _, bits = fmt
    v = struct.unpack('<%d%s' % (len(data) * 8 // bits, 'f' if kind == 3 else 'h'), data)
    v = [x if kind == 3 else x / 32768 for x in v]
    return kind, rate, bits, [v[i::c] for i in range(c)]


def scaled(channels, peak):
    most = max(abs(x) for c in channels for x in c)
    return [[x / most * peak for x in c] for c in channels]


# ---- the break: kick, snare, ghost notes and hats; the off beats of the hats come late (swing)
def add(to, start, sound, left, right):
    for i, v in enumerate(sound):
        if start + i < len(to[0]):
            to[0][start + i] += v * left
            to[1][start + i] += v * right


def kick():
    out, phase = [], 0.0
    for i in range(9000):
        t = i / RATE
        phase += 2 * math.pi * (48 + 130 * math.exp(-t * 45)) / RATE
        out.append(math.sin(phase) * math.exp(-t * 16) + 0.5 * math.exp(-t * 900) * math.cos(i))
    return out


def noise(r, length, decay, bright):
    out, low = [], 0.0
    for i in range(length):
        x = r.uniform(-1, 1)
        low += (x - low) * 0.35
        out.append((x - low if bright else 0.6 * x + 0.6 * low) * math.exp(-i / RATE * decay))
    return out


def snare(r):
    body = noise(r, 8000, 24, False)
    return [v + 0.6 * math.sin(2 * math.pi * 190 * i / RATE) * math.exp(-i / RATE * 30) for i, v in enumerate(body)]


SWING = 0.18                                                        # of a 1/16, later on every second 1/16
KICKS, SNARES = (0, 2, 10, 16, 18, 26), (4, 12, 20, 28)
GHOSTS, HATS = (7, 9, 15, 23, 25), range(0, 32, 2)


def place(step):
    return round((step + (SWING if step % 2 else 0)) * STEP)


def make_break():
    r = random.Random(170)
    to = [[0.0] * BARS2 for _ in range(2)]
    for s in KICKS:
        add(to, place(s), kick(), 0.95, 0.95)
    for s in SNARES:
        add(to, place(s), snare(r), 0.85, 0.75)
    for s in GHOSTS:
        add(to, place(s), snare(r), 0.24, 0.32)
    for s in HATS:
        add(to, place(s), noise(r, 2500, 90, True), 0.18, 0.34)
    for i in range(200):                                            # the end goes to nothing: no click where it repeats
        for c in to:
            c[-1 - i] *= i / 200
    return to


def tone(seconds):
    """A dull, steady bass tone, almost square: wherever several of them meet, their levels add up."""
    n = int(seconds * RATE)
    ends = [min(1.0, i / 400, (n - 1 - i) / 4000) for i in range(n)]
    return [math.tanh(4 * math.sin(2 * math.pi * 110 * i / RATE)) * ends[i] for i in range(n)]


def four_keys(sound, volume):
    """The highest level of C, D, E and F held together (computer keys: velocity 100), each started 0.1 s after the one before."""
    gain, most = (100 / 127) ** 2 * volume, [0.0] * 4
    ratios = [2 ** (k / 12) for k in (0, 2, 4, 5)]
    for i in range(int(3 * RATE)):
        total = 0.0
        for k, ratio in enumerate(ratios):
            at = (i - k * RATE // 10) * ratio
            if 0 <= at < len(sound) - 1:
                j = int(at)
                total += (sound[j] + (sound[j + 1] - sound[j]) * (at - j)) * gain
                most[k] = max(most[k], abs(total)) if k == 0 else most[k]
        most[3] = max(most[3], abs(total))
    return most[0], most[3]


def main(folder):
    folder.mkdir(parents=True, exist_ok=True)
    drums = make_break()
    mono = [(a + b) / 2 for a, b in zip(*drums)]
    quiet_then_loud = [[x * (0.2 if i < BARS2 // 4 else 1) for i, x in enumerate(c)] for c in drums]
    files = {
        '1 Break 170 BPM with swing.wav': (scaled(drums, level(-1)), False),
        '2 Break 170 BPM mono saved as stereo.wav': (scaled([mono, mono], level(-1)), False),
        '3 VERY LOUD float break peak 9 dB over.wav': (scaled([c[:BARS2 // 2] for c in quiet_then_loud], level(9)), True),
        '4 Float break peak -4 dBFS.wav': (scaled([c[:BARS2 // 2] for c in drums], level(-4)), True),
        '5 Steady tone for four keys at once.wav': (scaled([tone(4)], level(-1)), False),
    }
    for name, (channels, floats) in files.items():
        save(folder / name, channels, floats)
    for name in files:
        path = folder / name
        kind, rate, bits, ch = read(path)
        peak = max(abs(x) for c in ch for x in c)
        same = len(ch) == 2 and ch[0] == ch[1]
        print(f'{name}\n    {rate} Hz, {bits}-bit{" float" if kind == 3 else ""}, {len(ch)} channel{"s" if len(ch) > 1 else ""}{" (both the same)" if same else ""}, {len(ch[0])} frames, '
              f'{len(ch[0]) / rate:.3f} s, {path.stat().st_size // 1024} KB\n    peak {db(peak):+.3f} dBFS; with Gain +12 dB {db(peak) + 12:+.3f} dBFS   md5 {hashlib.md5(path.read_bytes()).hexdigest()}')
        if name[0] == '5':
            for volume in (1.0, 0.8, 0.6):
                one, four = four_keys(ch[0], volume)
                print(f'    app volume {volume:.0%}: one key {db(one):+.2f} dBFS, four keys C D E F {db(four):+.2f} dBFS')
    print('hits of the break, frames:', sorted({place(s) for s in (*KICKS, *SNARES, *GHOSTS, *HATS)}))


main(Path(sys.argv[1]))
