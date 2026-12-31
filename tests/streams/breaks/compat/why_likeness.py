#!/usr/bin/env python3
"""Why check_compat.py --play hears a likeness of only 0.83 over all frequencies (D-77, Review 14). A tool for the desk, like check_compat.py: polyphone,
fluidsynth, mido, numpy, soundfile.
Every number is the least over the slices: normalised correlation of the first 50 ms, left channel, at the best whole frame.

Usage: python3 -I why_likeness.py FOLDER SOURCE.wav"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import mido
import numpy as np
import soundfile as sf

folder, source = Path(sys.argv[1]).resolve(), Path(sys.argv[2])
entry = next(p for p in json.loads((folder / 'sonic-vault-manifest.json').read_text(encoding='utf-8'))['programs'] if p['kind'] == 'mid')
rate = int(re.search(r'at (\d+) Hz', entry['notes'][0]).group(1))
first, end = map(int, re.search(r'source frames (\d+)-(\d+)', entry['notes'][0]).groups())
slices = [tuple(map(int, re.fullmatch(r'slice \d+: note (\d+), tick \d+, source frames (\d+)-(\d+), file .+', n).groups())) for n in entry['notes'][1:]]
midi, sfz = folder / entry['path'], next(folder.glob('*.sfz'))
src = sf.read(source, dtype='float64', always_2d=True)[0]
L, SKIP = rate // 20, rate // 200


def like(a, b):
    return float(np.dot(a, b) / (np.sqrt(np.dot(a, a) * np.dot(b, b)) + 1e-30))


def fluid(sfz_file, midi_file, d):
    env = {'QT_QPA_PLATFORM': 'offscreen', 'PATH': '/usr/bin:/bin', 'HOME': str(d)}
    subprocess.run(['polyphone', '-1', '-i', str(sfz_file), '-d', str(d), '-o', 'k'], env=env, capture_output=True, timeout=120)
    subprocess.run(['fluidsynth', '-ni', '-R', '0', '-C', '0', '-g', '1', '-r', str(rate), '-O', 'float', '-T', 'wav', '-F', str(d / 'o.wav'), str(d / 'k.sf2'), str(midi_file)], capture_output=True, timeout=120)
    return sf.read(d / 'o.wav', dtype='float64', always_2d=True)[0]


def low_pass(x):
    """fluidsynth's voice filter as its documentation and source state it: two poles, no resonance (-3.01 dB), at most 0.45 x rate."""
    w = 2 * np.pi * min(440 * 2 ** ((13500 - 6900) / 1200), 0.45 * rate) / rate
    al = np.sin(w) / 2 * 10 ** (3.01 / 20)
    b1, a1, a2 = (1 - np.cos(w)) / (1 + al), -2 * np.cos(w) / (1 + al), (1 - al) / (1 + al)
    y, s1, s2 = np.zeros_like(x), 0.0, 0.0
    for i, v in enumerate(x):
        y[i] = b1 / 2 * v + s1
        s1, s2 = b1 * v - a1 * y[i] + s2, b1 / 2 * v - a2 * y[i]
    return y


def measure(played, ref, what):
    whole, later, delay = [], [], []
    for _, s, e in slices:
        x, at = ref[s:min(e, s + L)], s - first
        w = played[max(0, at - 400):at + 400 + len(x)]
        k = int(np.argmax(np.abs(np.correlate(w, x, 'valid'))))
        z = w[k:k + len(x)]
        whole.append(like(x, z))
        later.append(like(x[SKIP:], z[SKIP:]))
        delay.append(k - min(400, at))
    print(f'{what:58s} {min(whole):.4f}   without the first 5 ms {min(later):.4f}   delay {min(delay)} to {max(delay)} frames')


left = src[:, 0]
filtered = left.copy()
for _, s, e in slices:
    filtered[s:e] = low_pass(left[s:e])                                    # it begins anew with each note
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    played = fluid(sfz, midi, t)[:, 0]
    measure(played, left, 'fluidsynth against the source')
    measure(played, filtered, 'fluidsynth against the source through its low-pass')
    measure(np.append(filtered[first:end], np.zeros(1000)), left, 'no player: the source through that low-pass')
    # response, from all slices together
    xy, xx, yy = 0, 0, 0
    for _, s, e in slices:
        x, at = left[s:min(e, s + L)] * np.hanning(min(e, s + L) - s), s - first
        w = played[max(0, at - 400):at + 400 + len(x)]
        k = int(np.argmax(np.abs(np.correlate(w, x, 'valid'))))
        X, Z = np.fft.rfft(x, L), np.fft.rfft(w[k:k + len(x)] * np.hanning(len(x)), L)
        xy, xx, yy = xy + Z * np.conj(X), xx + abs(X) ** 2, yy + abs(Z) ** 2
    H, f, coherence = xy / xx, np.fft.rfftfreq(L, 1 / rate), abs(xy) ** 2 / (xx * yy)
    one = abs(H[np.argmin(abs(f - 1000))])
    for q in (1000, 6000, 12000, 15000, 18000, 20000):
        j = int(np.argmin(abs(f - q)))
        print(f'   {q:6d} Hz  {20 * np.log10(abs(H[j]) / one):7.2f} dB  {np.degrees(np.angle(H[j])):7.1f} degrees  coherence {coherence[j]:.4f}')
    # nothing of ours: noise, an SFZ of one line, a MIDI file of one note
    noise = np.random.default_rng(1).uniform(-.8, .8, (rate // 2, 2)) * np.exp(-np.arange(rate // 2) / 4000)[:, None]
    sf.write(t / 'noise.wav', noise, rate, subtype='PCM_16')
    (t / 'plain.sfz').write_text('<region> key=60 sample=noise.wav\n')
    m = mido.MidiFile(type=0, ticks_per_beat=960)
    m.tracks.append(mido.MidiTrack([mido.Message('note_on', note=60, velocity=127, time=0), mido.Message('note_off', note=60, time=1900)]))
    m.save(t / 'n.mid')
    y, x = fluid(t / 'plain.sfz', t / 'n.mid', t)[:, 0], sf.read(t / 'noise.wav', always_2d=True)[0][:L, 0]
    print(f'{"fluidsynth, a sound, SFZ and MIDI that are not ours":58s} {max(abs(like(x, y[q:q + L])) for q in range(400)):.4f}')
# our kit, played as it is written: each note starts its file, no filter, no envelope
regions = {int(re.search(r'lokey=(\d+)', r).group(1)): r.split('sample=')[1].strip() for r in sfz.read_text(encoding='utf-8').splitlines() if r.startswith('<region>')}
out, tick, tempo = np.zeros(end - first + 1000), 0, 500000
for msg in mido.MidiFile(midi).tracks[0]:
    tick += msg.time
    if msg.type == 'set_tempo':
        tempo = msg.tempo
    if msg.type == 'note_on' and msg.velocity:
        at, w = round(tick * tempo / 1e6 / 960 * rate), sf.read(folder / regions[msg.note], dtype='float64', always_2d=True)[0][:, 0]
        out[at:at + len(w)] = w[:len(out) - at]
measure(out, left, 'our kit and MIDI, a player without filter')
