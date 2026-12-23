#!/usr/bin/env python3
"""D-57 section 9: writes the audio of three invented libraries (synthetic sounds, real files). Usage: make_audio.py ROOT BULK
ROOT/Samples (online), ROOT/Drive/Old Drive (goes offline later), ROOT/Disabled Set (turned off). BULK: generated FX, vocal and bass names, so
that the first name update takes long enough to be interrupted."""
import struct, sys
from pathlib import Path
import numpy as np

R = 44100
root, bulk = Path(sys.argv[1]), int(sys.argv[2])

def wav(p, x, smpl_root=None, loop=None, text=None):
    x = np.asarray(x); x = x[:, None] if x.ndim == 1 else x
    d = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2").tobytes(); ch = x.shape[1]
    c = [(b"fmt ", struct.pack("<HHIIHH", 1, ch, R, R * ch * 2, ch * 2, 16)), (b"data", d)]
    if smpl_root is not None:
        l = b"" if loop is None else struct.pack("<6I", 0, 0, loop[0], loop[1], 0, 0)
        c.append((b"smpl", struct.pack("<9I", 0, 0, 22675, smpl_root, 0, 0, 0, 1 if loop else 0, 0) + l))
    if text: c.append((b"LIST", b"INFOICMT" + struct.pack("<I", len(text)) + text))
    b = b"WAVE" + b"".join(i + struct.pack("<I", len(v)) + v + b"\0" * (len(v) % 2) for i, v in c)
    p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b"RIFF" + struct.pack("<I", len(b)) + b)

t = lambda s: np.arange(int(s * R)) / R
tone = lambda hz, s=0.5, a=0.4: a * sum(np.sin(2 * np.pi * hz * k * t(s)) / k for k in (1, 2, 3, 4)) / 1.6
def noise(seed, s=0.4, a=0.4): return a * np.random.default_rng(seed).uniform(-1, 1, int(s * R)) * np.exp(-t(s) * 6)
def drums(bpm, bars, seed):
    n = int(round(bars * 240 / bpm * R)); x = np.zeros(n + R)
    for i in range(bars * 8):
        h = noise(seed + i % 4, 0.12, 0.7 if i % 2 == 0 else 0.3); k = int(i * 30 / bpm * R); x[k:k + len(h)] += h
    return x[:n]

S = root / "Samples"
wav(S / "09 FX/Amun Re FX_01.wav", noise(1)); wav(S / "09 FX/Amun Re FX_02.wav", noise(2)); wav(S / "09 FX/Riser FX 03.wav", noise(3))
wav(S / "09 FX/Mine is a voice FX_04.wav", noise(4)); wav(S / "09 FX/Rejected FX_05.wav", noise(5)); wav(S / "09 FX/Cleared FX_06.wav", noise(6))
wav(S / "Vocals/Vocal chop FX_01.wav", tone(300)); wav(S / "Vocals/Ragga Vox FX 02.wav", tone(280)); wav(S / "Vocals/Female Vocal Phrase Am.wav", tone(220))
wav(S / "ACID LAB/Bass/808_Bass_01_F.wav", tone(43.654, 0.8), smpl_root=60); wav(S / "ACID LAB/Bass/808_Bass_02_G.wav", tone(49.0, 0.8), smpl_root=60)
wav(S / "ACID LAB/Bass/Reese_Bass_F#_174.wav", np.stack([tone(46.25, 1.0), tone(46.6, 1.0)], 1)); wav(S / "ACID LAB/Bass/Sub E.wav", tone(41.2, 1.0))
wav(S / "Breaks/Amen_170.wav", drums(170, 2, 10)); wav(S / "Breaks/Think 168 BPM.wav", drums(168, 2, 20)); wav(S / "Breaks/Jungle Break 172 1bar.wav", drums(172, 1, 30))
wav(S / "Pads/Dark_Pad_Am.wav", tone(220, 2.0)); wav(S / "Pads/Looped Drone C3.wav", tone(130.8, 1.5), smpl_root=48, loop=(1000, 50000))
wav(S / "Drums/Kick 01.wav", tone(55, 0.3)); wav(S / "Drums/Kick 01 copy.wav", tone(55, 0.3)); wav(S / "Drums/Kick 01 tagged.wav", tone(55, 0.3), text=b"another comment ")
wav(S / "Drums/Clipped Snare.wav", np.clip(noise(7, 0.3, 8.0), -1, 1)); wav(S / "Misc/Test123.wav", noise(8)); wav(S / "Misc/T\u00eate \u00e9lectrique.wav", noise(9))
D = root / "Drive/Old Drive"
for i in range(12): wav(D / f"FX/Offline FX_{i:02d}.wav", noise(100 + i))
wav(D / "Bass/Offline 808_Bass_03_D.wav", tone(36.7, 0.6)); wav(D / "Vocals/Offline Vox FX.wav", noise(120))
for i in range(4): wav(root / f"Disabled Set/FX/Asleep FX_{i}.wav", noise(140 + i))
pat = ["09 FX/Bulk/Impact FX_{:04d}", "09 FX/Bulk/Vocal Shout FX_{:04d}", "ACID LAB/Bass/Bulk/808_Bass_{:04d}_F", "Breaks/Bulk/Break {:04d} 170"]
for i in range(bulk): wav(S / (pat[i % 4].format(i) + ".wav"), noise(1000 + i, 0.03))
print(sum(1 for _ in root.rglob("*.wav")), "files")
