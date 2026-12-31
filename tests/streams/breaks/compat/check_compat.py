#!/usr/bin/env python3
"""Reads a Break Out folder with programs that are not ours (D-74, Review 13 ruling 6). A tool for the desk, not a test of the suite and not a
dependency of the app: it needs the packages below, none of which is in the repository or in the app.

  mido (MIT), pretty_midi (MIT), numpy, soundfile (BSD): the MIDI file and the WAV files
  @sfz-tools/core (CC0-1.0), sfz-parser (MIT), from npm:  the SFZ file, two parsers; --node DIR is the folder with their node_modules
  polyphone (GPL-3), fluidsynth (LGPL-2.1), from Ubuntu:  the SFZ loaded by a sample editor, turned into a SoundFont, and the MIDI file played on it

Usage: python3 -I check_compat.py FOLDER SOURCE.wav [--node DIR] [--play]
What it cannot say: how Ableton Live or a given SFZ player behaves."""
import argparse
import json
import re
import subprocess
import tempfile
from pathlib import Path

import mido
import numpy as np
import pretty_midi
import soundfile as sf

ap = argparse.ArgumentParser()
ap.add_argument('folder', type=Path)
ap.add_argument('source', type=Path)
ap.add_argument('--node', type=Path)
ap.add_argument('--play', action='store_true')
a = ap.parse_args()
bad = []


def check(ok, what):
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        bad.append(what)


manifest = json.loads((a.folder / 'sonic-vault-manifest.json').read_text(encoding='utf-8'))
entry = next(p for p in manifest['programs'] if p['kind'] == 'mid')
rate = int(re.search(r'at (\d+) Hz', entry['notes'][0]).group(1))
first, end = map(int, re.search(r'source frames (\d+)-(\d+)', entry['notes'][0]).groups())
slices = [re.fullmatch(r'slice \d+: note (\d+), tick (\d+), source frames (\d+)-(\d+), file (.+)', n).groups() for n in entry['notes'][1:]]
slices = [(int(n), int(t), int(s), int(e), f) for n, t, s, e, f in slices]
midi_file, sfz_file = a.folder / entry['path'], next(a.folder.glob('*.sfz'))

# ---- names and cover
wavs = sorted(p.name for p in a.folder.glob('*.wav'))
check(wavs == [s[4] for s in slices], f'{len(wavs)} WAV files; by name they are in the order of the slices')
check(sorted(wavs, key=str.lower) == wavs, 'also when capitals do not count (Finder, Explorer)')
check(slices[0][0] == 36 and [s[0] for s in slices] == list(range(36, 36 + len(slices))) and slices[-1][0] <= 127, f'notes 36 to {slices[-1][0]}')
check(slices[0][2] == first and slices[-1][3] == end and all(x[3] == y[2] for x, y in zip(slices, slices[1:])), 'the slices cover the part without gap or overlap')
src, r = sf.read(a.source, dtype='float64', always_2d=True)
check(r == rate and sf.info(a.source).samplerate == rate, f'{rate} Hz')
parts = [sf.read(a.folder / s[4], dtype='float64', always_2d=True)[0] for s in slices]
whole = np.concatenate(parts)
check(whole.shape == src[first:end].shape and np.array_equal(whole, src[first:end]), f'libsndfile: the slices one after another are the source, {np.count_nonzero(whole != src[first:end]) if whole.shape == src[first:end].shape else "?"} samples differ')

# ---- MIDI
m = mido.MidiFile(midi_file)
msgs = [x for x in m.tracks[0]]
on = [x for x in msgs if x.type == 'note_on' and x.velocity > 0]
check(m.type == 0 and len(m.tracks) == 1 and m.ticks_per_beat == 960, f'mido: type {m.type}, {len(m.tracks)} track, {m.ticks_per_beat} ticks')
check([x.note for x in on] == [s[0] for s in slices] and {x.velocity for x in on} == {127} and {x.channel for x in on} == {0}, 'mido: one note for each slice, upwards, velocity 127, channel 1')
check([x.type for x in msgs if x.is_meta] == ['track_name', 'set_tempo', 'time_signature', 'end_of_track'], 'mido: name, tempo, 4/4, end; nothing else')
tempo = next(x.tempo for x in msgs if x.type == 'set_tempo')
print(f'      tempo {60e6 / tempo:.4f} BPM')
pm = pretty_midi.PrettyMIDI(str(midi_file))
notes = sorted((n for i in pm.instruments for n in i.notes), key=lambda n: n.start)
tick = tempo / 1e6 / 960
off = [abs(n.start - (s[2] - first) / rate) / tick for n, s in zip(notes, slices)]
check(len(notes) == len(slices) and max(off) < 1, f'pretty_midi: worst note {max(off):.3f} tick ({max(off) * tick * 1000:.4f} ms) from its slice')
check(all(n.end <= x.start + 1e-9 for n, x in zip(notes, notes[1:])), 'pretty_midi: no note sounds into the next')

