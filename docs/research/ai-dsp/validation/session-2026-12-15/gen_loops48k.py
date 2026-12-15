"""20 generated loops at 48 kHz (drum loops and chord loops, 4 to 8 s), for the suggestion-pass cost comparison.
Independent generator (NumPy); ground truth is not used here, only the before/after comparison of stored results."""
import sys, os, wave
import numpy as np
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
sr = 48000
rng = np.random.default_rng(11)
def write(name, x):
    x = np.clip(x / max(1e-9, np.max(np.abs(x))) * 0.8, -1, 1)
    with wave.open(os.path.join(out, name), "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr)
        w.writeframes((x * 32767).astype("<i2").tobytes())
for i in range(10):
    bpm = 120 + 6 * i
    beats = 16
    n = int(round(beats * 60 / bpm * sr))
    x = np.zeros(n)
    for b in range(beats * 4):
        t0 = int(round(b * 15 / bpm * sr))
        if b % 4 == 0:
            k = np.arange(min(int(0.3 * sr), n - t0)) / sr
            x[t0:t0 + len(k)] += np.sin(2 * np.pi * (50 + 100 * np.exp(-k / 0.03)) * k) * np.exp(-k / 0.2)
        if b % 8 == 4:
            k = np.arange(min(int(0.2 * sr), n - t0)) / sr
            x[t0:t0 + len(k)] += 0.6 * rng.standard_normal(len(k)) * np.exp(-k / 0.05)
        if b % 2 == 1:
            k = np.arange(min(int(0.05 * sr), n - t0)) / sr
            x[t0:t0 + len(k)] += 0.2 * np.diff(rng.standard_normal(len(k) + 1)) * np.exp(-k / 0.01)
    write(f"Drum_Loop_{bpm}_{i}.wav", x)
for i in range(10):
    tonic = (i * 5) % 12
    chords = [(0, 4), (5, 4), (7, 4), (0, 4)] if i % 2 == 0 else [(0, 3), (5, 3), (7, 4), (0, 3)]
    seg = int(0.9 * sr)
    x = []
    for root, third in chords:
        t = np.arange(seg) / sr
        c = np.zeros(seg)
        for m in (60 + tonic + root, 60 + tonic + root + third, 60 + tonic + root + 7, 36 + tonic + root):
            f = 440 * 2 ** ((m - 69) / 12)
            for h in range(1, 10):
                if h * f < 0.45 * sr: c += np.sin(2 * np.pi * h * f * t) / h
        x.append(c * np.minimum(1, np.minimum(t / 0.005, (seg / sr - t) / 0.05)))
    write(f"Chord_Loop_{i}.wav", np.concatenate(x))
