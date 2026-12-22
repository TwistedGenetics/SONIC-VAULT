#!/usr/bin/env python3
"""D-57 section 6: deterministic fixtures with known content, written with this file's own WAV writer (no application code).

    python3 fixtures.py OUTDIR      writes tones/, stereo/, library/ and fixtures.json (what each file is, SHA-256 of each)

Every value below is chosen here, not measured. Synthetic signals only: nothing measured on them is real-world accuracy.
"""
import hashlib
import json
import struct
import sys
from pathlib import Path

import numpy as np

RATE = 48000
MID_HZ, MID_AMP, SIDE_HZ, SIDE_AMP = 440.0, 0.30, 1000.0, 0.15   # the stereo reference: L = M + S, R = M - S


def write_wav(path, x, rate=RATE, root=None, loop=None, text=None):
    """32-bit float WAV. root/loop: a smpl chunk; text: a LIST/INFO comment (metadata only, the audio is the same)."""
    x = np.asarray(x, dtype="<f4")
    if x.ndim == 1:
        x = x[:, None]
    n, ch = x.shape
    chunks = [(b"fmt ", struct.pack("<HHIIHHH", 3, ch, rate, rate * ch * 4, ch * 4, 32, 0)), (b"fact", struct.pack("<I", n)), (b"data", x.tobytes())]
    if root is not None or loop is not None:
        loops = b"" if loop is None else struct.pack("<6I", 0, 0, loop[0], loop[1] - 1, 0, 0)
        chunks.append((b"smpl", struct.pack("<9I", 0, 0, 10 ** 9 // rate, 60 if root is None else root, 0, 0, 0, 0 if loop is None else 1, 0) + loops))
    if text:
        t = text.encode() + b"\0"
        t += b"\0" * (len(t) % 2)
        chunks.append((b"LIST", b"INFOICMT" + struct.pack("<I", len(t)) + t))
    body = b"WAVE" + b"".join(i + struct.pack("<I", len(d)) + d + b"\0" * (len(d) % 2) for i, d in chunks)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"RIFF" + struct.pack("<I", len(body)) + body)


def t(seconds):
    return np.arange(int(round(seconds * RATE))) / RATE


def harmonics(hz, amps, seconds=2.0):
    x = np.zeros(int(round(seconds * RATE)))
    for k, a in amps:
        if k * hz < 20000:
            x += a * np.sin(2 * np.pi * k * hz * t(seconds))
    return x


def saw(hz, a=0.25):
    return harmonics(hz, [(k, a / k) for k in range(1, 400)])


def square(hz, a=0.3):
    return harmonics(hz, [(k, a / k) for k in range(1, 400, 2)])


def distorted(hz):
    """tanh(3 sin): only odd harmonics, taken from its own Fourier series so that nothing folds back."""
    p = np.arange(65536) / 65536
    c = np.fft.rfft(np.tanh(3 * np.sin(2 * np.pi * p))) / 32768
    return harmonics(hz, [(k, 0.4 * -c[k].imag) for k in range(1, 100, 2)])


def chord(notes):
    x = sum(harmonics(440 * 2 ** ((n - 69) / 12), [(1, 0.12), (2, 0.05), (3, 0.03), (4, 0.015)], 3.0) for n in notes)
    return x * np.minimum(1, (3.0 - t(3.0)) / 0.05)


def drums(bpm, bars, seed):
    """Kick on 1 and 3, snare on 2 and 4, hats on eighths, exactly on the grid."""
    rng = np.random.default_rng(seed)
    beat = 60 / bpm
    x = np.zeros(int(round(bars * 4 * beat * RATE)))

    def put(at, s):
        i = int(round(at * RATE))
        s = s[: max(0, len(x) - i)]
        x[i:i + len(s)] += s
    tk, ts, th = t(0.25), t(0.18), t(0.04)
    for b in range(bars * 4):
        if b % 2 == 0:
            put(b * beat, 0.6 * np.sin(2 * np.pi * (50 * tk + 6 * (1 - np.exp(-tk * 30)))) * np.exp(-tk * 14))
        else:
            put(b * beat, 0.35 * rng.standard_normal(len(ts)) * np.exp(-ts * 25) * 0.6)
        for e in (0, 0.5):
            put((b + e) * beat, 0.12 * rng.standard_normal(len(th)) * np.exp(-th * 120))
    return x


def percussion(seed):
    rng = np.random.default_rng(seed)
    return 0.4 * rng.standard_normal(RATE) * np.exp(-t(1.0) * 12) * 0.5


def main(out):
    out = Path(out)
    d = {}

    def add(rel, x, note, **kw):
        info = {k: kw.pop(k) for k in ("hz", "midi", "root", "expect") if k in kw}
        if "root" in info:
            kw["root"] = info["root"]
        write_wav(out / rel, x, **kw)
        d[rel] = dict(note=note, sha256=hashlib.sha256((out / rel).read_bytes()).hexdigest(), **info)

    tones = [("sine_55", harmonics(55, [(1, 0.5)]), 55.0), ("sine_440", harmonics(440, [(1, 0.5)]), 440.0), ("saw_55", saw(55), 55.0),
             ("square_55", square(55), 55.0), ("distorted_bass_55", distorted(55), 55.0),
             ("detuned_bass_55_plus20c", harmonics(55 * 2 ** (20 / 1200), [(1, 0.4), (2, 0.15), (3, 0.08)]), 55 * 2 ** (20 / 1200))]
    for name, x, hz in tones:
        add(f"tones/{name}.wav", x, "tone", hz=hz)
    m = MID_AMP * np.sin(2 * np.pi * MID_HZ * t(2.0))
    s = SIDE_AMP * np.sin(2 * np.pi * SIDE_HZ * t(2.0))
    add("stereo/mid440_side1000.wav", np.stack([m + s, m - s], 1), "mid 0.30 at 440 Hz, side 0.15 at 1000 Hz")
    add("stereo/mid_only.wav", np.stack([m, m], 1), "side is zero: width must change nothing")
    add("stereo/side_only.wav", np.stack([s, -s], 1), "mid is zero: width 0 must give silence")
    add("stereo/mono_file.wav", m, "one channel: there is no side; a width stage must be refused, not skipped")
    # the analysis library (file names say nothing about pitch, key or tempo, so nothing can be read from them)
    L = "library/"
    for n, (name, x, hz) in enumerate(tones):
        add(f"{L}item_{n:02d}.wav", x, name, hz=hz, expect=dict(root={33: 33, 69: 69}[int(round(69 + 12 * np.log2(hz / 440)))]))
    add(L + "item_10.wav", chord([60, 64, 67]), "C major triad", expect=dict(root=None, key="C major"))
    add(L + "item_11.wav", chord([57, 60, 64]), "A minor triad", expect=dict(root=None, key="A minor"))
    add(L + "item_12.wav", percussion(12), "unpitched percussion", expect=dict(root=None, key=None, bpm=None))
    add(L + "item_13.wav", drums(140, 1, 13), "one bar at 140 BPM (1.714 s)", expect=dict(bpm=140.0, short=True))
    add(L + "item_14.wav", drums(120, 4, 14), "four bars at 120 BPM (8 s)", expect=dict(bpm=120.0))
    add(L + "item_15.wav", harmonics(440, [(1, 0.4), (2, 0.1)]), "A4 with a smpl chunk that says C4 (60)", hz=440.0, root=60, expect=dict(root=69, embedded=60))
    dup = harmonics(330, [(1, 0.3), (2, 0.1)])
    add(L + "item_20.wav", dup, "duplicate set: first", expect=dict(group="dup"))
    add(L + "copies/item_20.wav", dup, "duplicate set: exact copy in another folder", expect=dict(group="dup"))
    add(L + "item_21_renamed.wav", dup, "duplicate set: exact copy, renamed", expect=dict(group="dup"))
    add(L + "item_22.wav", dup, "the same audio with a comment chunk", text="other metadata", expect=dict(group="same_audio"))
    add(L + "item_23.wav", harmonics(220, [(1, 0.3), (2, 0.1)]), "a distinct note, A3", expect=dict(root=57, group="alone"))
    add(L + "item_24.wav", harmonics(440 * 2 ** (-10 / 12), [(1, 0.3), (2, 0.1)]), "a distinct note, B3", expect=dict(root=59, group="alone"))
    add(L + "item_25.wav", 0.1 * np.random.default_rng(25).standard_normal(2 * RATE), "unrelated recording: noise", expect=dict(root=None, group="alone"))
    (out / "fixtures.json").write_text(json.dumps(d, indent=1) + "\n")
    print(f"{len(d)} fixtures in {out}")


if __name__ == "__main__":
    main(sys.argv[1])