# ---- SFZ, by two parsers
want = [(s[0], s[4]) for s in slices]
if a.node:
    # sfz-parser 0.0.9 loses the last header of every file (its pattern asks for \\Z, which JavaScript does not know; three plain regions give two): one more is put after it.
    read = {'@sfz-tools/core': "const {parseSfz,parseHeaders}=require('@sfz-tools/core/dist/parse');parseSfz(t,'').then(h=>out(parseHeaders(h,'').map(r=>[r.lokey,r.hikey,r.pitch_keycenter,r.sample])))",
            'sfz-parser': "out(require('sfz-parser').transform(t+'\\n<end> ').filter(x=>x.type==='region').map(x=>x.property).map(p=>[p.lokey,p.hikey,p.pitch_keycenter,p.sample]))"}
    for name, code in read.items():
        js = "const t=require('fs').readFileSync(process.argv[1],'utf8');const out=x=>console.log('RESULT'+JSON.stringify(x));" + code
        p = subprocess.run(['node', '-e', js, str(sfz_file.resolve())], cwd=a.node, capture_output=True, text=True)
        got = re.search(r'RESULT(.*)', p.stdout)
        if not got:
            check(False, f'{name} reads the SFZ: {p.stderr.strip()[-300:]}')
            continue
        regions = json.loads(got.group(1))
        check([(int(lo), str(f).lstrip('/')) for lo, _, _, f in regions] == want and all(int(x[0]) == int(x[1]) == int(x[2]) for x in regions), f'{name}: {len(regions)} regions, each key and file as in the list')
        if [(int(lo), str(f)) for lo, _, _, f in regions] != want:
            print('      first region as read:', regions[0])

# ---- loaded and played
if a.play:
    with tempfile.TemporaryDirectory() as d:
        subprocess.run(['polyphone', '-1', '-i', str(sfz_file.resolve()), '-d', d, '-o', 'kit'], env={'QT_QPA_PLATFORM': 'offscreen', 'PATH': '/usr/bin:/bin', 'HOME': d}, capture_output=True, timeout=120)
        sf2 = Path(d) / 'kit.sf2'
        check(sf2.exists() and sf2.stat().st_size > whole.size, 'polyphone loads the SFZ with its samples')
        if sf2.exists():
            wav = Path(d) / 'out.wav'
            subprocess.run(['fluidsynth', '-ni', '-R', '0', '-C', '0', '-g', '1', '-r', str(rate), '-O', 'float', '-T', 'wav', '-F', str(wav), str(sf2), str(midi_file.resolve())], capture_output=True, timeout=120)
            played = sf.read(wav, dtype='float64', always_2d=True)[0].mean(axis=1)
            mono = src.mean(axis=1)

            def low(v):                                                    # below 6 kHz: a SoundFont player rounds the treble off, the same for every slice
                spectrum = np.fft.rfft(v)
                spectrum[int(6000 * len(v) / rate):] = 0
                return np.fft.irfft(spectrum, len(v))
            full = []
            played_low, mono_low = low(played), low(mono)
            worst_like, places = 1.0, []
            for n, t, s, e, f in slices:
                x = mono[s:min(e, s + rate // 20)]                         # its first 50 ms
                at = s - first
                y = played[max(0, at - 400):at + 400 + len(x)]
                c = np.correlate(y, x, 'valid')
                k = int(np.argmax(np.abs(c)))
                z = y[k:k + len(x)]
                full.append(abs(float(np.dot(z, x) / (np.linalg.norm(z) * np.linalg.norm(x) + 1e-30))))
                z, x = played_low[max(0, at - 400) + k:][:len(x)], mono_low[s:s + len(x)]
                worst_like = min(worst_like, abs(float(np.dot(z, x) / (np.linalg.norm(z) * np.linalg.norm(x) + 1e-30))))
                places.append(k - min(400, at))
            spread = max(places) - min(places)
            check(min(full) > 0.9, f'fluidsynth plays the MIDI file on it: every slice sounds as in the source, all frequencies (least likeness {min(full):.3f}, limit 0.9; why: why_likeness.py)')
            check(worst_like > 0.9, f'beside it, below 6 kHz only: which slice plays where (least likeness {worst_like:.3f})')
            check(spread <= 2 * 64, f'fluidsynth: all at the same distance from their places within {spread} frames (it starts notes in blocks of 64)')

print(f'{"FAILED: " + str(len(bad)) if bad else "all ok"}')
raise SystemExit(bool(bad))
